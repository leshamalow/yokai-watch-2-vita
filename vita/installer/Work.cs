// From the player's copy of the game to its code for the Vita, as vita/build_game.ps1 does it, with nothing to install: the recompiler is in this
// program, and the compiler, VitaSDK's, is fetched from its makers. Nothing of the game leaves the PC but for the player's own console.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

// What this program starts, and what that starts in turn, ends with it, even when it is killed: compilers left behind would write what the next run writes
static class Leash {
    [StructLayout(LayoutKind.Sequential)] public struct Limits { // JOBOBJECT_EXTENDED_LIMIT_INFORMATION
        public long ProcessTime, JobTime;
        public uint Flags;
        public UIntPtr Least, Most;
        public uint Active;
        public UIntPtr Affinity;
        public uint Priority, Scheduling;
        public ulong Reads, Writes, Others, ReadBytes, WriteBytes, OtherBytes;
        public UIntPtr ProcessMemory, JobMemory, PeakProcess, PeakJob;
    }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr security, string name);
    [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int what, ref Limits limits, int size);
    [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll")] static extern bool TerminateJobObject(IntPtr job, uint code);
    static readonly IntPtr job = Make();
    static IntPtr Make() {
        IntPtr j = CreateJobObject(IntPtr.Zero, null);
        var l = new Limits { Flags = 0x2000 }; // KILL_ON_JOB_CLOSE
        return j != IntPtr.Zero && SetInformationJobObject(j, 9, ref l, Marshal.SizeOf(l)) ? j : IntPtr.Zero;
    }
    public static void Put(Process p) {
        try { if (job != IntPtr.Zero) AssignProcessToJobObject(job, p.Handle); } catch (InvalidOperationException) {} // it has ended already
    }
    public static void EndAll() { if (job != IntPtr.Zero) TerminateJobObject(job, 1); }
}

class Version_ { // as runtime/src/frontend/games.h has them
    public string Id, Binary, French, English;
    public static readonly Version_[] All = {
        New("00040000001B2900", "yw2_eur", "Spectres Psychiques (Europe)", "Psychic Specters (Europe)"),
        New("000400000019AB00", "yw2bf_eur", "Esprits farceurs (Europe)", "Bony Spirits (Europe)"),
        New("000400000019AC00", "yw2bf_eur", "Fantômes bouffis (Europe)", "Fleshy Souls (Europe)"),
        New("00040000001B2700", "yw2", "Spectres Psychiques (États-Unis)", "Psychic Specters (USA)"),
        New("000400000019A900", "yw2bf", "Esprits farceurs (États-Unis)", "Bony Spirits (USA)"),
        New("000400000019AA00", "yw2bf", "Fantômes bouffis (États-Unis)", "Fleshy Souls (USA)"),
        New("0004000000155100", "yw2_jpn", "Shin'uchi (Japon)", "Shin'uchi (Japan)"),
        New("000400000012F900", "yw2bf_jpn", "Ganso (Japon)", "Ganso (Japan)"),
        New("000400000012F800", "yw2bf_jpn", "Honke (Japon)", "Honke (Japan)"),
        New("00040000001B2A00", "yw2_kor", "Spectres Psychiques (Corée)", "Psychic Specters (Korea)"),
        New("000400000019AE00", "yw2bf_kor", "Esprits farceurs (Corée)", "Bony Spirits (Korea)"),
        New("000400000019AF00", "yw2bf_kor", "Fantômes bouffis (Corée)", "Fleshy Souls (Korea)"),
    };
    static Version_ New(string id, string binary, string fr, string en) { return new Version_ { Id = id, Binary = binary, French = fr, English = en }; }
    public string Name { get { return L.T(French, English); } }
    public bool Shares { get { return Binary.StartsWith("yw2bf"); } }
}

static class L {
    public static bool French = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "fr";
    public static string T(string fr, string en) { return French ? fr : en; }
}

