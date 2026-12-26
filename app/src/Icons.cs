// The small file icons of Windows, by file type.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Microsoft.Win32;

public static class Icons {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct FI {
        public IntPtr hIcon;
        public int i;
        public uint a;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string n;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 80)]
        public string t;
    }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr SHGetFileInfo(string p, uint a, ref FI f, int n, uint fl);
    [DllImport("user32.dll")]
    static extern bool DestroyIcon(IntPtr h);
    static readonly Dictionary<string, ImageSource> C = new Dictionary<string, ImageSource>();
    public static ImageSource Of(string name, bool dir) {
        string k = dir ? "/" : Path.GetExtension(name).ToLowerInvariant();
        ImageSource s;
        if (C.TryGetValue(k, out s)) return s;
        if (k == Product.Ext || k == ".gnm") return C[k] = Art.Render(Art.FileIcon(true), 32);
        var f = new FI();
        if (SHGetFileInfo(dir ? "folder" : "file" + k, dir ? 0x10u : 0x80u, ref f, Marshal.SizeOf(typeof(FI)), 0x110) ==
                IntPtr.Zero ||
            f.hIcon == IntPtr.Zero)
            return C[k] = null;
        s = Imaging.CreateBitmapSourceFromHIcon(f.hIcon, Int32Rect.Empty, BitmapSizeOptions.FromEmptyOptions());
        s.Freeze();
        DestroyIcon(f.hIcon);
        return C[k] = s;
    }
}
