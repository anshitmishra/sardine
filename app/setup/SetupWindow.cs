// The pages of the installer and the uninstaller.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Runtime.Versioning;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;

class SetupWindow : Window {
    readonly Grid body = new Grid();
    string dir;
    readonly CheckBox menu = new CheckBox { Content = "Show Sardine when I right-click files and folders",
                                            IsChecked = true },
                      desk = new CheckBox { Content = "Put an icon on the desktop" };
    bool busy;
    public SetupWindow(string title) {
        Title = title;
        Width = 800;
        Height = 540;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        var g = Ui.Frame(this, false, false);
        var side = new Border { Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Art.Lemon)) };
        Grid.SetRowSpan(side, 2);
        var outer = new Grid();
        outer.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(270) });
        outer.ColumnDefinitions.Add(new ColumnDefinition());
        Grid.SetRowSpan(outer, 2);
        Panel.SetZIndex(outer, -1);
        outer.Children.Add(side);
        var art = new StackPanel { VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(30, 0, 24, 0) };
        art.Children.Add(new Image { Source = new DrawingImage(Art.Mark(Art.Ink, Art.Lemon)), Width = 190, Height = 190,
                                     HorizontalAlignment = HorizontalAlignment.Left,
                                     Margin = new Thickness(-24, 0, 0, 0) });
        var n = Ui.Text("SARDINE", "H1", 42);
        n.Foreground = Brushes.Black;
        art.Children.Add(n);
        var l = Ui.Text(Product.Line, null, 15);
        l.Foreground = Brushes.Black;
        art.Children.Add(l);
        outer.Children.Add(art);
        Grid.SetColumn(body, 1);
        body.Margin = new Thickness(34, 56, 34, 28);
        outer.Children.Add(body);
        g.Children.Add(outer);
        Closing += (s, e) => {
            if (busy) e.Cancel = true;
        };
    }
    void Page(string head, UIElement mid, params Button[] b) {
        body.Children.Clear();
        body.RowDefinitions.Clear();
        body.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        body.RowDefinitions.Add(new RowDefinition());
        body.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        body.Children.Add(Ui.Text(head, "H1", 27));
        if (mid != null) {
            ((FrameworkElement)mid).Margin = new Thickness(0, 14, 0, 0);
            Grid.SetRow(mid, 1);
            body.Children.Add(mid);
        }
        var r = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right,
                                 Margin = new Thickness(0, 18, 0, 0) };
        foreach (var x in b) {
            x.Margin = new Thickness(8, 0, 0, 0);
            r.Children.Add(x);
        }
        Grid.SetRow(r, 2);
        body.Children.Add(r);
        Ui.FadeIn(body);
        if (b.Length > 0) Dispatcher.BeginInvoke(new Action(() => b[b.Length - 1].Focus()), DispatcherPriority.Input);
    }
    static StackPanel Lines(params string[] t) {
        var p = new StackPanel();
        foreach (var x in t) {
            var b = Ui.Text(x);
            b.Margin = new Thickness(0, 0, 0, 12);
            p.Children.Add(b);
        }
        return p;
    }

    public void Terms(string at) {
        dir = at;
        bool update = Inst.Where() != null;
        var t = new TextBox { Text = Res.Text("terms.txt"),
                              IsReadOnly = true,
                              AcceptsReturn = true,
                              TextWrapping = TextWrapping.Wrap,
                              VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                              Padding = new Thickness(0, 10, 0, 10),
                              VerticalContentAlignment = VerticalAlignment.Top,
                              FontSize = 13 };
        AutomationProperties.SetName(t, "Terms and privacy");
        var ok = new CheckBox { Content = "I accept the terms", Margin = new Thickness(0, 14, 0, 0) };
        var next = Ui.Button("Continue", "Strong", () => Options(update));
        next.IsEnabled = false;
        Ui.OnSwitch(ok, () => next.IsEnabled = ok.IsChecked == true);
        var p = new DockPanel();
        DockPanel.SetDock(ok, Dock.Bottom);
        p.Children.Add(ok);
        p.Children.Add(t);
        Page(update ? "Update Sardine" : "Welcome aboard", p, Ui.Button("Cancel", null, Close), next);
        Dispatcher.BeginInvoke(new Action(() => ok.Focus()), DispatcherPriority.Input);
    }
    void Options(bool update) {
        menu.IsChecked = !update || Explorer.MenuOn;
        var p = new StackPanel();
        p.Children.Add(Ui.Text("Folder", "H2"));
        var
            where = new TextBox { Text = dir, IsReadOnly = update }; AutomationProperties.SetName(where, "Folder");
        var row = new DockPanel { Margin = new Thickness(0, 8, 0, 0) };
        if (!update) {
            var b = Ui.Button("Browse", null, () => {
                var d = Pick.Folder(this, "Install Sardine in");
                if (d != null)
                        where.Text = Path.GetFileName(d).Equals("Sardine",
  StringComparison.OrdinalIgnoreCase) ? d : Path.Combine(d, "Sardine");
            });
            b.Margin = new Thickness(8, 0, 0, 0);
            DockPanel.SetDock(b, Dock.Right);
            row.Children.Add(b);
        } row.Children.Add(where);
        p.Children.Add(row);
        var small = Ui.Text("Only for your Windows account. About 3 MB. No administrator rights needed.", "Soft");
        small.Margin = new Thickness(0, 8, 0, 22);
        p.Children.Add(small);
        foreach (var c in new[] { menu, desk }) {
            if (c.Parent != null) ((Panel)c.Parent).Children.Remove(c);
            c.Margin = new Thickness(0, 0, 0, 13);
            p.Children.Add(c);
        }
        var err = Ui.Text("");
        err.SetResourceReference(TextBlock.ForegroundProperty, "Danger");
        p.Children.Add(err);
        Page("Pick a spot", p, Ui.Button("Back", null, () => Terms(dir)),
             Ui.Button(update ? "Update" : "Install", "Strong", () => {
                 string d =
                     where.Text.Trim();
                 if (d.Length < 4 || !Path.IsPathRooted(d)) {
                     err.Text = "Enter a complete folder, such as C:\\Tools\\Sardine.";
                     return;
                 }
                 dir = d;
                 Work(update);
             }));
    }
    void Work(bool update) {
        busy = true;
        var tin = new Tin();
        var p = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        p.Children.Add(tin);
        Page(update ? "Updating" : "Packing you in", p);
        bool m = menu.IsChecked == true, d = desk.IsChecked == true;
        Ui.Background(() => {
            string e = Inst.Install(dir, m, d, v => {
                Dispatcher.BeginInvoke(new Action(() => tin.Go(v)));
                Thread.Sleep(Theme.Motion ? 130 : 0);
            });
            Thread.Sleep(350);
            Dispatcher.BeginInvoke(new Action(() => {
                busy = false;
                if (e != null)
                    Page("Not installed", Lines(e), Ui.Button("Close", null, Close),
                         Ui.Button("Try again", "Strong", () => Options(update)));
                else
                    Page(
                        update ? "Sardine is up to date" : "You're all packed",
                        Lines(
                            m ? "Right-click a folder and choose \"Compress with Sardine\". On Windows 11, choose \"Show more options\" first, or hold Shift while you right-click."
                              : "Open Sardine from the Start menu, then drop a folder on it.",
                            "Double-click an .ansh archive to look inside."),
                        Ui.Button("Close", null, Close), Ui.Button("Open Sardine", "Strong", () => {
                            try {
                                Process.Start(Path.Combine(dir, "Sardine.exe"));
                            } catch {
                            }
                            Close();
                        }));
            }));
        }, true);
    }
    public void AskRemove(string from, Action go) {
        Page("Leaving already?",
             Lines("This removes Sardine, its right-click entries, your settings and the history.",
                   "Your .ansh archives stay, but you need Sardine to open them. Unpack what you still need first."),
             Ui.Button("Keep Sardine", null, Close), Ui.Button("Remove", "Strong", go));
    }
    public void Removing(string from) {
        busy = true;
        Page("Removing", null);
        Ui.Background(() => {
            string e = Inst.Remove(from);
            Dispatcher.BeginInvoke(new Action(() => {
                busy = false;
                Page(
                    e == null ? "Sardine is removed" : "Not removed",
                    Lines(e
                          ?? "Your .ansh archives are where you left them. To open them later, install Sardine again."),
                    Ui.Button("Close", "Strong", Close));
            }));
        }, true);
    }
    public void Only(string head, string text) { Page(head, Lines(text), Ui.Button("Close", "Strong", Close)); }
}
