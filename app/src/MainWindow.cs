// The main window: compress, open archive, history, settings and about.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Reflection;
using System.Runtime.Versioning;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

public class Row {
    public string Name { get; set; }
    public string Full { get; set; }
    public string SizeText { get; set; }
    public string TimeText { get; set; }
    public ImageSource Icon { get; set; }
    public bool Dir;
    public long Size;
    public DateTime Time;
    public override string ToString() { return Name; }
}

public partial class MainWindow : Window {
    static readonly string[] PAGES = { "Compress", "Archive", "Videos", "History", "Settings", "About" };
    readonly FrameworkElement root;
    readonly Grid frame;
    JobView job;
    ArchiveInfo ar;
    string at = "", outDir;
    readonly List<Row> items = new List<Row>();
    string sortBy = "Name";
    bool sortUp = true, nameTouched;
    readonly List<string> temp = new List<string>();
    CancellationTokenSource measuring;
    T F<T>(string n)
        where T : class { return root.FindName(n) as T; }
    FrameworkElement E(string n) { return (FrameworkElement)root.FindName(n); }
    void On(string n, Action a) { F<ButtonBase>(n).Click += (s, e) => a(); }
    static void Vis(UIElement e, bool v) { e.Visibility = v ? Visibility.Visible : Visibility.Collapsed; }
    public MainWindow() {
        Title = Product.Name;
        Width = 1000;
        Height = 690;
        MinWidth = 840;
        MinHeight = 560;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        frame = Ui.Frame(this, true, true, true);
        root = (FrameworkElement)Res.Xaml("main.xaml");
        Grid.SetRow(root, 1);
        frame.Children.Add(root);
        F<ContentControl>("DropTin").Content =
            new Tin { Value = 13 / 14.0, Width = 330, HorizontalAlignment = HorizontalAlignment.Center };
        F<Image>("BigLogo").Source = new DrawingImage(Art.Logo(false));
        F<Image>("FileArt").Source = new DrawingImage(Art.FileIcon(false));
        F<TextBlock>("VersionText").Text =
            "Version " + Product.Version + ", with " + Product.Engine + " " + Product.Version;
        foreach (var p in PAGES) {
            var q = p;
            F<RadioButton>("N" + p).Checked += (s, e) => Page(q);
        }
        Compress();
        Browse();
        SettingsPage();
        VideoPage();
        On("Terms", () => {
            var t = new TextBox { Text = Res.Text("terms.txt"),
                                  IsReadOnly = true,
                                  TextWrapping = TextWrapping.Wrap,
                                  AcceptsReturn = true,
                                  Height = 330,
                                  VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                                  Padding = new Thickness(0, 10, 0, 10),
                                  VerticalContentAlignment = VerticalAlignment.Top };
            AutomationProperties.SetName(t, "Terms and privacy");
            Sheet.Show(this, "Terms and privacy", null, t, null, null, null, "Close");
        });
        Vis(E("GitHub"), Product.GitHub != "");
        On("GitHub", () => Ui.OpenUrl(Product.GitHub));
        F<ListView>("Past").MouseDoubleClick += (s, e) => OpenPast();
        F<ListView>("Past").KeyDown += (s, e) => {
            if (e.Key == Key.Enter) OpenPast();
        };
        On("ClearHistory", () => {
            History.Clear();
            Past();
        });
        root.DragEnter += Over;
        root.DragOver += Over;
        root.DragLeave += (s, e) => Vis(E("DropHint"), false);
        root.Drop += (s, e) => {
            Vis(E("DropHint"), false);
            var f = e.Data.GetData(DataFormats.FileDrop) as string[];
            if (f != null && !Busy) Take(f);
            e.Handled = true;
        };
        PreviewKeyDown += (s, e) => {
            if (Busy || Keyboard.Modifiers != ModifierKeys.Control) return;
            if (e.Key == Key.O) {
                ChooseArchive();
                e.Handled = true;
            }
            if (e.Key == Key.F && ar != null) {
                Go("Archive");
                F<TextBox>("Search").Focus();
                e.Handled = true;
            }
            if (e.Key == Key.N) {
                Go("Compress");
                e.Handled = true;
            }
        };
        Closing += (s, e) => {
            if (Busy) {
                e.Cancel = true;
                job.AskStop();
            } else if (shrinking) {
                e.Cancel = true;
                AskStopVideos(true);
            }
        };
        Closed += (s, e) => {
            foreach (var d in temp) try {
                    Directory.Delete(d, true);
                } catch {
                }
        };
    }
    bool Busy {
        get { return job != null && job.Busy; }
    }
    void Over(object s, DragEventArgs e) {
        var f = e.Data.GetData(DataFormats.FileDrop) as string[];
        bool ok = f != null && !Busy && E("JobLayer").Visibility != Visibility.Visible;
        e.Effects = ok ? DragDropEffects.Copy : DragDropEffects.None;
        if (ok)
            F<TextBlock>("DropText").Text =
                f.Length == 1 && IsArchive(f[0]) ? "Let go to look inside." : "Let go. It'll fit.";
        Vis(E("DropHint"), ok);
        e.Handled = true;
    }
    public static bool IsArchive(string p) {
        var x = Path.GetExtension(p).ToLowerInvariant();
        return (x == Product.Ext || x == ".gnm") && File.Exists(p);
    }
    public void Take(string[] f) {
        if (f.Length == 1 && IsArchive(f[0]))
            OpenArchive(f[0]);
        else if (E("PVideos").Visibility == Visibility.Visible && !shrinking && f.All(IsVideo))
            AddVideos(f);
        else {
            Go("Compress");
            AddItems(f);
        }
    }
    void Go(string p) { F<RadioButton>("N" + p).IsChecked = true; }
    void Page(string p) {
        foreach (var q in PAGES) Vis(E("P" + q), q == p);
        Ui.FadeIn(E("P" + p));
        if (p == "History") Past();
        if (p == "Videos") LookForTools();
    }
    JobView NewJob(string back) {
        job = new JobView(this);
        F<Border>("JobLayer").Child = job;
        Vis(E("JobLayer"), true);
        foreach (var n in PAGES.Select(x => "N" + x)) E(n).IsEnabled = false;
        Action off = () => {
            Vis(E("JobLayer"), false);
            F<Border>("JobLayer").Child = null;
            job = null;
            foreach (var n in PAGES.Select(x => "N" + x))
                E(n).IsEnabled = true;
        };
        job.Closed += off;
        job.OpenArchive += p => {
            off();
            items.Clear();
            Items();
            OpenArchive(p);
        };
        return job;
    }

