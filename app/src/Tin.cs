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

// The sardine tin: progress is shown by fish taking their places. It is dark in both themes, like the real thing.
public class Tin : FrameworkElement {
    public static readonly DependencyProperty ValueProperty =
        DependencyProperty.Register("Value", typeof(double), typeof(Tin),
                                    new FrameworkPropertyMetadata(0.0, FrameworkPropertyMetadataOptions.AffectsRender));
    public double Value {
        get { return (double)GetValue(ValueProperty); }
        set { SetValue(ValueProperty, value); }
    }
    public int Fish = 14;
    static readonly Geometry F = Geometry.Parse(Art.Sardine);
    static SolidColorBrush C(string c) {
        var b = new SolidColorBrush((Color)ColorConverter.ConvertFromString(c));
        b.Freeze();
        return b;
    }
    static readonly Brush Can = C("#1F2225"), Rim = C("#8D9298"), Inner = C("#121315"), Slot = C("#2C3034"),
                          Silver = C("#D4D7DA"), Lemon = C("#FFD21F"), Eye = C("#141516");
    public void Go(double v) {
        v = Math.Max(0, Math.Min(1, v));
        if (!Theme.Motion || v < Value) {
            BeginAnimation(ValueProperty, null);
            Value = v;
        } else
            BeginAnimation(ValueProperty, new DoubleAnimation(v, TimeSpan.FromMilliseconds(320)) {
                EasingFunction = new QuadraticEase { EasingMode = EasingMode.EaseOut }
            });
    }
    protected override Size MeasureOverride(Size a) {
        double w = double.IsInfinity(a.Width) ? 460 : a.Width;
        return new Size(w, Math.Min(double.IsInfinity(a.Height) ? 1e9 : a.Height, w * .32));
    }
    protected override System.Windows.Automation.Peers.AutomationPeer OnCreateAutomationPeer() {
        return new Peer(this);
    }
    class Peer : System.Windows.Automation.Peers.FrameworkElementAutomationPeer {
        public Peer(Tin t) : base(t) {}
        protected override System.Windows.Automation.Peers.AutomationControlType GetAutomationControlTypeCore() {
            return System.Windows.Automation.Peers.AutomationControlType.ProgressBar;
        }
        protected override string GetNameCore() { return "Progress " + (int)(((Tin)Owner).Value * 100) + " percent"; }
    }
    protected override void OnRender(DrawingContext d) {
        double w = ActualWidth, h = ActualHeight;
        if (w < 20 || h < 20) return;
        double r = h * .3, m = h * .085;
        d.DrawRoundedRectangle(Can, new Pen(Rim, Math.Max(1.5, h * .02)), new Rect(1, 1, w - 2, h - 2), r, r);
        d.DrawRoundedRectangle(Inner, null, new Rect(m, m, w - 2 * m, h - 2 * m), r * .8, r * .8);
        double x0 = m + r * .34, span = w - 2 * x0, step = span / Fish, fh = h - 2 * m - h * .12, fw = step * .94,
               top = m + h * .06;
        d.PushClip(new RectangleGeometry(new Rect(m, m, w - 2 * m, h - 2 * m), r * .8, r * .8));
        double pos = Value * Fish;
        int full = Value >= .9995 ? Fish : (int)pos;
        for (int i = 0; i < Fish; i++) {
            bool up = i % 2 == 0;
            double cx = x0 + step * (i + .5);
            if (i >= full) Draw(d, cx, top, fw, fh, up, Slot, false);
            if (i < full)
                Draw(d, cx, top, fw, fh, up, Silver, true);
            else if (i == full) {
                double t = pos - full;
                d.PushClip(new RectangleGeometry(new Rect(cx - step, m, step * 2, (h - 2 * m) * Math.Max(.0, t))));
                Draw(d, cx, top - (1 - t) * h * .25, fw, fh, up, Lemon, true);
                d.Pop();
            }
        }
        d.Pop();
    }
    void Draw(DrawingContext d, double cx, double top, double fw, double fh, bool up, Brush b, bool eye) {
        var t = new TransformGroup();
        t.Children.Add(new TranslateTransform(-50, -13));
        t.Children.Add(new ScaleTransform(fh / 100, fw / 26));
        t.Children.Add(new RotateTransform(up ? -90 : 90));
        t.Children.Add(new TranslateTransform(cx, top + fh / 2));
        d.PushTransform(t);
        d.DrawGeometry(b, null, F);
        if (eye) {
            double q = 3.4;
            d.DrawEllipse(Eye, null, new Point(85, 11), q * Math.Min(1, fw / 26 / (fh / 100)),
                          q * Math.Min(1.0, (fh / 100) / (fw / 26)));
        }
        d.Pop();
    }
}
