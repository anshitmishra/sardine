// Old-style H.264 video (Baseline: I and P slices, CAVLC): undo the bit codes, predict the numbers inside from the
// blocks around them and from the previous picture, and rebuild every slice bit for bit. A slice that cannot be rebuilt
// exactly stays as it is. Pictures are never decoded; only the numbers that describe them are read.
#pragma once
#include "jpeg.h"

namespace avc {
struct Bad : runtime_error {
  using runtime_error::runtime_error;
};

// ---- the code tables of the standard: length and bits ----
// coeff_token for four ranges of nC: index = 4 * numbers + trailing ones; then chroma DC, total_zeros, run_before
static const U8 CT_LEN[4][68] = {
    {1,  0,  0,  0,  6,  2,  0,  0,  8,  6,  3,  0,  9,  8,  7,  5,  10, 9,  8,  6,  11, 10, 9,
     7,  13, 11, 10, 8,  13, 13, 11, 9,  13, 13, 13, 10, 14, 14, 13, 11, 14, 14, 14, 13, 15, 15,
     14, 14, 15, 15, 15, 14, 16, 15, 15, 15, 16, 16, 16, 15, 16, 16, 16, 16, 16, 16, 16, 16},
    {2,  0,  0,  0,  6,  2,  0,  0,  6,  5,  3,  0,  7,  6,  6,  4,  8,  6,  6,  4,  8,  7,  7,
     5,  9,  8,  8,  6,  11, 9,  9,  6,  11, 11, 11, 7,  12, 11, 11, 9,  12, 12, 12, 11, 12, 12,
     12, 11, 13, 13, 13, 12, 13, 13, 13, 13, 13, 14, 13, 13, 14, 14, 14, 13, 14, 14, 14, 14},
    {4, 0, 0, 0, 6, 4, 0, 0, 6, 5, 4, 0, 6, 5, 5, 4, 7, 5, 5,  4, 7, 5, 5,  4,  7,  6,  6,  4,  7,  6,  6,  4,  8,  7,
     7, 5, 8, 8, 7, 6, 9, 8, 8, 7, 9, 9, 8, 8, 9, 9, 9, 8, 10, 9, 9, 9, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10},
    {6, 0, 0, 0, 6, 6, 0, 0, 6, 6, 6, 0, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
     6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6}};
static const U8 CT_BITS[4][68] = {
    {1, 0,  0,  0,  5,  1,  0,  0, 7, 4,  1,  0,  7,  6,  5,  3,  7, 6,  5,  3,  7,  6,  5,
     4, 15, 6,  5,  4,  11, 14, 5, 4, 8,  10, 13, 4,  15, 14, 9,  4, 11, 10, 13, 12, 15, 14,
     9, 12, 11, 10, 13, 8,  15, 1, 9, 12, 11, 14, 13, 8,  7,  10, 9, 12, 4,  6,  5,  8},
    {3, 0, 0,  0,  11, 2,  0,  0,  7, 7,  3,  0,  7, 10, 9,  5, 7,  6,  5,  4,  4,  6, 5,
     6, 7, 6,  5,  8,  15, 6,  5,  4, 11, 14, 13, 4, 15, 10, 9, 4,  11, 14, 13, 12, 8, 10,
     9, 8, 15, 14, 13, 12, 11, 10, 9, 12, 7,  11, 6, 8,  9,  8, 10, 1,  7,  6,  5,  4},
    {15, 0,  0,  0,  15, 14, 0,  0, 11, 15, 13, 0,  8,  12, 14, 12, 15, 10, 11, 11, 11, 8,  9,
     10, 9,  14, 13, 9,  8,  10, 9, 8,  15, 14, 13, 13, 11, 14, 10, 12, 15, 10, 13, 12, 11, 14,
     9,  12, 8,  10, 13, 8,  13, 7, 9,  12, 9,  12, 11, 10, 5,  8,  7,  6,  1,  4,  3,  2},
    {3,  0,  0,  0,  0,  1,  0,  0,  4,  5,  6,  0,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
     19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41,
     42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63}};
static const U8 CC_LEN[20] = {2, 0, 0, 0, 6, 1, 0, 0, 6, 6, 3, 0, 6, 7, 7, 6, 6, 8, 8, 7},
                CC_BITS[20] = {1, 0, 0, 0, 7, 1, 0, 0, 4, 6, 1, 0, 3, 3, 2, 5, 2, 3, 2, 0};
static const U8 TZ_LEN[15][16] = {{1, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 9},
                                  {3, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 6, 6, 6, 6},
                                  {4, 3, 3, 3, 4, 4, 3, 3, 4, 5, 5, 6, 5, 6},
                                  {5, 3, 4, 4, 3, 3, 3, 4, 3, 4, 5, 5, 5},
                                  {4, 4, 4, 3, 3, 3, 3, 3, 4, 5, 4, 5},
                                  {6, 5, 3, 3, 3, 3, 3, 3, 4, 3, 6},
                                  {6, 5, 3, 3, 3, 2, 3, 4, 3, 6},
                                  {6, 4, 5, 3, 2, 2, 3, 3, 6},
                                  {6, 6, 4, 2, 2, 3, 2, 5},
                                  {5, 5, 3, 2, 2, 2, 4},
                                  {4, 4, 3, 3, 1, 3},
                                  {4, 4, 2, 1, 3},
                                  {3, 3, 1, 2},
                                  {2, 2, 1},
                                  {1, 1}};
static const U8 TZ_BITS[15][16] = {{1, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 1},
                                   {7, 6, 5, 4, 3, 5, 4, 3, 2, 3, 2, 3, 2, 1, 0},
                                   {5, 7, 6, 5, 4, 3, 4, 3, 2, 3, 2, 1, 1, 0},
                                   {3, 7, 5, 4, 6, 5, 4, 3, 3, 2, 2, 1, 0},
                                   {5, 4, 3, 7, 6, 5, 4, 3, 2, 1, 1, 0},
                                   {1, 1, 7, 6, 5, 4, 3, 2, 1, 1, 0},
                                   {1, 1, 5, 4, 3, 3, 2, 1, 1, 0},
                                   {1, 1, 1, 3, 3, 2, 2, 1, 0},
                                   {1, 0, 1, 3, 2, 1, 1, 1},
                                   {1, 0, 1, 3, 2, 1, 1},
                                   {0, 1, 1, 2, 1, 3},
                                   {0, 1, 1, 1, 1},
                                   {0, 1, 1, 1},
                                   {0, 1, 1},
                                   {0, 1}};
static const U8 CZ_LEN[3][4] = {{1, 2, 3, 3}, {1, 2, 2, 0}, {1, 1, 0, 0}},
                CZ_BITS[3][4] = {{1, 1, 1, 0}, {1, 1, 0, 0}, {1, 0, 0, 0}};
static const U8 RB_LEN[7][15] = {{1, 1},
                                 {1, 2, 2},
                                 {2, 2, 2, 2},
                                 {2, 2, 2, 3, 3},
                                 {2, 2, 3, 3, 3, 3},
                                 {2, 3, 3, 3, 3, 3, 3},
                                 {3, 3, 3, 3, 3, 3, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
                RB_BITS[7][15] = {{1, 0},
                                  {1, 1, 0},
                                  {3, 2, 1, 0},
                                  {3, 2, 1, 1, 0},
                                  {3, 2, 3, 2, 1, 0},
                                  {3, 0, 1, 3, 2, 5, 4},
                                  {7, 6, 5, 4, 3, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1}};
static const U8 CBP_INTER[48] = {0,  16, 1,  2,  4,  8,  32, 3,  5,  10, 12, 15, 47, 7,  11, 13,
                                 14, 6,  9,  31, 35, 37, 42, 44, 33, 34, 36, 40, 39, 43, 45, 46,
                                 17, 18, 20, 24, 19, 21, 26, 28, 23, 27, 29, 30, 22, 25, 38, 41},
                CBP_INTRA[48] = {47, 31, 15, 0,  23, 27, 29, 30, 7,  11, 13, 14, 39, 43, 45, 46,
                                 16, 3,  5,  10, 12, 19, 21, 26, 28, 35, 37, 42, 44, 1,  2,  4,
                                 8,  17, 18, 20, 24, 6,  9,  22, 25, 32, 33, 34, 36, 40, 38, 41};

struct Code {
  vector<U16> t;  // by the next 16 bits: length << 8 | symbol
  void build(const U8* len, const U8* bits, int n) {
    t.assign(65536, 0);
    for (int i = 0; i < n; i++)
      if (len[i])
        for (int k = 0; k < 1 << (16 - len[i]); k++) t[(bits[i] << (16 - len[i])) + k] = (U16)(len[i] << 8 | i);
  }
};

struct Codes {
  Code token[4], tokenDC, zeros[15], zerosDC[3], run[7];
  U8 interIndex[48], intraIndex[48];
  Codes() {
    for (int i = 0; i < 4; i++) token[i].build(CT_LEN[i], CT_BITS[i], 68);
    tokenDC.build(CC_LEN, CC_BITS, 20);
    for (int i = 0; i < 15; i++) zeros[i].build(TZ_LEN[i], TZ_BITS[i], 16 - i);
    for (int i = 0; i < 3; i++) zerosDC[i].build(CZ_LEN[i], CZ_BITS[i], 4 - i);
    for (int i = 0; i < 7; i++) run[i].build(RB_LEN[i], RB_BITS[i], i < 6 ? i + 2 : 15);
    for (int i = 0; i < 48; i++) {
      interIndex[CBP_INTER[i]] = (U8)i;
      intraIndex[CBP_INTRA[i]] = (U8)i;
    }
  }
};

static const Codes& codes() {
  static const Codes c;
  return c;
}

struct Reader {
  const U8* d;
  size_t n, p = 0;  // in bits; n: without the closing 1 and the zeros after it
  explicit Reader(const vector<U8>& v) : d(v.data()), n(v.size() * 8) {
    while (n && !(d[(n - 1) >> 3] >> (7 - ((n - 1) & 7)) & 1)) n--;
    if (n) n--;
  }
  U32 peek(int k) const {  // up to 32 bits; zeros after the end
    U64 v = 0;
    const size_t b = p >> 3, e = (n + 8) >> 3;
    for (int i = 0; i < 5; i++) v = v << 8 | (b + i < e ? d[b + i] : 0);
    return (U32)(v >> (40 - (p & 7) - k) & ((1ull << k) - 1));
  }
  U32 u(int k) {
    if (!k) return 0;
    if (p + k > n) throw Bad("past the end");
    const U32 v = peek(k);
    p += k;
    return v;
  }
  U32 ue() {
    int z = 0;
    while (!u(1))
      if (++z > 30) throw Bad("number");
    return z ? (1u << z) - 1 + u(z) : 0;
  }
  int se() {
    const U32 v = ue();
    return v & 1 ? (int)(v / 2 + 1) : -(int)(v / 2);
  }
  int symbol(const Code& c) {
    const U32 e = c.t[peek(16)];
    if (!e) throw Bad("code");
    p += e >> 8;
    if (p > n) throw Bad("past the end");
    return e & 255;
  }
  bool more() const { return p < n; }
};

struct Writer {
  vector<U8>& o;
  U64 buf = 0;
  int n = 0;
  explicit Writer(vector<U8>& out) : o(out) {}
  void u(U32 v, int k) {
    if (!k) return;
    buf = buf << k | (v & (U32)((1ull << k) - 1));
    n += k;
    while (n >= 8) {
      o.push_back((U8)(buf >> (n - 8)));
      n -= 8;
    }
  }
  void ue(U32 v) {
    int z = 0;
    while ((v + 1) >> (z + 1)) z++;
    u(0, z);
    u(v + 1, z + 1);
  }
  void se(int v) { ue(v > 0 ? 2 * v - 1 : -2 * v); }
  void end() {
    u(1, 1);
    if (n) u(0, 8 - n);
  }
};

// ---- what one block of 16 x 16 pixels consists of ----
struct Block {
  S16 c[16] = {};  // in zigzag order
  U8 n = 0;        // how many are not zero
};

struct Macro {
  bool skip = false, intra = false;
  U8 type = 0;     // P: 0 whole, 1 two rows, 2 two columns, 3 and 4 quarters; intra: 0 small blocks, 1 whole
  U8 whole = 0;    // intra whole: direction 0-3
  U8 pattern = 0;  // which quarters (4 bits) and colours (value << 4) have numbers
  U8 colour = 0;   // intra: direction of the colours
  U8 sub[4] = {}, ref[4] = {};
  signed char mode[16] = {};  // intra small blocks: -1 as expected, else 0-7
  signed char rf[4] = {-1, -1, -1, -1};
  U8 parts = 0;
  int quant = 0, change = 0;
  int slice = -1;
  S16 mvd[16][2] = {}, mv[16][2] = {};
  Block y[16], ydc, cdc[2], cac[2][4];
  bool large() const { return intra && type; }
  bool numbers() const { return pattern || large(); }
};

static const U8 PLACE[4][4] = {{0, 1, 4, 5}, {2, 3, 6, 7}, {8, 9, 12, 13}, {10, 11, 14, 15}};
static inline int blockX(int i) {
  return (i & 1) + (i >> 2 & 1) * 2;
}
static inline int blockY(int i) {
  return (i >> 1 & 1) + (i >> 3) * 2;
}

struct Part {
  int x, y, w, h, ref, shape;  // in cells of 4 x 4 pixels; shape 1: rows, 2: columns, 0: other
};

static int partsOf(const Macro& m, Part* p) {
  int n = 0;
  auto add = [&](int x, int y, int w, int h, int ref, int shape) { p[n++] = {x, y, w, h, ref, shape}; };
  if (m.type == 0)
    add(0, 0, 4, 4, m.ref[0], 0);
  else if (m.type == 1) {
    add(0, 0, 4, 2, m.ref[0], 1);
    add(0, 2, 4, 2, m.ref[1], 1);
  } else if (m.type == 2) {
    add(0, 0, 2, 4, m.ref[0], 2);
    add(2, 0, 2, 4, m.ref[1], 2);
  } else
    for (int i = 0; i < 4; i++) {
      const int x = i & 1 ? 2 : 0, y = i & 2 ? 2 : 0, r = m.ref[i];
      if (m.sub[i] == 0)
        add(x, y, 2, 2, r, 0);
      else if (m.sub[i] == 1) {
        add(x, y, 2, 1, r, 0);
        add(x, y + 1, 2, 1, r, 0);
      } else if (m.sub[i] == 2) {
        add(x, y, 1, 2, r, 0);
        add(x + 1, y, 1, 2, r, 0);
      } else
        for (int j = 0; j < 4; j++) add(x + (j & 1), y + (j >> 1), 1, 1, r, 0);
    }
  return n;
}

// ---- parameters and slice headers ----
struct Sps {
  bool ok = false, deltaZero = false;
  int w = 0, h = 0, frameBits = 4, orderType = 0, orderBits = 4;
};

struct Pps {
  bool ok = false, orderInSlice = false, weights = false, deblock = false, redundant = false;
  int sps = 0, refs = 1, quant = 26;
};

struct Slice {
  int first = 0, count = 0, refs = 1, quant = 0;
  bool p = false;        // P slice
  size_t bits = 0;       // length of the header
  int w = 0, total = 0;  // of the picture, in blocks of 16 x 16
};

struct Params {
  map<int, Sps> sps;
  map<int, Pps> pps;
  bool oldStyle = false;  // at least one picture parameter set that this code can handle

  void add(const vector<U8>& nal) {
    if (nal.size() < 4) return;
    vector<U8> v(nal.begin() + 1, nal.end());
    try {
      if ((nal[0] & 31) == 7) addSps(v);
      if ((nal[0] & 31) == 8) addPps(v);
    } catch (const Bad&) {
    }
  }
  void addSps(const vector<U8>& v) {
    Reader r(v);
    Sps s;
    const int profile = r.u(8);
    r.u(16);
    const U32 id = r.ue();
    if (id > 31) return;
    if (profile >= 100 && (r.ue() != 1 || r.ue() || r.ue() || r.u(1) || r.u(1)))
      return;  // only 4:2:0, 8 bits, no own scaling
    s.frameBits = r.ue() + 4;
    s.orderType = r.ue();
    if (s.orderType == 0)
      s.orderBits = r.ue() + 4;
    else if (s.orderType == 1) {
      s.deltaZero = r.u(1);
      r.se();
      r.se();
      const U32 n = r.ue();
      if (n > 255) return;
      for (U32 i = 0; i < n; i++) r.se();
    }
    r.ue();
    r.u(1);
    const U32 w = r.ue() + 1, h = r.ue() + 1;
    if (w > 512 || h > 512 || w * h > 36864 || s.frameBits > 16 || s.orderBits > 16 || s.orderType > 2) return;
    s.w = (int)w;
    s.h = (int)h;
    s.ok = r.u(1);  // whole pictures only, no interlacing
    sps[(int)id] = s;
  }
  void addPps(const vector<U8>& v) {
    Reader r(v);
    Pps p;
    const U32 id = r.ue(), sp = r.ue();
    if (id > 255 || sp > 31) return;
    p.sps = (int)sp;
    const bool arithmetic = r.u(1);
    p.orderInSlice = r.u(1);
    if (arithmetic || r.ue()) return;
    p.refs = r.ue() + 1;
    r.ue();
    p.weights = r.u(1);
    if (r.u(2)) return;
    p.quant = 26 + r.se();
    r.se();
    r.se();
    p.deblock = r.u(1);
    r.u(1);
    p.redundant = r.u(1);
    if (r.more()) return;  // extensions of newer profiles
    p.ok = p.refs <= 32;
    pps[(int)id] = p;
    oldStyle = oldStyle || p.ok;
  }

  Slice header(Reader& r, int nalType, int nalRef) const {
    Slice s;
    const U32 first = r.ue(), type = r.ue() % 5, id = r.ue();
    if (type != 0 && type != 2) throw Bad("kind of slice");
    auto a = pps.find((int)id);
    if (a == pps.end() || !a->second.ok) throw Bad("no parameters");
    const Pps& p = a->second;
    auto b = sps.find(p.sps);
    if (b == sps.end() || !b->second.ok) throw Bad("no parameters");
    const Sps& q = b->second;
    s.p = type == 0;
    s.w = q.w;
    s.total = q.w * q.h;
    if (first >= (U32)s.total) throw Bad("position");
    s.first = (int)first;
    r.u(q.frameBits);
    if (nalType == 5) r.ue();
    if (q.orderType == 0) {
      r.u(q.orderBits);
      if (p.orderInSlice) r.se();
    } else if (q.orderType == 1 && !q.deltaZero) {
      r.se();
      if (p.orderInSlice) r.se();
    }
    if (p.redundant) r.ue();
    s.refs = p.refs;
    if (s.p) {
      if (r.u(1)) s.refs = r.ue() + 1;
      if (s.refs > 32) throw Bad("references");
      if (r.u(1))
        while (r.ue() != 3) r.ue();
      if (p.weights) {
        r.ue();
        r.ue();
        for (int i = 0; i < s.refs; i++) {
          if (r.u(1)) {
            r.se();
            r.se();
          }
          if (r.u(1))
            for (int k = 0; k < 4; k++) r.se();
        }
      }
    }
    if (nalRef) {
      if (nalType == 5)
        r.u(2);
      else if (r.u(1))
        for (U32 k; (k = r.ue());) {
          if (k > 6) throw Bad("marking");
          if (k == 1 || k == 3) r.ue();
          if (k == 2) r.ue();
          if (k == 3 || k == 6) r.ue();
          if (k == 4) r.ue();
        }
    }
    s.quant = p.quant + r.se();
    if (s.quant < 0 || s.quant > 51) throw Bad("quantiser");
    if (p.deblock && r.ue() != 1) {
      r.se();
      r.se();
    }
    s.bits = r.p;
    return s;
  }
};

// ---- a picture made of blocks; neighbours count only within the same slice ----
struct Picture {
  vector<Macro> m;
  int w = 1;
  const Macro* left(int at) const { return at % w && m[at - 1].slice == m[at].slice ? &m[at - 1] : nullptr; }
  const Macro* above(int at) const { return at >= w && m[at - w].slice == m[at].slice ? &m[at - w] : nullptr; }

  // expected count of numbers, which selects the code table; colour: 0 or 1, or -1 for brightness
  int expected(int at, int i, int colour) const {
    int a = -1, b = -1;
    if (colour < 0) {
      const int x = blockX(i), y = blockY(i);
      if (x)
        a = m[at].y[PLACE[y][x - 1]].n;
      else if (const Macro* q = left(at))
        a = q->y[PLACE[y][3]].n;
      if (y)
        b = m[at].y[PLACE[y - 1][x]].n;
      else if (const Macro* q = above(at))
        b = q->y[PLACE[3][x]].n;
    } else {
      if (i & 1)
        a = m[at].cac[colour][i - 1].n;
      else if (const Macro* q = left(at))
        a = q->cac[colour][i + 1].n;
      if (i & 2)
        b = m[at].cac[colour][i - 2].n;
      else if (const Macro* q = above(at))
        b = q->cac[colour][i + 2].n;
    }
    return a >= 0 && b >= 0 ? (a + b + 1) >> 1 : a >= 0 ? a : b >= 0 ? b : 0;
  }
};

static inline int tableFor(int expected) {
  return expected < 2 ? 0 : expected < 4 ? 1 : expected < 8 ? 2 : 3;
}

// ---- reading and writing one block of numbers ----
static void readBlock(Reader& r, Block& b, int expected, int from, int room) {
  const Codes& C = codes();
  const int t = r.symbol(room == 4 ? C.tokenDC : C.token[tableFor(expected)]), n = t >> 2, ones = t & 3;
  if (n > room) throw Bad("too many numbers");
  b = Block();
  b.n = (U8)n;
  if (!n) return;
  int level[16], suffix = n > 10 && ones < 3;
  for (int i = 0; i < n; i++) {
    if (i < ones) {
      level[i] = r.u(1) ? -1 : 1;
      continue;
    }
    int prefix = 0;
    while (!r.u(1))
      if (++prefix > 20) throw Bad("level");
    int code = min(15, prefix) << suffix, size = suffix;
    if (prefix == 14 && !suffix) size = 4;
    if (prefix >= 15) size = prefix - 3;
    code += r.u(size);
    if (prefix >= 15 && !suffix) code += 15;
    if (prefix >= 16) code += (1 << (prefix - 3)) - 4096;
    if (i == ones && ones < 3) code += 2;
    level[i] = code & 1 ? -(code + 1) / 2 : (code + 2) / 2;
    if (abs(level[i]) > 32000) throw Bad("level");
    if (!suffix) suffix = 1;
    if (abs(level[i]) > 3 << (suffix - 1) && suffix < 6) suffix++;
  }
  int zeros = 0;
  if (n < room) zeros = r.symbol(room == 4 ? C.zerosDC[n - 1] : C.zeros[n - 1]);
  int at = zeros + n - 1;
  if (at >= room) throw Bad("zeros");
  for (int i = 0; i < n; i++) {
    b.c[from + at] = (S16)level[i];
    if (i == n - 1) break;
    int run = 0;
    if (zeros > 0) {
      run = r.symbol(C.run[min(zeros, 7) - 1]);
      zeros -= run;
      if (zeros < 0) throw Bad("run");
    }
    at -= 1 + run;
  }
}

static void writeBlock(Writer& w, const Block& b, int expected, int from, int room) {
  int level[16], run[16], n = 0, zeros = 0;
  for (int k = room - 1; k >= 0; k--)
    if (b.c[from + k]) {
      level[n] = b.c[from + k];
      run[n++] = 0;
    } else if (n) {
      run[n - 1]++;
      zeros++;
    }
  int ones = 0;
  while (ones < 3 && ones < n && abs(level[ones]) == 1) ones++;
  const int t = n * 4 + ones;
  if (room == 4)
    w.u(CC_BITS[t], CC_LEN[t]);
  else
    w.u(CT_BITS[tableFor(expected)][t], CT_LEN[tableFor(expected)][t]);
  if (!n) return;
  int suffix = n > 10 && ones < 3;
  for (int i = 0; i < n; i++) {
    if (i < ones) {
      w.u(level[i] < 0, 1);
      continue;
    }
    int code = level[i] > 0 ? 2 * level[i] - 2 : -2 * level[i] - 1;
    if (i == ones && ones < 3) code -= 2;
    if (!suffix && code < 14)
      w.u(1, code + 1);
    else if (!suffix && code < 30) {
      w.u(1, 15);
      w.u(code - 14, 4);
    } else if (suffix && code < 15 << suffix) {
      w.u(1, (code >> suffix) + 1);
      w.u(code & ((1 << suffix) - 1), suffix);
    } else {
      code -= (15 << suffix) + (suffix ? 0 : 15);
      int prefix = 15;
      while (code - (prefix > 15 ? (1 << (prefix - 3)) - 4096 : 0) >= 1 << (prefix - 3)) prefix++;
      if (prefix > 20) throw Bad("level");
      w.u(1, prefix + 1);
      w.u(code - (prefix > 15 ? (1 << (prefix - 3)) - 4096 : 0), prefix - 3);
    }
    if (!suffix) suffix = 1;
    if (abs(level[i]) > 3 << (suffix - 1) && suffix < 6) suffix++;
  }
  if (n < room) {
    if (room == 4)
      w.u(CZ_BITS[n - 1][zeros], CZ_LEN[n - 1][zeros]);
    else
      w.u(TZ_BITS[n - 1][zeros], TZ_LEN[n - 1][zeros]);
  }
  for (int i = 0; i < n - 1 && zeros > 0; i++) {
    const int k = min(zeros, 7) - 1;
    w.u(RB_BITS[k][run[i]], RB_LEN[k][run[i]]);
    zeros -= run[i];
  }
}

// visits every block of numbers that a macro has, in file order: f(block, index, colour or -1, first position, room)
template <class M, class F>
static void eachBlock(M& m, F f) {
  if (!m.numbers()) return;
  const bool large = m.large();
  if (large) f(m.ydc, 0, -1, 0, 16);
  for (int i = 0; i < 16; i++)
    if (m.pattern >> (i >> 2) & 1) f(m.y[i], i, -1, large ? 1 : 0, large ? 15 : 16);
  if (m.pattern >> 4)
    for (auto& c : m.cdc) f(c, 0, -2, 0, 4);
  if (m.pattern >> 5)
    for (int p = 0; p < 2; p++)
      for (int i = 0; i < 4; i++) f(m.cac[p][i], i, p, 1, 15);
}

// ---- a whole slice from and to bits ----
static void readSlice(Reader& r, Slice& s, Picture& p) {
  p.w = s.w;
  p.m.assign(s.total, Macro());
  int at = s.first, quant = s.quant;
  while (true) {
    if (s.p) {
      const U32 run = r.ue();
      if (run > (U32)(s.total - at)) throw Bad("too many skipped");
      for (U32 i = 0; i < run; i++) {
        Macro& m = p.m[at++];
        m.skip = true;
        m.slice = 0;
      }
      if (!r.more()) break;
    }
    if (at >= s.total) throw Bad("too long");
    Macro& m = p.m[at];
    m.slice = 0;
    U32 t = r.ue();
    m.intra = !s.p || t > 4;
    if (m.intra) {
      if (s.p) t -= 5;
      if (t > 24) throw Bad("raw block");
      m.type = t > 0;
      if (t) {
        m.whole = (U8)((t - 1) & 3);
        m.pattern = (U8)((t - 1) / 4 % 3 << 4 | (t > 12 ? 15 : 0));
      } else
        for (auto& x : m.mode) x = r.u(1) ? -1 : (signed char)r.u(3);
      const U32 c = r.ue();
      if (c > 3) throw Bad("direction");
      m.colour = (U8)c;
    } else {
      m.type = (U8)t;
      const int n = t == 0 ? 1 : t < 3 ? 2 : 4;
      if (t > 2)
        for (auto& x : m.sub) {
          const U32 v = r.ue();
          if (v > 3) throw Bad("part");
          x = (U8)v;
        }
      if (s.refs > 1 && t != 4)
        for (int i = 0; i < n; i++) {
          const U32 v = s.refs == 2 ? !r.u(1) : r.ue();
          if (v >= (U32)s.refs) throw Bad("reference");
          m.ref[i] = (U8)v;
        }
      Part part[16];
      m.parts = (U8)partsOf(m, part);
      for (int i = 0; i < m.parts; i++)
        for (int d = 0; d < 2; d++) {
          const int v = r.se();
          if (abs(v) > 16000) throw Bad("vector");
          m.mvd[i][d] = (S16)v;
        }
    }
    if (!m.large()) {
      const U32 c = r.ue();
      if (c > 47) throw Bad("pattern");
      m.pattern = m.intra ? CBP_INTRA[c] : CBP_INTER[c];
    }
    if (m.numbers()) {
      m.change = r.se();
      if (abs(m.change) > 26) throw Bad("quantiser");
      quant = (quant + m.change + 52) % 52;
    }
    m.quant = quant;
    eachBlock(m, [&](Block& b, int i, int colour, int from, int room) {
      readBlock(r, b, colour == -2 ? 0 : p.expected(at, i, colour), from, room);
    });
    at++;
    if (!r.more()) break;
  }
  if (r.p != r.n) throw Bad("does not end at the end");
  s.count = at - s.first;
}

static void writeSlice(const vector<U8>& head, const Slice& s, const Picture& p, vector<U8>& o) {
  Writer w(o);
  for (size_t i = 0; i < s.bits; i += 8) {
    const int k = (int)min<size_t>(8, s.bits - i);
    w.u(head[i / 8] >> (8 - k), k);
  }
  U32 run = 0;
  for (int at = s.first; at < s.first + s.count; at++) {
    const Macro& m = p.m[at];
    if (m.skip) {
      run++;
      continue;
    }
    if (s.p) w.ue(run);
    run = 0;
    if (m.intra) {
      const int t = m.type ? 1 + m.whole + (m.pattern >> 4) * 4 + (m.pattern & 15 ? 12 : 0) : 0;
      w.ue(t + (s.p ? 5 : 0));
      if (!m.type)
        for (auto x : m.mode) {
          w.u(x < 0, 1);
          if (x >= 0) w.u(x, 3);
        }
      w.ue(m.colour);
    } else {
      w.ue(m.type);
      const int n = m.type == 0 ? 1 : m.type < 3 ? 2 : 4;
      if (m.type > 2)
        for (auto x : m.sub) w.ue(x);
      if (s.refs > 1 && m.type != 4)
        for (int i = 0; i < n; i++)
          if (s.refs == 2)
            w.u(!m.ref[i], 1);
          else
            w.ue(m.ref[i]);
      for (int i = 0; i < m.parts; i++) {
        w.se(m.mvd[i][0]);
        w.se(m.mvd[i][1]);
      }
    }
    if (!m.large()) w.ue(m.intra ? codes().intraIndex[m.pattern] : codes().interIndex[m.pattern]);
    if (m.numbers()) w.se(m.change);
    eachBlock(m, [&](const Block& b, int i, int colour, int from, int room) {
      writeBlock(w, b, colour == -2 ? 0 : p.expected(at, i, colour), from, room);
    });
  }
  if (run) w.ue(run);
  w.end();
}

// inside a NAL unit, 00 00 03 stands for 00 00
static vector<U8> unescape(const U8* d, size_t n) {
  vector<U8> o;
  o.reserve(n);
  int z = 0;
  for (size_t i = 0; i < n; i++) {
    if (z >= 2 && d[i] == 3) {
      z = 0;
      continue;
    }
    o.push_back(d[i]);
    z = d[i] ? 0 : z + 1;
  }
  return o;
}

static vector<U8> escape(U8 first, const vector<U8>& v) {
  vector<U8> o;
  o.reserve(v.size() + v.size() / 64 + 8);
  o.push_back(first);
  int z = first ? 0 : 1;
  for (U8 c : v) {
    if (z >= 2 && c <= 3) {
      o.push_back(3);
      z = 0;
    }
    o.push_back(c);
    z = c ? 0 : z + 1;
  }
  return o;
}

// ---- finding the slices in an MP4 or MOV file ----
struct Unit {
  size_t at, len;
};

struct Movie {
  Params params;
  vector<vector<U8>> sets;  // SPS and PPS, as they are in the file
  vector<Unit> units;       // slices in file order
};

static inline U32 be(const U8* p) {
  return (U32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

struct Box {
  U32 type;
  size_t at, end;  // of the contents
};

static vector<Box> boxes(const vector<U8>& f, size_t a, size_t e) {
  vector<Box> o;
  while (a + 8 <= e && o.size() < 10000) {
    U64 n = be(&f[a]);
    size_t h = 8;
    if (n == 1 && a + 16 <= e) {
      n = (U64)be(&f[a + 8]) << 32 | be(&f[a + 12]);
      h = 16;
    } else if (n == 0)
      n = e - a;
    if (n < h || n > e - a) break;
    o.push_back({be(&f[a + 4]), a + h, a + (size_t)n});
    a += (size_t)n;
  }
  return o;
}

static const Box* inside(const vector<Box>& b, const char* type) {
  for (auto& x : b)
    if (x.type == be((const U8*)type)) return &x;
  return nullptr;
}

static bool isMovie(const U8* d, size_t n) {
  return n > 32 && !memcmp(d + 4, "ftyp", 4);
}

// the parameter sets of the first old-style track in the index ("moov") at moov; false if there is none
static bool track(const vector<U8>& f, const Box& moov, Movie& m, vector<Box>& table, int& lengthSize) {
  for (auto& t : boxes(f, moov.at, moov.end)) {
    if (t.type != be((const U8*)"trak")) continue;
    auto b1 = boxes(f, t.at, t.end);
    const Box* mdia = inside(b1, "mdia");
    if (!mdia) continue;
    auto b2 = boxes(f, mdia->at, mdia->end);
    const Box* minf = inside(b2, "minf");
    if (!minf) continue;
    auto b3 = boxes(f, minf->at, minf->end);
    const Box* stbl = inside(b3, "stbl");
    if (!stbl) continue;
    table = boxes(f, stbl->at, stbl->end);
    const Box* stsd = inside(table, "stsd");
    if (!stsd || stsd->end - stsd->at < 16) continue;
    auto kinds = boxes(f, stsd->at + 8, stsd->end);
    if (kinds.size() != 1 || kinds[0].type != be((const U8*)"avc1") || kinds[0].end - kinds[0].at < 86) continue;
    auto extra = boxes(f, kinds[0].at + 78, kinds[0].end);
    const Box* c = inside(extra, "avcC");
    if (!c || c->end - c->at < 7 || f[c->at] != 1) continue;
    lengthSize = (f[c->at + 4] & 3) + 1;
    size_t p = c->at + 5;
    Movie got;
    for (int kind = 0; kind < 2; kind++) {
      if (p >= c->end) break;
      int n = f[p++] & (kind ? 255 : 31);
      while (n-- && p + 2 <= c->end) {
        const size_t k = f[p] << 8 | f[p + 1];
        p += 2;
        if (k > c->end - p) break;
        got.sets.push_back(vector<U8>(f.begin() + p, f.begin() + p + k));
        p += k;
      }
    }
    for (auto& s : got.sets)
      if (!s.empty()) got.params.add(unescape(s.data(), s.size()));
    if (!got.params.oldStyle) continue;
    m = move(got);
    return true;
  }
  return false;
}

static bool open(const vector<U8>& f, Movie& m) {
  if (!isMovie(f.data(), f.size())) return false;
  auto top = boxes(f, 0, f.size());
  const Box* moov = inside(top, "moov");
  vector<Box> t;
  int lengthSize = 4;
  if (!moov || !track(f, *moov, m, t, lengthSize)) return false;
  const Box *sizes = inside(t, "stsz"), *chunks = inside(t, "stsc"), *place = inside(t, "stco"),
            *place64 = inside(t, "co64");
  if (!sizes || !chunks || (!place && !place64) || sizes->end - sizes->at < 12 || chunks->end - chunks->at < 8)
    return false;
  const Box& pl = place ? *place : *place64;
  const size_t wide = place ? 4 : 8;
  if (pl.end - pl.at < 8) return false;
  const U32 fixed = be(&f[sizes->at + 4]), n = be(&f[sizes->at + 8]), nc = be(&f[pl.at + 4]),
            ns = be(&f[chunks->at + 4]);
  if (n > 10000000 || (!fixed && n > (sizes->end - sizes->at - 12) / 4) || nc > (pl.end - pl.at - 8) / wide ||
      ns > (chunks->end - chunks->at - 8) / 12 || !ns)
    return false;
  U32 sample = 0, rule = 0;
  for (U32 c = 0; c < nc && sample < n; c++) {
    while (rule + 1 < ns && be(&f[chunks->at + 8 + 12 * (rule + 1)]) <= c + 1) rule++;
    U32 count = be(&f[chunks->at + 12 + 12 * rule]);
    U64 at = place ? be(&f[pl.at + 8 + 4 * c]) : (U64)be(&f[pl.at + 8 + 8 * c]) << 32 | be(&f[pl.at + 12 + 8 * c]);
    for (; count-- && sample < n; sample++) {
      const U64 size = fixed ? fixed : be(&f[sizes->at + 12 + 4 * sample]);
      if (at > f.size() || size > f.size() - at) return !m.units.empty();
      size_t p = (size_t)at, e = p + (size_t)size;
      while (p + lengthSize < e) {
        size_t k = 0;
        for (int i = 0; i < lengthSize; i++) k = k << 8 | f[p + i];
        p += lengthSize;
        if (!k || k > e - p) break;
        const int type = f[p] & 31;
        if (type == 1 || type == 5) m.units.push_back({p, k});
        p += k;
      }
      at += size;
    }
  }
  sort(m.units.begin(), m.units.end(), [](const Unit& a, const Unit& b) { return a.at < b.at; });
  for (size_t i = 1; i < m.units.size(); i++)
    if (m.units[i].at < m.units[i - 1].at + m.units[i - 1].len) return false;
  return !m.units.empty();
}

// reads one slice and proves that it can be written again; false = leave it as it is
static bool understand(const Params& P, const U8* d, size_t n, Slice& s, vector<U8>& head, Picture& p) {
  try {
    const vector<U8> v = unescape(d + 1, n - 1);
    Reader r(v);
    s = P.header(r, d[0] & 31, d[0] >> 5 & 3);
    head.assign(v.begin(), v.begin() + (s.bits + 7) / 8);
    if (s.bits & 7) head.back() &= (U8)(0xFF00 >> (s.bits & 7));
    readSlice(r, s, p);
    vector<U8> o;
    o.reserve(v.size() + 8);
    writeSlice(head, s, p, o);
    const vector<U8> back = escape(d[0], o);
    return back.size() == n && !memcmp(back.data(), d, n);
  } catch (const Bad&) {
    return false;
  }
}

// ---- the predictor. One code for both directions: "want" holds the values when writing and is ignored when reading.
// Predictions use only blocks that are finished in both directions, so the two can never disagree. ----
template <bool WRITE>
struct Coder {
  jpg::Bits<WRITE>& B;
  jpg::Model& M;
  U32* h;
  Picture now, before;
  Slice s;
  int slices = 0, quant = 0, lastChange = 0;
  U32 skips = 0;
  int speed[2] = {};
  int sum = 0, last = 0, lastSign = 0;  // within one macro
  const Macro empty;

  explicit Coder(jpg::Bits<WRITE>& b) : B(b), M(b.m), h(b.m.h) {}

  void restart() {  // before a picture that needs no other
    now.m.clear();
    before.m.clear();
    skips = 0;
    lastChange = speed[0] = speed[1] = 0;
  }

  int bit(int y, int set1, int set2, int c) { return B.bit(y, set1 & 1023, set2 & 1023, c & 1023); }
  void context(U32 tag, initializer_list<U32> l) {
    int i = 0;
    for (U32 v : l) {
      const U32 x = (v * 0x2545F491u + (U32)i * 0x9E3779B1u) ^ tag * 0x01000193u;
      h[i++] = x ^ x >> 15;
    }
    for (; i < jpg::Model::N; i++) h[i] = tag * 0x01000193u + i;
  }
  static U32 level(int a) {
    return a < 0 ? 0 : a < 4 ? a : a < 6 ? 4 : a < 9 ? 5 : a < 14 ? 6 : a < 24 ? 7 : a < 48 ? 8 : a < 128 ? 9 : 10;
  }

  // a number from 0 up: single steps to "steps", then its length and bits; ask(step) sets the contexts
  template <class F>
  int number(int v, int steps, int s1, int s2, F ask) {
    for (int i = 0; i < steps; i++) {
      ask(i);
      if (!bit(v > i, s1 + min(i, 7), s2 + min(i, 7), s1 + min(i, 7))) return i;
    }
    const int r = v - steps + 1;
    int n = 0;
    while (true) {
      ask(40 + n);
      if (!bit(r >> (n + 1) != 0, s1 + 7, s2 + 7, s1 + 7)) break;
      if (++n > 15) throw Bad("number");
    }
    int x = 1;
    for (int k = n - 1; k >= 0; k--) {
      ask(60 + k);
      x = x * 2 + bit(r >> k & 1, s1 + 7, s2 + 7, s1 + 7);
    }
    return x - 1 + steps;
  }

  static U32 kind(const Macro& m) { return m.skip ? 7 : m.intra ? 5 + (m.type > 0) : m.type; }
  static int motion(const Macro& m) {
    int s = 0;
    for (int i = 0; i < m.parts; i++) s += abs(m.mvd[i][0]) + abs(m.mvd[i][1]);
    return s;
  }
  static U32 sign(int v) { return (v > 0) - (v < 0) + 1; }

  // ---- vectors, predicted as the standard says ----
  bool cell(int at, int x, int y, int done, int* v, int& ref) const {
    int dx = 0, dy = 0;
    if (x < 0) {
      dx = -1;
      x += 4;
    } else if (x > 3) {
      dx = 1;
      x -= 4;
    }
    if (y < 0) {
      dy = -1;
      y += 4;
    }
    if (dx == 1 && !dy) return false;
    const int mx = at % now.w + dx, k = at + dx + dy * now.w;
    if (mx < 0 || mx >= now.w || k < 0) return false;
    const Macro& m = now.m[k];
    if (m.slice != slices || (k == at && !(done >> (y * 4 + x) & 1))) return false;
    ref = m.intra ? -1 : m.rf[(y >> 1) * 2 + (x >> 1)];
    v[0] = ref < 0 ? 0 : m.mv[y * 4 + x][0];
    v[1] = ref < 0 ? 0 : m.mv[y * 4 + x][1];
    return true;
  }
  void expect(int at, const Part& q, int done, int* p) const {
    int a[2] = {}, b[2] = {}, c[2] = {}, ra = -2, rb = -2, rc = -2;
    const bool A = cell(at, q.x - 1, q.y, done, a, ra), U = cell(at, q.x, q.y - 1, done, b, rb);
    bool C = cell(at, q.x + q.w, q.y - 1, done, c, rc);
    if (!C) C = cell(at, q.x - 1, q.y - 1, done, c, rc);
    const int* one = nullptr;
    if (q.shape == 1 && !q.y && rb == q.ref) one = b;
    if (q.shape == 1 && q.y && ra == q.ref) one = a;
    if (q.shape == 2 && !q.x && ra == q.ref) one = a;
    if (q.shape == 2 && q.x && rc == q.ref) one = c;
    if (!one && !U && !C && A) one = a;
    if (!one && (ra == q.ref) + (rb == q.ref) + (rc == q.ref) == 1) one = ra == q.ref ? a : rb == q.ref ? b : c;
    for (int i = 0; i < 2; i++) p[i] = one ? one[i] : max(min(a[i], b[i]), min(max(a[i], b[i]), c[i]));
  }
  void skipVector(int at) {
    Macro& m = now.m[at];
    for (auto& r : m.rf) r = 0;
    int a[2], b[2], ra = -2, rb = -2, p[2] = {};
    if (cell(at, -1, 0, 0, a, ra) && cell(at, 0, -1, 0, b, rb) && !(ra == 0 && !a[0] && !a[1]) &&
        !(rb == 0 && !b[0] && !b[1]))
      expect(at, {0, 0, 4, 4, 0, 0}, 0, p);
    for (auto& v : m.mv) {
      v[0] = (S16)p[0];
      v[1] = (S16)p[1];
    }
  }

  // ---- one block of numbers ----
  void block(Block& b, const Block& want, int from, int room, const Block* L, const Block* U, const Block& T, int group,
             int index, const Macro& m) {
    static const Block NONE;
    const Block &l = L ? *L : NONE, &u = U ? *U : NONE;
    const int nl = L ? L->n : -1, nu = U ? U->n : -1, nt = T.n;
    const U32 av = nl < 0 ? max(nu, 0) : nu < 0 ? nl : (nl + nu + 1) / 2, q = m.quant / 3;
    auto count = [&](int y, int node) {
      context(1000 + group * 64 + node,
              {av, (U32)(nl + 1) << 5 | (nu + 1), (U32)nt, (U32)nt << 5 | av, q << 5 | av, (U32)index << 5 | min(nt, 7),
               (U32)m.pattern, (U32)(m.intra << 4 | m.type) << 5 | av, level(sum) << 5 | nt, (U32)last << 5 | av,
               (U32)last << 10 | nt << 5 | av, level(sum) << 8 | q});
      return bit(y, group * 32 + min(node, 31), 512 + min<int>(av, 16) * 8 + min(node, 7), group * 16 + min(node, 15));
    };
    b = Block();
    int n = 0;
    if (count(want.n > 0, 0)) {
      int node = 1;
      for (int i = room == 4 ? 1 : 3; i >= 0; i--) node = node * 2 + count((want.n - 1) >> i & 1, node);
      n = (node & (room == 4 ? 3 : 15)) + 1;
      if (n > room) throw Bad("too many numbers");
    }
    b.n = (U8)n;
    last = n;
    sum += n;
    int todo = n, previous = 0, largest = 0, total = 0, run = 0;
    for (int k = from; todo; k++) {
      const int left = from + room - k, al = abs(l.c[k]), au = abs(u.c[k]), at = abs(T.c[k]), around = al + au;
      const int w = (k > from ? abs(b.c[k - 1]) * 2 : 0) + (k > from + 1 ? abs(b.c[k - 2]) : 0);
      auto ask = [&](int step) {
        context(5000 + (group << 4 | k) * 8 + min(step, 7) + (step > 7 ? 9000 + step : 0),
                {(U32)todo << 5 | left, level(around) << 4 | level(at), level(w) << 4 | min(todo, 7),
                 level(total) << 5 | todo, (U32)min(al, 7) << 6 | min(au, 7) << 3 | min(at, 7), q << 4 | level(w),
                 (U32)min(run, 7) << 4 | level(previous), (U32)n << 4 | level(around + at),
                 (U32)(m.intra << 3 | m.type) << 5 | n, level(largest) << 4 | level(around),
                 level(around + at * 2 + w) << 3 | min(todo, 7), q << 5 | todo});
      };
      if (todo < left) {
        ask(0);
        if (!bit(want.c[k] != 0, 128 + group * 16 + k, 700 + min(todo, 7) * 8 + min<int>(level(around + at), 7),
                 200 + group * 16 + k)) {
          run++;
          continue;
        }
      }
      todo--;
      const int a = 1 + number(abs(want.c[k]) - 1, 13, 256 + group * 16, 800 + min<int>(level(previous), 7) * 8,
                               [&](int step) { ask(1 + step); });
      if (a > 32000) throw Bad("level");
      const U32 sl = sign(l.c[k]), su = sign(u.c[k]), st = sign(T.c[k]), a7 = min(a, 7);
      context(9000 + (group << 4 | k),
              {sl << 4 | su << 2 | st, st << 3 | a7, sl << 2 | su, a7, sl << 3 | a7, su << 3 | a7,
               k > from ? sign(b.c[k - 1]) : 3, (U32)m.type, (U32)m.whole, (U32)lastSign});
      lastSign = bit(want.c[k] < 0, 900 + group, 910 + k, 400 + group);
      b.c[k] = (S16)(lastSign ? -a : a);
      previous = a;
      largest = max(largest, a);
      total += a;
      run = 0;
    }
  }

  // ---- one macro ----
  void macro(int at, const Macro& want) {
    Macro& m = now.m[at];
    m = Macro();
    m.slice = slices;
    const int w = now.w;
    const Macro *a = now.left(at), *b = now.above(at);
    const Macro &A = a ? *a : empty, &U = b ? *b : empty, &T = before.m[at];
    const Macro &TR = at % w + 1 < w ? before.m[at + 1] : empty,
                &TD = at + w < (int)before.m.size() ? before.m[at + w] : empty;
    const Macro& UR = b && at % w + 1 < w && now.m[at - w + 1].slice == slices ? now.m[at - w + 1] : empty;
    const U32 ka = kind(A), kb = kind(U), kt = kind(T), both = ka << 3 | kb;
    sum = last = 0;
    m.quant = quant;
    if (s.p) {
      const U32 edge = (a ? 1 : 0) | (b ? 2 : 0);
      context(1, {both, kt << 6 | both, kt, (U32)A.skip << 3 | U.skip << 2 | T.skip << 1 | UR.skip,
                  (U32)(A.skip + U.skip + T.skip + TR.skip + TD.skip + UR.skip), kind(TR) << 6 | kind(TD) << 3 | kt,
                  (U32)T.pattern << 2 | A.skip << 1 | U.skip, (U32)A.pattern << 6 | U.pattern,
                  level(motion(A) + motion(U)) << 4 | level(motion(T)), skips & 255, skips & 15, edge << 3 | kt});
      m.skip = bit(want.skip, 0, 1 + kt * 8 + ka, 0);
      skips = skips << 1 | m.skip;
      if (m.skip) {
        skipVector(at);
        return;
      }
    }
    auto about = [&](int tag, U32 x) {
      context(20 + tag,
              {x << 6 | both, x << 3 | kt, x << 9 | kt << 6 | both, x, x << 3 | ka, x << 3 | kb, x << 6 | T.pattern,
               x << 8 | level(motion(A) + motion(U)) << 4 | level(motion(T)), x << 2 | (skips & 6) >> 1,
               x << 6 | kind(TR) << 3 | kind(TD), x << 6 | A.pattern, x << 6 | U.pattern});
    };
    m.intra = true;
    if (s.p) {
      about(0, 0);
      m.intra = bit(want.intra, 70, 71 + kt, 1);
    }
    if (m.intra)
      directions(m, want, a, b, T, kt, both);
    else
      movement(at, m, want, A, U, T, TR, TD, UR, a, b, kt, both, about);
    if (!m.large())
      pattern(m, want, a, b, A, U, T, TR, TD);
    else {
      context(420, {both, kt});
      int c = bit(want.pattern & 1, 392, 393, 30) ? 15 : 0, i = 0;
      for (; i < 2; i++) {
        context(421 + i, {(U32)A.pattern >> 4 << 2 | U.pattern >> 4});
        if (!bit(want.pattern >> 4 > i, 394 + i, 396, 31)) break;
      }
      m.pattern = (U8)(i << 4 | c);
    }
    if (!m.numbers()) return;
    context(430, {(U32)lastChange, both, (U32)quant});
    if (bit(want.change != 0, 398, 399, 32)) {
      context(431, {(U32)lastChange, (U32)quant});
      const int neg = bit(want.change < 0, 400, 401, 33);
      const int v = 1 + number(abs(want.change) - 1, 10, 402, 412, [&](int step) {
                      context(440 + step, {(U32)lastChange, 0});
                    });
      if (v > 26) throw Bad("quantiser");
      m.change = neg ? -v : v;
      lastChange = neg ? 1 : 2;
    } else
      lastChange = 0;
    quant = (quant + m.change + 52) % 52;
    m.quant = quant;
    numbers(m, want, a, b, T);
  }

  void directions(Macro& m, const Macro& want, const Macro* a, const Macro* b, const Macro& T, U32 kt, U32 both) {
    auto simple = [&](int tag, U32 x) { context(20 + tag, {x << 6 | both, x << 3 | kt, x << 9 | kt << 6 | both, x}); };
    simple(2, 0);
    m.type = (U8)bit(want.type > 0, 120, 121 + kt, 6);
    if (m.type) {
      simple(3, 1);
      const int hi = bit(want.whole >> 1, 130, 131, 7);
      simple(3, 2 + hi);
      m.whole = (U8)(hi * 2 + bit(want.whole & 1, 132, 133, 8));
    } else
      for (int i = 0; i < 16; i++) {
        const int x = blockX(i), y = blockY(i);
        auto of = [](const Macro* z, int j) {
          return (U32)(z && z->intra && !z->type && !z->skip ? z->mode[j] + 2 : 0);
        };
        const U32 l = x ? of(&m, PLACE[y][x - 1]) : of(a, PLACE[y][3]),
                  u = y ? of(&m, PLACE[y - 1][x]) : of(b, PLACE[3][x]);
        auto ask = [&](U32 n) {
          context(40, {n << 8 | l << 4 | u, n << 4 | l, n << 4 | u, n, n << 4 | i, n << 4 | of(&T, i)});
        };
        ask(1);
        if (bit(want.mode[i] < 0, 140, 141 + l, 9)) {
          m.mode[i] = -1;
          continue;
        }
        int node = 1;
        for (int k = 2; k >= 0; k--) {
          ask(node + 1);
          node = node * 2 + bit(want.mode[i] >> k & 1, 160 + node, 180 + l, 10);
        }
        m.mode[i] = (signed char)(node & 7);
      }
    int i = 0;
    for (; i < 3; i++) {
      context(50 + i, {(U32)(a ? a->colour : 0) << 2 | (b ? b->colour : 0), (U32)(m.type ? m.whole : 7), both, 0});
      if (!bit(want.colour > i, 200 + i, 204, 11)) break;
    }
    m.colour = (U8)i;
  }

  template <class F>
  void movement(int at, Macro& m, const Macro& want, const Macro& A, const Macro& U, const Macro& T, const Macro& TR,
                const Macro& TD, const Macro& UR, const Macro* a, const Macro* b, U32 kt, U32 both, F about) {
    int i = 0;
    for (; i < 4; i++) {
      about(1, i);
      if (!bit(want.type > i, 80 + i, 84 + i + kt * 4, 2 + i)) break;
    }
    m.type = (U8)i;
    const int np = m.type == 0 ? 1 : m.type < 3 ? 2 : 4;
    auto subOf = [](const Macro& x, int j) { return (U32)(!x.intra && !x.skip && x.type >= 3 ? x.sub[j] : 4); };
    if (m.type >= 3)
      for (int j = 0; j < 4; j++) {
        const U32 pre = j ? m.sub[j - 1] : 4;
        int k = 0;
        for (; k < 3; k++) {
          context(60 + k, {pre << 2 | j, subOf(A, j) << 3 | subOf(U, j), pre, subOf(T, j), both});
          if (!bit(want.sub[j] > k, 210 + k, 214 + pre, 12 + k)) break;
        }
        m.sub[j] = (U8)k;
      }
    if (s.refs > 1 && m.type != 4)
      for (int j = 0; j < np; j++) {
        const int v = number(want.ref[j], 4, 220, 230, [&](int step) {
          context(70 + step, {(U32)A.ref[0] << 5 | U.ref[0], (U32)(j ? m.ref[j - 1] : 33), (U32)T.ref[0], 0});
        });
        if (v >= s.refs) throw Bad("reference");
        m.ref[j] = (U8)v;
      }
    Part part[16];
    m.parts = (U8)partsOf(m, part);
    for (int j = 0; j < 4; j++)
      m.rf[j] = (signed char)(m.type == 0   ? m.ref[0]
                              : m.type == 1 ? m.ref[j >> 1]
                              : m.type == 2 ? m.ref[j & 1]
                                            : m.ref[j]);
    int done = 0;
    for (int k = 0; k < m.parts; k++) {
      const Part& q = part[k];
      int p[2] = {};
      expect(at, q, done, p);
      for (int d = 0; d < 2; d++) {
        // how the neighbours, the earlier parts and the same place in the previous picture moved, against what is
        // expected here
        auto typical = [&](const Macro& x) {
          int t = 0;
          for (int j = 0; j < x.parts; j++) t += abs(x.mvd[j][d]);
          return x.parts ? t / x.parts : 0;
        };
        const int c = q.y * 4 + q.x;
        auto against = [&](const Macro* x, int cellAt) {
          return (U32)(!x || x->slice < 0 || x->intra ? 163 : max(-60, min(60, x->mv[cellAt][d] - p[d])) + 64);
        };
        const int na = typical(A), nu = typical(U), nt = typical(T), pre = k ? abs(m.mvd[k - 1][d]) : 0,
                  other = d ? abs(m.mvd[k][0]) : 0;
        const U32 e1 = against(&T, c), e4 = k ? against(&m, part[k - 1].y * 4 + part[k - 1].x) : 163,
                  e5 = against(a, c | 3), e6 = against(b, 12 + q.x);
        const U32 nn = level(na + nu), spot = (U32)d << 4 | min(k, 3) << 2;
        auto ask = [&](int step) {
          context(100 + d * 100 + step,
                  {nn << 8 | spot, level(na) << 4 | level(nu), level(nt) << 4 | nn, e1, level(other) << 4 | nn,
                   (U32)m.type << 4 | k, level(pre) << 8 | level(other) << 4 | nn,
                   level(speed[d]) << 4 | level(speed[d] + na), kt << 6 | both, e1 << 8 | level(other), e5 << 8 | e6,
                   e1 << 16 | e4 << 4 | min(k, 3)});
        };
        int v = number(abs(want.mvd[k][d]), 12, 240 + d * 8, 260 + nn * 8, ask);
        if (v > 16000) throw Bad("vector");
        speed[d] = (speed[d] * 3 + v) / 4;
        if (v) {
          auto way = [&](const Macro& x) {
            int t = 0;
            for (int j = 0; j < x.parts; j++) t += x.mvd[j][d];
            return sign(t);
          };
          const U32 size = min(v, 15);
          context(300 + d, {way(A) << 2 | way(U), way(T) << 5 | size, k ? sign(m.mvd[k - 1][d]) : 3,
                            way(A) << 4 | way(U) << 2 | way(T), d ? sign(m.mvd[k][0]) : 3, size, way(UR), e1, e4,
                            e5 << 8 | e6, e1 << 5 | size, e4 << 5 | size});
          if (bit(want.mvd[k][d] < 0, 360 + d, 362 + d, 20 + d)) v = -v;
        }
        m.mvd[k][d] = (S16)v;
      }
      for (int y = q.y; y < q.y + q.h; y++)
        for (int x = q.x; x < q.x + q.w; x++) {
          m.mv[y * 4 + x][0] = (S16)(p[0] + m.mvd[k][0]);
          m.mv[y * 4 + x][1] = (S16)(p[1] + m.mvd[k][1]);
          done |= 1 << (y * 4 + x);
        }
    }
    (void)TR;
    (void)TD;
  }

  void pattern(Macro& m, const Macro& want, const Macro* a, const Macro* b, const Macro& A, const Macro& U,
               const Macro& T, const Macro& TR, const Macro& TD) {
    const U32 km = kind(m);
    int c = 0;
    for (int i = 0; i < 4; i++) {
      const U32 l = i & 1 ? c >> (i - 1) & 1
                    : a   ? A.pattern >> (i + 1) & 1
                          : 2,
                u = i & 2 ? c >> (i - 2) & 1
                    : b   ? U.pattern >> (i + 2) & 1
                          : 2;
      const U32 lu = l << 2 | u, t = T.pattern >> i & 1;
      const int busy = T.y[i * 4].n + T.y[i * 4 + 1].n + T.y[i * 4 + 2].n + T.y[i * 4 + 3].n;
      context(400 + i, {lu, t << 4 | lu, (U32)c, (U32)c << 4 | (T.pattern & 15), km << 4 | lu, level(busy) << 4 | lu,
                        level(motion(m)) << 4 | lu, (U32)T.pattern, (U32)A.pattern << 6 | U.pattern,
                        (U32)(TR.pattern & 15) << 4 | (TD.pattern & 15), (U32)quant, km << 7 | c << 3 | t});
      c |= bit(want.pattern >> i & 1, 370 + i, 374 + i + t * 4, 24 + i) << i;
    }
    const U32 ca = A.pattern >> 4, cu = U.pattern >> 4, ct = T.pattern >> 4, au = ca << 2 | cu;
    int i = 0;
    for (; i < 2; i++) {
      context(410 + i, {au, ct << 4 | au, (U32)c, (U32)c << 2 | ct, km << 4 | au, (U32)quant, ct});
      if (!bit(want.pattern >> 4 > i, 384 + i, 386 + i + ct * 2, 28 + i)) break;
    }
    m.pattern = (U8)(i << 4 | c);
  }

  void numbers(Macro& m, const Macro& want, const Macro* a, const Macro* b, const Macro& T) {
    const bool large = m.large();
    if (large)
      block(m.ydc, want.ydc, 0, 16, a && a->large() ? &a->ydc : nullptr, b && b->large() ? &b->ydc : nullptr, T.ydc, 0,
            0, m);
    for (int i = 0; i < 16; i++) {
      if (!(m.pattern >> (i >> 2) & 1)) continue;
      const int x = blockX(i), y = blockY(i);
      block(m.y[i], want.y[i], large ? 1 : 0, large ? 15 : 16,
            x   ? &m.y[PLACE[y][x - 1]]
            : a ? &a->y[PLACE[y][3]]
                : nullptr,
            y   ? &m.y[PLACE[y - 1][x]]
            : b ? &b->y[PLACE[3][x]]
                : nullptr,
            T.y[i], 1, i, m);
    }
    sum = last = 0;
    if (m.pattern >> 4)
      for (int p = 0; p < 2; p++)
        block(m.cdc[p], want.cdc[p], 0, 4,
              p   ? &m.cdc[0]
              : a ? &a->cdc[0]
                  : nullptr,
              b ? &b->cdc[p] : nullptr, T.cdc[p], 2, p, m);
    if (m.pattern >> 5)
      for (int p = 0; p < 2; p++)
        for (int i = 0; i < 4; i++)
          block(m.cac[p][i], want.cac[p][i], 1, 15,
                i & 1 ? &m.cac[p][i - 1]
                : a   ? &a->cac[p][i + 1]
                      : nullptr,
                i & 2 ? &m.cac[p][i - 2]
                : b   ? &b->cac[p][i + 2]
                      : nullptr,
                T.cac[p][i], 3, p * 4 + i, m);
  }

  void slice(const Slice& s_, const Picture* want) {
    s = s_;
    if (!s.first || (int)now.m.size() != s.total) {
      swap(now.m, before.m);
      now.m.assign(s.total, Macro());
      now.w = before.w = s.w;
      if ((int)before.m.size() != s.total) before.m.assign(s.total, Macro());
    }
    slices++;
    quant = s.quant;
    for (int at = s.first; at < s.first + s.count; at++) {
      if (!((at - s.first) & 63)) {
        if (gStop) throw Stopped();
        while (gPause && !gStop) this_thread::sleep_for(chrono::milliseconds(50));
      }
      macro(at, WRITE ? want->m[at] : empty);
    }
  }
};

// ---- a whole file: the slices go to streams, everything else ("rest") to the general engine ----
struct Segment {  // starts with a picture that needs no other
  U32 units = 0, stream = 0;
};

struct Kept {  // one slice that went to a stream
  size_t at = 0, len = 0;
  Slice s;
  vector<U8> head;  // first byte of the unit and the bits of the slice header
};

struct Film {
  size_t item = 0, size = 0;
  Movie movie;
  vector<Segment> segments;
  vector<vector<Kept>> kept;  // by segment
};

static const int BITS = 18;  // table size of the predictor
static const size_t MEMORY =
    (12ull * 4 << BITS) + (135u << 20);  // for one stream: three pictures of up to 36864 macros
static const U32 STREAMS = 32;

static void putBytes(vector<U8>& o, const vector<U8>& v) {
  putV(o, (U32)v.size());
  o.insert(o.end(), v.begin(), v.end());
}

static vector<U8> getBytes(In& q, const vector<U8>& from) {
  const U32 n = getV(q);
  if (n > from.size() - min(q.p, from.size())) throw Bad("cut short");
  vector<U8> v(from.begin() + q.p, from.begin() + q.p + n);
  q.p += n;
  return v;
}

// description and rest of a film, for the general engine
static vector<U8> describe(const Film& m, const vector<U8>& f) {
  vector<U8> o, gaps, counts, bits, heads;
  size_t p = 0;
  U32 n = 0;
  vector<U8> rest;
  for (auto& g : m.kept)
    for (auto& k : g) {
      putV(gaps, (U32)(k.at - p));
      rest.insert(rest.end(), f.begin() + p, f.begin() + k.at);
      p = k.at + k.len;
      putV(counts, (U32)(k.s.total - k.s.first - k.s.count));
      putV(bits, (U32)k.s.bits);
      heads.insert(heads.end(), k.head.begin(), k.head.end());
      n++;
    }
  rest.insert(rest.end(), f.begin() + p, f.end());
  putV(o, (U32)m.movie.sets.size());
  for (auto& s : m.movie.sets) putBytes(o, s);
  putV(o, (U32)m.segments.size());
  for (size_t i = 0; i < m.segments.size(); i++) {
    putV(o, (U32)m.kept[i].size());
    putV(o, m.segments[i].stream);
  }
  putV(o, n);
  putBytes(o, gaps);
  putBytes(o, counts);
  putBytes(o, bits);
  putBytes(o, heads);
  putBytes(o, rest);
  return o;
}

struct Plan {  // what the unpacker knows about a film before it reads the streams
  Params params;
  vector<Segment> segments;
  struct One {
    U32 gap = 0;
    Slice s;
    vector<U8> head;
  };
  vector<One> units;
  vector<U8> rest;
  vector<vector<U8>> made;  // the finished slices
};

static Plan understandPlan(const vector<U8>& o) {
  Plan p;
  In q{o};
  U32 n = getV(q);
  if (n > 300) throw Bad("sets");
  while (n--) {
    const auto s = getBytes(q, o);
    if (!s.empty()) p.params.add(unescape(s.data(), s.size()));
  }
  n = getV(q);
  if (n > o.size()) throw Bad("segments");
  U64 sum = 0;
  for (U32 i = 0; i < n; i++) {
    Segment g;
    g.units = getV(q);
    g.stream = getV(q);
    sum += g.units;
    p.segments.push_back(g);
  }
  n = getV(q);
  if (n != sum || n > o.size()) throw Bad("slices");
  const auto gaps = getBytes(q, o), counts = getBytes(q, o), bits = getBytes(q, o), heads = getBytes(q, o);
  p.rest = getBytes(q, o);
  In a{gaps}, b{counts}, c{bits};
  size_t at = 0;
  U64 total = 0;
  for (U32 i = 0; i < n; i++) {
    Plan::One u;
    u.gap = getV(a);
    total += u.gap;
    const U32 less = getV(b), k = getV(c), bytes = 1 + (k + 7) / 8;
    if (k > 100000 || bytes > heads.size() - at) throw Bad("header");
    u.head.assign(heads.begin() + at, heads.begin() + at + bytes);
    at += bytes;
    vector<U8> v(u.head.begin() + 1, u.head.end());
    v.push_back(0x80);
    Reader r(v);
    u.s = p.params.header(r, u.head[0] & 31, u.head[0] >> 5 & 3);
    if (u.s.bits != k || less >= (U32)(u.s.total - u.s.first)) throw Bad("header");
    u.s.count = u.s.total - u.s.first - (int)less;
    p.units.push_back(move(u));
  }
  if (total > p.rest.size()) throw Bad("gaps");
  p.made.resize(n);
  return p;
}

static vector<U8> assemble(Plan& p, size_t size) {
  vector<U8> f;
  f.reserve(size);
  size_t at = 0;
  for (size_t i = 0; i < p.units.size(); i++) {
    f.insert(f.end(), p.rest.begin() + at, p.rest.begin() + at + p.units[i].gap);
    at += p.units[i].gap;
    if (f.size() + p.made[i].size() > size) throw Bad("too long");
    f.insert(f.end(), p.made[i].begin(), p.made[i].end());
    vector<U8>().swap(p.made[i]);
  }
  f.insert(f.end(), p.rest.begin() + at, p.rest.end());
  return f;
}
}  // namespace avc
