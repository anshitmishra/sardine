// The page "Shrink videos": a list of videos, one after the other, with progress, comparison and results.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Shell;
using System.Windows.Threading;

public class VideoRow : Row, INotifyPropertyChanged {
    string state = "Waiting";
    public VideoResult Result;
    public event PropertyChangedEventHandler PropertyChanged;
    public string State {
        get { return state; }
        set {
            state = value;
            if (PropertyChanged != null) PropertyChanged(this, new PropertyChangedEventArgs("State"));
        }
    }
}

public partial class MainWindow {
    static readonly string[] VIDEO = { ".mp4", ".mov", ".m4v", ".mkv", ".3gp", ".avi", ".webm" };
    readonly List<VideoRow> videos = new List<VideoRow>();
    bool shrinking, toolsFine;
    string videoDir;
    VideoTools tools;
    Tin videoTin;

    [DllImport("kernel32.dll")]
    static extern uint SetThreadExecutionState(uint f);

    public static bool IsVideo(string p) {
        return VIDEO.Contains(Path.GetExtension(p).ToLowerInvariant()) && File.Exists(p);
    }

    void VideoPage() {
        F<ContentControl>("VideoTin").Content = videoTin = new Tin { Fish = 9, MaxHeight = 96 };
        F<TextBox>("NeedCommand").Text = VideoTools.Command;
        On("NeedCopy", () => {
            try {
                Clipboard.SetText(VideoTools.Command);
                F<Button>("NeedCopy").Content = "Copied";
            } catch (ExternalException) {  // another program holds the clipboard; the text can still be selected
                F<TextBox>("NeedCommand").Focus();
                F<TextBox>("NeedCommand").SelectAll();
            }
        });
        On("NeedAgain", () => LookForTools());
        On("PickVideos", ChooseVideos);
        On("AddVideos", ChooseVideos);
        On("ClearVideos", () => {
            videos.Clear();
            Videos();
        });
        Action rem = () => {
            if (shrinking) return;
            foreach (VideoRow r in F<ListView>("Videos").SelectedItems.Cast<VideoRow>().ToList()) videos.Remove(r);
            Videos();
        };
        On("RemoveVideo", rem);
        var l = F<ListView>("Videos");
        l.KeyDown += (s, e) => {
            if (e.Key == Key.Delete) rem();
        };
        l.SelectionChanged += (s, e) => VideoButtons();
        l.MouseDoubleClick += (s, e) => {
            var r = l.SelectedItem as VideoRow;
            if (r != null && r.Result != null && r.Result.Smaller) Compare(r);
        };
        On("VideoWhere", () => {
            var d = Pick.Folder(this, "Save the smaller videos in", videoDir);
            if (d == null) return;
            videoDir = d;
            F<TextBlock>("VideoDir").Text = "in " + d;
        });
        On("ShrinkGo", StartVideos);
        On("VideoStop", () => AskStopVideos(false));
        On("VideoPause", () => {
            if (tools == null) return;
            tools.Pause(!tools.Paused);
            F<Button>("VideoPause").Content = tools.Paused ? "Continue" : "Pause";
            if (tools.Paused) F<TextBlock>("VideoPhase").Text = "Paused";
        });
        On("CompareVideo", () => Compare(F<ListView>("Videos").SelectedItem as VideoRow));
        On("ShowVideo", () => {
            var r = F<ListView>("Videos").SelectedItem as VideoRow;
            if (r != null && r.Result != null && r.Result.Smaller) Names.Reveal(r.Result.File);
        });
        On("BinVideo", AskBin);
    }

    void LookForTools() {
        if (toolsFine || shrinking) return;
        string missing = "";
        F<Button>("NeedAgain").IsEnabled = false;
        Cursor = Cursors.AppStarting;
        Ui.Background(() => {
            missing = VideoTools.Missing();
            Dispatcher.BeginInvoke(new Action(() => {
                Cursor = null;
                F<Button>("NeedAgain").IsEnabled = true;
                toolsFine = missing == null;
                F<TextBlock>("NeedText").Text = missing ?? "";
                Videos();
            }));
        });
    }

