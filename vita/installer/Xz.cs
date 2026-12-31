// Unpacks .tar.xz: Windows 10's own tar can't. Only what xz itself writes for such an archive (LZMA2, no other filter); that nothing is damaged is known
// beforehand, from the archive's SHA-256. C# 5, for the compiler every Windows has.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

class XzStream : Stream {
    readonly Stream from;
    byte[] window; // the dictionary, around and around
    int at;        // where the next byte goes in it
    readonly byte[] piece = new byte[1 << 21]; // of what comes out
    int pieceSize, pieceAt;
    readonly byte[] packed = new byte[1 << 16];
    bool inBlock, ended;
    int checkSize;
    long blockRead; // bytes since the block began, for its padding

    public XzStream(Stream from) {
        this.from = from;
        var h = new byte[12];
        Fill(h, 12);
        if (h[0] != 0xFD || h[1] != '7' || h[2] != 'z' || h[3] != 'X' || h[4] != 'Z') throw new InvalidDataException("not an .xz file");
        checkSize = new[] {0, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 32, 64, 64, 64}[h[7] & 15];
    }

    byte One() {
        int b = from.ReadByte();
        if (b < 0) throw new EndOfStreamException();
        blockRead++;
        return (byte)b;
    }
    void Fill(byte[] to, int n) {
        for (int done = 0; done < n;) {
            int r = from.Read(to, done, n - done);
            if (r <= 0) throw new EndOfStreamException();
            done += r;
        }
        blockRead += n;
    }

    bool BeginBlock() {
        blockRead = 0;
        int size = One();
        if (size == 0) return false; // the index: all blocks are done
        var h = new byte[(size + 1) * 4];
        Fill(h, h.Length - 1); // it begins with the flags
        int i = 1;
        Func<ulong> number = () => {
            ulong v = 0;
            for (int shift = 0;; shift += 7) {
                byte b = h[i++];
                v |= (ulong)(b & 127) << shift;
                if (b < 128) return v;
            }
        };
        if ((h[0] & 0x40) != 0) number();
        if ((h[0] & 0x80) != 0) number();
        if ((h[0] & 3) != 0 || number() != 0x21 || number() != 1) throw new InvalidDataException("an .xz file with other filters");
        int bits = h[i];
        long dictionary = bits == 40 ? uint.MaxValue : (long)(2 | bits & 1) << (bits / 2 + 11);
        if (dictionary > 1 << 28) throw new InvalidDataException("an .xz file with too large a dictionary");
        window = new byte[dictionary];
        at = 0;
        return true;
    }

    // the next piece of the block, at most 2 MB; false: that was all
    bool NextPiece() {
        for (;;) {
            if (ended) return false;
            if (!inBlock && !(inBlock = BeginBlock())) return !(ended = true);
            int control = One();
            if (control == 0) {
                while (blockRead % 4 != 0) One();
                for (int i = 0; i < checkSize; i++) One();
                inBlock = false;
                continue;
            }
            pieceAt = 0;
            if (control == 1 || control >= 0xE0) { // nothing before counts any more
                at = 0;
                total = 0;
                window[window.Length - 1] = 0;
            }
            if (control < 0x80) { // as it is
                pieceSize = (One() << 8 | One()) + 1;
                Fill(piece, pieceSize);
                for (int i = 0; i < pieceSize; i++) {
                    window[at] = piece[i];
                    if (++at == window.Length) at = 0;
                }
                total += pieceSize;
                return true;
            }
            pieceSize = ((control & 31) << 16 | One() << 8 | One()) + 1;
            int size = (One() << 8 | One()) + 1, reset = control >> 5 & 3;
            if (reset >= 2) {
                int p = One();
                lc = p % 9;
                p /= 9;
                pb = p / 5;
                lp = p % 5;
            }
            if (reset >= 1) ResetState();
            Fill(packed, size);
            Decode();
            return true;
        }
    }

    // ---- LZMA, as in Igor Pavlov's specification ----

