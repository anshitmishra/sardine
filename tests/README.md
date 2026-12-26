# Tests

Build first. The tests write only to `tests/work`, which you can delete at any time. The app and installer tests open real windows, so leave mouse and keyboard alone while they run.

| Test | What it checks |
|---|---|
| `app.ps1` | The app by its buttons: compress, password, browse, unpack, pause, cancel, trouble |
| `video.ps1` | The page Shrink videos, with made-up videos. Needs FFmpeg |
| `setup.ps1` | Installer: terms, right-click menu, update, removal. Does not run if Sardine is installed |
| `awkward.ps1` | Command line: very long paths, other alphabets, links, locked files, overwriting, a simulated memory error |
| `mem.ps1` | Memory use against `--mem` |
| `channel.py` | The connection between app and engine, passwords, picking files, damaged protected archives. Needs WSL |
| `cross.py` | Archives made on Windows open on Linux and the other way round. Needs WSL and `build/brine` |
| `photos.py` | Photos packed on Windows open exactly on Linux and the other way round. Needs WSL, `build/brine` and a folder with JPEG files |
| `photos.sh` | Linux: broken photos and broken archives with photos, with memory checkers |
| `films.py` | The same for old-style videos. Needs WSL, `build/brine` and a folder with small MP4 files |
| `films.sh` | Linux: broken videos and broken archives with videos, with memory checkers |
| `damage.sh` | Linux: damaged and hostile archives, with memory checkers |
| `lock.sh` | Linux: encryption against the published examples and against Python |
| `ctrlc.sh` | Linux: stopping leaves nothing behind |
| `bench.py` | Size and time against 7-Zip: `python tests/bench.py <folder> fast,normal` |

`drive.ps1` and `menu.ps1` are helpers. `pictures.ps1` takes the pictures for the README.

```powershell
powershell -ExecutionPolicy Bypass -File tests\app.ps1
```
