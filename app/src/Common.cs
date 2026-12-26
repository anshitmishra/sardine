// Name, version, built-in files and saved settings.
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

public static class Product {
    public const string Name = "Sardine", Version = "1.0", Engine = "Brine", Line = "Packed tight. Nothing lost.",
                        Ext = ".ansh";
    public static string GitHub {
        get { return Res.Text("github.txt").Trim(); }
    }
}

public static class Res {
    public static Stream Open(string n) { return Assembly.GetExecutingAssembly().GetManifestResourceStream(n); }
    public static string Text(string n) {
        using (var s = Open(n)) {
            if (s == null) return "";
            using (var r = new StreamReader(s, Encoding.UTF8)) return r.ReadToEnd();
        }
    }
    public static byte[] Bytes(string n) {
        using (var s = Open(n)) {
            var b = new byte[s.Length];
            int k = 0, q;
            while (k < b.Length && (q = s.Read(b, k, b.Length - k)) > 0) k += q;
            return b;
        }
    }
    public static object Xaml(string n) { return XamlReader.Parse(Text(n)); }
}

public static class Settings {
    const string K = @"HKEY_CURRENT_USER\Software\Sardine";
    public static string Get(string n, string d) {
        try {
            return Registry.GetValue(K, n, d) as string ?? d;
        } catch {
            return d;
        }
    }
    public static void Set(string n, string v) {
        try {
            Registry.SetValue(K, n, v);
        } catch {
        }
    }
    public static bool On(string n, bool d) { return Get(n, d ? "1" : "0") == "1"; }
}
