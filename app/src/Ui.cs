// The window frame with its own title bar, and small helpers for text, buttons, sizes and times.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Shapes;
using System.Windows.Shell;
using Microsoft.Win32;

public static class Ui {
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr h, int a, ref int v, int n);
    // our own title bar on a normal Windows window: snapping, shadows and rounded corners stay as they are
    public static Grid Frame(Window w, bool canResize, bool mark = true, bool github = false) {
        w.WindowStyle = WindowStyle.SingleBorderWindow;
        w.ResizeMode = canResize ? ResizeMode.CanResize : ResizeMode.CanMinimize;
        w.SetResourceReference(Control.BackgroundProperty, "Bg");
        w.SetResourceReference(Control.ForegroundProperty, "Text");
        w.SetResourceReference(Control.FontFamilyProperty, "Body");
        w.FontSize = 14;
        w.UseLayoutRounding = true;
        TextOptions.SetTextFormattingMode(w, TextFormattingMode.Ideal);
        w.Icon = Art.Render(Art.Logo(false), 64);
        WindowChrome.SetWindowChrome(
            w, new WindowChrome { CaptionHeight = 44, ResizeBorderThickness = new Thickness(canResize ? 6 : 0),
                                  GlassFrameThickness = new Thickness(0, 0, 0, 1), CornerRadius = new CornerRadius(0),
                                  UseAeroCaptionButtons = false });
        var g = new Grid();
        g.RowDefinitions.Add(new RowDefinition { Height = new GridLength(44) });
        g.RowDefinitions.Add(new RowDefinition());
        var bar = new DockPanel { LastChildFill = false };
        if (mark) {
            var im = new Image { Source = new DrawingImage(Art.Logo(true)), Width = 22, Height = 22,
                                 Margin = new Thickness(14, 0, 10, 0) };
            bar.Children.Add(im);
            var t = Text("SARDINE", "H2");
            t.FontWeight = FontWeights.Bold;
            t.FontSize = 15;
            t.VerticalAlignment = VerticalAlignment.Center;
            bar.Children.Add(t);
        }
        Action<string, string, string, Action> cap = (glyph, name, tag, act) => {
            var b = new Button { Content = glyph, Tag = tag };
            b.SetResourceReference(FrameworkElement.StyleProperty, "Cap");
            AutomationProperties.SetName(b, name);
            b.ToolTip = name;
            b.Click += (s, e) => act();
            DockPanel.SetDock(b, Dock.Right);
            bar.Children.Add(b);
        };
        cap("\uE8BB", "Close", "close", w.Close);
        if (canResize) {
            cap("\uE922", "Maximize", "max",
                () => w.WindowState =
                    w.WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized);
        }
        cap("\uE921", "Minimize", "min", () => w.WindowState = WindowState.Minimized);
        if (github && Product.GitHub != "") {
            var gh = new Button { Tag = Geometry.Parse(Art.GitHub), ToolTip = "Sardine on GitHub",
                                  Margin = new Thickness(0, 0, 8, 0) };
            gh.SetResourceReference(FrameworkElement.StyleProperty, "CapPath");
            AutomationProperties.SetName(gh, "Sardine on GitHub");
            gh.Click += (s, e) => OpenUrl(Product.GitHub);
            DockPanel.SetDock(gh, Dock.Right);
            bar.Children.Add(gh);
        }
        g.Children.Add(bar);
        w.StateChanged += (s, e) => g.Margin =
            w.WindowState == WindowState.Maximized ? new Thickness(7) : new Thickness(0);
        w.Content = g;
        Action paint = () => {
            var h = new WindowInteropHelper(w).Handle;
            if (h != IntPtr.Zero) {
                int v = Theme.Dark ? 1 : 0;
                DwmSetWindowAttribute(h, 20, ref v, 4);
                v = 2;
                DwmSetWindowAttribute(h, 33, ref v, 4);
            }
        };
        w.SourceInitialized += (s, e) => paint();
        Theme.Changed += paint;
        w.Closed += (s, e) => Theme.Changed -= paint;
        return g;
    }
    public static TextBlock Text(string t, string style = null, double size = 0) {
        var b = new TextBlock { Text = t };
        if (style != null) b.SetResourceReference(FrameworkElement.StyleProperty, style);
        if (size > 0) b.FontSize = size;
        return b;
    }
    public static Button Button(string t, string style, Action a) {
        var b = new Button { Content = t };
        if (style != null) b.SetResourceReference(FrameworkElement.StyleProperty, style);
        b.Click += (s, e) => a();
        return b;
    }
    // also fires when a screen reader switches the box, which Click does not
    public static void OnSwitch(CheckBox c, Action a) {
        c.Checked += (s, e) => a();
        c.Unchecked += (s, e) => a();
    }
    public static StackPanel Row(double gap, params UIElement[] e) {
        var p = new StackPanel { Orientation = Orientation.Horizontal };
        for (int i = 0; i < e.Length; i++) {
            if (i > 0) ((FrameworkElement)e[i]).Margin = new Thickness(gap, 0, 0, 0);
            p.Children.Add(e[i]);
        }
        return p;
    }
    public static string Size(double n) {
        var c = System.Globalization.CultureInfo.CurrentCulture;
        if (n < 1000) return n.ToString("0", c) + (n == 1 ? " byte" : " bytes");
        if (n < 999500) return (n / 1e3).ToString("0", c) + " KB";
        if (n < 999.95e6) return (n / 1e6).ToString("0.0", c) + " MB";
        return (n / 1e9).ToString("0.00", c) + " GB";
    }
    public static string Files(long n) { return n.ToString("N0") + (n == 1 ? " file" : " files"); }
    public static string Time(double s) {
        if (s < 90) return Math.Max(1, Math.Round(s)).ToString("0") + " s";
        if (s < 5400) return (s / 60).ToString("0") + " min";
        if (s < 172800) return (s / 3600).ToString(s < 36000 ? "0.0" : "0") + " hours";
        return (s / 86400).ToString("0") + " days";
    }
    public static void FadeIn(UIElement e) {
        if (!Theme.Motion) {
            e.Opacity = 1;
            return;
        }
        e.BeginAnimation(UIElement.OpacityProperty, new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(140)));
    }
    // work away from the window, so that it stays responsive. keepAlive: finish even if the window is closed
    public static void Background(Action work, bool keepAlive = false) {
        var t = new System.Threading.Thread(() => work());
        t.IsBackground = !keepAlive;
        t.Start();
    }
    public static void OpenUrl(string u) {
        try {
            System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(u) { UseShellExecute = true });
        } catch {
        }
    }
}
