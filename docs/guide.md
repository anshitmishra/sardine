# Sardine

**Packed tight. Nothing lost.**

Sardine packs folders and files into small `.ansh` archives. **Sardine** is the app, **Brine** is the compression method inside it, and `brine` is the command-line tool. It runs on Windows; the command-line tool also runs on Linux, and archives can be exchanged between the two.

## Install

1. Double-click `Sardine-Setup.exe`, read and accept the terms, and choose **Install**. No administrator rights are needed.
2. Right-click a folder or file. On Windows 11, choose **Show more options** first, or hold Shift while you right-click.
3. Choose **Compress with Sardine**, then a mode, or **More options** for the name, the place and a password.

To remove it, open Windows Settings, Installed apps, Sardine. Your archives stay, but you need Sardine to open them.

## What the app does

- **Compress:** drop files or folders on the window, choose how tight, and see a rough time before you start. You can pause, continue and cancel.
- **Look inside:** double-click an archive to browse, search and sort it. View a single file without unpacking the rest.
- **Unpack:** everything, or only what you selected.
- **Password:** protects the contents and the file names.
- **Check:** makes sure that everything in an archive can be unpacked.
- **History and settings:** light, dark or like Windows; usual mode; memory limit; right-click entries on or off.

Nothing is ever replaced. If a name is taken, the new one gets a number, such as `Photos (2).ansh`. If you select several items, they go into one archive.

Shortcuts: Ctrl+N compress, Ctrl+O open an archive, Ctrl+F search, Backspace up one folder.

## Passwords

The password is turned into a key with scrypt, and the archive is encrypted and protected against changes with ChaCha20-Poly1305. The implementation matches the published examples in RFC 7914 and RFC 8439. It has not been reviewed by an outside expert. A lost password cannot be recovered.

## Command line

Open PowerShell in the folder that holds `brine.exe` (after installing: `%LOCALAPPDATA%\Programs\Sardine`).

```powershell
.\brine.exe pack "C:\path\to\folder" backup.ansh
```
```powershell
.\brine.exe unpack backup.ansh "C:\path\to\new folder"
```
```powershell
.\brine.exe list backup.ansh
```
```powershell
.\brine.exe test backup.ansh
```

## Which mode?

| Mode | Use it for |
|---|---|
| `--fast` | Everyday use |
| `--normal` (default) | Smaller archives when you can wait |
| `--best` ("Smallest" in the app) | Small folders you will keep for a long time. Very slow: on the Vim folder it took over 40 times as long as `--normal` for a 3% smaller archive |

| Folder | Mode | Archive | Against best 7z | Packing, with check | Checking only |
|---|---|--:|--:|--:|--:|
| Vim tutorials, 68 text files, 1.69 MB (7z: 370,957 bytes) | fast | 282,962 | -23.7% | 11 s | 5 s |
| | normal | 265,252 | -28.5% | 44 s | 22 s |
| | best | 256,348 | -30.9% | 32 min | 5 min |
| npm, 2,246 program files, 11.8 MB (7z: 1,620,213 bytes) | fast | 1,294,198 | -20.1% | 30 s | 15 s |
| | normal | 1,124,664 | -30.6% | 113 s | 38 s |

Measured on a 6-core laptop with 7 GB of memory while another program was also computing. On an idle computer it should be faster. Free memory matters too: with too little of it for more than one core, `normal` took 6 minutes for the npm folder.

Checking or unpacking took between a seventh and half of the packing time in these tests. That is much slower than 7z or zip.

## What it does well, and what it does not

- **Good:** programs, source code, documents in text form, web pages, logs, and PNG, gzip and zip data inside other files.
- **Little or no gain:** photos (JPEG), music, video, and encrypted files. One photo we tried shrank by 6%, in 16 seconds.
- **Too slow for:** very large folders. Above a few hundred MB, use 7z.

## Options (command line)

| Option | Meaning |
|---|---|
| `--mem 2000` | Memory in MB the program may use (default 1500). More memory lets more cores work |
| `--threads 4` | Processor cores to use |
| `--only text` | Unpack only files whose path contains this text. Capital letters matter |
| `--password` | Protect the archive. You are asked for the password |
| `--overwrite` | Replace an existing archive or existing files. Without it, nothing is ever replaced |

Exit codes: 0 all fine, 1 archive made but some files were left out (they are listed), 2 wrong use, 3 error, 130 stopped.

## Safety

- Your original files are only read, never changed or deleted.
- Before an archive gets its name, every part is unpacked again and compared with the files as they are on disk. If that fails, the part is packed again, and after three failures the program gives up and keeps nothing.
- Cancel, or Ctrl+C on the command line, stops at any time and cleans up. When unpacking, files that were already finished stay. If the program is killed or the power fails, a file ending in `.part-` and a number can be left; delete it by hand.
- Unpacking first checks for existing files and stops before writing anything if there are some.
- Dangerous paths inside an archive (`..`, absolute paths, device names) are refused, and nothing is written through links.
- **Keep your originals until you trust it.** This is a new format. For your only copy of something important, use an established format as well.

## What is kept

Names (all languages, long paths), contents, folder structure with empty folders, modification dates, the read-only and hidden marks, and on Linux the "executable" mark.

Not kept: links (they are skipped and listed), owners and permissions, creation dates, alternate data streams.

## Needs

A 64-bit processor with AVX2 (Intel since 2013, AMD since 2015). Windows 10 (version 1903) or later, or Linux for the command line.

## More

The code, how it works and the file format: https://github.com/anshitmishra/sardine