class Work {
    // VitaSDK's compiler, as its makers have published it: the version this was tried with, and nothing else
    public const string SDK = "https://github.com/vitasdk/autobuilds/releases/download/sdk-snapshot-20261226.1046.1/vitasdk-core-0.20261226.337-1-x86_64-w64-mingw32.pkg.tar.xz";
    public const string SDK_SHA256 = "616e5f3bee8c54a4c91723cca63a9cae862194bb32005df58e214655849bbdc1";
    const long SDK_SIZE = 61302568;
    // what is needed of it, out of 500 MB
    static readonly string[] WANTED = {
        "bin/arm-vita-eabi-gcc-*.exe", "bin/arm-vita-eabi-gcc.exe", "bin/vita-elf-create.exe", "bin/vita-make-fself.exe", "arm-vita-eabi/bin/as.exe", "arm-vita-eabi/bin/ld.bfd.exe", "arm-vita-eabi/bin/ld.exe",
        "lib/gcc/arm-vita-eabi/*/cc1.exe", "lib/gcc/arm-vita-eabi/*/collect2.exe", "lib/gcc/arm-vita-eabi/*/libgcc.a", "lib/gcc/arm-vita-eabi/*/include/*", "lib/gcc/arm-vita-eabi/*/include-fixed/*",
        "lib/gcc/arm-vita-eabi/*/liblto_plugin.dll", "arm-vita-eabi/include/*.h", "arm-vita-eabi/include/sys/*", "arm-vita-eabi/include/machine/*", "arm-vita-eabi/include/bits/*", "arm-vita-eabi/lib/libc.a", "arm-vita-eabi/lib/libm.a", "arm-vita-eabi/lib/ldscripts/*",
    };

    public readonly string Root; // a folder of its own
    public Action<string> Log = delegate {};
    public CancellationToken Stop;
    public int Jobs;
    public string SdkFile; // for tests: the archive, instead of fetching it

    public Work(string root) {
        Root = root;
        Directory.CreateDirectory(root);
        // each compiler takes up to 300 MB
        long free = (long)Memory() >> 20;
        Jobs = (int)Math.Max(1, Math.Min(Environment.ProcessorCount - (Environment.ProcessorCount > 2 ? 1 : 0), free / 450));
    }
    public static string DefaultRoot() {
        // the compiler can't read every letter there is in a user's name
        string mine = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if (mine.Any(c => c > 126)) mine = Environment.GetEnvironmentVariable("PUBLIC") ?? @"C:\Users\Public";
        return Path.Combine(mine, "YokaiWatch2Vita");
    }

    [StructLayout(LayoutKind.Sequential)]
    struct MemoryStatus {
        public uint Length, Load;
        public ulong Total, Free, TotalPage, FreePage, TotalVirtual, FreeVirtual, FreeExtended;
    }
    [DllImport("kernel32.dll")] static extern bool GlobalMemoryStatusEx(ref MemoryStatus m);
    static ulong Memory() {
        var m = new MemoryStatus { Length = 64 };
        return GlobalMemoryStatusEx(ref m) ? m.Free : 2UL << 30;
    }