    void ChooseVideos() {
        var f = Pick.Files(this, "Choose videos", "Videos|*" + string.Join(";*", VIDEO), true);
        if (f.Length > 0) AddVideos(f);
    }

    public void OpenVideos(List<string> f) {
        Go("Videos");
        AddVideos(f);
    }

    public void AddVideos(IEnumerable<string> f) {
        if (shrinking) return;
        foreach (var p in f.Where(IsVideo))
            if (!videos.Any(r => string.Equals(r.Full, p, StringComparison.OrdinalIgnoreCase)))
                videos.Add(new VideoRow { Full = p, Name = Path.GetFileName(p), Icon = Icons.Of(p, false),
                                          Size = new FileInfo(p).Length, State = Ui.Size(new FileInfo(p).Length) });
        Videos();
    }

    void Videos() {
        Vis(E("NeedTools"), !toolsFine && F<TextBlock>("NeedText").Text != "");
        Vis(E("VideoDrop"), toolsFine && videos.Count == 0);
        Vis(E("VideoReady"), toolsFine && videos.Count > 0);
        Vis(E("VideoError"), false);
        var l = F<ListView>("Videos");
        l.ItemsSource = null;
        l.ItemsSource = videos;
        VideoButtons();
    }

    void VideoButtons() {
        var r = F<ListView>("Videos").SelectedItem as VideoRow;
        bool any = videos.Any(x => x.Result != null && x.Result.Smaller),
             ready = r != null && r.Result != null && r.Result.Smaller;
        Vis(E("VideoSetup"), !shrinking);
        Vis(E("VideoRun"), shrinking);
        Vis(E("VideoEdit"), !shrinking);
        Vis(E("VideoDone"), any);
        E("CompareVideo").IsEnabled = E("ShowVideo").IsEnabled = ready;
        E("BinVideo").IsEnabled = ready && File.Exists(r.Full);
        E("RemoveVideo").IsEnabled = r != null;
        E("ShrinkGo").IsEnabled = videos.Any(x => x.Result == null);
        long a = videos.Sum(x => x.Size),
             b = videos.Sum(x => x.Result != null && x.Result.Smaller ? x.Result.Size : x.Size);
        F<TextBlock>("VideoTotal").Text =
            (videos.Count == 1 ? "1 video, " : videos.Count.ToString("N0") + " videos, ") + Ui.Size(a) +
            (any ? ". With the copies instead of the originals: " + Ui.Size(b) + ", " +
                       Math.Round(100 - 100.0 * b / a) + "% less"
                 : "");
    }

