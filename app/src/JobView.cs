// One running job on screen: packing, unpacking or checking, and what came of it.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Effects;
using System.Windows.Shapes;
using System.Windows.Shell;
using System.Windows.Threading;

public class PackSpec {
    public List<string> Paths;
    public string Out, Mode, Password;
}

public class UnpackSpec {
    public ArchiveInfo Archive;
    public string Dir, To, Made, Strip;
    public List<string> Picks;
}

public class JobView : Grid {
    readonly Window w;
    Engine en;
    public bool Busy;
    bool paused, waiting;
    double done, total = 1, best;
    readonly Stopwatch clock = new Stopwatch();
    DispatcherTimer timer;
    TextBlock state, big;
    Tin tin;
    Button pause;
    StackPanel box;
    public event Action Closed;
    public event Action<string> OpenArchive;
    readonly List<string> skipped = new List<string>();
    string[] result;
    string kind, text;
    public JobView(Window win) {
        w = win;
        if (w.TaskbarItemInfo == null) w.TaskbarItemInfo = new TaskbarItemInfo();
    }
    void Page(params UIElement[] e) {
        Children.Clear();
        box = new StackPanel { MaxWidth = 560, VerticalAlignment = VerticalAlignment.Center };
        foreach (var x in e) box.Children.Add(x);
        Children.Add(new ScrollViewer { Content = box, VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                                        Padding = new Thickness(34, 20, 34, 24), Focusable = false });
        Ui.FadeIn(this);
    }
    void Running(string title, string sub) {
        var h = Ui.Text(title, "H1", 25);
        h.TextWrapping = TextWrapping.NoWrap;
        h.TextTrimming = TextTrimming.CharacterEllipsis;
        var s = Ui.Text(sub, "Soft");
        s.Margin = new Thickness(0, 4, 0, 22);
        s.TextWrapping = TextWrapping.NoWrap;
        s.TextTrimming = TextTrimming.CharacterEllipsis;
        tin = new Tin { MaxHeight = 128 };
        big = Ui.Text("0%", "H1", 46);
        state = Ui.Text("Getting ready", "Soft");
        state.VerticalAlignment = VerticalAlignment.Bottom;
        state.Margin = new Thickness(16, 0, 0, 9);
        state.TextWrapping = TextWrapping.NoWrap;
        var line = new DockPanel { Margin = new Thickness(0, 14, 0, 20) };
        line.Children.Add(big);
        line.Children.Add(state);
        pause = Ui.Button("Pause", null, () => {
            paused = !paused;
            en.Pause(paused);
            pause.Content = paused ? "Continue" : "Pause";
            if (paused)
                clock.Stop();
            else
                clock.Start();
            w.TaskbarItemInfo.ProgressState =
                paused ? TaskbarItemProgressState.Paused : TaskbarItemProgressState.Normal;
            Tick();
        });
        pause.IsEnabled = false;
        var c = Ui.Button("Cancel", null, AskStop);
        Page(h, s, tin, line, Ui.Row(8, pause, c));
    }
    void Tick() {
        if (!Busy) return;
        if (en.Stopped) {
            state.Text = "Stopping";
            return;
        }
        if (waiting) {
            state.Text = "Waiting for another archive to finish";
            return;
        }
        double f = Math.Min(.999, done / total);
        best = Math.Max(best, f);
        f = best;
        tin.Go(f);
        big.Text = (int)(f * 100) + "%";
        w.TaskbarItemInfo.ProgressValue = f;
        double e = clock.Elapsed.TotalSeconds;
        state.Text = paused             ? "Paused"
                     : total <= 1       ? "Getting ready"
                     : f > .02 && e > 4 ? "About " + Ui.Time(e / f - e) + " left"
                                        : Ui.Time(e) + " so far";
    }
    public void AskStop() {
        if (!Busy || en.Stopped) return;
        bool was = paused;
        if (!was) en.Pause(true);
        Sheet.Show(w, "Stop now?", "The work so far is thrown away. Your original files are not affected.", null,
                   "Stop",
                   () => {
                       Stop();
                       return null;
                   },
                   () => {
                       if (!was && Busy) en.Pause(false);
                   },
                   "Keep going");
    }
    public void Stop() {
        if (en != null) en.Stop();
        Tick();
    }
    void Start(string title, string sub, List<string> args, List<string> first, bool queue, Action finished) {
        Busy = true;
        en = new Engine();
        var mine = en;
        paused = false;
        best = done = 0;
        total = 1;
        waiting = false;
        skipped.Clear();
        result = null;
        kind = text = null;
        Running(title, sub);
        w.TaskbarItemInfo.ProgressState = TaskbarItemProgressState.Normal;
        w.TaskbarItemInfo.ProgressValue = 0;
        clock.Restart();
        timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(200) };
        timer.Tick += (s, e) => Tick();
        timer.Start();
        args.InsertRange(1, new[] { "--mem", Engine.Memory });
        Ui.Background(() => {
            int code = 3;
            Mutex turn = null;
            bool held = false;
            try {
                if (queue) {
                    turn = new Mutex(false, @"Local\SardinePacking");
                    while (!held && !mine.Stopped) {
                        try {
                            held = turn.WaitOne(150);
                        } catch (AbandonedMutexException) {
                            held = true;
                        }
                        waiting = !held;
                    }
                }
                if (mine.Stopped)
                    code = 130;
                else {
                    Post(() => {
                        clock.Restart();
                        pause.IsEnabled = true;
                    });
                    code = mine.Run(args, first, m => {
                        if (m[0] == "progress") {
                            done = double.Parse(m[1]);
                            total = Math.Max(1, double.Parse(m[2]));
                        } else if (m[0] == "skip")
                            lock (skipped) skipped.Add(m[1]);
                        else if (m[0] == "error") {
                            kind = m[1];
                            text = Engine.Clean(m[2]);
                        } else
                            result = m;
                    });
                }
            } catch (Exception e) {
                kind = "error";
                text = "The compression engine could not be started. Install Sardine again. (" + e.Message + ")";
            } finally {
                if (held) turn.ReleaseMutex();
                if (turn != null) turn.Dispose();
            }
            if (mine.Stopped)
                kind = "stopped";
            else if (result == null && kind == null) {
                kind = "error";
                text = "The compression engine stopped unexpectedly (code " + code + ").";
            }
            Post(() => {
                Busy = false;
                timer.Stop();
                clock.Stop();
                w.TaskbarItemInfo.ProgressState =
                    kind != null && kind != "stopped" ? TaskbarItemProgressState.Error : TaskbarItemProgressState.None;
                finished();
                if (!w.IsActive) Flash();
            });
        }, true);
    }
    void Post(Action a) { w.Dispatcher.BeginInvoke(a); }
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool FlashWindow(IntPtr h, bool i);
    void Flash() { FlashWindow(new System.Windows.Interop.WindowInteropHelper(w).Handle, true); }
    Button CloseBtn(string t, string style = null) {
        return Ui.Button(t, style, () => {
            w.TaskbarItemInfo.ProgressState = TaskbarItemProgressState.None;
            if (Closed != null) Closed();
        });
    }
    void Finish(string title, UIElement mid, string note, bool warn, params Button[] b) {
        var h = Ui.Text(title, "H1", 34);
        AutomationProperties.SetLiveSetting(h, AutomationLiveSetting.Polite);
        var l = new List<UIElement> { h };
        if (mid != null) {
            ((FrameworkElement)mid).Margin = new Thickness(0, 18, 0, 0);
            l.Add(mid);
        }
        if (note != null) {
            var n = Ui.Text(note, warn ? null : "Soft");
            if (warn) n.SetResourceReference(TextBlock.ForegroundProperty, "Danger");
            n.Margin = new Thickness(0, 14, 0, 0);
            l.Add(n);
        }
        var r = new WrapPanel { Margin = new Thickness(0, 24, 0, 0) };
        foreach (var x in b) {
            x.Margin = new Thickness(0, 0, 8, 8);
            r.Children.Add(x);
        }
        l.Add(r);
        Page(l.ToArray());
        if (b.Length > 0) w.Dispatcher.BeginInvoke(new Action(() => b[0].Focus()), DispatcherPriority.Input);
    }
    static UIElement Bar(string name, long n, double part, string brush, string on) {
        var g = new Grid { Height = 40, Margin = new Thickness(0, 0, 0, 6) };
        g.ColumnDefinitions.Add(
            new ColumnDefinition { Width = new GridLength(Math.Max(.02, part), GridUnitType.Star) });
        g.ColumnDefinitions.Add(
            new ColumnDefinition { Width = new GridLength(Math.Max(0, 1 - part), GridUnitType.Star) });
        var b = new Border { CornerRadius = new CornerRadius(6) };
        b.SetResourceReference(Border.BackgroundProperty, brush);
        g.Children.Add(b);
        var t = Ui.Text(name + "  " + Ui.Size(n));
        t.FontWeight = FontWeights.SemiBold;
        t.VerticalAlignment = VerticalAlignment.Center;
        t.TextWrapping = TextWrapping.NoWrap;
        bool inside = part > .45;
        t.Margin = new Thickness(inside ? 14 : 12, 0, 0, 0);
        t.SetResourceReference(TextBlock.ForegroundProperty, inside ? on : "Text");
        if (!inside) Grid.SetColumn(t, 1);
        g.Children.Add(t);
        return g;
    }
    TextBox Details(IEnumerable<string> l) {
        var t = new TextBox { Text = string.Join("\n", l.Select(x => x.Replace('/', '\\'))),
                              TextWrapping = TextWrapping.Wrap,
                              FontSize = 13,
                              Padding = new Thickness(0, 6, 0, 6),
                              IsReadOnly = true,
                              AcceptsReturn = true,
                              MaxHeight = 140,
                              VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        return t;
    }

    public void Pack(PackSpec s) {
        string name = System.IO.Path.GetFileName(s.Out);
        var a = new List<string> { "pack", s.Mode };
        if (s.Password != null) a.Add("--password");
        a.AddRange(s.Paths);
        a.Add(s.Out);
        var f = new List<string>();
        if (s.Password != null) f.Add("password\t" + s.Password);
        string m = s.Mode == "--fast" ? "Fast" : s.Mode == "--best" ? "Smallest" : "Normal";
        Start(
            "Packing " + name,
            m + (s.Password != null ? ", protected with a password" : "") + ", into " +
                System.IO.Path.GetDirectoryName(s.Out),
            a, f, true, () => {
                if (kind == "stopped") {
                    Finish("Stopped", null, "No archive was made. Your files are as they were.", false,
                           CloseBtn("Back", "Strong"));
                    return;
                }
                if (kind != null) {
                    Finish("Not packed", null, text + " Your files were not changed.", true,
                           CloseBtn("Back", "Strong"));
                    return;
                }
                long i = long.Parse(result[1]), o = long.Parse(result[2]);
                double part = i > 0 ? (double)o / i : 1;
                History.Add("Packed", s.Out, Ui.Size(i) + " to " + Ui.Size(o));
                var bars = new StackPanel();
                bars.Children.Add(Bar("Before", i, 1, "Raised", "Text"));
                bars.Children.Add(Bar("Now", o, Math.Min(1, part), "Accent", "OnAccent"));
                string note = "Unpacked again and compared with your files: every byte matches.";
                if (part > .9)
                    note =
                        "These files were already compact, as photos, music and video are, so there was little left to squeeze. " +
                        note;
                if (skipped.Count > 0) {
                    note = "The rest was unpacked again and compared with your files: every byte matches.";
                    bars.Children.Add(Ui.Text(
                        "\n" + Ui.Files(skipped.Count) + " could not be included. Do not delete the originals.", "H2"));
                    var d = Details(skipped);
                    d.Margin = new Thickness(0, 8, 0, 0);
                    AutomationProperties.SetName(d, "Files that are not in the archive");
                    bars.Children.Add(d);
                }
                Finish(skipped.Count > 0 ? "Packed, but not everything"
                       : part <= .995    ? (100 - Math.Floor(part * 100 + .5)) + "% smaller"
                                         : "Packed",
                       bars, note, false, Ui.Button("Show in folder", "Strong", () => Names.Reveal(s.Out)),
                       Ui.Button("Open archive", null, () => {
                           if (OpenArchive != null) OpenArchive(s.Out);
                       }), CloseBtn("Done"));
            });
    }
    public void Unpack(UnpackSpec s) {
        var a = new List<string> { "unpack", s.Archive.File, s.To };
        var f = new List<string>();
        if (s.Archive.Password != null) f.Add("password\t" + s.Archive.Password);
        if (s.Picks != null)
            foreach (var p in s.Picks) f.Add("pick\t" + p);
        if (!string.IsNullOrEmpty(s.Strip)) f.Add("strip\t" + s.Strip);
        string name = System.IO.Path.GetFileName(s.Archive.File);
        Start("Unpacking " + name, "Into " + s.To, a, f, false, () => {
            bool part = Names.Taken(s.Made);
            if (kind != null) {
                string left = part ? " Files that were already finished are in \"" +
                                         System.IO.Path.GetFileName(s.Made) + "\". That folder is incomplete."
                                   : " Nothing was written.";
                var b = new List<Button>();
                if (part) b.Add(Ui.Button("Show in folder", null, () => Names.Reveal(s.Made)));
                b.Insert(0, CloseBtn("Back", "Strong"));
                Finish(kind == "stopped" ? "Stopped" : "Not unpacked", null, (kind == "stopped" ? "" : text) + left,
                       kind != "stopped", b.ToArray());
                return;
            }
            History.Add("Unpacked", s.Archive.File,
                        Ui.Files(long.Parse(result[1])) + ", " + Ui.Size(double.Parse(result[2])));
            if (Settings.On("show", true)) Names.Reveal(s.Made);
            Finish("All out",
                   Ui.Text(Ui.Files(long.Parse(result[1])) + ", " + Ui.Size(double.Parse(result[2])) + ", in \"" +
                           System.IO.Path.GetFileName(s.Made) + "\"."),
                   "Every file matches its checksum.", false,
                   Ui.Button("Show in folder", "Strong", () => Names.Reveal(s.Made)), CloseBtn("Done"));
        });
    }
    public void Test(ArchiveInfo a) {
        var f = new List<string>();
        if (a.Password != null) f.Add("password\t" + a.Password);
        Start("Checking " + System.IO.Path.GetFileName(a.File), "Nothing is written to the disk",
              new List<string> { "test", a.File }, f, false, () => {
                  if (kind == "stopped")
                      Finish("Stopped", null, "The archive was not checked completely.", false,
                             CloseBtn("Back", "Strong"));
                  else if (kind != null)
                      Finish("This archive has a problem", null, text, true, CloseBtn("Back", "Strong"));
                  else
                      Finish("Good as new",
                             Ui.Text("All " + Ui.Files(long.Parse(result[1])) + " (" +
                                     Ui.Size(double.Parse(result[2])) + ") unpack exactly."),
                             null, false, CloseBtn("Done", "Strong"));
              });
    }
}
