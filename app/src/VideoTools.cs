// Finds FFmpeg on this computer and runs it: quietly, at low priority, and so that it can be paused and stopped.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

public class VideoError : Exception {
    public VideoError(string text) : base(text) {}
}

public class VideoStopped : Exception {}

public class VideoTools {
    public const string Command = "winget install --id Gyan.FFmpeg -e";
    public readonly string Folder;  // where FFmpeg and our scratch files meet
    static string ffmpeg, ffprobe;
    readonly object gate = new object();
    Process now;
    volatile bool stopped, paused;

    [DllImport("ntdll.dll")]
    static extern int NtSuspendProcess(IntPtr h);

    [DllImport("ntdll.dll")]
    static extern int NtResumeProcess(IntPtr h);

    public VideoTools() {
        Folder = Path.Combine(Path.GetTempPath(), "Sardine", "video-" + Guid.NewGuid().ToString("N").Substring(0, 10));
        Directory.CreateDirectory(Folder);
    }

    // null when everything needed is there, otherwise what is missing
    public static string Missing() {
        if (Environment.GetEnvironmentVariable("SARDINE_TEST_NOTOOLS") == "1") return "FFmpeg is not on this computer yet.";
        ffmpeg = Find("ffmpeg.exe");
        ffprobe = Find("ffprobe.exe");
        if (ffmpeg == null || ffprobe == null) return "FFmpeg is not on this computer yet.";
        try {
            string e = Simple(ffmpeg, "-hide_banner -encoders"), f = Simple(ffmpeg, "-hide_banner -filters");
            if (!e.Contains("libsvtav1") || !f.Contains("libvmaf"))
                return "The FFmpeg on this computer cannot write AV1 or measure quality.";
        } catch (Exception x) {
            return "FFmpeg could not be started. " + x.Message;
        }
        return null;
    }

    static string Find(string name) {
        var dirs =
            new List<string> { Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location) };
        // the settings of this moment, so that a fresh installation is found without starting Sardine again
        foreach (var t in new[] { EnvironmentVariableTarget.Process, EnvironmentVariableTarget.User,
                                  EnvironmentVariableTarget.Machine })
            dirs.AddRange((Environment.GetEnvironmentVariable("PATH", t) ?? "").Split(';'));
        foreach (var d in dirs) {
            try {
                if (d.Trim() == "") continue;
                var p = Path.Combine(Environment.ExpandEnvironmentVariables(d.Trim().Trim('"')), name);
                if (File.Exists(p)) return p;
            } catch (ArgumentException) {
            }
        }
        return null;
    }

    static string Simple(string exe, string args) {
        var i = new ProcessStartInfo(exe, args) { UseShellExecute = false, CreateNoWindow = true,
                                                  RedirectStandardOutput = true };
        using (var p = Process.Start(i)) {
            var o = p.StandardOutput.ReadToEnd();
            p.WaitForExit();
            return o;
        }
    }

    public string Ffmpeg(string[] args, Action<int> frame = null) {
        var a = new List<string> { "-y", "-hide_banner", "-v", "error" };
        if (frame != null) a.AddRange(new[] { "-nostats", "-progress", "pipe:1" });
        a.AddRange(args);
        string err;
        var o = Run(ffmpeg, a, frame, out err, true);
        return o;
    }

    // for checks: gives the messages instead of failing
    public bool Try(string[] args, out string output, out string errors, Action<int> frame = null) {
        var a = new List<string> { "-y", "-hide_banner", "-v", "error" };
        if (frame != null) a.AddRange(new[] { "-nostats", "-progress", "pipe:1" });
        a.AddRange(args);
        output = Run(ffmpeg, a, frame, out errors, false);
        return output != null;
    }

    public string Probe(params string[] args) {
        string err;
        return Run(ffprobe, new[] { "-v", "error" }.Concat(args), null, out err, true);
    }

    string Run(string exe, IEnumerable<string> args, Action<int> frame, out string errors, bool must) {
        if (stopped) throw new VideoStopped();
        var i = new ProcessStartInfo(
            exe, string.Join(" ", args.Select(Engine.Quote))) { UseShellExecute = false,
                                                                CreateNoWindow = true,
                                                                RedirectStandardOutput = true,
                                                                RedirectStandardError = true,
                                                                RedirectStandardInput = true,
                                                                WorkingDirectory = Folder,
                                                                StandardOutputEncoding = Encoding.UTF8,
                                                                StandardErrorEncoding = Encoding.UTF8 };
        var err = new StringBuilder();
        var o = new StringBuilder();
        Process p;
        lock (gate) {
            p = now = Process.Start(i);
            try {
                p.PriorityClass = ProcessPriorityClass.BelowNormal;
            } catch (InvalidOperationException) {
            }
            if (paused) NtSuspendProcess(p.Handle);
        }
        using (p) {
            p.ErrorDataReceived += (s, e) => {
                if (e.Data != null && err.Length < 100000) lock (err) err.AppendLine(e.Data);
            };
            p.BeginErrorReadLine();
            string l;
            while ((l = p.StandardOutput.ReadLine()) != null) {
                int n;
                if (frame == null)
                    o.Append(l).Append('\n');
                else if (l.StartsWith("frame=") && int.TryParse(l.Substring(6).Trim(), out n))
                    frame(n);
            }
            p.WaitForExit();
            lock (gate) now = null;
            if (stopped) throw new VideoStopped();
            lock (err) errors = err.ToString();
            if (p.ExitCode == 0) return o.ToString();
            if (!must) return null;
            var lines = errors.Split('\n').Select(x => x.Trim()).Where(x => x != "" && !x.StartsWith("Svt[")).ToList();
            throw new VideoError(lines.Count == 0 ? "FFmpeg stopped with code " + p.ExitCode + "."
                                                  : lines[lines.Count - 1]);
        }
    }

    public bool Paused {
        get { return paused; }
    }

    public void Pause(bool on) {
        lock (gate) {
            if (paused == on) return;
            paused = on;
            if (now == null) return;
            try {
                if (on)
                    NtSuspendProcess(now.Handle);
                else
                    NtResumeProcess(now.Handle);
            } catch (InvalidOperationException) {
            }
        }
    }

    public void Stop() {
        lock (gate) {
            stopped = true;
            paused = false;
            if (now == null) return;
            try {
                now.Kill();
            } catch (Exception) {  // it has just ended by itself
            }
        }
    }

    public void CleanUp() {
        try {
            Directory.Delete(Folder, true);
        } catch (Exception) {
        }
    }
}