    void StartVideos() {
        var todo = videos.Where(x => x.Result == null).ToList();
        Action<string> no = x => {
            F<TextBlock>("VideoError").Text = x;
            Vis(E("VideoError"), true);
        };
        foreach (var d in todo.Select(x => videoDir ?? Path.GetDirectoryName(x.Full))
                     .Distinct(StringComparer.OrdinalIgnoreCase))
            if (!Names.CanWrite(d)) {
                no("Windows does not let you save in " + d + ". Change where the copies go.");
                return;
            }
        bool small = F<RadioButton>("VSmall").IsChecked == true;
        shrinking = true;
        tools = new VideoTools();
        F<Button>("VideoPause").Content = "Pause";
        VideoButtons();
        TaskbarItemInfo = TaskbarItemInfo ?? new TaskbarItemInfo();
        TaskbarItemInfo.ProgressState = TaskbarItemProgressState.Normal;
        SetThreadExecutionState(0x80000001);  // no sleep while working; the screen may switch off
        var mine = tools;
        string dir = videoDir;
        Ui.Background(() => {
            for (int i = 0; i < todo.Count; i++) {
                var r = todo[i];
                int k = i;
                double best = 0;
                Dispatcher.Invoke(new Action(() => {
                    r.State = "Working";
                    F<TextBlock>("VideoNow").Text = r.Name;
                    videoTin.Go(0);
                }));
                VideoResult v;
                bool stop = false;
                try {
                    v = new VideoShrinker(mine, small, (f, phase) => {
                            best = Math.Max(best, f);
                            double now = best;
                            Dispatcher.BeginInvoke(new Action(() => {
                                if (!shrinking || tools != mine || mine.Paused) return;
                                videoTin.Go(now);
                                F<TextBlock>("VideoPercent").Text = (int)(now * 100) + "%";
                                F<TextBlock>("VideoPhase").Text =
                                    phase + (todo.Count > 1 ? "\nVideo " + (k + 1) + " of " + todo.Count : "");
                                TaskbarItemInfo.ProgressValue = (k + now) / todo.Count;
                            }));
                        }).Shrink(r.Full, dir ?? Path.GetDirectoryName(r.Full));
                } catch (VideoStopped) {
                    v = null;
                    stop = true;
                } catch (Exception x) {
                    v = new VideoResult { Text = "Not possible: " + x.Message };
                }
                Dispatcher.Invoke(new Action(() => {
                    r.Result = v;
                    r.State = v == null ? Ui.Size(r.Size) : v.Smaller ? Math.Round(100 - 100.0 * v.Size / r.Size) + "% smaller, now " + Ui.Size(v.Size) : v.Text;
                    if (v != null && v.Smaller) History.Add("Shrunk", v.File, v.Text);
                    if (!stop) VideoButtons();
                }));
                if (stop) break;
            }
            mine.CleanUp();
            Dispatcher.BeginInvoke(new Action(() => {
                shrinking = false;
                SetThreadExecutionState(0x80000000);
                TaskbarItemInfo.ProgressState = TaskbarItemProgressState.None;
                var l = F<ListView>("Videos");
                if (l.SelectedItem == null) l.SelectedItem = videos.FirstOrDefault(x => x.Result != null && x.Result.Smaller);
                VideoButtons();
                if (closeAfter) Close();
            }));
        }, true);
    }

    bool closeAfter;

    void AskStopVideos(bool close) {
        bool was = tools.Paused;
        tools.Pause(true);
        Sheet.Show(this, close ? "Stop and close Sardine?" : "Stop now?",
                   "Finished copies stay. The video in progress is given up; its original is not affected.", null,
                   "Stop",
                   () => {
                       closeAfter = close;
                       tools.Stop();
                       return null;
                   },
                   () => {
                       if (!was) tools.Pause(false);
                   },
                   "Keep going");
    }

    void Compare(VideoRow r) {
        if (r == null || r.Result == null || !r.Result.Smaller) return;
        if (!File.Exists(r.Full) || !File.Exists(r.Result.File)) {
            Sheet.Tell(this, "Nothing to compare",
                       "One of the two videos is no longer there. It may have been moved or deleted.");
            return;
        }
        new CompareWindow(r.Full, r.Result) { Owner = this }.Show();
    }

    void AskBin() {
        var r = F<ListView>("Videos").SelectedItem as VideoRow;
        if (r == null || r.Result == null || !r.Result.Smaller) return;
        if (!File.Exists(r.Result.File)) {
            Sheet.Tell(this, "The smaller copy is gone", "The original stays where it is.");
            return;
        }
        Sheet.Show(
            this, "Move the original to the Recycle Bin?",
            "\"" + r.Name +
                "\" is the best version you have. The smaller copy looks the same but is not identical, and older devices may not play it. Compare the two and play the copy first.",
            null, "Move to Recycle Bin", () => {
                try {
                    Microsoft.VisualBasic.FileIO.FileSystem.DeleteFile(
                        r.Full, Microsoft.VisualBasic.FileIO.UIOption.AllDialogs,
                        Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin,
                        Microsoft.VisualBasic.FileIO.UICancelOption.DoNothing);
                } catch (Exception x) {
                    return "Windows did not move it. " + x.Message;
                }
                if (!File.Exists(r.Full)) r.State += ". Original in the Recycle Bin";
                VideoButtons();
                return null;
            });
    }
}
