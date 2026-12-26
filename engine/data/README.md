# Built-in data

| File | Contents |
|---|---|
| `library.txt` | 12 ready-made models, in the engine's own notation |
| `start1.bin` | 465 KB of sample text and source code |
| `start2.bin` | 1,000 KB of sample program code |

The predictor can read a sample before it starts, which makes small archives smaller. The samples come only from Python (PSF licence), SQLite (public domain) and Sardine's own source code. See [THIRD-PARTY-NOTICES.md](../../THIRD-PARTY-NOTICES.md).

They were made with `engine/tools/make_samples.py` and `engine/tools/choose_samples.cpp`. The second tool counts which short strings occur in many ordinary files, and keeps the pieces that cover the most of them. The files used for counting are not part of the samples.

**Do not change the samples.** Normal and Smallest archives made with the current ones could no longer be unpacked. A change needs a new format version (`FORMAT` in `main.cpp`).
