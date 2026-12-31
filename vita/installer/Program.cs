// The installer's window: the player's copy of the game, how to reach the console, and off it goes. See Work.cs for what it does.
//   Installer.exe test dump=<file> [also=<file>] [root=<folder>] [to=<address or folder>] [sdk=<archive>] [jobs=<n>]     the same without a window; root\log.txt tells
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Yo-kai Watch 2 - PS Vita")]
[assembly: AssemblyDescription("Installer of an unofficial port. Nothing of the game is in it.")]
[assembly: AssemblyVersion("1.0.0.0")]

static class Program {
    static string version;
    public static string VERSION { // changes with whatever the code is made by: then it has to be made again
        get {
            if (version == null)
                using (var h = SHA256.Create()) {
                    var all = new[] {"recomp.exe", "recomp.h", "game_module.h", "module.c", "arm_ops.c"}.SelectMany(n => h.ComputeHash(Work.Inside(n))).ToArray();
                    version = BitConverter.ToString(h.ComputeHash(all), 0, 8).Replace("-", "") + Work.SDK_SHA256.Substring(0, 8);
                }
            return version;
        }
    }

    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [STAThread]
    static int Main(string[] arguments) {
        if (arguments.Length > 0 && arguments[0] == "test") return Test(arguments);
        SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        if (arguments.Length > 0 && arguments[0] == "pictures") { // of the window, for the README: pictures <folder> [fr|en]
            if (arguments.Length > 2) L.French = arguments[2] == "fr";
            using (var w = new Window()) w.Pictures(arguments[1]);
            return 0;
        }
        if (arguments.Length > 3 && arguments[0] == "window") { // the window by itself, out of sight: window <root> <copy> <address, or nothing> [stop after <s>]. What it says goes to root\window.txt
            using (var w = new Window(arguments[1])) w.ByItself(arguments[2], arguments[3], arguments.Length > 4 ? double.Parse(arguments[4]) : 0);
            return 0;
        }
        for (var w = new Window(); w != null; w = w.Again ? new Window().After(w) : null) Application.Run(w);
        return 0;
    }

    public static Action<string> Logger(string root) {
        var gate = new object();
        string file = Path.Combine(root, "log.txt");
        Directory.CreateDirectory(root);
        File.WriteAllText(file, "");
        return s => { lock (gate) File.AppendAllText(file, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); };
    }

    static int Test(string[] arguments) {
        var o = arguments.Skip(1).ToDictionary(a => a.Substring(0, a.IndexOf('=')), a => a.Substring(a.IndexOf('=') + 1));
        Func<string, string> get = k => o.ContainsKey(k) ? o[k] : null;
        var w = new Work(get("root") ?? Work.DefaultRoot());
        w.Log = Logger(w.Root);
        if (get("sdk") != null) w.SdkFile = get("sdk");
        if (get("jobs") != null) w.Jobs = int.Parse(get("jobs"));
        if (get("lang") != null) L.French = get("lang") == "fr";
        var began = DateTime.UtcNow;
        string last = "";
        Action<string, double, string> tell = (who, d, s) => {
            string line = who + " " + (int)(d * 100) + "% " + s;
            if (line == last) return;
            last = line;
            w.Log(line);
        };
        try {
            Job.Run(w, get("dump"), get("also"), get("to") == null ? null : get("to").Contains(":\\") || get("to").Contains(":/") ? (Target)new Card(get("to")) : new Ftp(get("to")),
                (d, s) => tell("code", d, s), (d, s) => tell("send", d, s));
            w.Log("done in " + (DateTime.UtcNow - began).TotalMinutes.ToString("0.0") + " min; jobs " + w.Jobs);
            return 0;
        } catch (Exception e) {
            w.Log("stopped: " + (e is Told ? e.Message : e.ToString()));
            return 1;
        }
    }
}