    int lc, lp, pb, state;
    uint rep0, rep1, rep2, rep3, range, code;
    int packedAt;
    static ushort[] Half(int n) {
        var p = new ushort[n];
        for (int i = 0; i < n; i++) p[i] = 1024;
        return p;
    }
    class Lengths {
        public ushort[] Choice = Half(2), Low = Half(16 << 3), Middle = Half(16 << 3), High = Half(256);
    }
    ushort[] literals, isMatch, isRep, isRep0, isRep1, isRep2, isRep0Long, slots, special, align;
    Lengths lengths, repLengths;
    void ResetState() {
        state = 0;
        rep0 = rep1 = rep2 = rep3 = 0;
        literals = Half(0x300 << (lc + lp));
        isMatch = Half(12 << 4);
        isRep = Half(12);
        isRep0 = Half(12);
        isRep1 = Half(12);
        isRep2 = Half(12);
        isRep0Long = Half(12 << 4);
        slots = Half(4 << 6);
        special = Half(115);
        align = Half(16);
        lengths = new Lengths();
        repLengths = new Lengths();
    }
    uint Bit(ushort[] p, int i) {
        uint bound = (range >> 11) * p[i], bit;
        if (code < bound) {
            range = bound;
            p[i] += (ushort)((2048 - p[i]) >> 5);
            bit = 0;
        } else {
            range -= bound;
            code -= bound;
            p[i] -= (ushort)(p[i] >> 5);
            bit = 1;
        }
        if (range < 1u << 24) {
            range <<= 8;
            code = code << 8 | packed[packedAt++ & 0xFFFF];
        }
        return bit;
    }
    uint Tree(ushort[] p, int from, int bits) {
        uint m = 1;
        for (int i = 0; i < bits; i++) m = m << 1 | Bit(p, from + (int)m);
        return m - (1u << bits);
    }
    uint Reverse(ushort[] p, int from, int bits) {
        uint m = 1, v = 0;
        for (int i = 0; i < bits; i++) {
            uint b = Bit(p, from + (int)m);
            m = m << 1 | b;
            v |= b << i;
        }
        return v;
    }
    int LengthOf(Lengths l, int posState) {
        if (Bit(l.Choice, 0) == 0) return (int)Tree(l.Low, posState << 3, 3);
        if (Bit(l.Choice, 1) == 0) return 8 + (int)Tree(l.Middle, posState << 3, 3);
        return 16 + (int)Tree(l.High, 0, 8);
    }
    long total; // bytes since the dictionary began: their low bits choose the probabilities
    void Decode() {
        packedAt = 1;
        range = uint.MaxValue;
        code = 0;
        for (int i = 0; i < 4; i++) code = code << 8 | packed[packedAt++];
        int done = 0;
        byte[] w = window;
        while (done < pieceSize) {
            int posState = (int)total & (1 << pb) - 1;
            if (Bit(isMatch, (state << 4) + posState) == 0) {
                byte before = w[at == 0 ? w.Length - 1 : at - 1];
                int from = 0x300 * ((((int)total & (1 << lp) - 1) << lc) + (before >> (8 - lc)));
                uint symbol = 1;
                if (state >= 7) {
                    uint match = Back(rep0);
                    do {
                        uint matchBit = match >> 7 & 1;
                        match <<= 1;
                        uint bit = Bit(literals, from + (int)((1 + matchBit << 8) + symbol));
                        symbol = symbol << 1 | bit;
                        if (matchBit != bit) break;
                    } while (symbol < 0x100);
                }
                while (symbol < 0x100) symbol = symbol << 1 | Bit(literals, from + (int)symbol);
                Put((byte)symbol, ref done);
                state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
                continue;
            }
            int length;
            if (Bit(isRep, state) != 0) {
                if (Bit(isRep0, state) == 0) {
                    if (Bit(isRep0Long, (state << 4) + posState) == 0) {
                        state = state < 7 ? 9 : 11;
                        Put(Back(rep0), ref done);
                        continue;
                    }
                } else {
                    uint distance;
                    if (Bit(isRep1, state) == 0) distance = rep1;
                    else {
                        if (Bit(isRep2, state) == 0) distance = rep2;
                        else {
                            distance = rep3;
                            rep3 = rep2;
                        }
                        rep2 = rep1;
                    }
                    rep1 = rep0;
                    rep0 = distance;
                }
                length = LengthOf(repLengths, posState);
                state = state < 7 ? 8 : 11;
            } else {
                rep3 = rep2;
                rep2 = rep1;
                rep1 = rep0;
                length = LengthOf(lengths, posState);
                state = state < 7 ? 7 : 10;
                int slot = (int)Tree(slots, (length < 4 ? length : 3) << 6, 6);
                if (slot < 4) rep0 = (uint)slot;
                else {
                    int direct = (slot >> 1) - 1;
                    uint d = (uint)(2 | slot & 1) << direct;
                    if (slot < 14) d += Reverse(special, (int)d - slot, direct);
                    else {
                        uint v = 0;
                        for (int i = 0; i < direct - 4; i++) {
                            range >>= 1;
                            code -= range;
                            uint t = 0 - (code >> 31);
                            code += range & t;
                            if (range < 1u << 24) {
                                range <<= 8;
                                code = code << 8 | packed[packedAt++ & 0xFFFF];
                            }
                            v = (v << 1) + t + 1;
                        }
                        d += v << 4;
                        d += Reverse(align, 0, 4);
                    }
                    rep0 = d;
                }
            }
            if (rep0 >= (ulong)w.Length || rep0 >= total) throw new InvalidDataException("the .xz file is damaged");
            int source = at - (int)rep0 - 1;
            if (source < 0) source += w.Length;
            for (length += 2; length > 0; length--) {
                if (done == pieceSize) throw new InvalidDataException("the .xz file is damaged");
                Put(w[source], ref done);
                if (++source == w.Length) source = 0;
            }
        }
    }
    byte Back(uint distance) {
        int i = at - (int)distance - 1;
        return window[i < 0 ? i + window.Length : i];
    }
    void Put(byte b, ref int done) {
        window[at] = b;
        if (++at == window.Length) at = 0;
        piece[done++] = b;
        total++;
    }

