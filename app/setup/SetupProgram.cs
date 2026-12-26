// The start of Sardine-Setup.exe and Uninstall.exe. Both are built from the same code; Setup carries the program files inside.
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

[assembly:TargetFramework(".NETFramework,Version=v4.8")]
[assembly:AssemblyTitle("Sardine Setup")]
[assembly:AssemblyProduct("Sardine")]
[assembly:AssemblyVersion("1.3.0.0")]
[assembly:AssemblyFileVersion("1.3.0.0")]
[assembly:AssemblyInformationalVersion("1.3")]

static class SetupProgram {
    [STAThread]
    static int Main(string[] a) {
        bool silent = a.Contains("/S"), noMenu = a.Contains("/nomenu");
        string dir = null, rem = null, bad = null;
        foreach (var x in a) {
            if (x.StartsWith("/dir="))
                dir = x.Substring(5);
            else if (x.StartsWith("/remove="))
                rem = x.Substring(8);
            else if (x != "/S" && x != "/nomenu")
                bad = x;
        }
        string here = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
        if (silent) {
            if (bad != null) return 2;
            if (Inst.IsSetup) return Inst.Install(dir ?? Inst.Default, !noMenu, false, v => {}) == null ? 0 : 1;
            if (rem != null) return Inst.Remove(rem) == null ? 0 : 1;
            return Away(here, true) ? 0 : 1;
        }
        var app = new Application();
        Theme.Start();
        var w = new SetupWindow(Inst.IsSetup ? "Sardine Setup" : "Remove Sardine");
        if (bad != null)
            w.Only("Unknown option",
                   "\"" + bad + "\" is not an option. Setup knows /S (no questions), /nomenu and /dir=folder.");
        else if (Inst.IsSetup) {
            if (Inst.CpuOk)
                w.Terms(dir ?? Inst.Default);
            else
                w.Only(
                    "Sardine cannot run here",
                    "The processor of this computer is too old. Sardine needs AVX2, which Intel has offered since 2013 and AMD since 2015.");
        } else if (rem != null)
            w.Removing(rem);
        else if (!File.Exists(Path.Combine(here, "Sardine.exe")) && Inst.Where() != here)
            w.Only("Nothing to remove", "Sardine is not installed in this folder.");
        else
            w.AskRemove(here, () => {
                if (Away(here, false))
                    w.Close();
                else
                    w.Only("Not removed", "The temporary folder cannot be used.");
            });
        return app.Run(w);
    }
    // a running program cannot delete itself, so a copy in the temporary folder finishes the job
    static bool Away(string from, bool silent) {
        try {
            string t = Path.Combine(Path.GetTempPath(), "Sardine-remove.exe");
            try {
                File.Copy(Assembly.GetExecutingAssembly().Location, t, true);
            } catch (IOException) {
                t = Path.Combine(Path.GetTempPath(), "Sardine-remove-" + Process.GetCurrentProcess().Id + ".exe");
                File.Copy(Assembly.GetExecutingAssembly().Location, t, true);
            }
            Process.Start(new ProcessStartInfo(t, "\"/remove=" + from + "\"" + (silent ? " /S" : "")) {
                UseShellExecute = false, WorkingDirectory = Path.GetTempPath()
            });
            return true;
        } catch (Exception) {
            return false;
        }
    }
}