// The code is made and the copy is sent at the same time: each takes its half hour, or its hour
static class Job {
    public static string Run(Work w, string dump, string also, Target to, Action<double, string> code, Action<double, string> send) {
        var version = w.Read(dump, "game");
        w.Log(version.Id + " " + version.Binary);
        var folders = new List<string> {"game"};
        var ids = new List<string> {version.Id};
        if (also != null) {
            var other = w.Read(also, "game2");
            if (other.Binary != version.Binary || other.Id == version.Id) throw new Told(L.T("Ces deux copies n'ont pas le même code : faites-les l'une après l'autre.", "These two copies don't share the same code: do them one at a time."));
            folders.Add("game2");
            ids.Add(other.Id);
        }
        string made = null;
        Exception wrong = null;
        var ready = new ManualResetEvent(false);
        var maker = new Thread(() => {
            try {
                code(0, L.T("Préparation du compilateur", "Getting the compiler"));
                w.Tools(d => code(0.08 * d, L.T("Téléchargement du compilateur (61 Mo)", "Downloading the compiler (61 MB)")));
                made = w.Code(version, folders, ids, (d, s) => code(0.08 + 0.92 * d, s));
            } catch (Exception e) {
                wrong = e;
            }
            ready.Set();
        }) { IsBackground = true };
        maker.Start();
        Func<string> get = () => {
            ready.WaitOne();
            if (wrong != null) throw wrong is Told || wrong is OperationCanceledException ? wrong : new Told(wrong.Message);
            return made;
        };
        if (to != null) w.Send(to, dump, version, get, send);
        else w.Application();
        return get();
    }
}

class Window : Form {
    readonly TextBox address = new TextBox();
    readonly RadioButton wifi = new RadioButton(), cable = new RadioButton(), self = new RadioButton();
    readonly Button choose = new Button(), start = new Button(), open = new Button();
    readonly Label found = new Label(), cableState = new Label(), codeText = new Label(), sendText = new Label(), result = new Label(), codeName = new Label(), sendName = new Label();
    readonly LinkLabel other = new LinkLabel(), language = new LinkLabel();
    public bool Again; // in the other language
    string typed; // the address: a closed window forgets it
    readonly ProgressBar codeBar = new ProgressBar(), sendBar = new ProgressBar();
    readonly System.Windows.Forms.Timer look = new System.Windows.Forms.Timer { Interval = 2000 };
    readonly Work work;
    string dump, also, drive;
    Version_ version;
    CancellationTokenSource stop;
    bool working;
    static readonly Color INK = Color.FromArgb(30, 27, 62), NOTE = Color.FromArgb(104, 100, 132), GOOD = Color.FromArgb(24, 128, 70), BAD = Color.FromArgb(190, 40, 40);

    [DllImport("kernel32.dll")] static extern uint SetThreadExecutionState(uint flags);

    public Window(string root = null) {
        work = new Work(root ?? Work.DefaultRoot());
        work.Log = Program.Logger(work.Root);
        Text = L.T("Yo-kai Watch 2 sur PS Vita : installation", "Yo-kai Watch 2 on PS Vita: installer");
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96, 96);
        Font = new Font("Segoe UI", 10);
        ClientSize = new Size(600, 640);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Color.White;
        ForeColor = INK;

        Head(1, L.T("Votre copie du jeu", "Your copy of the game"), 18);
        Put(choose, 24, 52, 190, 34, L.T("Choisir le fichier…", "Choose the file..."));
        Put(found, 226, 52, 350, 40, L.T("N'importe quelle version de Yo-kai Watch 2, copiée de votre cartouche avec GodMode9 et déchiffrée.", "Any version of Yo-kai Watch 2, copied from your cartridge with GodMode9 and decrypted."));
        found.ForeColor = NOTE;
        Put(other, 226, 94, 350, 20, "");
        Put(language, 476, 22, 100, 20, L.French ? "English" : "Français");
        language.TextAlign = ContentAlignment.TopRight;
        language.BringToFront();
        other.Visible = false;

        Head(2, L.T("Votre PS Vita", "Your PS Vita"), 128);
        Put(wifi, 24, 162, 180, 26, L.T("Par Wi-Fi, à l'adresse", "Over Wi-Fi, at address"));
        Put(address, 210, 161, 190, 28, "192.168.1.");
        Note(L.T("Dans VitaShell, SELECT affiche l'adresse (sinon : START, « Bouton SELECT » sur FTP).\r\nLaissez cet écran ouvert, une heure ou un peu plus.", "In VitaShell, SELECT shows the address (if not: START, then set \"SELECT button\" to FTP).\r\nKeep that screen open, for an hour or a bit more."), 44, 190);
        Put(cable, 24, 232, 400, 26, L.T("Par câble USB, bien plus rapide", "Over a USB cable, much faster"));
        Note(L.T("Dans VitaShell : START, puis « Bouton SELECT » sur USB. Branchez, et appuyez sur SELECT.", "In VitaShell: START, then set \"SELECT button\" to USB. Plug the cable in, and press SELECT."), 44, 258);
        Put(cableState, 44, 278, 530, 20, "");
        Put(self, 24, 302, 540, 26, L.T("Je copierai les fichiers moi-même", "I'll copy the files myself"));
        wifi.Checked = true;

