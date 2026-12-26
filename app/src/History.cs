// The list of archives that were made or unpacked, kept on this computer only.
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

public static class History {
    public static string Dir {
        get {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                "SardineData");
        }
    }
    static string F {
        get { return Path.Combine(Dir, "history.txt"); }
    }
    public static List<string[]> Read() {
        try {
            return File.ReadAllLines(F, Encoding.UTF8).Select(l => l.Split('\t')).Where(x => x.Length == 4).ToList();
        } catch {
            return new List<string[]>();
        }
    }
    public static void Add(string what, string file, string sizes) {
        if (!Settings.On("history", true)) return;
        try {
            Directory.CreateDirectory(Dir);
            var l = Read();
            l.Insert(0, new[] { DateTime.UtcNow.Ticks.ToString(), what, file, sizes });
            File.WriteAllLines(F, l.Take(100).Select(x => string.Join("\t", x)), Encoding.UTF8);
        } catch {
        }
    }
    public static void Clear() {
        try {
            File.Delete(F);
            Directory.Delete(Dir);
        } catch {
        }
    }
}
