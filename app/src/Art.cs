// The logo as geometry: one source for the app, the installer, the icons and the SVG files.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public static class Art {
    public const string Lemon = "#FFD21F", Ink = "#141516", White = "#FFFFFF", Grey = "#A9ADB2";
    // 256 x 256. The fish is a square, held between two press plates.
    public const string Body =
        "M74,64 L152,64 A32,32 0 0 1 184,96 L184,111 L213,81 A8,8 0 0 1 226,90 L210,128 L226,166 A8,8 0 0 1 213,175 L184,145 L184,160 A32,32 0 0 1 152,192 L74,192 A32,32 0 0 1 42,160 L42,96 A32,32 0 0 1 74,64 Z";
    public const string PlateTop = "M49,30 L177,30 A7,7 0 0 1 177,46 L49,46 A7,7 0 0 1 49,30 Z",
                        PlateBottom = "M49,210 L177,210 A7,7 0 0 1 177,226 L49,226 A7,7 0 0 1 49,210 Z";
    public const string EyeWhite = "M66,112 A25,25 0 0 0 116,112 Z", Pupil = "M78,112 A11,11 0 0 0 100,112 Z",
                        Lid = "M61,107 L121,107 L121,114 L61,114 Z", Mouth = "M42,157 L82,157 L82,165 L42,165 Z",
                        Gill = "M140,94 Q164,128 140,162 L148,167 Q176,128 148,89 Z";
    public const string
        Page =
            "M56,12 L160,12 L212,64 L212,232 A12,12 0 0 1 200,244 L56,244 A12,12 0 0 1 44,232 L44,24 A12,12 0 0 1 56,12 Z",
        Fold = "M160,12 L212,64 L168,64 A8,8 0 0 1 160,56 Z";
    // GitHub's own mark, 16 x 16, used only as the link to the project's page
    public const string GitHub =
        "M8,0 C3.58,0 0,3.58 0,8 c0,3.54 2.29,6.53 5.47,7.59 0.4,0.07 0.55,-0.17 0.55,-0.38 0,-0.19 -0.01,-0.82 -0.01,-1.49 -2.01,0.37 -2.53,-0.49 -2.69,-0.94 -0.09,-0.23 -0.48,-0.94 -0.82,-1.13 -0.28,-0.15 -0.68,-0.52 -0.01,-0.53 0.63,-0.01 1.08,0.58 1.23,0.82 0.72,1.21 1.87,0.87 2.33,0.66 0.07,-0.52 0.28,-0.87 0.51,-1.07 -1.78,-0.2 -3.64,-0.89 -3.64,-3.95 0,-0.87 0.31,-1.59 0.82,-2.15 -0.08,-0.2 -0.36,-1.02 0.08,-2.12 0,0 0.67,-0.21 2.2,0.82 0.64,-0.18 1.32,-0.27 2,-0.27 0.68,0 1.36,0.09 2,0.27 1.53,-1.04 2.2,-0.82 2.2,-0.82 0.44,1.1 0.16,1.92 0.08,2.12 0.51,0.56 0.82,1.27 0.82,2.15 0,3.07 -1.87,3.75 -3.65,3.95 0.29,0.25 0.54,0.73 0.54,1.48 0,1.07 -0.01,1.93 -0.01,2.2 0,0.21 0.15,0.46 0.55,0.38 A8.013,8.013 0 0 0 16,8 c0,-4.42 -3.58,-8 -8,-8 z";
    // One sardine for the tin, 100 x 26, facing right
    public const string Sardine = "M2,1 L22,11 Q46,0 72,2 Q92,4 99,13 Q92,22 72,24 Q46,26 22,15 L2,25 Q9,13 2,1 Z";
    static Brush B(string c) {
        var b = (Brush) new BrushConverter().ConvertFromString(c);
        b.Freeze();
        return b;
    }
    static void Add(DrawingGroup g, string path, string color) {
        g.Children.Add(new GeometryDrawing(B(color), null, Geometry.Parse(path)));
    }
    static void Fish(DrawingGroup g, string body, string light, string cut, bool small) {
        Add(g, Body, body);
        Add(g, EyeWhite, light);
        if (!small) {
            Add(g, Pupil, body);
            Add(g, Lid, cut);
            Add(g, Mouth, cut);
            Add(g, Gill, cut);
        } else
            Add(g, Mouth, light);
    }
    public static DrawingGroup Logo(bool small) {
        var g = new DrawingGroup();
        g.Children.Add(new GeometryDrawing(B(Lemon), null, new RectangleGeometry(new Rect(0, 0, 256, 256), 56, 56)));
        Add(g, PlateTop, Ink);
        Add(g, PlateBottom, Ink);
        Fish(g, Ink, White, Lemon, small);
        g.Freeze();
        return g;
    }
    // without the tile, in any two colours
    public static DrawingGroup Mark(string body, string cut) {
        var g = new DrawingGroup();
        g.Children.Add(new GeometryDrawing(Brushes.Transparent, null, new RectangleGeometry(new Rect(0, 0, 256, 256))));
        Add(g, PlateTop, body);
        Add(g, PlateBottom, body);
        Fish(g, body, cut, cut, false);
        g.Freeze();
        return g;
    }
    public static DrawingGroup FileIcon(bool small) {
        var g = new DrawingGroup();
        g.Children.Add(new GeometryDrawing(Brushes.Transparent, null, new RectangleGeometry(new Rect(0, 0, 256, 256))));
        g.Children.Add(new GeometryDrawing(B(White), new Pen(B("#8D9298"), small ? 12 : 5), Geometry.Parse(Page)));
        Add(g, Fold, "#C6CACE");
        var f = new DrawingGroup { Transform = new MatrixTransform(small ? .78 : .66, 0, 0, small ? .78 : .66,
                                                                   small ? 24 : 40, small ? 52 : 62) };
        Fish(f, Ink, White, White, small);
        g.Children.Add(f);
        if (!small) Add(g, "M44,206 L212,206 L212,232 A12,12 0 0 1 200,244 L56,244 A12,12 0 0 1 44,232 Z", Lemon);
        g.Freeze();
        return g;
    }
    public static BitmapSource Render(DrawingGroup d, int n) {
        var v = new DrawingVisual();
        using (var c = v.RenderOpen()) {
            c.PushTransform(new ScaleTransform(n / 256.0, n / 256.0));
            c.DrawDrawing(d);
        }
        var r = new RenderTargetBitmap(n, n, 96, 96, PixelFormats.Pbgra32);
        r.Render(v);
        r.Freeze();
        return r;
    }
    public static byte[] Png(BitmapSource s) {
        var e = new PngBitmapEncoder();
        e.Frames.Add(BitmapFrame.Create(s));
        using (var m = new MemoryStream()) {
            e.Save(m);
            return m.ToArray();
        }
    }
}
