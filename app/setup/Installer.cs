// Copies the files, adds the entries in Windows, and removes them again. Everything is for the current user only.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Runtime.Versioning;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;

static class Inst {
    public static readonly string[] Files = { "Sardine.exe", "brine.exe", "archive.ico",
                                              "README.md",   "Terms.txt", "THIRD-PARTY-NOTICES.md", "Uninstall.exe" };
    const string Un = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\";
    [DllImport("kernel32.dll")]
    static extern bool IsProcessorFeaturePresent(uint f);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool MoveFileEx(string a, string b, uint f);
    public static bool CpuOk {
        get { return IsProcessorFeaturePresent(40); }
    }
    public static bool IsSetup {
        get { return Assembly.GetExecutingAssembly().GetManifestResourceInfo("Sardine.exe") != null; }
    }
    static string Lnk(string n) {
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), n + ".lnk");
    }
    static string Desk {
        get {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Sardine.lnk");
        }
    }
    public static string Where(string product = "Sardine") {
        using (var r = Registry.CurrentUser.OpenSubKey(Un + product)) return r == null
            ? null
            : r.GetValue("InstallLocation") as string;
    }
    public static string Default {
        get {
            return Where() ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                           "Programs", "Sardine");
        }
    }
    [ComImport, Guid("00021401-0000-0000-C000-000000000046")] class LinkObj {}
    [ComImport, Guid("000214F9-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ILink {
        void a1();
        void a2();
        void a3();
        void a4();
        void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string s);
        void a5();
        void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string s);
        void a6();
        void a7();
        void a8();
        void a9();
        void b1();
        void b2();
        void b3();
        void b4();
        void b5();
        void b6();
        void SetPath([MarshalAs(UnmanagedType.LPWStr)] string s);
    }
    static void Link(string at, string exe) {
        var l = (ILink) new LinkObj();
        l.SetPath(exe);
        l.SetWorkingDirectory(Path.GetDirectoryName(exe));
        l.SetDescription("Compress files and open .ansh archives");
        ((IPersistFile)l).Save(at, true);
    }
    // null when all went well, otherwise what went wrong. step reports 0..1
    public static string Install(string dir, bool menu, bool desktop, Action<double> step) {
        if (!CpuOk)
            return "The processor of this computer is too old for Sardine. It needs AVX2, which Intel has offered since 2013 and AMD since 2015.";
        bool fresh = !Directory.Exists(dir);
        var made = new List<string>();
        try {
            Directory.CreateDirectory(dir);
            long size = 0;
            for (int i = 0; i < Files.Length; i++) {
                var b = Res.Bytes(Files[i]);
                size += b.Length;
                string p = Path.Combine(dir, Files[i] + ".new");
                made.Add(p);
                using (var f = new FileStream(p, FileMode.Create, FileAccess.Write)) {
                    f.Write(b, 0, b.Length);
                    f.Flush(true);
                }
                step(.1 + .5 * (i + 1) / Files.Length);
            }
            // everything is written before anything is replaced, so a full disk cannot leave a mixture
            foreach (var n in Files)
                if (!MoveFileEx(Path.Combine(dir, n + ".new"), Path.Combine(dir, n), 1)) {
                    return "Sardine is running. Close its windows, then try again.";
                }
            step(.75);
            string exe = Path.Combine(dir, "Sardine.exe");
            RemoveOld();
            Explorer.AddType(exe);
            if (menu)
                Explorer.AddMenu(exe);
            else
                Explorer.RemoveMenu();
            Link(Lnk("Sardine"), exe);
            if (desktop) Link(Desk, exe);
            step(.9);
            using (var r = Registry.CurrentUser.CreateSubKey(Un + "Sardine")) {
                string q = "\"" + Path.Combine(dir, "Uninstall.exe") + "\"";
                r.SetValue("DisplayName", "Sardine");
                r.SetValue("DisplayVersion", Product.Version);
                r.SetValue("DisplayIcon", exe + ",0");
                r.SetValue("InstallLocation", dir);
                r.SetValue("UninstallString", q);
                r.SetValue("QuietUninstallString", q + " /S");
                r.SetValue("EstimatedSize", (int)(size / 1024));
                r.SetValue("NoModify", 1);
                r.SetValue("NoRepair", 1);
                if (Product.GitHub != "") r.SetValue("URLInfoAbout", Product.GitHub);
            }
            step(1);
            return null;
        } catch (Exception e) {
            return "Sardine could not be installed in this folder. " + e.Message;
        } finally {
            foreach (var p in made) try {
                    File.Delete(p);
                } catch {
                }
            if (fresh) try {
                    Directory.Delete(dir);
                } catch {
                }
        }
    }
    static bool Gone(string p, int tries) {
        for (int i = 0; i < tries; i++) {
            try {
                File.Delete(p);
                return true;
            } catch (DirectoryNotFoundException) {
                return true;
            } catch {
                Thread.Sleep(100);
            }
        }
        return false;
    }
    // the version from before the name Sardine
    static void RemoveOld() {
        string d = Where("Ansh");
        if (d == null) return;
        foreach (var n in new[] { "Ansh.exe", "gnm.exe", "README.md", "Uninstall.exe" }) Gone(Path.Combine(d, n), 3);
        try {
            Directory.Delete(d);
        } catch {
        }
        foreach (var k in new[] { @"Software\Classes\Directory\shell\Ansh", @"Software\Classes\*\shell\Ansh",
                                  Un + "Ansh" })
            Registry.CurrentUser.DeleteSubKeyTree(k, false);
        Explorer.RemoveType("Ansh.Archive");
        Gone(Lnk("Ansh"), 1);
    }
    public static string Remove(string dir) {
        if (!Gone(Path.Combine(dir, "Sardine.exe"), 30) || !Gone(Path.Combine(dir, "brine.exe"), 30))
            return "Sardine is still running. Close its windows, then try again.";
        Explorer.RemoveMenu();
        Explorer.RemoveType();
        Explorer.Refresh();
        Registry.CurrentUser.DeleteSubKeyTree(Un + "Sardine", false);
        Registry.CurrentUser.DeleteSubKeyTree(@"Software\Sardine", false);
        Gone(Lnk("Sardine"), 1);
        if (File.Exists(Desk)) Gone(Desk, 1);
        History.Clear();
        foreach (var n in Files) Gone(Path.Combine(dir, n), 30);
        try {
            Directory.Delete(dir);
        } catch {
        }
        return null;
    }
}
