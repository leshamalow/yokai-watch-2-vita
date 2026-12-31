// Gets the files to the console: over VitaShell's FTP server, or onto its card, which VitaShell shows as a drive over a cable.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

class Told : Exception { // something for the player to read
    public Told(string what) : base(what) {}
}

class Item {
    public string From, To; // `To`: from the card's root on, "data/ykw2/rom/..."
    public long Start, Size; // a part of the file
}

abstract class Target {
    public const string ROM = "data/ykw2/rom";
    public abstract long SizeOf(string path); // -1: it isn't there
    public abstract void Put(Item item, Action<int> moved, CancellationToken stop);
    public abstract void MakeFolders();
    public abstract long PartSize { get; }
    public virtual bool? HasShaderCompiler() { return null; } // null: it can't be seen from here
}

// VitaShell's server is a small one: a connection for each part, and a file whose transfer is cut is deleted. So only the part being sent is lost
class Ftp : Target {
    readonly string host;
    readonly int port;
    public Ftp(string address) {
        var m = Regex.Match(address.Trim(), @"^(?:ftp://)?([0-9A-Za-z.\-]+)(?::(\d+))?/?$");
        if (!m.Success) throw new Told(L.T("Cette adresse n'est pas de la forme 192.168.1.20:1337.", "The address should look like 192.168.1.20:1337."));
        host = m.Groups[1].Value;
        port = m.Groups[2].Success ? int.Parse(m.Groups[2].Value) : 1337;
    }
    public override long PartSize { get { return 64L << 20; } }

    class Session : IDisposable {
        readonly TcpClient control;
        readonly NetworkStream stream;
        readonly string host;
        public Session(string host, int port) {
            this.host = host;
            control = Connect(host, port);
            stream = control.GetStream();
            stream.ReadTimeout = 30000;
            Reply();
            Ask("USER anonymous");
            Ask("PASS anonymous");
            Ask("TYPE I");
        }
        public static TcpClient Connect(string host, int port) {
            var c = new TcpClient();
            var r = c.BeginConnect(host, port, null, null);
            if (!r.AsyncWaitHandle.WaitOne(8000)) {
                c.Close();
                throw new IOException(L.T("pas de réponse", "no answer"));
            }
            c.EndConnect(r);
            c.NoDelay = true;
            return c;
        }
        public string Reply() {
            for (;;) {
                var line = new StringBuilder();
                for (int b; (b = stream.ReadByte()) != '\n';) {
                    if (b < 0) throw new IOException(L.T("la Vita a coupé", "the Vita closed the connection"));
                    if (b != '\r') line.Append((char)b);
                }
                string s = line.ToString();
                if (s.Length > 3 && s[3] == '-') continue;
                return s;
            }
        }
        public void Say(string command) {
            var b = Encoding.UTF8.GetBytes(command + "\r\n");
            stream.Write(b, 0, b.Length);
        }
        public string Ask(string command) {
            Say(command);
            return Reply();
        }
        public TcpClient Data(string command) {
            var m = Regex.Match(Ask("PASV"), @"(\d+),(\d+)\)?[^\d,]*$");
            if (!m.Success) throw new IOException("PASV");
            var c = Connect(host, int.Parse(m.Groups[1].Value) * 256 + int.Parse(m.Groups[2].Value));
            string r = Ask(command);
            if (r[0] != '1') {
                c.Close();
                throw new IOException(r);
            }
            return c;
        }
        public void Dispose() { control.Close(); }
    }

