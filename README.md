<p align="center">
  <img src="brand/logo.svg" width="150" alt="The Sardine logo: a fish pressed into a square, looking unimpressed">
</p>

<h1 align="center">Sardine</h1>

<p align="center"><b>Packed tight. Nothing lost.</b><br>A file compressor for Windows with a compression method of its own.</p>

![Sardine in dark mode, ready to compress](docs/images/compress-dark.png)

**Sardine** is the app. **Brine** is the lossless compression method inside it, and `brine` is its command line for Windows and Linux. Archives end in `.ansh`.

## What it does

- **Compress** files and folders by drag and drop or from the right-click menu, in three modes, with a rough time before you start. Pause, continue, cancel.
- **Look inside** an archive: browse, search, sort, view one file, take out only what you need.
- **Shrink videos:** makes a smaller, normal video that still looks the same, next to your original. Needs the free FFmpeg.
- **Protect** an archive with a password. File names are hidden too.
- **Shrink JPEG photos by about a quarter**, without changing a single byte of the photo you get back.
- **Shrink old-style videos by about a sixth**, just as exactly. Many phones and messengers save such videos (H.264 Baseline).
- **Check itself:** every archive is unpacked and compared with your files before it counts as finished.
- **Light and dark mode**, history, settings, and an installer that needs no administrator rights.
- **Never replaces a file** and never touches your originals.

| | |
|---|---|
| ![An open archive in light mode](docs/images/browse-light.png) | ![The result: 72% smaller](docs/images/done-dark.png) |

## How small, how fast

Compared with 7-Zip at its strongest setting (`-mx=9`), on a 6-core laptop with 7 GB of memory while another program was also computing:

| Folder | Mode | Archive | Against 7-Zip | Time to pack and check |
|---|---|--:|--:|--:|
| Vim tutorials, 68 text files, 1.69 MB | Fast | 282,962 | -23.7% | 11 s |
| | Normal | 265,252 | -28.5% | 44 s |
| | Smallest | 256,348 | -30.9% | 32 min |
| npm, 2,246 program files, 11.8 MB | Fast | 1,294,198 | -20.1% | 30 s |
| | Normal | 1,124,664 | -30.6% | 113 s |

7-Zip needed 3 seconds for the npm folder when nothing else was running hard. Times vary with free memory: with less of it, Normal took 6 minutes for that folder. That folder was also used while tuning the modes, so its numbers are slightly favourable.

**Photos:** on 79 JPEG photos that were not used while building it, 61.8 MB in all, the photo mode saved 27.8%. Every photo came back byte for byte. General archivers save next to nothing on such files. Speed on the same laptop, on battery and with other programs running: about 0.1 MB per second on each processor core.

**Old-style videos:** on 46 phone and camera videos in the simplest form of H.264, 361.6 MB became 294.4 MB, 18.6% less, and every video came back byte for byte. The method was tuned on 9 of these; on 36 others the picture data alone shrank by 19.8%. Packing and checking ran at about 0.3 MB per second on the whole laptop. Newer videos (most H.264, HEVC, AV1) gain nothing and are stored as they are.

**The page Shrink videos** is something else, because it is not lossless: the copy looks the same but is not identical. Sardine tries several strengths on short samples, encodes the picture as AV1, copies the sound untouched, and then checks the number and timing of all pictures, the sound and the quality (VMAF) before it keeps the copy. On 73 phone and camera videos, 914 MB became 359 MB, 61% less. 17 of them were left alone, mostly because there was too little to save. It is slow: about 2.4 hours for 24 minutes of video, mostly on battery and with other programs running.

**Good to know before you use it**

- Sardine is much slower than 7-Zip or ZIP, for packing and unpacking. It is not meant for folders above a few hundred MB.
- Inside archives, music and newer videos hardly shrink. JPEG photos and old-style videos do: see above.
- It is not a record: in our research tests, paq8px made archives about 3% smaller than Brine's best. The built-in samples have been replaced since then, which costs Brine a little more.
- The format is new. Keep your originals.

## Install

Download `Sardine-Setup.exe` from the [releases](https://github.com/anshitmishra/sardine/releases) and open it. The program is not signed, so Windows may warn that the publisher is unknown. The [guide](docs/guide.md) explains everything else.

For the page Shrink videos, FFmpeg must be installed; the app shows the command. It is not part of Sardine.

Needs a 64-bit processor with AVX2 (Intel since 2013, AMD since 2015) and Windows 10 version 1903 or later.

## Build it yourself

**Windows:** install the Visual Studio Build Tools (2019 or newer) with C++, then run:

```powershell
.\build.cmd
```

This makes `build\Sardine-Setup.exe`, `build\Sardine.exe` and `build\brine.exe`. Nothing is downloaded.

**Linux**, command line only, with g++ 13 or newer:

```bash
bash build.sh
```

## What is where

```text
engine/          Brine, the compression method and command line (C++)
  src/           the code; main.cpp is the start
  data/          ready-made models and sample data built into the program
  tools/         the tools that made the sample data
app/             Sardine, the app (C#, WPF)
  src/           windows, pages and the parts they share
  assets/        layout, styles, terms and the GitHub address
  setup/         installer and uninstaller
  tools/         draws the icons in brand/
brand/           logo and icons
docs/            guide, how it works, file format
tests/           tests for the engine, the app and the installer
build.cmd        builds everything on Windows
build.sh         builds the command line on Linux
```

More: [how Brine works](docs/how-it-works.md), [the file format](docs/file-format.md), [running the tests](tests/README.md).

## Terms

See [TERMS.md](TERMS.md). The built-in sample data contains excerpts from Python (PSF licence) and SQLite (public domain); see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
