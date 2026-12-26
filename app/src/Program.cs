// The start of Sardine.exe: reads what Explorer passes on and opens the right window.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Reflection;
using System.Runtime.Versioning;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

[assembly:TargetFramework(".NETFramework,Version=v4.8")]
[assembly:AssemblyTitle("Sardine")]
[assembly:AssemblyProduct("Sardine")]
[assembly:AssemblyVersion("1.3.0.0")]
[assembly:AssemblyFileVersion("1.3.0.0")]
[assembly:AssemblyInformationalVersion("1.3")]

static class Program {
    // Explorer starts one copy per selected item. The first copy collects the others' items, so that they end up in one
    // archive.
    static List<string> Collect(string key, string path, out bool first) {
        key = "Sardine-" + key + "-" + Process.GetCurrentProcess().SessionId;
        var all = new List<string> { path };
        Mutex m = new Mutex(false, @"Local\" + key);
        bool own;
        try {
            own = m.WaitOne(0);
        } catch (AbandonedMutexException) {
            own = true;
        }
        first = own;
        if (!own) {
            try {
                using (var c = new NamedPipeClientStream(".", key, PipeDirection.Out)) {
                    c.Connect(4000);
                    var b = Encoding.UTF8.GetBytes(path);
                    c.Write(b, 0, b.Length);
                    return all;
                }
            } catch (Exception) {
                first = true;
                return all;
            }
        }
        try {
            using (var s = new NamedPipeServerStream(key, PipeDirection.In, 1, PipeTransmissionMode.Byte,
                                                     PipeOptions.Asynchronous)) {
                while (true) {
                    var r = s.BeginWaitForConnection(null, null);
                    if (!r.AsyncWaitHandle.WaitOne(700)) break;
                    s.EndWaitForConnection(r);
                    using (var t = new MemoryStream()) {
                        var b = new byte[4096];
                        int k;
                        while ((k = s.Read(b, 0, b.Length)) > 0) t.Write(b, 0, k);
                        all.Add(Encoding.UTF8.GetString(t.ToArray()));
                    }
                    s.Disconnect();
                }
            }
        } catch (Exception) {
        } finally {
            m.ReleaseMutex();
        }
        return all.Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderBy(x => x, StringComparer.OrdinalIgnoreCase)
            .ToList();
    }
    [STAThread]
    static int Main(string[] a) {
        List<string> many = null;
        string cmd = a.Length > 0 ? a[0] : "";
        if ((cmd == "pack" && a.Length == 3) || ((cmd == "add" || cmd == "videos") && a.Length == 2)) {
            bool first;
            string p = Path.GetFullPath(a[a.Length - 1]);
            many = Collect(cmd + (cmd == "pack" ? a[1] : "") +
                               (Path.GetDirectoryName(p) ?? "").ToLowerInvariant().GetHashCode().ToString("x"),
                           p, out first);
            if (!first) return 0;
        }
        var app = new Application { ShutdownMode = ShutdownMode.OnLastWindowClose };
        app.DispatcherUnhandledException += (s, e) => {
            MessageBox.Show("Something went wrong in Sardine:\n\n" + e.Exception.Message +
                                "\n\nYour original files are not affected.",
                            "Sardine");
            e.Handled = true;
        };
        try {
            Theme.Start();
            if (cmd == "pack" && many != null) {
                var w = new JobWindow();
                w.Loaded += (s, e) => w.Pack(many, a[1]);
                return app.Run(w);
            }
            if ((cmd == "unpack" || cmd == "check") && a.Length == 2) {
                var w = new JobWindow();
                w.Loaded += (s, e) => w.Open(Path.GetFullPath(a[1]), cmd == "check");
                return app.Run(w);
            }
            var m = new MainWindow();
            if (cmd == "open" && a.Length == 2)
                m.Loaded += (s, e) => m.OpenArchive(Path.GetFullPath(a[1]));
            else if (cmd == "videos" && many != null)
                m.Loaded += (s, e) => m.OpenVideos(many);
            else if (cmd == "add" && many != null)
                m.Loaded += (s, e) => m.AddItems(many);
            else if (a.Length == 1 && MainWindow.IsArchive(a[0]))
                m.Loaded += (s, e) => m.OpenArchive(Path.GetFullPath(a[0]));
            return app.Run(m);
        } catch (Exception e) {
            MessageBox.Show("Sardine cannot start:\n\n" + e.Message +
                                (e.GetBaseException() != e ? "\n\n" + e.GetBaseException().Message : ""),
                            "Sardine");
            return 3;
        }
    }
}