    static string Full(string path) { return "ux0:/" + path; }
    public override long SizeOf(string path) {
        using (var s = new Session(host, port)) {
            string r = s.Ask("SIZE " + (path.Contains(":") ? path : Full(path)));
            long n;
            return r.StartsWith("213") && long.TryParse(r.Substring(4).Trim(), out n) ? n : -1;
        }
    }
    public override void MakeFolders() {
        using (var s = new Session(host, port)) {
            s.Ask("MKD " + Full("data/ykw2"));
            s.Ask("MKD " + Full(ROM));
        }
    }
    public override bool? HasShaderCompiler() {
        return SizeOf("ur0:/data/libshacccg.suprx") > 0 || SizeOf("ur0:/data/external/libshacccg.suprx") > 0 || SizeOf("ux0:/data/libshacccg.suprx") > 0;
    }
    public override void Put(Item item, Action<int> moved, CancellationToken stop) {
        string path = Full(item.To);
        using (var s = new Session(host, port)) {
            using (var f = File.OpenRead(item.From))
            using (var c = s.Data("STOR " + path)) {
                c.SendBufferSize = 2 << 20; // the Vita's Wi-Fi answers slowly: a small one would spend its time waiting
                c.SendTimeout = 60000;
                var to = c.GetStream();
                var block = new byte[256 << 10];
                f.Position = item.Start;
                for (long left = item.Size; left > 0;) {
                    stop.ThrowIfCancellationRequested();
                    int n = f.Read(block, 0, (int)Math.Min(left, block.Length));
                    if (n <= 0) throw new EndOfStreamException();
                    to.Write(block, 0, n);
                    left -= n;
                    moved(n);
                }
                c.Client.Shutdown(SocketShutdown.Send);
            }
            s.Reply();
        }
        if (SizeOf(item.To) != item.Size) throw new IOException(L.T("le fichier est arrivé incomplet : la carte est-elle pleine ?", "the file arrived incomplete: is the card full?"));
        // and a sample of it, read back
        int length = (int)Math.Min(item.Size, 128 << 10);
        long at = (long)(new Random().NextDouble() * (item.Size - length));
        byte[] here = new byte[length], there = new byte[length];
        using (var f = File.OpenRead(item.From)) {
            f.Position = item.Start + at;
            for (int done = 0; done < length;) done += f.Read(here, done, length - done);
        }
        using (var s = new Session(host, port)) {
            if (at > 0) s.Ask("REST " + at);
            using (var c = s.Data("RETR " + path)) {
                var from = c.GetStream();
                from.ReadTimeout = 30000;
                for (int done = 0; done < length;) {
                    int n = from.Read(there, done, length - done);
                    if (n <= 0) throw new IOException(L.T("la relecture s'est arrêtée", "reading it back stopped"));
                    done += n;
                }
            }
        }
        for (int i = 0; i < length; i++)
            if (here[i] != there[i]) throw new IOException(L.T("le fichier relu est différent", "the file reads back differently"));
    }
}

class Card : Target { // a folder: the card's, or one to copy from later
    readonly string root;
    public Card(string root) { this.root = root; }
    public override long PartSize { get { return 1L << 30; } } // some cards can't have files of 4 GB
    string Full(string path) { return Path.Combine(root, path.Replace('/', '\\')); }
    public override long SizeOf(string path) {
        var f = new FileInfo(Full(path));
        return f.Exists ? f.Length : -1;
    }
    public override void MakeFolders() { Directory.CreateDirectory(Full(ROM)); }
    public override void Put(Item item, Action<int> moved, CancellationToken stop) {
        string to = Full(item.To), part = to + ".part";
        using (var f = File.OpenRead(item.From))
        using (var t = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None, 1 << 20)) {
            var block = new byte[1 << 20];
            f.Position = item.Start;
            for (long left = item.Size; left > 0;) {
                stop.ThrowIfCancellationRequested();
                int n = f.Read(block, 0, (int)Math.Min(left, block.Length));
                if (n <= 0) throw new EndOfStreamException();
                t.Write(block, 0, n);
                left -= n;
                moved(n);
            }
            t.Flush(true);
        }
        if (File.Exists(to)) File.Delete(to);
        File.Move(part, to);
    }
    // a drive that has the folders of a Vita's card
    public static string Find() {
        foreach (var d in DriveInfo.GetDrives()) {
            try {
                if (d.IsReady && Directory.Exists(d.Name + "app") && Directory.Exists(d.Name + "data") && (Directory.Exists(d.Name + "appmeta") || Directory.Exists(d.Name + "license"))) return d.Name;
            } catch (IOException) {}
        }
        return null;
    }
}

static class Dumps {
    // the padding at the end of a cartridge's copy isn't needed
    public static long Useful(string path) {
        long all = new FileInfo(path).Length, end = 0;
        var h = new byte[0x200];
        using (var f = File.OpenRead(path))
            if (f.Read(h, 0, h.Length) < h.Length || Encoding.ASCII.GetString(h, 0x100, 4) != "NCSD") return all;
        for (int i = 0; i < 8; i++) end = Math.Max(end, ((long)BitConverter.ToUInt32(h, 0x120 + 8 * i) + BitConverter.ToUInt32(h, 0x124 + 8 * i)) * 0x200);
        return Math.Min(all, end);
    }
    public static List<Item> Parts(string path, string to, long size) {
        var l = new List<Item>();
        long all = Useful(path);
        for (long at = 0; at < all; at += size) l.Add(new Item { From = path, To = to + "." + l.Count.ToString("000", CultureInfo.InvariantCulture), Start = at, Size = Math.Min(size, all - at) });
        return l;
    }
}