    // ---- compress ----
    void Compress() {
        On("PickFolder", AddFolder);
        On("AddFolder", AddFolder);
        On("PickFiles", AddFiles);
        On("AddFiles", AddFiles);
        On("ClearItems", () => {
            items.Clear();
            Items();
        });
        Action rem = () => {
            foreach (Row r in F<ListView>("Items").SelectedItems.Cast<Row>().ToList()) items.Remove(r);
            Items();
        };
        On("RemoveItem", rem);
        F<ListView>("Items").KeyDown += (s, e) => {
            if (e.Key == Key.Delete) rem();
        };
        F<ListView>("Items").SelectionChanged += (s, e) => E("RemoveItem").IsEnabled =
            F<ListView>("Items").SelectedItems.Count > 0;
        E("RemoveItem").IsEnabled = false;
        F<TextBox>("OutName").PreviewTextInput += (s, e) => nameTouched = true;
        On("OutBrowse", () => {
            var d = Pick.Folder(this, "Save the archive in", outDir);
            if (d != null) {
                outDir = d;
                F<TextBlock>("OutDir").Text = "in " + d;
            }
        });
        var c = F<CheckBox>("UsePass");
        Ui.OnSwitch(c, () => {
            Vis(E("PassBox"), c.IsChecked == true);
            if (c.IsChecked == true) F<PasswordBox>("Pass1").Focus();
        });
        Mode(Settings.Get("mode", "--fast"));
        On("Go", StartPack);
    }
    void Mode(string m) {
        F<RadioButton>(m == "--best" ? "MBest" : m == "--normal" ? "MNormal" : "MFast").IsChecked = true;
    }
    void AddFolder() {
        var d = Pick.Folder(this, "Choose a folder to compress");
        if (d != null) AddItems(new[] { d });
    }
    void AddFiles() {
        var f = Pick.Files(this, "Choose files to compress", "All files|*.*", true);
        if (f.Length > 0) AddItems(f);
    }
    public void AddItems(IEnumerable<string> f) {
        foreach (var p in f) {
            var q = p.TrimEnd('\\');
            if (items.Any(r => string.Equals(r.Full, q, StringComparison.OrdinalIgnoreCase)) || !Names.Taken(q) ||
                q.EndsWith(":")) {
                if (q.EndsWith(":")) Sheet.Tell(this, "A whole drive does not fit", "Choose a folder on it instead.");
                continue;
            }
            bool d = Directory.Exists(q);
            items.Add(new Row { Full = q, Name = Path.GetFileName(q), Dir = d, Icon = Icons.Of(q, d), Size = -1,
                                SizeText = "" });
        }
        Items();
    }
    void Items() {
        var l = F<ListView>("Items");
        l.ItemsSource = null;
        l.ItemsSource = items;
        Vis(E("Drop"), items.Count == 0);
        Vis(E("Ready"), items.Count > 0);
        Vis(E("PackError"), false);
        if (measuring != null) measuring.Cancel();
        if (items.Count == 0) {
            outDir = null;
            nameTouched = false;
            F<TextBox>("OutName").Text = "";
            F<CheckBox>("UsePass").IsChecked = false;
            F<PasswordBox>("Pass1").Password = F<PasswordBox>("Pass2").Password = "";
            Vis(E("PassBox"), false);
            return;
        }
        var first = items[0];
        if (outDir == null) {
            outDir = Path.GetDirectoryName(first.Full);
            F<TextBlock>("OutDir").Text = "in " + outDir;
        }
        if (!nameTouched) F<TextBox>("OutName").Text = SuggestName(items.Select(r => r.Full).ToList());
        var tk = measuring = new CancellationTokenSource();
        var copy = items.ToList();
        F<TextBlock>("ItemsTotal").Text = "Measuring";
        Ui.Background(() => {
            long all = 0, n = 0;
            foreach (var r in copy) {
                if (r.Size < 0) {
                    long c = 0;
                    var z = Measure(r, tk.Token, ref c);
                    if (tk.IsCancellationRequested) return;
                    r.Size = z;
                    r.Time = new DateTime(Math.Max(1, c));
                }
                all += r.Size;
                n += r.Time.Ticks;
            }
            Dispatcher.BeginInvoke(new Action(() => {
                if (tk.IsCancellationRequested) return;
                foreach (var r in copy) r.SizeText = Ui.Size(r.Size);
                CollectionViewSource.GetDefaultView(l.ItemsSource).Refresh();
                F<TextBlock>("ItemsTotal").Text = Ui.Files(n) + ", " + Ui.Size(all);
                Estimate(all);
            }));
        });
    }
    static long Measure(Row r, CancellationToken t, ref long n) {
        if (!r.Dir) {
            n = 1;
            try {
                return new FileInfo(r.Full).Length;
            } catch {
                return 0;
            }
        }
        long s = 0;
        var todo = new Stack<string>();
        todo.Push(r.Full);
        while (todo.Count > 0 && !t.IsCancellationRequested) {
            try {
                foreach (var x in new DirectoryInfo(todo.Pop()).EnumerateFileSystemInfos()) {
                    if ((x.Attributes & FileAttributes.ReparsePoint) != 0 && x is DirectoryInfo) continue;
                    if (x is DirectoryInfo)
                        todo.Push(x.FullName);
                    else {
                        s += ((FileInfo)x).Length;
                        n++;
                    }
                }
            } catch (Exception) {
            }
        }
        return s;
    }
    // from measurements on a six-core laptop; only meant to tell minutes from days
    void Estimate(long b) {
        Action<string, string, double> f = (n, t, speed) => {
            var r = F<RadioButton>(n);
            r.Tag = t + ". Roughly " + Ui.Time(2 + b / speed) + " here";
            AutomationProperties.SetHelpText(r, (string)r.Tag);
        };
        f("MFast", "For everyday use", 280e3);
        f("MNormal", "Smaller, but takes longer", 31e3);
        f("MBest", "A little smaller, very slow", 1e3);
    }
    public static string SuggestName(List<string> p) {
        if (p.Count == 1) return Path.GetFileName(p[0]);
        var d = Path.GetFileName(Path.GetDirectoryName(p[0]));
        return string.IsNullOrEmpty(d) ? "Archive" : d;
    }
    void StartPack() {
        Action<string> no = t => {
            F<TextBlock>("PackError").Text = t;
            Vis(E("PackError"), true);
        };
        Vis(E("PackError"), false);
        var n = F<TextBox>("OutName").Text.Trim();
        if (n.EndsWith(Product.Ext, StringComparison.OrdinalIgnoreCase))
            n = n.Substring(0, n.Length - Product.Ext.Length);
        if (n == "") {
            no("Give the archive a name.");
            return;
        }
        if (n.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 || n.EndsWith(".")) {
            no("The name must not contain \\ / : * ? \" < > | or end with a dot.");
            return;
        }
        string pw = null;
        if (F<CheckBox>("UsePass").IsChecked == true) {
            pw = F<PasswordBox>("Pass1").Password;
            if (pw == "") {
                no("Enter a password, or turn password protection off.");
                return;
            }
            if (pw != F<PasswordBox>("Pass2").Password) {
                no("The two passwords are different.");
                return;
            }
        }
        if (!Names.CanWrite(outDir)) {
            no("Windows does not let you save in this folder. Change where the archive goes.");
            return;
        }
        string m = F<RadioButton>("MBest").IsChecked == true     ? "--best"
                   : F<RadioButton>("MNormal").IsChecked == true ? "--normal"
                                                                 : "--fast";
        var j = NewJob("Compress");
        var ok = new PackSpec { Paths = items.Select(r => r.Full).ToList(), Out = Names.Free(outDir, n, Product.Ext),
                                Mode = m, Password = pw };
        j.Closed += () => {
            if (File.Exists(ok.Out)) {
                items.Clear();
                Items();
            }
        };
        j.Pack(ok);
    }