    public override int Read(byte[] to, int offset, int count) {
        if (pieceAt == pieceSize && !NextPiece()) return 0;
        int n = Math.Min(count, pieceSize - pieceAt);
        Buffer.BlockCopy(piece, pieceAt, to, offset, n);
        pieceAt += n;
        return n;
    }
    public override bool CanRead { get { return true; } }
    public override bool CanSeek { get { return false; } }
    public override bool CanWrite { get { return false; } }
    public override long Length { get { throw new NotSupportedException(); } }
    public override long Position { get { throw new NotSupportedException(); } set { throw new NotSupportedException(); } }
    public override void Flush() {}
    public override long Seek(long o, SeekOrigin s) { throw new NotSupportedException(); }
    public override void SetLength(long v) { throw new NotSupportedException(); }
    public override void Write(byte[] b, int o, int n) { throw new NotSupportedException(); }
}

static class Tar {
    static bool Fill(Stream s, byte[] b, int n) {
        for (int done = 0; done < n;) {
            int r = s.Read(b, done, n - done);
            if (r <= 0) return false;
            done += r;
        }
        return true;
    }
    static string Field(byte[] h, int at, int n) {
        int end = Array.IndexOf(h, (byte)0, at, n);
        return Encoding.UTF8.GetString(h, at, (end < 0 ? at + n : end) - at);
    }
    // each file whose place `where` gives; null: not wanted. `progress` gets how many files there were
    public static int Extract(Stream s, Func<string, string> where, Action<int> progress) {
        var h = new byte[512];
        var block = new byte[1 << 16];
        string longName = null;
        int written = 0;
        for (int seen = 0; Fill(s, h, 512) && h[0] != 0; seen++) {
            string name = Field(h, 0, 100), prefix = Field(h, 257, 5) == "ustar" ? Field(h, 345, 155) : "";
            if (prefix != "" && h[263] == '0') name = prefix + "/" + name;
            long size = Convert.ToInt64("0" + Field(h, 124, 12).Trim(' ', '\0'), 8);
            char type = (char)h[156];
            if (type == 'L' || type == 'x') { // the next one's name, longer than there is room for
                var b = new byte[size];
                Fill(s, b, (int)size);
                Fill(s, h, (int)((512 - size % 512) % 512));
                string text = Encoding.UTF8.GetString(b).TrimEnd('\0');
                if (type == 'L') longName = text;
                else
                    foreach (string line in text.Split('\n'))
                        if (line.Contains(" path=")) longName = line.Substring(line.IndexOf(" path=") + 6);
                continue;
            }
            if (longName != null) name = longName;
            longName = null;
            string to = type == '0' || type == '\0' || type == '1' ? where(name) : null;
            if (type == '1') { // the same file as an earlier one, which has to be wanted, too
                string first = to == null ? null : where(Field(h, 157, 100));
                if (first != null && File.Exists(first)) {
                    Directory.CreateDirectory(Path.GetDirectoryName(to));
                    File.Copy(first, to, true);
                    written++;
                }
                continue;
            }
            if (to != null) {
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                written++;
            }
            using (var f = to == null ? null : File.Create(to))
                for (long left = (size + 511) / 512 * 512, real = size; left > 0;) {
                    int n = (int)Math.Min(left, block.Length);
                    if (!Fill(s, block, n)) throw new EndOfStreamException();
                    if (f != null) f.Write(block, 0, (int)Math.Min(n, real));
                    real = Math.Max(0, real - n);
                    left -= n;
                }
            progress(seen);
        }
        return written;
    }
}
