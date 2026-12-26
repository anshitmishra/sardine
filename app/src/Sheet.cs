// Dialogs that open inside a window, including the password question.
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

public static class Sheet {
    // ok returns null when done, or the text of a problem to show
    public static Action Show(Window w, string title, string text, UIElement body, string ok, Func<string> onOk,
                              Action onCancel = null, string cancel = "Cancel", UIElement focus = null) {
        var host = (Grid)w.Content;
        var layer = new Grid { Focusable = false };
        Grid.SetRowSpan(layer, 9);
        Grid.SetColumnSpan(layer, 9);
        Panel.SetZIndex(layer, 50);
        var scrim = new Border();
        scrim.SetResourceReference(Border.BackgroundProperty, "Scrim");
        layer.Children.Add(scrim);
        var before = Keyboard.FocusedElement;
        bool gone = false;
        var others = host.Children.Cast<UIElement>().Skip(1).Where(x => x.IsEnabled).ToList();
        Action close = () => {
            if (gone) return;
            gone = true;
            host.Children.Remove(layer);
            foreach (var x in others) x.IsEnabled = true;
            if (before != null) Keyboard.Focus(before);
        };
        var err = Ui.Text("");
        err.SetResourceReference(TextBlock.ForegroundProperty, "Danger");
        err.Margin = new Thickness(0, 10, 0, 0);
        err.Visibility = Visibility.Collapsed;
        AutomationProperties.SetLiveSetting(err, AutomationLiveSetting.Assertive);
        var p = new StackPanel();
        var h = Ui.Text(title, "H2", 19);
        p.Children.Add(h);
        if (text != null) {
            var t = Ui.Text(text);
            t.Margin = new Thickness(0, 8, 0, 0);
            p.Children.Add(t);
        }
        if (body != null) {
            ((FrameworkElement)body).Margin = new Thickness(0, 14, 0, 0);
            p.Children.Add(body);
        }
        p.Children.Add(err);
        var row =
            new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right,
                             Margin = new Thickness(0, 20, 0, 0) };
        Button go = null;
        if (cancel != null) {
            var c = Ui.Button(cancel, null, () => {
                close();
                if (onCancel != null) onCancel();
            });
            c.IsCancel = true;
            row.Children.Add(c);
        }
        if (ok != null) {
            go = Ui.Button(ok, "Strong", () => {
                var e = onOk == null ? null : onOk();
                if (e == null)
                    close();
                else {
                    err.Text = e;
                    err.Visibility = Visibility.Visible;
                }
            });
            go.IsDefault = true;
            go.Margin = new Thickness(8, 0, 0, 0);
            row.Children.Add(go);
        }
        p.Children.Add(row);
        var card = new Border { CornerRadius = new CornerRadius(12),
                                BorderThickness = new Thickness(1),
                                Padding = new Thickness(24, 20, 24, 20),
                                Child = p,
                                Width = Math.Min(460, Math.Max(300, w.ActualWidth - 60)),
                                HorizontalAlignment = HorizontalAlignment.Center,
                                VerticalAlignment = VerticalAlignment.Center };
        card.SetResourceReference(Border.BackgroundProperty, "Surface");
        card.SetResourceReference(Border.BorderBrushProperty, "Line");
        KeyboardNavigation.SetTabNavigation(card, KeyboardNavigationMode.Cycle);
        layer.Children.Add(card);
        foreach (var x in others) x.IsEnabled = false;
        host.Children.Add(layer);
        Ui.FadeIn(layer);
        w.Dispatcher.BeginInvoke(new Action(() => Keyboard.Focus((IInputElement)(focus ?? go ?? row.Children[0]))),
                                 DispatcherPriority.Input);
        return close;
    }
    public static void Tell(Window w, string title, string text) {
        Show(w, title, text, null, null, null, null, "Close");
    }
    public static void Password(Window w, string file, string problem, Action<string> ok, Action cancel) {
        var b = new PasswordBox();
        AutomationProperties.SetName(b, "Password");
        Show(w, "This archive is protected",
             problem ?? "Enter the password for \"" + System.IO.Path.GetFileName(file) + "\".", b, "Open", () => {
                 if (b.Password.Length == 0) return "Enter the password first.";
                 var s = b.Password;
                 w.Dispatcher.BeginInvoke(new Action(() => ok(s)));
                 return null;
             }, cancel, "Cancel", b);
    }
    // reads an archive in the background and asks for the password as often as needed
    public static void Open(Window w, string file, string password, Action<ArchiveInfo> ok, Action<string> fail) {
        w.Cursor = Cursors.AppStarting;
        Ui.Background(() => {
            string k, x;
            var a = Engine.List(file, password, out k, out x);
            w.Dispatcher.BeginInvoke(new Action(() => {
                w.Cursor = null;
                if (a != null)
                    ok(a);
                else if (k == "password")
                    Password(w, file, string.IsNullOrEmpty(password) ? null : x, s => Open(w, file, s, ok, fail),
                             () => fail(null));
                else
                    fail(x);
            }));
        });
    }
}
