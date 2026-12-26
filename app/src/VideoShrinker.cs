// Makes the smallest AV1 copy of a video that still looks the same: look, decide, try, encode, check.
// The original is only read. A copy that fails a check is thrown away.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

public class VideoResult {
    public bool Smaller;
    public string Text;  // what happened, for people
    public string File;  // the new video
    public long Size;
    public double Score;
    public int Strength;
}

public class VideoShrinker {
    public const double Target = 96;  // of 100, as an average; the weakest twentieth may be 5 lower
    const int Weakest = 41, Strongest = 12, Start = 34;
    static readonly CultureInfo C = CultureInfo.InvariantCulture;
    readonly VideoTools t;
    readonly bool smallest;
    readonly Action<double, string> progress;

    public VideoShrinker(VideoTools tools, bool smallest_, Action<double, string> progress_) {
        t = tools;
        smallest = smallest_;
        progress = progress_;
    }

    class Info {
        public int Width, Height, Frames, Audio;
        public string Codec, Transfer, Primaries, Matrix, Range, Clock;
        public double Duration;
        public long Picture;  // bytes of the picture stream
        public List<double> Times;
        public bool Large {
            get { return Math.Max(Width, Height) > 2600; }
        }
    }

    static double Num(string s) {
        double d;
        return double.TryParse(s, NumberStyles.Float, C, out d) ? d : 0;
    }

    static string N(double d) { return d.ToString("0.######", C); }

    Info Look(string file) {
        try {
            return LookInside(file);
        } catch (VideoError e) {
            if (e.Message.Contains("Invalid data") || e.Message.Contains("moov atom")) throw new VideoError("not a video, or damaged");
            throw;
        }
    }

    Info LookInside(string file) {
        var all = t.Probe(
            "-show_entries",
            "stream=index,codec_type,codec_name,width,height,color_transfer,color_primaries,color_space,color_range,time_base:stream_disposition=attached_pic:format=duration",
            "-of", "flat=h=0", file);
        var d = new Dictionary<string, string>();
        foreach (var l in all.Split('\n')) {
            int k = l.IndexOf('=');
            if (k > 0) d[l.Substring(0, k)] = l.Substring(k + 1).Trim().Trim('"');
        }
        Func<int, string, string> get = (i, n) => {
            string v;
            foreach (var pre in new[] { "streams.stream." + i + ".", "stream." + i + "." })
                if (d.TryGetValue(pre + n, out v)) return v;
            return "";
        };
        var r = new Info();
        int pictures = 0, at = -1;
        for (int i = 0; get(i, "codec_type") != ""; i++) {
            if (get(i, "codec_type") == "audio") r.Audio++;
            if (get(i, "codec_type") != "video" || get(i, "disposition.attached_pic") == "1") continue;
            pictures++;
            at = i;
        }
        if (pictures != 1) throw new VideoError("this file does not hold exactly one video");
        r.Codec = get(at, "codec_name");
        r.Width = (int)Num(get(at, "width"));
        r.Height = (int)Num(get(at, "height"));
        r.Transfer = get(at, "color_transfer");
        r.Primaries = get(at, "color_primaries");
        r.Matrix = get(at, "color_space");
        r.Range = get(at, "color_range");
        r.Clock = get(at, "time_base").Split('/').Last();
        string v2;
        r.Duration = d.TryGetValue("format.duration", out v2) ? Num(v2) : 0;
        r.Times = Times(file, out r.Picture);
        r.Frames = r.Times.Count;
        return r;
    }

    List<double> Times(string file, out long bytes) {
        bytes = 0;
        var o = new List<double>();
        foreach (var l in t
                     .Probe("-select_streams", "v:0", "-show_entries", "packet=pts_time,size", "-of", "csv=p=0", file)
                     .Split('\n')) {
            var p = l.Trim().Split(',');
            if (p.Length < 2) continue;
            bytes += (long)Num(p[1]);
            if (p[0] != "N/A") o.Add(Num(p[0]));
        }
        o.Sort();
        return o;
    }

    string[] Encoder(int crf, bool large) {
        // 4K needs 3 GB of memory with the usual settings and 2 GB with these
        return new[] { "-svtav1-params",
                       large ? "lp=2:lookahead=16" : "lp=4",
                       "-pix_fmt",
                       "yuv420p10le",
                       "-c:v",
                       "libsvtav1",
                       "-preset",
                       smallest ? "4" : "6",
                       "-crf",
                       crf.ToString(),
                       "-g",
                       "300" };
    }

