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

// Explorer: right-click entries and the .ansh file type, for the current user only. Only our own keys are ever removed.
public static class Explorer {
    const string C = @"Software\Classes\", Prog = "Sardine.Archive";
    [DllImport("shell32.dll")]
    static extern void SHChangeNotify(int e, uint f, IntPtr a, IntPtr b);
    static void Put(string k, string n, string v) {
        using (var r = Registry.CurrentUser.CreateSubKey(C + k)) r.SetValue(n, v);
    }
    public static void Refresh() { SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero); }
    public static bool MenuOn {
        get { using (var r = Registry.CurrentUser.OpenSubKey(C + @"Directory\shell\Sardine")) return r != null; }
    }
    public static void AddMenu(string exe) {
        foreach (var w in new[] { "Directory", "*" }) {
            string k = w + @"\shell\Sardine";
            Put(k, "MUIVerb", "Compress with Sardine");
            Put(k, "Icon", exe + ",0");
            Put(k, "SubCommands", "");
            Put(k, "MultiSelectModel", "Player");
            foreach (var m in new[] { new[] { "1fast", "Fast", "pack --fast" },
                                      new[] { "2normal", "Normal", "pack --normal" },
                                      new[] { "3best", "Smallest (very slow)", "pack --best" },
                                      new[] { "4more", "More options...", "add" } }) {
                Put(k + @"\shell\" + m[0], "MUIVerb", m[1]);
                Put(k + @"\shell\" + m[0], "MultiSelectModel", "Player");
                Put(k + @"\shell\" + m[0] + @"\command", "", "\"" + exe + "\" " + m[2] + " \"%1\"");
            }
        }
        Refresh();
    }
    public static void RemoveMenu() {
        foreach (var w in new[] { "Directory", "*" })
            Registry.CurrentUser.DeleteSubKeyTree(C + w + @"\shell\Sardine", false);
        Refresh();
    }
    public static void AddType(string exe) {
        string q = "\"" + exe + "\" ";
        Put(Prog, "", "Sardine archive");
        Put(Prog + @"\DefaultIcon", "", Path.Combine(Path.GetDirectoryName(exe), "archive.ico"));
        Put(Prog + @"\shell", "", "open");
        Put(Prog + @"\shell\open", "MUIVerb", "Open with Sardine");
        Put(Prog + @"\shell\open\command", "", q + "open \"%1\"");
        Put(Prog + @"\shell\unpack", "MUIVerb", "Unpack here");
        Put(Prog + @"\shell\unpack", "Icon", exe + ",0");
        Put(Prog + @"\shell\unpack\command", "", q + "unpack \"%1\"");
        Put(Prog + @"\shell\check", "MUIVerb", "Check archive");
        Put(Prog + @"\shell\check\command", "", q + "check \"%1\"");
        Put(Product.Ext, "", Prog);
        Put(Product.Ext + @"\OpenWithProgids", Prog, "");
        Refresh();
    }
    public static void RemoveType(string prog = Prog) {
        Registry.CurrentUser.DeleteSubKeyTree(C + prog, false);
        using (var r = Registry.CurrentUser.OpenSubKey(C + Product.Ext, true)) {
            if (r == null) return;
            if ((r.GetValue("") as string) == prog) r.DeleteValue("", false);
            using (var o = r.OpenSubKey("OpenWithProgids", true)) if (o != null) o.DeleteValue(prog, false);
        }
        using (var r = Registry.CurrentUser.OpenSubKey(
                   C + Product.Ext + @"\OpenWithProgids")) if (r != null && r.ValueCount + r.SubKeyCount > 0) return;
        using (var r = Registry.CurrentUser.OpenSubKey(C + Product.Ext)) if (r != null && r.ValueCount == 0) {
            r.Close();
            Registry.CurrentUser.DeleteSubKeyTree(C + Product.Ext, false);
        }
    }
}
