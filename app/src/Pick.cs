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

// folder picker of Windows itself
public static class Pick {
    [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")]
    class Dlg {}
    [ComImport, Guid("42f85136-db7e-439c-85f1-e4075d135fc8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IDlg {
        [PreserveSig]
        int Show(IntPtr o);
        void a1();
        void a2();
        void a3();
        void a4();
        void a5();
        void SetOptions(uint f);
        void GetOptions(out uint f);
        void a6();
        void SetFolder(IItem i);
        void a7();
        void a8();
        void a9();
        void b1();
        void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string t);
        void b2();
        void b3();
        void GetResult(out IItem i);
    }
    [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IItem {
        void a();
        void b();
        void GetDisplayName(uint k, [MarshalAs(UnmanagedType.LPWStr)] out string n);
    }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode, PreserveSig = false)]
    static extern void SHCreateItemFromParsingName(string p, IntPtr b, [MarshalAs(UnmanagedType.LPStruct)] Guid g,
                                                   out IItem i);
    public static string Folder(Window w, string title, string start = null) {
        var d = (IDlg) new Dlg();
        uint o;
        d.GetOptions(out o);
        d.SetOptions(o | 0x20 | 0x40);
        d.SetTitle(title);
        if (start != null) try {
                IItem i;
                SHCreateItemFromParsingName(start, IntPtr.Zero, typeof(IItem).GUID, out i);
                d.SetFolder(i);
            } catch {
            }
        if (d.Show(new WindowInteropHelper(w).Handle) != 0) return null;
        IItem r;
        d.GetResult(out r);
        string n;
        r.GetDisplayName(0x80058000, out n);
        return n;
    }
    public static string[] Files(Window w, string title, string filter, bool many) {
        var d = new OpenFileDialog { Title = title, Filter = filter, Multiselect = many };
        return d.ShowDialog(w) == true ? d.FileNames : new string[0];
    }
}