    struct Quality {
        public double Mean, Low;  // Low: 95% of the pictures are at least this good
        public long Size;
        public double Room {
            get { return Math.Min(Mean - Target, Low - Target + 5); }
        }
    }

    Quality Score(string made, string original, bool large, int every, Action<int> frame) {
        string g =
            "[0:v]setpts=N/30/TB,format=yuv420p[a];[1:v]setpts=N/30/TB,format=yuv420p[b];[a][b]libvmaf=model=version=" +
            (large ? "vmaf_4k_v0.6.1" : "vmaf_v0.6.1") + ":n_threads=6:n_subsample=" + every +
            ":log_fmt=csv:log_path=score.csv";
        t.Ffmpeg(new[] { "-i", made, "-i", original, "-lavfi", g, "-f", "null", "-" }, frame);
        var l = System.IO.File.ReadAllLines(Path.Combine(t.Folder, "score.csv"));
        int col = Array.IndexOf(l[0].Split(','), "vmaf");
        var v = l.Skip(1)
                    .Select(x => x.Split(','))
                    .Where(x => x.Length > col)
                    .Select(x => Num(x[col]))
                    .OrderBy(x => x)
                    .ToList();
        if (col < 0 || v.Count == 0) throw new VideoError("the quality could not be measured");
        return new Quality { Mean = v.Average(), Low = v[v.Count / 20],
                             Size = new FileInfo(Path.Combine(t.Folder, made)).Length };
    }

    // the strongest setting that still looks the same on up to three short samples; 0 = there is none
    int Search(string file, Info v, out double bytesPerPicture) {
        int each = v.Large ? 24 : 45, count = v.Frames < 4 * each ? 1 : v.Frames < 12 * each ? 2 : 3;
        var a = new List<string>();
        string f = "";
        for (int k = 0; k < count; k++) {
            int first = (int)((v.Frames - each) * (double)(k + 1) / (count + 1));
            a.AddRange(new[] { "-ss", N(Math.Max(0, v.Times[Math.Max(0, first)] - v.Times[0])), "-i", file });
            f += "[" + k + ":v]trim=end_frame=" + each + ",setpts=N/30/TB[s" + k + "];";
        }
        for (int k = 0; k < count; k++) f += "[s" + k + "]";
        a.AddRange(new[] { "-filter_complex", f + "concat=n=" + count + "[o]", "-map", "[o]", "-r", "30", "-c:v",
                           "utvideo", "-pix_fmt", "yuv420p", "sample.mkv" });
        progress(.03, "Taking samples");
        t.Ffmpeg(a.ToArray());
        var got = new SortedDictionary<int, Quality>();
        int crf = Start;
        for (int round = 0; round < 5; round++) {
            progress(.05 + .03 * round, "Finding the right strength");
            t.Ffmpeg(new[] { "-i", "sample.mkv" }.Concat(Encoder(crf, v.Large)).Concat(new[] { "try.mkv" }).ToArray());
            got[crf] = Score("try.mkv", "sample.mkv", v.Large, 2, null);
            int good = got.Where(x => x.Value.Room >= 0).Select(x => x.Key).DefaultIfEmpty(Strongest).Max();
            int bad = got.Where(x => x.Value.Room < 0 && x.Key > good).Select(x => x.Key).DefaultIfEmpty(Weakest).Min();
            if (bad - good <= 2) break;
            // quality falls almost in a straight line: aim where the line through the two nearest tries meets the
            // target
            var near = got.OrderBy(x => Math.Abs(x.Value.Room)).Take(2).ToList();
            double next = crf + (got[crf].Room >= 0 ? 6 : -6);
            if (near.Count == 2) {
                double slope = (near[1].Value.Room - near[0].Value.Room) / (near[1].Key - near[0].Key);
                if (Math.Abs(slope) < .02) slope = -.4;
                next = near[0].Key - near[0].Value.Room / slope;
            }
            crf = Math.Min(bad - 1, Math.Max(good + 1, (int)Math.Round(next)));
            if (got.ContainsKey(crf)) break;
        }
        bytesPerPicture = 0;
        var fit = got.Where(x => x.Value.Room >= 0).ToList();
        if (fit.Count == 0) return 0;
        bytesPerPicture = (double)fit.Last().Value.Size / (each * count);
        return fit.Last().Key;
    }

    string Sound(string file) {
        string o, e;
        t.Try(new[] { "-i", file, "-map", "0:a", "-c", "copy", "-f", "hash", "-hash", "sha256", "-" }, out o, out e);
        return o ?? "";
    }

