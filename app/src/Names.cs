// File names that never replace anything, and where unpacked files go.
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

public static class Names {
    public static bool Taken(string p) { return File.Exists(p) || Directory.Exists(p); }
    public static string Free(string dir, string name, string ext) {
        for (int i = 1;; i++) {
            var p = Path.Combine(dir, name + (i > 1 ? " (" + i + ")" : "") + ext);
            if (!Taken(p)) return p;
        }
    }
    public static bool CanWrite(string dir) {
        try {
            using (new FileStream(Path.Combine(dir, ".sardine-" + Guid.NewGuid().ToString("N")), FileMode.CreateNew,
                                  FileAccess.Write, FileShare.None, 8, FileOptions.DeleteOnClose)) return true;
        } catch {
            return false;
        }
    }
    // where a whole archive goes: straight here if it holds a single new folder or file, otherwise into a folder of its
    // own
    public static void Place(ArchiveInfo a, string dir, out string to, out string made) {
        var top =
            a.Entries.Select(e => e.Path.Split('/')[0]).Distinct(StringComparer.OrdinalIgnoreCase).Take(2).ToList();
        if (top.Count == 1 && !Taken(Path.Combine(dir, top[0]))) {
            to = dir;
            made = Path.Combine(dir, top[0]);
        } else
            to = made = Free(dir, Path.GetFileNameWithoutExtension(a.File), "");
    }
    public static void Reveal(string p) {
        IntPtr id;
        uint x;
        if (SHParseDisplayName(p, IntPtr.Zero, out id, 0, out x) == 0) {
            SHOpenFolderAndSelectItems(id, 0, null, 0);
            Marshal.FreeCoTaskMem(id);
        }
    }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    static extern int SHParseDisplayName(string n, IntPtr b, out IntPtr id, uint a, out uint o);
    [DllImport("shell32.dll")]
    static extern int SHOpenFolderAndSelectItems(IntPtr id, uint n, IntPtr[] a, uint f);
}