        Put(start, 24, 344, 552, 42, L.T("Installer", "Install"));
        start.Font = new Font(Font.FontFamily, 12, FontStyle.Bold);
        start.Enabled = false;

        Put(codeName, 24, 402, 552, 20, L.T("Le code du jeu, fabriqué sur ce PC (une demi-heure, une seule fois)", "The game's code, made on this PC (half an hour, once)"));
        Put(codeBar, 24, 424, 552, 14, "");
        Put(codeText, 24, 440, 552, 20, "");
        Put(sendName, 24, 466, 552, 20, L.T("L'envoi sur la Vita", "Sending to the Vita"));
        Put(sendBar, 24, 488, 552, 14, "");
        Put(sendText, 24, 504, 552, 20, "");
        codeText.ForeColor = sendText.ForeColor = NOTE;
        codeBar.Maximum = sendBar.Maximum = 1000;
        Put(result, 24, 534, 552, 92, "");
        Put(open, 396, 594, 180, 32, L.T("Ouvrir le dossier", "Open the folder"));
        open.Visible = false;
        Bars(false);
        result.Text = L.T("Il faut une Vita avec HENkaku ou Ensō, VitaShell, et le compilateur graphique de Sony, que l'application ShaRKBR33D installe. Rien du jeu n'est envoyé ailleurs que sur votre Vita.",
            "You need a Vita with HENkaku or Ensō, VitaShell, and Sony's shader compiler, which the ShaRKBR33D homebrew installs. Nothing from the game is sent anywhere but to your Vita.");
        result.ForeColor = NOTE;

        choose.Click += delegate { Choose(false); };
        other.LinkClicked += delegate { Choose(true); };
        language.LinkClicked += delegate {
            L.French = !L.French;
            Again = true;
            typed = address.Text;
            Close();
        };
        start.Click += delegate { if (working) Halt(); else Begin_(); };
        open.Click += delegate { Process.Start("explorer.exe", "\"" + Path.Combine(work.Root, "result") + "\""); };
        address.GotFocus += delegate { wifi.Checked = true; };
        look.Tick += delegate { Look(); };
        look.Start();
        Look();
        FormClosing += (o, e) => {
            if (!working) return;
            if (MessageBox.Show(this, L.T("L'installation n'est pas finie. Ce qui est fait sera repris la prochaine fois. Quitter ?", "The installation isn't finished. What is done will be kept for next time. Quit?"), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.No) e.Cancel = true;
            else stop.Cancel();
        };
    }

    public Window After(Window before) { // the same, in the other language
        address.Text = before.typed;
        wifi.Checked = before.wifi.Checked;
        cable.Checked = before.cable.Checked;
        self.Checked = before.self.Checked;
        if (before.dump != null) Shown += delegate { Chosen(before.dump, false); };
        return this;
    }

    public void Pictures(string folder) {
        look.Stop();
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        Location = new Point(-4000, -4000);
        Show();
        Action<string> take = name => {
            Refresh();
            using (var b = new Bitmap(Width, Height)) {
                DrawToBitmap(b, new Rectangle(0, 0, Width, Height));
                b.Save(Path.Combine(folder, "installer-" + name + ".png"));
            }
        };
        take("start");
        version = Version_.All[1];
        found.ForeColor = GOOD;
        found.Text = version.Name + "\r\nyo-kai-watch-2.3ds";
        other.Visible = true;
        other.Text = L.T("J'ai aussi l'autre version, faire les deux d'un coup", "I have the other version, too: do both at once");
        address.Text = "192.168.1.20:1337";
        start.Enabled = true;
        take("ready");
        other.Visible = false;
        Working(true);
        Say("", INK);
        Show_(codeBar, codeText, 0.46, L.T("Compilation, 41/97, encore 14 min environ", "Compiling, 41/97, about 14 min left"));
        Show_(sendBar, sendText, 0.31, L.T("Envoi de votre copie, 19/59, encore 44 min environ", "Sending your copy, 19/59, about 44 min left"));
        take("working");
        Working(false);
        Done(new Ftp("192.168.1.20:1337"), true);
        take("done");
        Done(new Ftp("192.168.1.20:1337"), false);
        take("compiler");
        working = false;
    }

