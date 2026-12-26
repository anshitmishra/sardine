# The .ansh file format

Version 3. The code is the reference: `main.cpp`, `media.h`, `jpeg.h`, `batch.h` and `lock.h`. Numbers of 4 bytes are little-endian. A *varint* stores 7 bits per byte, lowest first; the top bit means that more follow.

Version 2 has no photo layer: its parts begin directly with the general part described below. Version 1 was used before the first release. It is like version 2, but the built-in samples were different, so version 1 archives that use a sample cannot be opened any more.

## Plain archive

| Part | Contents |
|---|---|
| Head, 6 bytes | `GNMA`, version (3), 0 |
| Parts | compressed batches of files, one after the other |
| File list | see below |
| Foot, 20 bytes | position of the file list (8 bytes), its length (4), its CRC-32 (4), `GNMZ` |

The letters GNM come from the project's working name.

**File list:** two varints with the lengths of two compressed blocks, the blocks, then a CRC-32 for every file.

- **Block 1:** the number of parts, and for each its length, number of items, unpacked size and CRC-32. Then the largest item size and the number of entries. Then, for all entries, a flag byte (bit 0 folder, bit 1 read-only, bit 2 hidden, bit 3 executable, bit 4 never cut into pieces), the file sizes, and the dates as differences, in units of 100 ns since 1970.
- **Block 2:** the paths in UTF-8, each ended by a zero byte, with `/` between folders.

A path that is absolute, contains `..`, or is not allowed on Windows is refused when unpacking.

**Part:** one byte. 0: a general part follows. Otherwise bit 0 is set, and bit 1 says that a general part comes last. Then the table size of the photo coder, the lengths of a compressed description, of up to 8 photo streams and of the stored data, and these blocks. The description says for every item whether it is general, a photo or stored. For a photo it gives the size, the stream and the filling bits of each scan; everything in the photo file that is not picture data is an item of the general part.

**General part:** number of groups, flags, the lengths of an index, of a notes block and of every group, then these blocks. The index says which file is made of which pieces. The notes hold what is needed to rebuild taken-apart data exactly. Each group starts with its model.

## Protected archive

| Part | Contents |
|---|---|
| Head, 32 bytes | `GNMX`, version (1), log2 N, r, p, salt (16 bytes), 8 zero bytes |
| Pieces | up to 65,536 encrypted bytes, each piece followed by a 16-byte tag |

The encrypted contents are a complete plain archive. The nonce of a piece is its number (8 bytes) and a 4-byte field that is 1 for the last piece and 0 otherwise. The head is authenticated with every piece.