    // ---- open archive ----
    void ChooseArchive() {
        var f = Pick.Files(this, "Open an archive", "Sardine archives|*.ansh;*.gnm|All files|*.*", false);
        if (f.Length > 0) OpenArchive(f[0]);
    }
    public void OpenArchive(string f) {
        Go("Archive");
        Sheet.Open(this, f, null,
                   a => {
                       ar = a;
                       at = "";
                       var tops = a.Entries.Where(e => !e.Path.Contains("/")).ToList();
                       if (tops.Count == 1 && tops[0].Dir) at = tops[0].Path;
                       sortBy = "Name";
                       sortUp = true;
                       Vis(E("NoArchive"), false);
                       Vis(E("Browser"), true);
                       F<TextBox>("Search").Text = "";
                       F<TextBlock>("ArName").Text = Path.GetFileName(f);
                       F<TextBlock>("ArInfo").Text = Ui.Files(a.Files) + ", " + Ui.Size(a.Bytes) + " packed into " +
                                                     Ui.Size(a.Packed) +
                                                     (a.Locked ? ", protected with a password" : "");
                       Rows();
                   },
                   t => {
                       if (t != null) Sheet.Tell(this, "Cannot open " + Path.GetFileName(f), t);
                   });
    }
    void Browse() {
        On("OpenFile", ChooseArchive);
        On("OpenOther", ChooseArchive);
        On("UnpackAll", () => AskUnpack(null));
        On("UnpackSel", () => AskUnpack(Picked()));
        On("TestIt", () => NewJob("Archive").Test(ar));
        On("Up", () => {
            if (at != "") {
                at = ParentOf(at);
                Rows();
            }
        });
        var l = F<ListView>("Rows");
        l.MouseDoubleClick += (s, e) => {
            if (e.OriginalSource is DependencyObject &&
                ItemsControl.ContainerFromElement(l, (DependencyObject)e.OriginalSource) is ListViewItem)
                Enter();
        };
        l.KeyDown += (s, e) => {
            if (e.Key == Key.Enter) {
                Enter();
                e.Handled = true;
            }
            if (e.Key == Key.Back && at != "") {
                at = ParentOf(at);
                Rows();
                e.Handled = true;
            }
        };
        l.SelectionChanged += (s, e) => SelInfo();
        l.AddHandler(ButtonBase.ClickEvent, new RoutedEventHandler((s, e) => {
                         var h = e.OriginalSource as GridViewColumnHeader;
                         if (h == null || h.Content == null) return;
                         var c = h.Content.ToString().TrimEnd(' ', '\u2191', '\u2193');
                         if (sortBy == c)
                             sortUp = !sortUp;
                         else {
                             sortBy = c;
                             sortUp = true;
                         }
                         Rows();
                     }));
        F<TextBox>("Search").TextChanged += (s, e) => {
            if (ar != null) Rows();
        };
        F<TextBox>("Search").KeyDown += (s, e) => {
            if (e.Key == Key.Escape) F<TextBox>("Search").Text = "";
        };
    }
    static string ParentOf(string p) {
        int k = p.LastIndexOf('/');
        return k < 0 ? "" : p.Substring(0, k);
    }
    List<string> Picked() { return F<ListView>("Rows").SelectedItems.Cast<Row>().Select(r => r.Full).ToList(); }
    void Rows() {
        string q = F<TextBox>("Search").Text.Trim();
        var d = new Dictionary<string, Row>(StringComparer.Ordinal);
        string pre = at == "" ? "" : at + "/";
        foreach (var e in ar.Entries) {
            if (q != "") {
                string nm = e.Path.Substring(e.Path.LastIndexOf('/') + 1);
                if (nm.IndexOf(q, StringComparison.CurrentCultureIgnoreCase) >= 0)
                    d[e.Path] = new Row { Name = e.Path, Full = e.Path, Dir = e.Dir, Size = e.Size, Time = e.Time };
                continue;
            }
            if (!e.Path.StartsWith(pre, StringComparison.Ordinal)) continue;
            string rest = e.Path.Substring(pre.Length);
            int k = rest.IndexOf('/');
            string name = k < 0 ? rest : rest.Substring(0, k);
            Row r;
            if (!d.TryGetValue(name, out r))
                d[name] = r = new Row { Name = name, Full = pre + name, Dir = k >= 0 || e.Dir, Time = e.Time };
            if (k < 0) r.Time = e.Time;
            r.Size += e.Size;
        }
        IEnumerable<Row> l = d.Values;
        foreach (var r in l) {
            r.Icon = Icons.Of(r.Name, r.Dir);
            r.SizeText = Ui.Size(r.Size);
            r.TimeText = r.Time.Year > 1601 ? r.Time.ToString("g") : "";
        }
        Func<Row, object> by = r => sortBy == "Size" ? (object)r.Size : sortBy == "Changed" ? (object)r.Time : null;
        var o = l.OrderBy(r => r.Dir ? 0 : 1);
        o = sortBy == "Name" ? (sortUp ? o.ThenBy(r => r.Name, StringComparer.CurrentCultureIgnoreCase)
                                       : o.ThenByDescending(r => r.Name, StringComparer.CurrentCultureIgnoreCase))
            : sortUp         ? o.ThenBy(by)
                             : o.ThenByDescending(by);
        var v = o.ToList();
        var list = F<ListView>("Rows");
        list.ItemsSource = v;
        foreach (var c in ((GridView)list.View).Columns) {
            var h = c.Header.ToString().TrimEnd(' ', '\u2191', '\u2193');
            c.Header = h == sortBy ? h + (sortUp ? " \u2191" : " \u2193") : h;
        }
        if (v.Count > 0) list.ScrollIntoView(v[0]);
        var none = F<TextBlock>("NoRows");
        Vis(none, v.Count == 0);
        none.Text = q != "" ? "No file name contains \"" + q + "\"." : "This folder is empty.";
        E("Up").IsEnabled = at != "" && q == "";
        var cr = F<WrapPanel>("Crumbs");
        cr.Children.Clear();
        if (q != "")
            cr.Children.Add(Ui.Text(v.Count.ToString("N0") + " found", "Soft"));
        else {
            Action<string, string> add = (n, p) => {
                var b = Ui.Button(n, "Quiet", () => {
                    at = p;
                    Rows();
                });
                b.Padding = new Thickness(6, 4, 6, 4);
                cr.Children.Add(b);
            };
            add(Path.GetFileNameWithoutExtension(ar.File), "");
            string sofar = "";
            foreach (var x in at.Split(new[] { '/' }, StringSplitOptions.RemoveEmptyEntries)) {
                sofar = sofar == "" ? x : sofar + "/" + x;
                var sep = Ui.Text("\u203A", "Soft");
                sep.VerticalAlignment = VerticalAlignment.Center;
                cr.Children.Add(sep);
                add(x, sofar);
            }
        }
        SelInfo();
    }
    void SelInfo() {
        var s = F<ListView>("Rows").SelectedItems.Cast<Row>().ToList();
        E("UnpackSel").IsEnabled = s.Count > 0;
        F<TextBlock>("SelInfo").Text = s.Count == 0
                                           ? "Double-click a file to view it"
                                           : s.Count.ToString("N0") + " selected, " + Ui.Size(s.Sum(r => r.Size));
    }
    void Enter() {
        var r = F<ListView>("Rows").SelectedItem as Row;
        if (r == null) return;
        if (r.Dir) {
            F<TextBox>("Search").Text = "";
            at = r.Full;
            Rows();
            return;
        }
        var x = Path.GetExtension(r.Name).ToLowerInvariant();
        if ((";.exe;.msi;.bat;.cmd;.com;.scr;.ps1;.vbs;.vbe;.js;.jse;.wsf;.wsh;.hta;.lnk;.reg;.pif;.cpl;.msc;.jar;.appx;.msix;.url;.chm;.inf;.application;.settingcontent-ms;")
                .Contains(";" + x + ";"))
            Sheet.Show(
                this, "Run a program from this archive?",
                "\"" + Path.GetFileName(r.Name) +
                    "\" can change things on this computer. Only run it if you trust where the archive came from.",
                null, "Run it", () => {
                    View(r);
                    return null;
                });
        else
            View(r);
    }
    void View(Row r) {
        var d = Path.Combine(Path.GetTempPath(), "Sardine", Guid.NewGuid().ToString("N").Substring(0, 12));
        temp.Add(d);
        Cursor = Cursors.AppStarting;
        var a = ar;
        Ui.Background(() => {
            string err = null;
            try {
                var f = new List<string> { "pick\t" + r.Full };
                if (a.Password != null) f.Add("password\t" + a.Password);
                if (ParentOf(r.Full) != "") f.Add("strip\t" + ParentOf(r.Full));
                new Engine().Run(new[] { "unpack", "--mem", Engine.Memory, a.File, d }, f, m => {
                    if (m[0] == "error") err = Engine.Clean(m[2]);
                });
                if (err == null)
                    Process.Start(
                        new ProcessStartInfo(Path.Combine(d, Path.GetFileName(r.Full))) { UseShellExecute = true });
            } catch (Exception e) {
                err = e.Message;
            }
            Dispatcher.BeginInvoke(new Action(() => {
                Cursor = null;
                if (err != null) Sheet.Tell(this, "Cannot show this file", err);
            }));
        });
    }
    void AskUnpack(List<string> picks) {
        string dir = Path.GetDirectoryName(ar.File);
        var
            where = new TextBox { Text = dir }; AutomationProperties.SetName(where, "Unpack into");
        var b = Ui.Button("Browse", null, () => { var d = Pick.Folder(this, "Unpack into", where.Text);
            if (d != null) where.Text = d;
        });
        b.Margin = new Thickness(8, 0, 0, 0);
        DockPanel.SetDock(b, Dock.Right);
        var p = new DockPanel();
        p.Children.Add(b); p.Children.Add(where); Sheet.Show(this, picks == null ? "Unpack everything" : "Unpack " + picks.Count.ToString("N0") + " selected", "Choose the folder. Nothing in it is replaced; if a name is taken, the new one gets a number.", p, "Unpack", () => {
            string d =
                where.Text.Trim();
            if (!Path.IsPathRooted(d)) return "Enter a complete folder, such as C:\\Files.";
            try {
                if (!Directory.Exists(d)) Directory.CreateDirectory(d);
            } catch (Exception e) {
                return "This folder cannot be created. " + e.Message;
            }
            if (!Names.CanWrite(d)) return "Windows does not let you save in this folder. Choose another one.";
            var s = Spec(ar, d, picks);
            Dispatcher.BeginInvoke(new Action(() => NewJob("Archive").Unpack(s)));
            return null; }, null, "Cancel", where);
    }
    public static UnpackSpec Spec(ArchiveInfo a, string dir, List<string> picks) {
        var s = new UnpackSpec { Archive = a, Dir = dir, Picks = picks };
        if (picks == null) {
            Names.Place(a, dir, out s.To, out s.Made);
            return s;
        }
        string strip = ParentOf(picks[0]);
        foreach (var p in picks)
            while (strip != "" && !p.StartsWith(strip + "/", StringComparison.Ordinal)) strip = ParentOf(strip);
        s.Strip = strip;
        var tops = picks.Select(p => p.Substring(strip == "" ? 0 : strip.Length + 1).Split('/')[0]).Distinct().ToList();
        if (tops.Count == 1 && !Names.Taken(Path.Combine(dir, tops[0]))) {
            s.To = dir;
            s.Made = Path.Combine(dir, tops[0]);
        } else
            s.To = s.Made = Names.Free(dir, Path.GetFileNameWithoutExtension(a.File), "");
        return s;
    }