    string At(string path) { return Path.Combine(Root, path.Replace('/', '\\')); }
    public static byte[] Inside(string name) {
        using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) {
            var b = new byte[s.Length];
            for (int done = 0; done < b.Length;) done += s.Read(b, done, b.Length - done);
            return b;
        }
    }
    void Unpack(string name, string to) {
        byte[] b = Inside(name);
        if (File.Exists(At(to)) && new FileInfo(At(to)).Length == b.Length && File.ReadAllBytes(At(to)).SequenceEqual(b)) return;
        Directory.CreateDirectory(Path.GetDirectoryName(At(to)));
        File.WriteAllBytes(At(to), b);
    }

    // runs in Root, so that paths stay short and plain; what it says goes to the log
    int Run(string exe, string arguments, out string said) {
        var text = new StringBuilder();
        var p = new Process { StartInfo = new ProcessStartInfo(At(exe), arguments) { WorkingDirectory = Root, UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true } };
        // nothing of another toolchain's
        foreach (string v in new[] {"GCC_EXEC_PREFIX", "COMPILER_PATH", "LIBRARY_PATH", "CPATH", "C_INCLUDE_PATH"}) p.StartInfo.EnvironmentVariables.Remove(v);
        p.StartInfo.EnvironmentVariables["TMP"] = p.StartInfo.EnvironmentVariables["TEMP"] = At("tmp");
        DataReceivedEventHandler more = (o, e) => { if (e.Data != null) lock (text) text.AppendLine(e.Data); };
        p.OutputDataReceived += more;
        p.ErrorDataReceived += more;
        p.Start();
        Leash.Put(p);
        try { p.PriorityClass = ProcessPriorityClass.BelowNormal; } catch (InvalidOperationException) {}
        p.BeginOutputReadLine();
        p.BeginErrorReadLine();
        while (!p.WaitForExit(200))
            if (Stop.IsCancellationRequested) {
                Leash.EndAll(); // the compiler has started others
                try { p.Kill(); } catch (InvalidOperationException) {} catch (System.ComponentModel.Win32Exception) {}
                p.WaitForExit();
                Stop.ThrowIfCancellationRequested();
            }
        p.WaitForExit();
        said = text.ToString().Trim();
        if (p.ExitCode != 0) Log(exe + " " + arguments + "\r\n" + said);
        return p.ExitCode;
    }
    void Must(string exe, string arguments, string what) {
        string said;
        if (Run(exe, arguments, out said) != 0) throw new Told(what + "\r\n" + string.Join("\r\n", said.Split('\n').Take(4)));
    }
    static string Quoted(string s) { return "\"" + s + "\""; }

    // which version a copy is of; its code goes into `folder`
    public Version_ Read(string dump, string folder) {
        Unpack("ctrx.exe", "tools/ctrx.exe");
        if (Directory.Exists(At(folder))) Directory.Delete(At(folder), true);
        Directory.CreateDirectory(At("tmp"));
        string said;
        if (Run("tools/ctrx.exe", "--code-only " + Quoted(dump) + " " + folder, out said) != 0) {
            bool locked = said.IndexOf("crypt", StringComparison.OrdinalIgnoreCase) >= 0;
            throw new Told(locked ? L.T("Cette copie est chiffrée. Déchiffrez-la avec GodMode9 (« Decrypt file »), puis recommencez.", "This copy is encrypted. Decrypt it with GodMode9 (\"Decrypt file\"), then try again.")
                                  : L.T("Ce fichier n'est pas une copie de cartouche lisible (.3ds, .cci, .cxi ou .cia), ou il est incomplet.", "This file isn't a cartridge's copy that can be read (.3ds, .cci, .cxi or .cia), or it is cut short.") + "\r\n" + said.Split('\n')[0]);
        }
        var m = Regex.Match(File.ReadAllText(At(folder + "/info.txt")), @"^program id:\s+([0-9A-Fa-f]{16})", RegexOptions.Multiline);
        var v = Version_.All.FirstOrDefault(x => m.Success && x.Id == m.Groups[1].Value.ToUpperInvariant());
        if (v == null) throw new Told(L.T("Cette copie n'est pas Yo-kai Watch 2.", "This copy isn't Yo-kai Watch 2.") + (m.Success ? " (" + m.Groups[1].Value + ")" : ""));
        return v;
    }

    // the compiler, once. `progress`: 0 to 1
    public void Tools(Action<double> progress) {
        string mark = At("sdk/" + SDK_SHA256.Substring(0, 16) + ".ok");
        if (File.Exists(mark)) return;
        string archive = SdkFile ?? At("sdk.tar.xz");
        for (int attempt = 1; SdkFile == null && !(File.Exists(archive) && Sha256(archive) == SDK_SHA256); attempt++) {
            try {
                Fetch(archive, d => progress(d * 0.7));
            } catch (Exception e) {
                if (e is OperationCanceledException || attempt == 5) throw e is OperationCanceledException ? e : new Told(L.T("Le compilateur n'a pas pu être téléchargé : ", "The compiler couldn't be downloaded: ") + e.Message);
                Log("download: " + e.Message);
                if (Stop.WaitHandle.WaitOne(3000)) Stop.ThrowIfCancellationRequested();
                continue;
            }
            if (Sha256(archive) != SDK_SHA256) {
                File.Delete(archive);
                if (attempt >= 2) throw new Told(L.T("Le compilateur téléchargé n'est pas celui attendu : rien n'a été lancé.", "The compiler that came isn't the one expected: nothing of it was run."));
            }
        }
        if (Sha256(archive) != SDK_SHA256) throw new Told("SHA-256");
        var wanted = WANTED.Select(w => new Regex("^(?:.*/)??" + Regex.Escape(w).Replace(@"\*", "[^/]*") + "$")).ToArray();
        if (Directory.Exists(At("sdk"))) Directory.Delete(At("sdk"), true);
        int files;
        using (var f = new FileStream(archive, FileMode.Open, FileAccess.Read, FileShare.Read, 1 << 20))
            files = Tar.Extract(new XzStream(f), name => {
                Stop.ThrowIfCancellationRequested();
                int at = name.IndexOf("vitasdk/", StringComparison.Ordinal);
                string inside = at >= 0 ? name.Substring(at + 8) : name.StartsWith("./") ? name.Substring(2) : name;
                return wanted.Any(w => w.IsMatch(inside)) ? At("sdk/" + inside) : null;
            }, n => progress(0.7 + 0.3 * ((double)f.Position / f.Length)));
        Log("sdk: " + files + " files");
        if (!File.Exists(At("sdk/bin/arm-vita-eabi-gcc.exe"))) throw new Told("sdk: " + files);
        File.WriteAllText(mark, SDK);
        if (SdkFile == null) File.Delete(archive);
    }
    void Fetch(string to, Action<double> progress) {
        ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // TLS 1.2, which GitHub asks for
        long have = File.Exists(to) ? new FileInfo(to).Length : 0;
        if (have >= SDK_SIZE) {
            File.Delete(to);
            have = 0;
        }
        var q = (HttpWebRequest)WebRequest.Create(SDK);
        q.UserAgent = "yokai-watch-2-vita";
        q.Timeout = q.ReadWriteTimeout = 30000;
        if (have > 0) q.AddRange(have); // it goes on where it was cut
        using (var a = (HttpWebResponse)q.GetResponse())
        using (var s = a.GetResponseStream())
        using (var f = new FileStream(to, a.StatusCode == HttpStatusCode.PartialContent ? FileMode.Append : FileMode.Create)) {
            var b = new byte[1 << 16];
            for (int n; (n = s.Read(b, 0, b.Length)) > 0;) {
                Stop.ThrowIfCancellationRequested();
                f.Write(b, 0, n);
                progress((double)f.Length / SDK_SIZE);
            }
        }
    }
    static string Sha256(string file) {
        using (var h = SHA256.Create())
        using (var f = File.OpenRead(file)) return BitConverter.ToString(h.ComputeHash(f)).Replace("-", "").ToLowerInvariant();
    }

    // the same options as vita/CMakeLists.txt, whose reasons are there
    const string C = "-Wl,-q -DNDEBUG -std=gnu17 -ffunction-sections -fdata-sections -DRECOMP_PAGED_MEMORY -Iinclude ";
    public string Code(Version_ version, IList<string> folders, IList<string> ids, Action<double, string> progress) {
        string result = At("result/" + Target.ROM + "/" + version.Binary + ".suprx"), made = At("made-" + version.Binary + ".txt"), stamp = Program.VERSION + " " + string.Join(" ", ids);
        if (File.Exists(result) && File.Exists(made) && File.ReadAllText(made) == stamp) return result; // before, by this same version
        foreach (string h in new[] {"recomp.h", "game_module.h"}) Unpack(h, "include/" + h);
        foreach (string c in new[] {"module.c", "arm_ops.c", "exports.yml"}) Unpack(c, "module/" + c);
        Unpack("recomp.exe", "tools/recomp.exe");

        // what was compiled before it was stopped still serves
        string all = At("c/stamp");
        if (!File.Exists(all) || File.ReadAllText(all) != stamp) {
            progress(0, L.T("Traduction du code du jeu", "Translating the game's code"));
            foreach (string d in new[] {"c", "o"})
                if (Directory.Exists(At(d))) Directory.Delete(At(d), true);
            Must("tools/recomp.exe", "emit " + folders[0] + " c" + string.Concat(folders.Skip(1).Select(f => " " + f)), L.T("Le code de cette copie n'a pas pu être traduit.", "The code of this copy couldn't be translated."));
            File.WriteAllText(all, stamp);
        }
        Directory.CreateDirectory(At("o"));
        Directory.CreateDirectory(At("tmp"));
        var sources = new DirectoryInfo(At("c")).GetFiles("*.c").OrderByDescending(f => f.Length).ToList();
        long bytes = sources.Sum(f => f.Length), done = 0;
        int next = -1, finished = 0;
        Exception wrong = null;
        var began = DateTime.UtcNow;
        long atStart = 0;
        Action worker = () => {
            for (int i; wrong == null && (i = Interlocked.Increment(ref next)) < sources.Count;) {
                string name = Path.GetFileNameWithoutExtension(sources[i].Name), o = "o/" + name + ".o";
                try {
                    if (!File.Exists(At(o))) {
                        Must("sdk/bin/arm-vita-eabi-gcc.exe", C + "-Ic -DRECOMP_PAGE_FIXED -O2 -ffp-contract=off -fwrapv -w -c c/" + name + ".c -o o/" + name + ".part", L.T("Le compilateur s'est arrêté sur ", "The compiler has stopped at ") + name + ".");
                        File.Move(At("o/" + name + ".part"), At(o));
                    } else Interlocked.Add(ref atStart, sources[i].Length);
                } catch (Exception e) {
                    wrong = e;
                    return;
                }
                double share = (double)Interlocked.Add(ref done, sources[i].Length) / bytes, fresh = (double)(Interlocked.Read(ref done) - Interlocked.Read(ref atStart)) / bytes;
                double minutes = (DateTime.UtcNow - began).TotalMinutes;
                string left = fresh > 0.03 ? L.T(", encore ", ", about ") + Math.Max(1, Math.Round(minutes / fresh * (1 - share))) + L.T(" min environ", " min left") : "";
                progress(0.02 + 0.95 * share, L.T("Compilation, ", "Compiling, ") + Interlocked.Increment(ref finished) + "/" + sources.Count + left);
            }
        };
        progress(0.02, L.T("Compilation, 0/" + sources.Count + ". Les plus gros morceaux d'abord : quelques minutes", "Compiling, 0/" + sources.Count + ". The largest parts first: a few minutes"));
        var threads = Enumerable.Range(0, Jobs).Select(i => new Thread(() => worker()) { IsBackground = true }).ToList();
        threads.ForEach(t => t.Start());
        threads.ForEach(t => t.Join());
        if (wrong != null) throw wrong;
        Stop.ThrowIfCancellationRequested();

        progress(0.97, L.T("Assemblage", "Putting it together"));
        string cannot = L.T("Le code n'a pas pu être assemblé.", "The code couldn't be put together.");
        Must("sdk/bin/arm-vita-eabi-gcc.exe", C + "-O2 -DGAME_BINARY=\\\"" + version.Binary + "\\\" -DGAME_PROGRAMS=" + string.Join(",", ids.Select(i => "0x" + i + "ULL")) + " -c module/module.c -o o/module.obj", cannot);
        Must("sdk/bin/arm-vita-eabi-gcc.exe", C + "-O2 -c module/arm_ops.c -o o/arm_ops.obj", cannot);
        File.WriteAllLines(At("o/all.rsp"), sources.Select(f => "o/" + Path.GetFileNameWithoutExtension(f.Name) + ".o").Concat(new[] {"o/module.obj", "o/arm_ops.obj"}).ToArray());
        Must("sdk/bin/arm-vita-eabi-gcc.exe", "-Wl,-q -Wl,-z,nocopyreloc -nostartfiles -nodefaultlibs -Wl,-e,module_start -Wl,--undefined=module_stop -Wl,--gc-sections -Wl,--defsym=__sce_headroom=0x10000 @o/all.rsp -lm -lc -lgcc -o o/game.elf", cannot);
        Must("sdk/bin/vita-elf-create.exe", "-n -e module/exports.yml o/game.elf o/game.velf", cannot);
        Directory.CreateDirectory(Path.GetDirectoryName(result));
        Must("sdk/bin/vita-make-fself.exe", "-c -s o/game.velf o/game.suprx", cannot);
        if (File.Exists(result)) File.Delete(result);
        File.Move(At("o/game.suprx"), result);
        File.WriteAllText(made, stamp);
        // half a gigabyte that isn't needed any more. The compiler stays, for the next version
        foreach (string d in new[] {"c", "o", "tmp"}) {
            try { Directory.Delete(At(d), true); } catch (IOException) {} catch (UnauthorizedAccessException) {}
        }
        progress(1, "");
        return result;
    }

    public string Application() {
        Unpack("application.vpk", "result/yokai-watch-2-vita.vpk");
        return At("result/yokai-watch-2-vita.vpk");
    }

    // all that the console needs, in order; what is there already isn't sent again
    public void Send(Target to, string dump, Version_ version, Func<string> code, Action<double, string> progress) {
        string extension = Path.GetExtension(dump).ToLowerInvariant();
        var parts = Dumps.Parts(dump, Target.ROM + "/" + version.Binary + extension, to.PartSize);
        long all = parts.Sum(p => p.Size) + (12 << 20), moved = 0;
        var began = DateTime.UtcNow;
        long fresh = 0;
        string now = "";
        Action tell = () => {
            double minutes = (DateTime.UtcNow - began).TotalMinutes;
            string left = fresh > 32 << 20 ? L.T(", encore ", ", about ") + Math.Max(1, Math.Round(minutes / fresh * (all - moved))) + L.T(" min environ", " min left") : "";
            progress(Math.Min(0.999, (double)moved / all), now + left);
        };
        Action<Item, string> put = (item, name) => {
            now = name;
            tell();
            for (int attempt = 1;; attempt++) {
                long before = moved, before2 = fresh;
                try {
                    if (to.SizeOf(item.To) == item.Size && item.From == dump) { // the others are quick, and may have changed
                        moved += item.Size;
                        return;
                    }
                    to.Put(item, n => {
                        moved += n;
                        fresh += n;
                        tell();
                    }, Stop);
                    return;
                } catch (Exception e) {
                    if (!(e is IOException || e is System.Net.Sockets.SocketException || e is UnauthorizedAccessException) || e is Told) throw;
                    moved = before;
                    fresh = before2;
                    Log(item.To + ": " + e.Message);
                    if (attempt == 30) throw new Told(L.T("L'envoi ne passe pas : ", "It can't be sent: ") + e.Message);
                    progress((double)moved / all, L.T("La Vita ne répond pas, nouvel essai… Le FTP de VitaShell est-il ouvert ?", "The Vita doesn't answer, trying again... Is VitaShell's FTP open?"));
                    if (Stop.WaitHandle.WaitOne(5000)) Stop.ThrowIfCancellationRequested();
                }
            }
        };
        for (int attempt = 1;; attempt++)
            try {
                to.MakeFolders();
                break;
            } catch (Exception e) {
                if (!(e is IOException || e is System.Net.Sockets.SocketException) || attempt == 3) throw new Told(L.T("La Vita ne répond pas à cette adresse. Le FTP de VitaShell est-il ouvert, et le PC sur le même Wi-Fi ?", "The Vita doesn't answer there. Is VitaShell's FTP open, and the PC on the same Wi-Fi?") + "\r\n" + e.Message);
                if (Stop.WaitHandle.WaitOne(2000)) Stop.ThrowIfCancellationRequested();
            }
        string app = Application();
        put(new Item { From = app, To = "yokai-watch-2-vita.vpk", Size = new FileInfo(app).Length }, L.T("Envoi de l'application", "Sending the application"));
        // an earlier version of the port had it elsewhere: it is good there
        var before_ = Dumps.Parts(dump, "data/clockwork/dump/" + version.Binary + extension, to.PartSize);
        bool there = before_.All(p => to.SizeOf(p.To) == p.Size);
        if (there) moved += parts.Sum(p => p.Size);
        else
            for (int i = 0; i < parts.Count; i++) put(parts[i], L.T("Envoi de votre copie, ", "Sending your copy, ") + (i + 1) + "/" + parts.Count);
        now = L.T("En attente du code du jeu", "Waiting for the game's code");
        tell();
        string file = code(); // it may still be in the making
        put(new Item { From = file, To = Target.ROM + "/" + version.Binary + ".suprx", Size = new FileInfo(file).Length }, L.T("Envoi du code du jeu", "Sending the game's code"));
        progress(1, "");
    }
}