    void Put(Control c, int x, int y, int w, int h, string text) {
        c.SetBounds(x, y, w, h);
        c.Text = text;
        Controls.Add(c);
    }
    void Head(int number, string text, int y) {
        var l = new Label { Font = new Font(Font.FontFamily, 12.5f, FontStyle.Bold) };
        Put(l, 20, y, 440, 28, number + ".  " + text);
    }
    void Note(string text, int x, int y) {
        var l = new Label { ForeColor = NOTE, Font = new Font(Font.FontFamily, 9) };
        Put(l, x, y, 540, 40, text);
        l.SendToBack();
    }
    void Bars(bool shown) {
        foreach (Control c in new Control[] {codeName, codeBar, codeText, sendName, sendBar, sendText}) c.Visible = shown;
        if (self.Checked) sendName.Visible = sendBar.Visible = sendText.Visible = false;
    }
    void Look() {
        if (working) return;
        drive = Card.Find();
        cableState.Text = drive != null ? L.T("Carte de la Vita trouvée : ", "Vita card found: ") + drive : L.T("Pas de Vita branchée pour l'instant.", "No Vita plugged in yet.");
        cableState.ForeColor = drive != null ? GOOD : NOTE;
    }

    public void ByItself(string file, string to, double after) {
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        Location = new Point(-4000, -4000);
        var said = new List<string>();
        Action<string> note = s => { if (said.Count == 0 || said[said.Count - 1] != s) said.Add(s); };
        int step = 0;
        DateTime began = DateTime.UtcNow;
        var clock = new System.Windows.Forms.Timer { Interval = 50 };
        clock.Tick += delegate {
            note(start.Text + (start.Enabled ? "" : " (off)") + " | " + found.Text.Replace("\r\n", ", ") + " | " + result.Text.Replace("\r\n", " "));
            if (step == 0) {
                step = 1;
                Chosen(file, false);
            } else if (step == 1 && choose.Enabled) {
                step = start.Enabled ? 2 : 4;
                if (to == "nothing") self.Checked = true;
                else address.Text = to;
                began = DateTime.UtcNow;
                start.PerformClick();
            } else if (step == 2 && !working) step = 4;
            else if (step == 2 && after > 0 && (DateTime.UtcNow - began).TotalSeconds > after) {
                step = 3;
                start.PerformClick();
            } else if (step == 3 && !working) step = 4;
            else if (step == 4) {
                File.WriteAllLines(Path.Combine(work.Root, "window.txt"), said.ToArray());
                clock.Stop();
                Close();
            }
        };
        clock.Start();
        Application.Run(this);
    }

    void Choose(bool second) {
        using (var d = new OpenFileDialog { Title = L.T("Votre copie de Yo-kai Watch 2", "Your copy of Yo-kai Watch 2"), Filter = "Nintendo 3DS|*.3ds;*.cci;*.cxi;*.cia;*.app|*.*|*.*" }) {
            if (d.ShowDialog(this) == DialogResult.OK) Chosen(d.FileName, second);
        }
    }
    void Chosen(string file, bool second) {
        {
            choose.Enabled = start.Enabled = false;
            found.ForeColor = NOTE;
            found.Text = L.T("Lecture…", "Reading...");
            Aside(() => {
                Version_ v = null;
                string wrong = null;
                try {
                    v = work.Read(file, second ? "game2" : "game");
                    if (second && (v.Binary != version.Binary || v.Id == version.Id)) throw new Told(L.T("Ce n'est pas l'autre version de la même région.", "This isn't the other version of the same region."));
                } catch (Exception e) {
                    wrong = e.Message;
                }
                Here(() => {
                    choose.Enabled = true;
                    if (wrong != null) {
                        found.ForeColor = BAD;
                        found.Text = wrong.Split('\r')[0];
                        if (!second) dump = null;
                    } else if (second) also = file;
                    else {
                        dump = file;
                        version = v;
                        also = null;
                    }
                    if (wrong == null) {
                        found.ForeColor = GOOD;
                        found.Text = version.Name + (also != null ? " + " + v.Name : "") + "\r\n" + Path.GetFileName(dump);
                    }
                    other.Visible = dump != null && version.Shares && also == null;
                    other.Text = L.T("J'ai aussi l'autre version, faire les deux d'un coup", "I have the other version, too: do both at once");
                    start.Enabled = dump != null;
                });
            });
        }
    }