    // ---- history, settings ----
    void Past() {
        var l =
            History.Read()
                .Select(h => new Row { Name = Path.GetFileName(h[2]), Full = h[2], SizeText = h[1] + ", " + h[3],
                                       TimeText =
                                           new DateTime(long.Parse(h[0]), DateTimeKind.Utc).ToLocalTime().ToString("g"),
                                       Icon = Icons.Of(h[2], false) })
                .ToList();
        F<ListView>("Past").ItemsSource = l;
        Vis(E("NoPast"), l.Count == 0);
        Vis(E("ClearHistory"), l.Count > 0);
        Vis(E("Past"), l.Count > 0);
    }
    void OpenPast() {
        var r = F<ListView>("Past").SelectedItem as Row;
        if (r == null) return;
        if (File.Exists(r.Full))
            OpenArchive(r.Full);
        else
            Sheet.Tell(this, "This archive has moved",
                       "\"" + r.Full + "\" is no longer there. It may have been moved, renamed or deleted.");
    }
    void SettingsPage() {
        Action<string, string, string, bool, Action> radio = (n, k, v, on, then) => {
            var r = F<RadioButton>(n);
            r.IsChecked = on;
            r.Checked += (s, e) => {
                Settings.Set(k, v);
                if (then != null) then();
            };
        };
        string t = Settings.Get("theme", "system"), m = Settings.Get("mode", "--fast");
        radio("TSystem", "theme", "system", t == "system", Theme.Apply);
        radio("TLight", "theme", "light", t == "light", Theme.Apply);
        radio("TDark", "theme", "dark", t == "dark", Theme.Apply);
        foreach (var x in new[] { new[] { "DFast", "--fast" }, new[] { "DNormal", "--normal" },
                                  new[] { "DBest", "--best" } }) {
            var v = x[1];
            radio(x[0], "mode", v, m == v, () => Mode(v));
        }
        foreach (var g in new[] { "700", "1500", "3000", "6000" }) {
            var v = g;
            var r = new RadioButton { Content = g == "700"    ? "0.7 GB"
                                                : g == "1500" ? "1.5 GB"
                                                : g == "3000" ? "3 GB"
                                                              : "6 GB",
                                      GroupName = "mem", IsChecked = Engine.Memory == g };
            r.SetResourceReference(StyleProperty, "Seg");
            r.Checked += (s, e) => Settings.Set("memory", v);
            F<StackPanel>("Mem").Children.Add(r);
        }
        var sm = F<CheckBox>("SMenu");
        sm.IsChecked = Explorer.MenuOn;
        Ui.OnSwitch(sm, () => {
            if ((sm.IsChecked == true) == Explorer.MenuOn) return;
            try {
                if (sm.IsChecked == true)
                    Explorer.AddMenu(Assembly.GetExecutingAssembly().Location);
                else
                    Explorer.RemoveMenu();
            } catch (Exception x) {
                Sheet.Tell(this, "Windows did not accept the change", x.Message);
                sm.IsChecked = Explorer.MenuOn;
            }
        });
        foreach (var c in new[] { new[] { "SShow", "show" }, new[] { "SHistory", "history" } }) {
            var b = F<CheckBox>(c[0]);
            var k = c[1];
            b.IsChecked = Settings.On(k, true);
            Ui.OnSwitch(b, () => {
                Settings.Set(k, b.IsChecked == true ? "1" : "0");
                if (k == "history" && b.IsChecked != true) History.Clear();
            });
        }
    }
}
