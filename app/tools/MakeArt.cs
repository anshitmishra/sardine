// Writes the icons, PNG and SVG files in brand/ from Art.cs.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

static class MakeArt {
    static byte[] Bmp(BitmapSource s) {
        int n = s.PixelWidth;
        var c = new FormatConvertedBitmap(s, PixelFormats.Bgra32, null, 0);
        var p = new byte[n * n * 4];
        c.CopyPixels(p, n * 4, 0);
        var m = new MemoryStream();
        var w = new BinaryWriter(m);
        w.Write(40);
        w.Write(n);
        w.Write(n * 2);
        w.Write((short)1);
        w.Write((short)32);
        w.Write(0);
        w.Write(0);
        w.Write(0);
        w.Write(0);
        w.Write(0);
        w.Write(0);
        for (int y = n - 1; y >= 0; y--) w.Write(p, y * n * 4, n * 4);
        w.Write(new byte[(n + 31) / 32 * 4 * n]);
        return m.ToArray();
    }
    static void Ico(string f, Func<bool, DrawingGroup> d) {
        int[] S = { 16, 20, 24, 32, 40, 48, 64, 128, 256 };
        var D = new List<byte[]>();
        foreach (int n in S) {
            var b = Art.Render(d(n < 32), n);
            D.Add(n == 256 ? Art.Png(b) : Bmp(b));
        }
        using (var w = new BinaryWriter(File.Create(f))) {
            w.Write((short)0);
            w.Write((short)1);
            w.Write((short)S.Length);
            int at = 6 + 16 * S.Length;
            for (int i = 0; i < S.Length; i++) {
                w.Write((byte)(S[i] % 256));
                w.Write((byte)(S[i] % 256));
                w.Write((short)0);
                w.Write((short)1);
                w.Write((short)32);
                w.Write(D[i].Length);
                w.Write(at);
                at += D[i].Length;
            }
            foreach (var b in D) w.Write(b);
        }
    }
    static string P(string d, string c) { return "  <path fill=\"" + c + "\" d=\"" + d + "\"/>\n"; }
    static string Svg(bool tile, string body, string cut) {
        return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 256 256\" role=\"img\" aria-label=\"Sardine\">\n" +
               (tile ? "  <rect width=\"256\" height=\"256\" rx=\"56\" fill=\"" + Art.Lemon + "\"/>\n" : "") +
               P(Art.PlateTop, body) + P(Art.PlateBottom, body) + P(Art.Body, body) +
               P(Art.EyeWhite, tile ? Art.White : cut) + P(Art.Pupil, body) + P(Art.Lid, cut) + P(Art.Mouth, cut) +
               P(Art.Gill, cut) + "</svg>\n";
    }
    [STAThread]
    static void Main(string[] a) {
        string o = a[0];
        Ico(o + "\\sardine.ico", Art.Logo);
        Ico(o + "\\ansh-file.ico", Art.FileIcon);
        File.WriteAllBytes(o + "\\logo-512.png", Art.Png(Art.Render(Art.Logo(false), 512)));
        File.WriteAllText(o + "\\logo.svg", Svg(true, Art.Ink, Art.Lemon));
        File.WriteAllText(o + "\\mark-black.svg", Svg(false, Art.Ink, Art.White));
        File.WriteAllText(o + "\\mark-white.svg", Svg(false, Art.White, Art.Ink));
        var v = new DrawingVisual();
        using (var c = v.RenderOpen()) {
            c.DrawRectangle(new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F4F4F2")), null,
                            new Rect(0, 0, 560, 640));
            c.DrawRectangle(new SolidColorBrush((Color)ColorConverter.ConvertFromString("#141516")), null,
                            new Rect(560, 0, 560, 640));
            for (int side = 0; side < 2; side++) {
                double x = side * 560;
                c.DrawImage(Art.Render(Art.Logo(false), 256), new Rect(x + 30, 30, 256, 256));
                c.DrawImage(Art.Render(side == 0 ? Art.Mark(Art.Ink, "#F4F4F2") : Art.Mark("#F4F4F2", Art.Ink), 128),
                            new Rect(x + 310, 30, 128, 128));
                c.DrawImage(Art.Render(Art.FileIcon(false), 128), new Rect(x + 310, 170, 128, 128));
                int q = 30;
                foreach (int n in new[] { 16, 20, 24, 32, 48, 64 }) {
                    c.DrawImage(Art.Render(Art.Logo(n < 32), n), new Rect(x + q, 320, n, n));
                    c.DrawImage(Art.Render(Art.FileIcon(n < 32), n), new Rect(x + q, 400, n, n));
                    q += n + 20;
                }
                c.DrawText(new FormattedText("SARDINE", System.Globalization.CultureInfo.InvariantCulture,
                                             FlowDirection.LeftToRight,
                                             new Typeface(new FontFamily("Bahnschrift"), FontStyles.Normal,
                                                          FontWeights.Bold, FontStretches.Normal),
                                             92, side == 0 ? Brushes.Black : Brushes.White, 1),
                           new Point(x + 26, 490));
            }
        }
        var r = new RenderTargetBitmap(1120, 640, 96, 96, PixelFormats.Pbgra32);
        r.Render(v);
        File.WriteAllBytes(a[1], Art.Png(r));
    }
}