    void Begin_() {
        Target to = null;
        try {
            if (wifi.Checked) to = new Ftp(address.Text);
            if (cable.Checked) {
                if (drive == null) throw new Told(L.T("La carte de la Vita n'apparaît pas encore. Dans VitaShell, vérifiez que SELECT est réglé sur USB.", "The Vita's card hasn't shown up yet. In VitaShell, check that SELECT is set to USB."));
                long needs = Dumps.Useful(dump) + (64 << 20), free = new DriveInfo(drive).AvailableFreeSpace;
                if (free < needs && new Card(drive).SizeOf(Target.ROM + "/" + version.Binary + Path.GetExtension(dump).ToLowerInvariant() + ".000") < 0) throw new Told(L.T("Il manque de la place sur la carte : il faut ", "Not enough room on the card: it needs ") + (needs >> 20) + L.T(" Mo, il y en a ", " MB, and has ") + (free >> 20) + ".");
                to = new Card(drive);
            }
            long here = new DriveInfo(Path.GetPathRoot(work.Root)).AvailableFreeSpace >> 20;
            if (here < 1200) throw new Told(L.T("Il faut 1,2 Go libres sur ce PC, il reste ", "This PC needs 1.2 GB free, and has ") + here + L.T(" Mo.", " MB."));
        } catch (Told e) {
            Say(e.Message, BAD);
            return;
        }
        Working(true);
        Say("", INK);
        stop = new CancellationTokenSource();
        work.Stop = stop.Token;
        Aside(() => {
            string wrong = null;
            bool halted = false;
            bool? compiler = null;
            try {
                Job.Run(work, dump, also, to, (d, s) => Here(() => Show_(codeBar, codeText, d, s)), (d, s) => Here(() => Show_(sendBar, sendText, d, s)));
                if (to != null) try { compiler = to.HasShaderCompiler(); } catch (Exception) {}
            } catch (OperationCanceledException) {
                halted = true;
            } catch (Exception e) {
                wrong = e is Told ? e.Message : e.Message + "\r\n" + L.T("Le détail est dans ", "The details are in ") + Path.Combine(work.Root, "log.txt");
                work.Log(e.ToString());
                stop.Cancel(); // the other half, too
            }
            Here(() => {
                Working(false);
                if (halted) Say(L.T("Arrêté. Ce qui est fait sera repris si vous recommencez.", "Stopped. What is done will be picked up when you start again."), INK);
                else if (wrong != null) Say(wrong, BAD);
                else Done(to, compiler);
            });
        });
    }
    void Done(Target to, bool? compiler) {
        codeBar.Value = sendBar.Value = 1000;
        codeText.Text = sendText.Text = L.T("Fini", "Done");
        if (to == null) {
            Say(L.T("Prêt. Copiez le contenu de ce dossier dans ux0: sur la Vita, et votre copie du jeu dans ux0:data/ykw2/rom/. Puis, dans VitaShell, installez yokai-watch-2-vita.vpk.",
                "Ready. Copy what is in this folder to ux0: on the Vita, and your copy of the game to ux0:data/ykw2/rom/. Then, in VitaShell, install yokai-watch-2-vita.vpk."), GOOD);
            open.Visible = true;
            open.BringToFront();
            if (ShowInTaskbar) open.PerformClick();
        } else Say((compiler == false ? L.T("Il manque le compilateur graphique de Sony : installez et lancez ShaRKBR33D sur la Vita. Ensuite : ", "Sony's shader compiler is missing: install and run ShaRKBR33D on the Vita. Then: ") : L.T("Tout est sur la Vita. Dernière étape : ", "Everything is on the Vita. Last step: ")) +
            L.T("dans VitaShell, ouvrez ux0:, choisissez yokai-watch-2-vita.vpk, installez-le, et lancez le jeu.", "in VitaShell, open ux0:, pick yokai-watch-2-vita.vpk, install it, and start the game."), compiler == false ? BAD : GOOD);
    }
    void Halt() {
        start.Enabled = false;
        stop.Cancel();
    }
    void Working(bool on) {
        working = on;
        SetThreadExecutionState(on ? 0x80000001 : 0x80000000); // the PC stays awake meanwhile
        foreach (Control c in new Control[] {choose, other, language, wifi, cable, self, address}) c.Enabled = !on;
        start.Enabled = true;
        start.Text = on ? L.T("Arrêter", "Stop") : L.T("Installer", "Install");
        open.Visible = false;
        if (on) {
            codeBar.Value = sendBar.Value = 0;
            codeText.Text = sendText.Text = "";
            Bars(true);
        }
    }
    static void Show_(ProgressBar bar, Label text, double d, string s) {
        bar.Value = Math.Max(0, Math.Min(1000, (int)(d * 1000)));
        text.Text = s;
    }
    void Say(string text, Color color) {
        result.Text = text;
        result.ForeColor = color;
    }
    void Aside(Action a) { new Thread(() => a()) { IsBackground = true }.Start(); }
    void Here(Action a) {
        try { BeginInvoke(a); } catch (InvalidOperationException) {} // it has been closed
    }
}
