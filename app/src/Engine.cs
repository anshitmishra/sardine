// Runs brine.exe and turns its messages into events.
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

public class Entry {
    public bool Dir;
    public long Size;
    public DateTime Time;
    public string Path;
}

public class ArchiveInfo {
    public string File, Password;
    public bool Locked;
    public List<Entry> Entries = new List<Entry>();
    public long Files, Bytes, Packed;
}

public class Engine {
    static string Here {
        get { return Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location); }
    }
    public static string Exe {
        get { return Path.Combine(Here, "brine.exe"); }
    }
    Process p;
    volatile bool stopped;
    readonly object gate = new object();
    public bool Stopped {
        get { return stopped; }
    }
    public static string Quote(string a) {
        var s = new StringBuilder("\"");
        int b = 0;
        foreach (char c in a) {
            if (c == '\\') {
                b++;
                continue;
            }
            if (c == '"')
                s.Append('\\', b * 2 + 1);
            else
                s.Append('\\', b);
            b = 0;
            s.Append(c);
        }
        s.Append('\\', b * 2);
        return s.Append('"').ToString();
    }
    // blocks; msg is called on this thread. Returns the exit code.
    public int Run(IEnumerable<string> args, IEnumerable<string> first, Action<string[]> msg) {
        var i = new ProcessStartInfo(Exe, string.Join(" ", args.Select(Quote)) + " --ui") {
            UseShellExecute = false, CreateNoWindow = true, RedirectStandardInput = true, RedirectStandardOutput = true,
            StandardOutputEncoding = new UTF8Encoding(false)
        };
        lock (gate) {
            if (stopped) return 130;
            p = Process.Start(i);
        }
        Send(string.Join("", first.Select(x => x + "\n")) + "start\n");
        string l;
        while ((l = p.StandardOutput.ReadLine()) != null)
            if (l.StartsWith("@")) msg(l.Substring(1).Split('\t'));
        p.WaitForExit();
        return p.ExitCode;
    }
    void Send(string s) {
        lock (gate) {
            if (p == null) return;
            try {
                var b = Encoding.UTF8.GetBytes(s);
                p.StandardInput.BaseStream.Write(b, 0, b.Length);
                p.StandardInput.BaseStream.Flush();
            } catch (IOException) {
            } catch (InvalidOperationException) {
            }
        }
    }
    public void Stop() {
        stopped = true;
        Send("stop\n");
    }
    public void Pause(bool on) { Send(on ? "pause\n" : "go\n"); }
    public static string Memory {
        get { return Settings.Get("memory", "1500"); }
    }
    public static string Clean(string t) {
        t = t.Replace(" or use a lower --mem value", "")
                .Replace(", or use --overwrite to replace them", "")
                .Replace(", or --overwrite to replace it", "");
        int k = t.IndexOf("--mem ");
        if (k >= 0 && t.Contains("too low")) t = "the memory limit in Settings is too low for this mode";
        return t.Length == 0 ? t : char.ToUpper(t[0]) + t.Substring(1) + (t.EndsWith(".") ? "" : ".");
    }
    public static ArchiveInfo List(string file, string password, out string kind, out string text) {
        var a = new ArchiveInfo { File = file, Password = password };
        string k = null, t = null;
        var f = new List<string>();
        if (!string.IsNullOrEmpty(password)) f.Add("password\t" + password);
        int c;
        try {
            c = new Engine().Run(new[] { "list", file }, f, m => {
                if (m[0] == "e")
                    a.Entries.Add(new Entry { Dir = m[1] == "1", Size = long.Parse(m[2]), Time = Date(long.Parse(m[3])),
                                              Path = m[4] });
                else if (m[0] == "listed") {
                    a.Files = long.Parse(m[1]);
                    a.Bytes = long.Parse(m[2]);
                    a.Packed = long.Parse(m[3]);
                    a.Locked = m[4] == "1";
                } else if (m[0] == "error") {
                    k = m[1];
                    t = m[2];
                }
            });
        } catch (Exception e) {
            k = "error";
            t = e.Message;
            c = 3;
        }
        if (c != 0 && k == null) {
            k = "error";
            t = "the engine stopped unexpectedly";
        }
        kind = k;
        text = t == null ? null : Clean(t);
        return c == 0 && k == null ? a : null;
    }
    static DateTime Date(long t) {
        try {
            return new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddTicks(t).ToLocalTime();
        } catch {
            return DateTime.MinValue;
        }
    }
}