    // decodes everything; false at the first real error
    bool Clean(string file, Action<int> frame) {
        string o, e;
        bool ok = t.Try(
            new[] { "-xerror", "-err_detect", "explode", "-i", file, "-fps_mode", "passthrough", "-f", "null", "-" },
            out o, out e, frame);
        // phone videos have uneven frame rates, about which FFmpeg's empty output complains
        return ok && !e.Split('\n').Any(l => l.Trim() != "" && !l.Contains("monoton") &&
                                             !l.Contains("Last message repeated"));
    }

    static VideoResult Leave(string why) { return new VideoResult { Text = why }; }

    public VideoResult Shrink(string file, string dir) {
        long size = new FileInfo(file).Length;
        progress(.01, "Looking at the video");
        var v = Look(file);
        if (v.Codec == "av1") return Leave("Left alone: already AV1");
        if (v.Transfer == "smpte2084" || v.Transfer == "arib-std-b67")
            return Leave("Left alone: HDR is not supported yet");
        if (v.Frames < 30) return Leave("Left alone: too short");
        double per;
        int crf = Search(file, v, out per);
        if (crf == 0) return Leave("Left alone: would not look the same");
        if (per * v.Frames > .85 * v.Picture) return Leave("Left alone: too little to save");
        string part = Path.Combine(dir, ".sardine-" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".mp4");
        try {
            for (int round = 0; round < 3; round++, crf = Math.Max(8, crf - 4)) {
                var a = new List<string> { "-i",
                                           file,
                                           "-map",
                                           "0:v:0",
                                           "-map",
                                           "0:a?",
                                           "-map_metadata",
                                           "0",
                                           "-fps_mode",
                                           "passthrough",
                                           "-enc_time_base:v",
                                           "demux",
                                           "-video_track_timescale",
                                           v.Clock };
                a.AddRange(Encoder(crf, v.Large));
                foreach (var x in new[] { new[] { "-color_primaries", v.Primaries }, new[] { "-color_trc", v.Transfer },
                                          new[] { "-colorspace", v.Matrix }, new[] { "-color_range", v.Range } })
                    if (x[1] != "" && x[1] != "unknown") a.AddRange(x);
                a.AddRange(new[] { "-c:a", "copy", "-movflags", "+faststart+use_metadata_tags", part });
                string again = round == 0 ? "" : " again, more carefully";
                t.Ffmpeg(a.ToArray(), n => progress(.2 + .55 * Math.Min(1, (double)n / v.Frames),
                                                    "Making the smaller video" + again));
                progress(.76, "Checking pictures, timing and sound");
                long unused;
                var T = Times(part, out unused);
                if (T.Count != v.Frames) return Leave("Not kept: some pictures are missing");
                for (int i = 0; i < T.Count; i++)
                    if (Math.Abs((T[i] - T[0]) - (v.Times[i] - v.Times[0])) > .004)
                        return Leave("Not kept: the timing differs");
                if (v.Audio > 0 && Sound(part) != Sound(file)) return Leave("Not kept: the sound differs");
                if (!Clean(part, n => progress(.76 + .06 * Math.Min(1, (double)n / v.Frames),
                                               "Checking pictures, timing and sound")))
                    return Leave("Not kept: the new video has errors");
                var q =
                    Score(part, file, v.Large, Math.Max(1, v.Frames / 300),
                          n => progress(.82 + .17 * Math.Min(1, (double)n / v.Frames), "Comparing with the original"));
                if (q.Mean < Target - 1 || q.Low < Target - 7) continue;
                if (q.Size > .85 * size) return Leave("Left alone: too little to save");
                string to = Names.Free(dir, Path.GetFileNameWithoutExtension(file) + " (smaller)", ".mp4");
                System.IO.File.Move(part, to);
                System.IO.File.SetLastWriteTimeUtc(to, System.IO.File.GetLastWriteTimeUtc(file));
                return new VideoResult { Smaller = true,
                                         File = to,
                                         Size = q.Size,
                                         Score = q.Mean,
                                         Strength = crf,
                                         Text = Ui.Size(size) + " to " + Ui.Size(q.Size) + ", " +
                                                Math.Round(100 - 100.0 * q.Size / size) + "% smaller" };
            }
            return Leave("Left alone: would not look the same");
        } finally {
            try {
                System.IO.File.Delete(part);
            } catch (IOException) {
            }
        }
    }
}
