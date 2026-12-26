// The same moment from the original and the smaller video, with a border that can be moved.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public class CompareWindow : Window {
    readonly string original, made;
    readonly VideoTools t = new VideoTools();
    readonly Image a = new Image { Stretch = Stretch.Uniform }, b = new Image { Stretch = Stretch.Uniform };
    readonly Border line =
        new Border { Width = 2, HorizontalAlignment = HorizontalAlignment.Left, IsHitTestVisible = false };
    readonly Grid picture = new Grid { ClipToBounds = true, Cursor = Cursors.SizeWE, Background = Brushes.Black };
    readonly Slider slider = new Slider { Minimum = 0, Maximum = 1, Value = .5, SmallChange = .02, LargeChange = .1 };
    readonly TextBlock wait = Ui.Text("Taking pictures from both videos", "Soft");
    int loads;

    public CompareWindow(string original_, VideoResult r) {
        original = original_;
        made = r.File;
        Title = "Compare";
        Width = 980;
        Height = 760;
        MinWidth = 520;
        MinHeight = 420;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        var g = Ui.Frame(this, true);
        var all = new DockPanel { Margin = new Thickness(26, 4, 26, 22) };
        Grid.SetRow(all, 1);
        var head = new StackPanel();
        head.Children.Add(Ui.Text("Can you see a difference?", "H1", 24));
        head.Children.Add(
            Ui.Text("Left of the line: original. Right of it: the smaller copy, " + r.Text + ".", "Soft"));
        DockPanel.SetDock(head, Dock.Top);
        all.Children.Add(head);

        var row = new WrapPanel { Margin = new Thickness(0, 12, 0, 0) };
        DockPanel.SetDock(row, Dock.Bottom);
        var parts =
            new[] { new KeyValuePair<string, double>("Start", .1), new KeyValuePair<string, double>("Middle", .5),
                    new KeyValuePair<string, double>("End", .9) };
        foreach (var p in parts) {
            double at = p.Value;
            var c = new RadioButton { Content = p.Key, GroupName = "moment", IsChecked = at == .5 };
            c.SetResourceReference(StyleProperty, "Seg");
            c.Checked += (s, e) => Load(at);
            row.Children.Add(c);
        }
        var o = Ui.Button("Play original", null, () => Play(original));
        o.Margin = new Thickness(20, 0, 8, 0);
        row.Children.Add(o);
        row.Children.Add(Ui.Button("Play smaller copy", null, () => Play(made)));
        all.Children.Add(row);
        AutomationProperties.SetName(slider, "Border between original and smaller copy");
        slider.Margin = new Thickness(0, 10, 0, 0);
        DockPanel.SetDock(slider, Dock.Bottom);
        all.Children.Add(slider);

        line.SetResourceReference(Border.BackgroundProperty, "Accent");
        wait.HorizontalAlignment = HorizontalAlignment.Center;
        wait.VerticalAlignment = VerticalAlignment.Center;
        foreach (UIElement x in new UIElement[] { b, a, line, wait }) picture.Children.Add(x);
        picture.Margin = new Thickness(0, 12, 0, 0);
        all.Children.Add(picture);
        g.Children.Add(all);
        slider.ValueChanged += (s, e) => Move();
        picture.SizeChanged += (s, e) => Move();
        MouseEventHandler drag = (s, e) => {
            if (e.LeftButton == MouseButtonState.Pressed)
                slider.Value = e.GetPosition(picture).X / Math.Max(1, picture.ActualWidth);
        };
        picture.MouseMove += drag;
        picture.MouseLeftButtonDown += (s, e) => drag(s, e);
        Loaded += (s, e) => Load(.5);
        Closed += (s, e) => {
            t.Stop();
            t.CleanUp();
        };
    }

    void Move() {
        double x = picture.ActualWidth * slider.Value;
        line.Margin = new Thickness(Math.Max(0, x - 1), 0, 0, 0);
        // the picture may be narrower than its place; clip in its own coordinates
        double off = (picture.ActualWidth - a.ActualWidth) / 2;
        a.Clip = new RectangleGeometry(
            new Rect(0, 0, Math.Max(0, Math.Min(a.ActualWidth, x - off)), Math.Max(0, a.ActualHeight)));
    }

    void Load(double part) {
        int mine = ++loads;
        wait.Visibility = Visibility.Visible;
        wait.Text = "Taking pictures from both videos";
        Ui.Background(() => {
            BitmapSource p = null, q = null;
            string error = null;
            try {
                double d = double.Parse(t.Probe("-show_entries", "format=duration", "-of", "csv=p=0", made).Trim(),
                                        CultureInfo.InvariantCulture);
                string at = (d * part).ToString("0.###", CultureInfo.InvariantCulture);
                p = Take(original, at, "a" + mine + ".png");
                q = Take(made, at, "b" + mine + ".png");
            } catch (VideoStopped) {
                return;
            } catch (Exception x) {
                error = x.Message;
            }
            Dispatcher.BeginInvoke(new Action(() => {
                if (mine != loads) return;
                if (error != null) {
                    wait.Text = "The pictures could not be taken. " + error;
                    return;
                }
                wait.Visibility = Visibility.Collapsed;
                a.Source = p;
                b.Source = q;
                UpdateLayout();
                Move();
            }));
        });
    }

    BitmapSource Take(string file, string at, string name) {
        t.Ffmpeg(new[] { "-ss", at, "-i", file, "-frames:v", "1", name });
        var i = new BitmapImage();
        using (var s = File.OpenRead(Path.Combine(t.Folder, name))) {
            i.BeginInit();
            i.CacheOption = BitmapCacheOption.OnLoad;
            i.StreamSource = s;
            i.EndInit();
        }
        i.Freeze();
        return i;
    }

    void Play(string file) {
        try {
            Process.Start(new ProcessStartInfo(file) { UseShellExecute = true });
        } catch (Exception) {
            Sheet.Tell(
                this, "Windows cannot play this video",
                "There may be no player for AV1 on this computer. The free \"AV1 Video Extension\" from the Microsoft Store adds it.");
        }
    }
}
