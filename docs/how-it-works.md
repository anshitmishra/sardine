# How Brine works

Brine is lossless: unpacking gives back every byte. It belongs to the family of context-mixing compressors. It predicts the next bit, and stores only how far the prediction was off.

1. **Take packed data apart.** PNG, gzip and zip data inside files is unpacked and compressed again better. Brine first makes sure that it can rebuild the original bytes exactly; if not, the data stays as it is. (`wrap.h`, `defl.h`)
2. **Prepare programs.** In the code sections of x86 and x64 programs, jump targets are rewritten so that repeated calls look alike. (`xfilt.h`)
3. **Group.** Files with similar contents are put together, so that they can learn from each other. (`batch.h`)
4. **Choose a model for each group.** A model is a list of contexts: descriptions of what came before, such as "the last three bytes" or "the word above". Brine tries ready-made models on a sample. The Smallest mode also breeds new ones: it measures how much each context helps, removes the weak ones and tries others. The model is stored in the archive. (`models.h`, `core.h`, `themes.h`)
5. **Predict and mix.** Each context looks up what followed the last times. Small networks weigh these votes and keep learning while they work. Everything is integer arithmetic, so all computers get the same result. (`eng.h`)
6. **Code.** An arithmetic coder turns the predictions into bytes. (`coder.h`)
7. **Check.** Every part is unpacked and compared with memory and with the files on disk. Only then does the archive get its name. (`main.cpp`)

The modes differ in how many contexts a model has (16, 64 or 128), how large its tables are, and whether models are bred.

A small amount of sample text and program code is built in. The predictor can read it first, which helps small archives.

Unpacking makes the same predictions in the same order. That is why it is about as slow as packing without the search for a model.

## Password protection

`lock.h` turns the password into a key with scrypt (RFC 7914; N = 65,536, r = 8, p = 2) and a random salt for each archive. The archive is encrypted in pieces of 64 KB with ChaCha20-Poly1305 (RFC 8439). Changed, moved, missing or cut-off pieces are noticed. `tests/lock.cpp` checks the code against the published examples. It has not been reviewed by an outside expert.
