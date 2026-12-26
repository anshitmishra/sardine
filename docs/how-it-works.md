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

## Photos

A JPEG file holds blocks of 8 x 8 numbers, packed with Huffman codes. `jpeg.h` undoes the Huffman codes and codes the numbers better:

1. **Read and rebuild.** The file is rebuilt from its numbers at once. If one byte differs, the photo is treated like any other file. Ordinary and progressive JPEG files are understood.
2. **Predict.** For each number, twelve contexts look at the blocks above, to the left and one step further, at the numbers of the same block that are already known, and at the other colours. The inside of a block comes first, then its first row and column: these can be calculated from the edge of the neighbouring block, because a picture seldom jumps there. The average brightness comes last.
3. **Learn across photos.** Photos are coded in up to eight streams side by side. Within a stream, each photo starts with what the earlier ones taught.

The ideas of predicting block edges and of rebuilding the file exactly are known from packJPG and Lepton; the code here is our own.

## Old-style videos

Some phones, cameras and messengers save video in the simplest form of H.264 (Baseline, or any profile with CAVLC codes and without B pictures). Its bit codes are fixed tables that do not adapt to the film. `avc.h` undoes them:

1. **Find the pictures.** The index of the MP4 or MOV file says where each picture is. Sound and everything else goes through the general engine.
2. **Read and rebuild.** Every slice (a picture, or a part of one) is read into its numbers and written again at once. If one bit differs, that slice stays as it is.
3. **Predict.** Block types, movements and picture numbers are predicted from the blocks to the left and above, and from the same place in the previous picture. Movements are compared with the real movement of the neighbours, not only with the coded difference.
4. **Same code both ways.** Packing and unpacking run the same predictor, which sees only values that both sides already have.

No picture is ever decoded; the numbers alone are enough. Newer videos (H.264 with CABAC codes, HEVC, AV1) already use adaptive codes and are stored as they are.

Data that the engine cannot shrink, such as newer video, is recognised from samples and stored as it is (`media.h`).

## Smaller copies of videos

`VideoShrinker.cs` steers FFmpeg; the encoder is SVT-AV1, the measure is VMAF.

1. Up to three short samples are encoded with different strengths until the strongest one is found that averages at least 96 of 100, with the weakest twentieth of the pictures not below 91.
2. If the samples promise less than 15%, the video is left alone.
3. The whole video is encoded in 10-bit colour with the original time of every picture.
4. The copy must have the same number of pictures at the same times, the same sound data, no decoding errors, and enough quality over its whole length. Otherwise it is encoded again more carefully, or thrown away.

One strength for the whole video is enough: in tests on two long phone videos, choosing the strength piece by piece saved nothing.

## Password protection

`lock.h` turns the password into a key with scrypt (RFC 7914; N = 65,536, r = 8, p = 2) and a random salt for each archive. The archive is encrypted in pieces of 64 KB with ChaCha20-Poly1305 (RFC 8439). Changed, moved, missing or cut-off pieces are noticed. `tests/lock.cpp` checks the code against the published examples. It has not been reviewed by an outside expert.
