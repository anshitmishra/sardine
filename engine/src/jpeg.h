// JPEG photos: undo the Huffman coding, predict the numbers inside from the blocks around them, and rebuild the file
// byte for byte. A photo whose rebuilt copy differs in a single byte is not treated as a JPEG at all.
#pragma once
#include "coder.h"

namespace jpg {
struct Bad : runtime_error {
  using runtime_error::runtime_error;
};

static const U8 ZIG[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                           41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                           30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static const size_t MAX_NUMBERS = 100u << 20;  // of 2 bytes each

struct Huffman {
  bool set = false;
  int maxCode[17], offset[17];
  U8 symbol[256];
  U16 code[256];
  U8 length[256];
};

struct Component {
  int id = 0, h = 1, v = 1, table = 0;
  int w = 0, ht = 0;   // blocks that hold picture
  int bw = 0, bh = 0;  // blocks with the filling at the edges
  vector<S16> c;       // 64 numbers per block, in rows
  S16* block(int x, int y) { return &c[((size_t)y * bw + x) * 64]; }
};

struct Scan {
  vector<int> comp, dc, ac;
  int from = 0, to = 63, high = 0, low = 0;
};

// ---- the file structure; the same code reads a whole file and the shortened one without picture data ----
struct Photo {
  int W = 0, H = 0, hm = 1, vm = 1, restart = 0;
  bool progressive = false;
  U16 q[4][64] = {};
  Huffman dc[4], ac[4];
  vector<Component> comp;
  vector<U8> pad;  // one per scan: the bits that fill the last byte are 0 or 1

  static void readHuffman(const U8* d, size_t a, size_t e, Photo& P) {
    while (a < e) {
      if (a + 17 > e) throw Bad("huffman");
      const int t = d[a++];
      if ((t & 15) > 3 || (t >> 4) > 1) throw Bad("huffman");
      Huffman& h = (t >> 4 ? P.ac : P.dc)[t & 3];
      h = Huffman();
      h.set = true;
      int k = 0, code = 0, count[17];
      for (int i = 1; i <= 16; i++) count[i] = d[a++];
      size_t total = 0;
      for (int i = 1; i <= 16; i++) total += count[i];
      if (total > 256 || a + total > e) throw Bad("huffman");
      memset(h.length, 0, sizeof h.length);
      for (int i = 1; i <= 16; i++) {
        h.offset[i] = k - code;
        for (int j = 0; j < count[i]; j++) {
          const U8 s = d[a + k];
          h.symbol[k++] = s;
          h.code[s] = (U16)code++;
          h.length[s] = (U8)i;
        }
        if (code > 1 << i) throw Bad("huffman");
        h.maxCode[i] = count[i] ? code - 1 : -1;
        code <<= 1;
      }
      a += total;
    }
  }

  void frame(const U8* d, size_t a, size_t e) {
    if (!comp.empty() || a + 6 > e || d[a] != 8) throw Bad("frame");
    H = d[a + 1] << 8 | d[a + 2];
    W = d[a + 3] << 8 | d[a + 4];
    const int n = d[a + 5];
    if (!W || !H || n < 1 || n > 4 || a + 6 + 3 * n > e) throw Bad("frame");
    comp.resize(n);
    for (int i = 0; i < n; i++) {
      Component& c = comp[i];
      c.id = d[a + 6 + 3 * i];
      c.h = d[a + 7 + 3 * i] >> 4;
      c.v = d[a + 7 + 3 * i] & 15;
      c.table = d[a + 8 + 3 * i];
      if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4 || c.table > 3) throw Bad("frame");
      hm = max(hm, c.h);
      vm = max(vm, c.v);
    }
    size_t all = 0;
    for (auto& c : comp) {
      c.w = ((W * c.h + hm - 1) / hm + 7) / 8;
      c.ht = ((H * c.v + vm - 1) / vm + 7) / 8;
      c.bw = mcuW() * c.h;
      c.bh = mcuH() * c.v;
      all += (size_t)c.bw * c.bh * 64;
    }
    if (all > MAX_NUMBERS) throw Bad("too large");
    for (auto& c : comp) c.c.assign((size_t)c.bw * c.bh * 64, 0);
  }
  int mcuW() const { return (W + 8 * hm - 1) / (8 * hm); }
  int mcuH() const { return (H + 8 * vm - 1) / (8 * vm); }

  Scan scan(const U8* d, size_t a, size_t e) const {
    Scan s;
    if (comp.empty() || a >= e) throw Bad("scan");
    const int n = d[a++];
    if (n < 1 || n > (int)comp.size() || a + 2 * n + 3 > e) throw Bad("scan");
    for (int i = 0; i < n; i++, a += 2) {
      int k = 0;
      while (k < (int)comp.size() && comp[k].id != d[a]) k++;
      if (k == (int)comp.size() || (d[a + 1] >> 4) > 3 || (d[a + 1] & 15) > 3) throw Bad("scan");
      for (int j : s.comp)
        if (j == k) throw Bad("scan");
      s.comp.push_back(k);
      s.dc.push_back(d[a + 1] >> 4);
      s.ac.push_back(d[a + 1] & 15);
    }
    s.from = d[a];
    s.to = d[a + 1];
    s.high = d[a + 2] >> 4;
    s.low = d[a + 2] & 15;
    if (!progressive) {
      s.from = s.high = s.low = 0;
      s.to = 63;
    } else if (s.to > 63 || s.from > s.to || (!s.from && s.to) || (s.from && n > 1) || s.low > 13 ||
               (s.high && s.high != s.low + 1))
      throw Bad("scan");
    return s;
  }

  // calls block(position in the scan, component, numbers) for every block in file order, and mark(n) at each restart
  template <class B, class R>
  void walk(const Scan& s, B block, R mark) {
    const bool one = s.comp.size() == 1;
    const int mw = one ? comp[s.comp[0]].w : mcuW(), mh = one ? comp[s.comp[0]].ht : mcuH();
    int left = restart, n = 0;
    for (int y = 0; y < mh; y++) {
      if (gStop) throw Stopped();
      for (int x = 0; x < mw; x++) {
        if (restart && !left) {
          mark(n++ & 7);
          left = restart;
        }
        left--;
        if (one) {
          block(0, comp[s.comp[0]], comp[s.comp[0]].block(x, y));
          continue;
        }
        for (int i = 0; i < (int)s.comp.size(); i++) {
          Component& c = comp[s.comp[i]];
          for (int v = 0; v < c.v; v++)
            for (int u = 0; u < c.h; u++) block(i, c, c.block(x * c.h + u, y * c.v + v));
        }
      }
    }
  }

  // Steps through the markers of d. Everything that is not picture data goes to other(from, to); at the start of
  // picture data, picture(scan, position) handles it and returns where the next marker is.
  template <class O, class S>
  void markers(const vector<U8>& d, O other, S picture) {
    if (d.size() < 4 || d[0] != 0xFF || d[1] != 0xD8) throw Bad("no JPEG");
    size_t p = 2, from = 0;
    int scans = 0;
    while (true) {
      if (p + 4 > d.size()) {
        if (p + 2 <= d.size() && d[p] == 0xFF && d[p + 1] == 0xD9) break;
        throw Bad("cut short");
      }
      if (d[p] != 0xFF) throw Bad("marker");
      const int m = d[p + 1];
      if (m == 0xFF) {
        p++;
        continue;
      }
      if (m == 0xD9) break;
      if (m < 0xC0 || (m >= 0xD0 && m <= 0xD8)) throw Bad("marker");
      const size_t a = p + 4, e = p + 2 + (size_t)(d[p + 2] << 8 | d[p + 3]);
      if (e < a || e > d.size()) throw Bad("marker");
      if (m == 0xDB) {
        for (size_t b = a; b < e;) {
          const int t = d[b++], wide = t >> 4;
          if ((t & 15) > 3 || wide > 1 || b + (64 << wide) > e) throw Bad("table");
          for (int i = 0; i < 64; i++, b += 1 + wide) q[t & 3][ZIG[i]] = (U16)(wide ? d[b] << 8 | d[b + 1] : d[b]);
        }
      } else if (m == 0xC4)
        readHuffman(d.data(), a, e, *this);
      else if (m == 0xDD) {
        if (e < a + 2) throw Bad("restart");
        restart = d[a] << 8 | d[a + 1];
      } else if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
        progressive = m == 0xC2;
        frame(d.data(), a, e);
      } else if (m > 0xC2 && m <= 0xCF)
        throw Bad("kind");
      else if (m == 0xDA) {
        if (++scans > 100) throw Bad("too many scans");
        const Scan s = scan(d.data(), a, e);
        other(from, e);
        p = from = picture(s, e);
        continue;
      }
      p = e;
    }
    other(from, d.size());
    if (!scans) throw Bad("no picture");
  }
};

// ---- reading picture data ----
struct BitReader {
  const vector<U8>& d;
  size_t p;
  U32 buf = 0;
  int n = 0;
  int last = -1;  // value of the filling bits seen until now, -1 = none
  int bit() {
    if (!n) {
      if (p >= d.size()) throw Bad("cut short");
      buf = d[p++];
      if (buf == 0xFF) {
        if (p >= d.size() || d[p]) throw Bad("early marker");
        p++;
      }
      n = 8;
    }
    return buf >> --n & 1;
  }
  int bits(int k) {
    int v = 0;
    while (k--) v = v * 2 + bit();
    return v;
  }
  int number(int k) {
    if (!k) return 0;
    const int v = bits(k);
    return v < 1 << (k - 1) ? v - (1 << k) + 1 : v;
  }
  int symbol(const Huffman& h) {
    int c = 0;
    for (int l = 1; l <= 16; l++) {
      c = c * 2 + bit();
      if (h.maxCode[l] >= 0 && c <= h.maxCode[l]) return h.symbol[(c + h.offset[l]) & 255];
    }
    throw Bad("code");
  }
  void fill() {
    while (n) {
      const int b = bit();
      if (last >= 0 && b != last) throw Bad("filling");
      last = b;
    }
  }
};

static void need(const Photo& P, const Scan& s) {
  for (size_t i = 0; i < s.comp.size(); i++) {
    if (!s.from && !s.high && !P.dc[s.dc[i]].set) throw Bad("no table");
    if (s.to && !P.ac[s.ac[i]].set) throw Bad("no table");
  }
}

static size_t readScan(Photo& P, const Scan& s, const vector<U8>& d, size_t at) {
  need(P, s);
  BitReader r{d, at};
  int dc[4] = {}, eob = 0;
  auto put = [](S16& x, int v) {
    if (v < -32767 || v > 32767) throw Bad("range");
    x = (S16)v;
  };
  auto block = [&](int i, Component&, S16* b) {
    const Huffman& ha = P.ac[s.ac[i]];
    if (!P.progressive) {
      dc[i] += r.number(r.symbol(P.dc[s.dc[i]]) & 15);
      put(b[0], dc[i]);
      for (int k = 1; k < 64;) {
        const int t = r.symbol(ha), n = t & 15;
        if (!n) {
          if (t >> 4 != 15) {
            if (t) throw Bad("symbol");
            break;
          }
          k += 16;
          continue;
        }
        k += t >> 4;
        if (k > 63) throw Bad("run");
        b[ZIG[k++]] = (S16)r.number(n);
      }
      return;
    }
    if (!s.from) {
      if (s.high) {
        if (r.bit()) b[0] = (S16)(b[0] | 1 << s.low);
      } else {
        dc[i] += r.number(r.symbol(P.dc[s.dc[i]]) & 15);
        put(b[0], dc[i] * (1 << s.low));
      }
      return;
    }
    if (!s.high) {
      if (eob) {
        eob--;
        return;
      }
      for (int k = s.from; k <= s.to;) {
        const int t = r.symbol(ha), run = t >> 4, n = t & 15;
        if (!n) {
          if (run < 15) {
            eob = (1 << run) - 1 + r.bits(run);
            break;
          }
          k += 16;
          continue;
        }
        k += run;
        if (k > s.to) throw Bad("run");
        put(b[ZIG[k++]], r.number(n) * (1 << s.low));
      }
      return;
    }
    const int one = 1 << s.low;
    int k = s.from;
    auto refine = [&](S16& x) {
      if (r.bit()) put(x, x > 0 ? x + one : x - one);
    };
    if (!eob)
      for (; k <= s.to; k++) {
        const int t = r.symbol(ha), n = t & 15;
        int run = t >> 4, v = 0;
        if (n > 1) throw Bad("symbol");
        if (n)
          v = r.bit() ? one : -one;
        else if (run < 15) {
          eob = (1 << run) + r.bits(run);
          break;
        }
        for (; k <= s.to; k++) {
          S16& x = b[ZIG[k]];
          if (x)
            refine(x);
          else if (!run--) {
            if (v) x = (S16)v;
            break;
          }
        }
      }
    if (eob) {
      for (; k <= s.to; k++)
        if (b[ZIG[k]]) refine(b[ZIG[k]]);
      eob--;
    }
  };
  P.walk(s, block, [&](int n) {
    if (eob) throw Bad("run over a restart");
    r.fill();
    if (r.p + 2 > d.size() || d[r.p] != 0xFF || d[r.p + 1] != 0xD0 + n) throw Bad("restart");
    r.p += 2;
    memset(dc, 0, sizeof dc);
  });
  if (eob) throw Bad("run past the end");
  r.fill();
  P.pad.push_back(r.last == 0 ? 0 : 1);
  return r.p;
}

// ---- writing picture data, in the way nearly all programs do ----
struct BitWriter {
  vector<U8>& o;
  U64 buf = 0;
  int n = 0;
  void bits(U32 v, int k) {
    buf = buf << k | (v & ((1u << k) - 1));
    n += k;
    while (n >= 8) {
      const U8 b = (U8)(buf >> (n - 8));
      o.push_back(b);
      if (b == 0xFF) o.push_back(0);
      n -= 8;
    }
  }
  void symbol(const Huffman& h, int s) {
    if (!h.length[s]) throw Bad("symbol without a code");
    bits(h.code[s], h.length[s]);
  }
  void number(int v, int k) { bits((U32)(v < 0 ? v + (1 << k) - 1 : v), k); }
  void fill(int pad) {
    if (n) bits(pad ? 0xFF : 0, 8 - n);
  }
};

static inline int width(int a) {
  int n = 0;
  while (a >> n) n++;
  return n;
}

static void writeScan(Photo& P, const Scan& s, int pad, vector<U8>& o, size_t limit) {
  need(P, s);
  BitWriter w{o};
  int dc[4] = {};
  U32 eob = 0;
  vector<U8> kept, now;  // correction bits waiting for the end of a run of empty blocks
  auto flushRun = [&] {
    if (!eob) return;
    const Huffman& ha = P.ac[s.ac[0]];
    const int k = width((int)eob) - 1;
    w.symbol(ha, k << 4);
    if (k) w.bits(eob, k);
    eob = 0;
    for (U8 b : kept) w.bits(b, 1);
    kept.clear();
  };
  auto block = [&](int i, Component&, S16* b) {
    if (o.size() > limit) throw Bad("too long");
    const Huffman& ha = P.ac[s.ac[i]];
    if (!s.from && !s.high) {
      const int v = b[0] >> s.low, n = width(abs(v - dc[i]));
      if (n > 15) throw Bad("range");
      w.symbol(P.dc[s.dc[i]], n);
      if (n) w.number(v - dc[i], n);
      dc[i] = v;
      if (P.progressive) return;
    } else if (!s.from) {
      w.bits((U32)(b[0] >> s.low), 1);
      return;
    }
    int run = 0;
    if (!s.high) {
      for (int k = max(1, s.from); k <= s.to; k++) {
        const int x = b[ZIG[k]], a = abs(x) >> s.low;
        if (!a) {
          run++;
          continue;
        }
        flushRun();
        for (; run > 15; run -= 16) w.symbol(ha, 0xF0);
        const int n = width(a);
        if (n > 15) throw Bad("range");
        w.symbol(ha, run << 4 | n);
        w.number(x < 0 ? -a : a, n);
        run = 0;
      }
      if (run) {
        if (!P.progressive)
          w.symbol(ha, 0);
        else if (++eob == 0x7FFF)
          flushRun();
      }
      return;
    }
    int lastNew = 0;
    for (int k = s.from; k <= s.to; k++)
      if (abs(b[ZIG[k]]) >> s.low == 1) lastNew = k;
    now.clear();
    auto flushNow = [&] {
      for (U8 x : now) w.bits(x, 1);
      now.clear();
    };
    for (int k = s.from; k <= s.to; k++) {
      const int x = b[ZIG[k]], a = abs(x) >> s.low;
      if (!a) {
        run++;
        continue;
      }
      while (run > 15 && k <= lastNew) {
        flushRun();
        w.symbol(ha, 0xF0);
        run -= 16;
        flushNow();
      }
      if (a > 1) {
        now.push_back((U8)(a & 1));
        continue;
      }
      flushRun();
      w.symbol(ha, run << 4 | 1);
      w.bits(x > 0, 1);
      flushNow();
      run = 0;
    }
    if (run || !now.empty()) {
      eob++;
      kept.insert(kept.end(), now.begin(), now.end());
      if (eob == 0x7FFF || kept.size() > 937) flushRun();
    }
  };
  P.walk(s, block, [&](int n) {
    flushRun();
    w.fill(pad);
    o.push_back(0xFF);
    o.push_back((U8)(0xD0 + n));
    memset(dc, 0, sizeof dc);
  });
  flushRun();
  w.fill(pad);
}

// a file becomes its numbers plus everything else ("head"); false if it cannot be rebuilt exactly
static bool open(const vector<U8>& f, Photo& P, vector<U8>& head) {
  if (f.size() < 200 || f[0] != 0xFF || f[1] != 0xD8 || f[2] != 0xFF) return false;
  try {
    head.clear();
    P.markers(
        f, [&](size_t a, size_t b) { head.insert(head.end(), f.begin() + a, f.begin() + b); },
        [&](const Scan& s, size_t at) { return readScan(P, s, f, at); });
    return true;
  } catch (const Bad&) {
    return false;
  }
}

// the frame size is needed before the numbers can be read
static void openHead(const vector<U8>& head, Photo& P) {
  P.markers(
      head, [](size_t, size_t) {}, [](const Scan&, size_t at) { return at; });
}

static vector<U8> rebuild(const vector<U8>& head, const vector<U8>& pad, vector<Component>& comp, size_t size) {
  vector<U8> o;
  o.reserve(size + 64);
  Photo P;
  size_t n = 0;
  auto swapIn = [&] {
    for (size_t i = 0; i < P.comp.size(); i++) P.comp[i].c.swap(comp[i].c);
  };
  bool in = false;
  P.markers(
      head,
      [&](size_t a, size_t b) {
        if (o.size() + (b - a) > size) throw Bad("too long");
        o.insert(o.end(), head.begin() + a, head.begin() + b);
      },
      [&](const Scan& s, size_t at) {
        if (!in) {
          if (P.comp.size() != comp.size()) throw Bad("frame");
          for (size_t i = 0; i < comp.size(); i++)
            if (P.comp[i].c.size() != comp[i].c.size()) throw Bad("frame");
          swapIn();
          in = true;
        }
        if (n >= pad.size()) throw Bad("scan");
        writeScan(P, s, pad[n++], o, size);
        return at;
      });
  swapIn();
  return o;
}

// ---- the predictor: whole numbers only, so that every computer gets the same result ----
static const int WAVE[8][8] = {
    {2896, 2896, 2896, 2896, 2896, 2896, 2896, 2896},     {4017, 3406, 2276, 799, -799, -2276, -3406, -4017},
    {3784, 1567, -1567, -3784, -3784, -1567, 1567, 3784}, {3406, -799, -4017, -2276, 2276, 4017, 799, -3406},
    {2896, -2896, -2896, 2896, 2896, -2896, -2896, 2896}, {2276, -4017, 799, 3406, -3406, -799, 4017, -2276},
    {1567, -3784, 3784, -1567, -1567, 3784, -3784, 1567}, {799, -2276, 3406, -4017, 4017, -3406, 2276, -799}};

// the inside of a block first, then its first row and column: those are easier to predict once the inside is known
static const U8 INSIDE[64] = {0,  9,  10, 17, 18, 11, 25, 26, 19, 12, 33, 34, 27, 20, 13, 41, 42, 35, 28, 21, 14, 49,
                              50, 43, 36, 29, 22, 15, 57, 58, 51, 44, 37, 30, 23, 59, 52, 45, 38, 31, 60, 53, 46, 39,
                              61, 54, 47, 62, 55, 63, 1,  8,  2,  16, 3,  24, 4,  32, 5,  40, 6,  48, 7,  56};
static const U8* const ORDER = INSIDE;

static inline int level(int v) {  // 0..14, finer for small values
  static const U8 T[] = {0, 1, 2, 3, 4, 5, 5,  6,  6,  7,  7,  7,  8,  8,  8, 8,
                         9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 10, 10, 10, 10, 10};
  return v < 31 ? T[v] : v <= 45 ? 11 : v <= 70 ? 12 : v <= 120 ? 13 : 14;
}

struct Model {
  static const int N = 12, INPUTS = 2 * N, SETS = 1024, LIMIT = 255;
  struct Slot {
    U16 p, n;
  };
  int bits;
  vector<Slot> t;
  U8* base;  // weights, 32-byte aligned
  vector<U8> room;
  S32 *w1, *w2, *a = nullptr, *b = nullptr;
  vector<U16> sse;
  alignas(32) S32 x[INPUTS];
  U32 h[N];
  Slot* s[N];
  int pa = 0, pb = 0, pf = 0, at = 0;
  int rate[1024];
  Model(int bits_) : bits(bits_), t((size_t)N << bits_, Slot{32768, 0}), room((size_t)SETS * INPUTS * 8 + 64) {
    base = (U8*)(((size_t)room.data() + 31) & ~(size_t)31);
    w1 = (S32*)base;
    w2 = w1 + (size_t)SETS * INPUTS;
    for (size_t i = 0; i < (size_t)SETS * INPUTS; i++) w1[i] = w2[i] = i % INPUTS < N ? 65536 * 28 / 150 : 0;
    for (int i = 0; i < 1024; i++) rate[i] = 65536 * 10 / (i * 10 + 14);
    sse.resize(1024 * 33);
    for (size_t i = 0; i < sse.size(); i++) sse[i] = (U16)min(65535, squash(((int)(i % 33) - 16) * 128));
  }
  static int dot(const S32* w, const S32* x) {
    const __m256i *p = (const __m256i*)w, *q = (const __m256i*)x;
    __m256i m = _mm256_setzero_si256();
    for (int i = 0; i < INPUTS / 8; i++) m = _mm256_add_epi32(m, _mm256_srai_epi32(_mm256_mullo_epi32(p[i], q[i]), 6));
    __m128i v = _mm_add_epi32(_mm256_castsi256_si128(m), _mm256_extracti128_si256(m, 1));
    v = _mm_add_epi32(v, _mm_shuffle_epi32(v, 78));
    v = _mm_add_epi32(v, _mm_shuffle_epi32(v, 177));
    return clampst(_mm_cvtsi128_si32(v) >> 10);
  }
  static void learn(S32* w, const S32* x, int e) {  // weights stay within +-8, so that no product can overflow
    const __m256i k = _mm256_set1_epi32(e * 3 / 8), half = _mm256_set1_epi32(32768), top = _mm256_set1_epi32(524287);
    for (int i = 0; i < INPUTS / 8; i++) {
      __m256i* p = (__m256i*)w + i;
      const __m256i d = _mm256_srai_epi32(
          _mm256_add_epi32(_mm256_mullo_epi32(k, _mm256_load_si256((const __m256i*)x + i)), half), 16);
      *p = _mm256_max_epi32(_mm256_min_epi32(_mm256_add_epi32(*p, d), top),
                            _mm256_sub_epi32(_mm256_setzero_si256(), top));
    }
  }
  int predict(int set1, int set2, int c) {
    a = w1 + (size_t)set1 * INPUTS;
    b = w2 + (size_t)set2 * INPUTS;
    for (int i = 0; i < N; i++) {
      s[i] = &t[((size_t)i << bits) + ((h[i] * 0x9E3779B1u) >> (32 - bits))];
      _mm_prefetch((const char*)s[i], _MM_HINT_T0);
    }
    for (int i = 0; i < N; i++) {
      const int p = s[i]->p, n = s[i]->n, z = STR[p >> 4];
      x[i] = n > 2 ? z : z >> 1;
      x[N + i] = n ? (p - 32768) >> 5 : 0;
    }
    const int su = dot(a, x), sv = dot(b, x), m = (su + sv) >> 1;
    pa = squash(su);
    pb = squash(sv);
    const int q = m + 2048, k = q >> 7, f = q & 127;
    at = c * 33 + k;
    const int r = (sse[at] * (128 - f) + sse[at + 1] * f) >> 7;
    if (f > 63) at++;
    pf = (squash(m) + r + 1) >> 1;
    return pf = min(65535 - 32, max(32, pf));
  }
  void update(int y) {
    learn(a, x, (y << 16) - pa);
    learn(b, x, (y << 16) - pb);
    for (int i = 0; i < N; i++) {
      Slot& c = *s[i];
      c.p = (U16)min(65472, max(64, c.p + (((y << 16) - y - c.p) * rate[c.n] >> 16)));
      if (c.n < LIMIT) c.n++;
    }
    sse[at] = (U16)(sse[at] + (((y << 16) - y - sse[at]) >> 7));
  }
};

// arithmetic coder, both directions behind one function
template <bool WRITE>
struct Bits {
  Model& m;
  vector<U8>* o = nullptr;
  const U8* z = nullptr;
  size_t n = 0, ip = 0;
  U32 lo = 0, hi = ~0u, v = 0;
  Bits(Model& m_, vector<U8>& out) : m(m_), o(&out) {}
  Bits(Model& m_, const U8* in, size_t len) : m(m_), z(in), n(len) {
    for (int i = 0; i < 4; i++) v = v << 8 | next();
  }
  U32 next() { return ip < n ? z[ip++] : 0; }
  int bit(int y, int set1, int set2, int c) {
    const U32 mid = split(lo, hi, (U32)m.predict(set1, set2, c));
    if (!WRITE) y = v <= mid;
    if (y)
      hi = mid;
    else
      lo = mid + 1;
    m.update(y);
    while (!((lo ^ hi) >> 24)) {
      if (WRITE)
        o->push_back((U8)(hi >> 24));
      else
        v = v << 8 | next();
      lo <<= 8;
      hi = hi << 8 | 255;
    }
    return y;
  }
  void end() {
    if (WRITE)
      for (int i = 0; i < 4; i++) o->push_back((U8)(lo >> (24 - 8 * i)));
  }
};

template <bool WRITE>
struct Numbers {
  Bits<WRITE>& B;
  Model& m;
  size_t perRow = 0;  // for the progress display
  Numbers(Bits<WRITE>& b) : B(b), m(b.m) {}

  void photo(Photo& P) {
    for (int i = 0; i < (int)P.comp.size(); i++) plane(P, i);
  }

  void plane(Photo& P, int ci) {
    static const S16 NONE[64] = {};
    Component& c = P.comp[ci];
    const U16* q = P.q[c.table];
    const int cc = ci ? 1 : 0;
    vector<U8> count((size_t)c.bw * c.bh);
    for (int y = 0; y < c.bh; y++) {
      if (gStop) throw Stopped();
      while (gPause && !gStop) this_thread::sleep_for(chrono::milliseconds(50));
      gDone += perRow;
      for (int x = 0; x < c.bw; x++) {
        const size_t at = (size_t)y * c.bw + x;
        S16* b = c.block(x, y);
        const S16 *up = y ? c.block(x, y - 1) : NONE, *left = x ? c.block(x - 1, y) : NONE,
                  *diag = x && y ? c.block(x - 1, y - 1) : NONE,
                  *right = y && x + 1 < c.bw ? c.block(x + 1, y - 1) : NONE, *other = NONE,
                  *up2 = y > 1 ? c.block(x, y - 2) : up, *left2 = x > 1 ? c.block(x - 2, y) : left;
        if (ci) {
          Component& o = P.comp[ci - 1];
          other = o.block(min(o.bw - 1, x * o.bw / c.bw), min(o.bh - 1, y * o.bh / c.bh));
        }
        block(b, up, left, diag, right, other, up2, left2, q, cc, x, y, count, at, c.bw);
      }
    }
  }

  // expected value of an edge number: the picture should continue across the border
  static int across(const S16* n, const S16* c, const U16* q, int z, bool above) {
    int64_t s = 0;
    for (int i = 0; i < 8; i++) {
      const int k = above ? i * 8 + (z & 7) : (z & ~7) + i;
      s += (int64_t)n[k] * q[k] * WAVE[i][7] - (int64_t)c[k] * q[k] * WAVE[i][0];
    }
    return (int)(s * 4 / (2896 * (int64_t)max<int>(1, q[z])));  // in quarters
  }

  void block(S16* b, const S16* up, const S16* left, const S16* diag, const S16* right, const S16* other,
             const S16* up2, const S16* left2, const U16* q, int cc, int x, int y, vector<U8>& count, size_t at,
             int bw) {
    U32* h = m.h;
    const int cu = y   ? count[at - bw]
                   : x ? count[at - 1]
                       : 10,
              cl = x ? count[at - 1] : cu, cd = x && y ? count[at - bw - 1] : (cu + cl) / 2,
              cr = y && x + 1 < bw ? count[at - bw + 1] : cu,
              c2 = (y > 1 ? count[at - 2 * bw] : cu) + (x > 1 ? count[at - 2] : cl);
    int co = 0, n = 0;
    for (int i = 1; i < 64; i++) co += other[i] != 0;
    if (WRITE)
      for (int i = 1; i < 64; i++) n += b[i] != 0;
    // how many numbers are not zero
    int node = 1;
    for (int i = 5; i >= 0; i--) {
      const U32 z = (U32)node << 1 | cc;
      h[0] = z | (cu + cl) / 2 << 8;
      h[1] = z | level(cu) << 8 | level(cl) << 12 | 1 << 24;
      h[2] = z | level(co) << 8 | level((cu + cl) / 2) << 12 | 2 << 24;
      h[3] = z | cu << 8 | 3 << 24;
      h[4] = z | cl << 8 | 4 << 24;
      h[5] = z | 5 << 24;
      h[6] = z | level(cd) << 8 | level((cu + cl) / 2) << 12 | 6 << 24;
      h[7] = z | co << 8 | 7 << 24;
      h[8] = z | cu << 8 | level(cl) << 14 | 32 << 24;
      h[9] = z | cl << 8 | level(cu) << 14 | 33 << 24;
      h[10] = z | level(cr) << 8 | level(cu) << 12 | level(cl) << 16 | 34 << 24;
      h[11] = z | level(c2) << 8 | level(cu + cl) << 12 | 35 << 24;
      node = node * 2 + B.bit(n >> i & 1, 900 + min(node, 63), 900 + i, 1000 + i);
    }
    n = node & 63;
    count[at] = (U8)n;
    alignas(32) S16 c[64] = {};  // what has been coded until now; the predictions look only at this copy
    int todo = n, zeros = 0;
    for (int k = 1; k < 64 && todo; k++) {
      const int z = ORDER[k], u = z & 7, v = z >> 3, w = q[z] ? q[z] : 1;
      const int nearby = (abs(up[z]) * 13 + abs(left[z]) * 13 + abs(diag[z]) * 3 + abs(right[z]) * 3 + 8) / 16;
      int in = 0;
      if (u) in += abs(c[z - 1]) * q[z - 1];
      if (v) in += abs(c[z - 8]) * q[z - 8];
      if (u && v) in += abs(c[z - 9]) * q[z - 9];
      if (u > 1) in += abs(c[z - 2]) * q[z - 2] / 2;
      if (v > 1) in += abs(c[z - 16]) * q[z - 16] / 2;
      in = in * 2 / w;
      const bool edge = !u || !v;
      const int e4 = !v && y ? across(up, c, q, z, true) : !u && x ? across(left, c, q, z, false) : 0;
      const int e = (e4 + (e4 < 0 ? -2 : 2)) / 4, ea = min(40, abs(e)), eq = min(63, abs(e4));
      const int lo = level(abs(other[z])), ln = level(nearby), li = level(in), lf = min(todo, 20);
      const int au = min(15, abs(up[z])), al = min(15, abs(left[z]));
      const U32 kk = (U32)k << 1 | cc;
      const int wide = 2 * (abs(up[z]) + abs(left[z])) + abs(up2[z]) + abs(left2[z]) + abs(diag[z]) + abs(right[z]);
      const int bu = u ? level(abs(c[z - 1]) * q[z - 1] * 2 / w) : 15,
                bv = v ? level(abs(c[z - 8]) * q[z - 8] * 2 / w) : 15;
      const int same = level(abs(up[z] + left[z])), beyond = level(abs(up2[z]) + abs(left2[z]));
      auto ask = [&](int bit, int nd) {
        const U32 g = (U32)nd << 7 | kk;
        h[0] = g | ln << 13 | min(lf, 7) << 17 | 8u << 24;
        h[1] = g | li << 13 | lf << 17 | 9u << 24;
        h[2] = (edge ? g | ea << 13 : g | ln << 13 | li << 17 | 1 << 21) | 10u << 24;
        h[3] = g | lo << 13 | ln << 17 | 11u << 24;
        h[4] = (U32)nd << 7 | cc | lf << 13 | level(63 - k) << 18 | 12u << 24;
        h[5] = g | au << 13 | al << 17 | 13u << 24;
        h[6] = g | level(nearby + in / 2) << 13 | level(cu + cl) << 17 | 14u << 24;
        h[7] = (edge ? g | ea << 13 | ln << 19 : g | level((nearby * 2 + in) / 3) << 13 | (level(co) >> 1) << 17) |
               15u << 24;
        h[8] = g | bu << 13 | bv << 17 | 36u << 24;
        h[9] = g | (wide < 24 ? wide : 24 + level(wide / 8)) << 13 | 37u << 24;
        h[10] = (edge ? g | eq << 13 : g | same << 13 | beyond << 17) | 38u << 24;
        h[11] = g | min(zeros, 15) << 13 | min(todo, 31) << 17 | 39u << 24;
        return B.bit(bit, kk * 4 + min(nd, 3), min(nd, 7) * 64 + min(ln, 7) * 8 + (edge ? min(ea, 7) : min(li, 7)),
                     min(nd, 15) * 16 + (edge ? min(ea, 15) : ln));
      };
      int val = b[z], a = abs(val);
      if (!ask(a > 0, 0)) {
        zeros++;
        continue;
      }
      todo--;
      zeros = 0;
      int g = 1;
      while (g < 14 && ask(a > g, g)) g++;
      if (g == 14) {  // rare large values: length, then bits
        const int r = a - 14 + 1;
        int len = 0;
        while (len < 15 && ask(r >> (len + 1) != 0, 15 + min(len, 12))) len++;
        int rr = 1;
        for (int i = len - 1; i >= 0; i--) rr = rr * 2 + ask(r >> i & 1, 30 + i);
        g = rr - 1 + 14;
      }
      const int se = (e > 0) - (e < 0) + 1, su = (up[z] > 0) - (up[z] < 0) + 1, sl = (left[z] > 0) - (left[z] < 0) + 1,
                so = (other[z] > 0) - (other[z] < 0) + 1;
      h[0] = kk | se << 7 | min(15, ea) << 9 | 16u << 24;
      h[1] = kk | su << 7 | sl << 9 | 17u << 24;
      h[2] = kk | so << 7 | 18u << 24;
      h[3] = kk | (e4 < 0) << 7 | eq << 8 | 19u << 24;
      h[4] = kk | se << 7 | min(15, ea) << 9 | min(g, 7) << 13 | 20u << 24;
      h[5] = kk | so << 7 | su << 9 | 21u << 24;
      h[6] = kk | se << 7 | su << 9 | sl << 11 | 22u << 24;
      h[7] = (U32)cc | se << 7 | min(15, ea) << 9 | min(g, 7) << 13 | 23u << 24;
      const int s1 = u ? (c[z - 1] > 0) - (c[z - 1] < 0) + 1 : 3, s2 = v ? (c[z - 8] > 0) - (c[z - 8] < 0) + 1 : 3;
      h[8] = kk | s1 << 7 | s2 << 9 | 40u << 24;
      h[9] = kk | s1 << 7 | s2 << 9 | su << 11 | sl << 13 | 41u << 24;
      h[10] = kk | (max(-15, min(15, up[z] + left[z])) + 15) << 7 | 42u << 24;
      h[11] = kk | su << 7 | ((up2[z] > 0) - (up2[z] < 0) + 1) << 9 | so << 11 | 43u << 24;
      const int neg = B.bit(val < 0, 960 + (edge ? min(ea, 15) : 16 + cc), 700 + k, 512 + (edge ? min(ea, 15) : 16));
      c[z] = (S16)(neg ? -g : g);
    }
    if (!WRITE && todo) throw Bad("numbers");
    if (!WRITE) memcpy(b + 1, c + 1, 63 * sizeof(S16));
    average(b, up, left, q, cc, x, y, n, cu, cl, co);
  }

  // where the borders of the finished block and its neighbour meet
  static int64_t border(const S16* n, const S16* b, const U16* q, bool above) {
    int64_t sum = 0;
    for (int f = 0; f < 8; f++) {
      int64_t nearby = 0, mine = 0;
      for (int g = 0; g < 8; g++) {
        const int k = above ? g * 8 + f : f * 8 + g;
        nearby += (int64_t)n[k] * q[k] * WAVE[g][7];
        if (k) mine += (int64_t)b[k] * q[k] * WAVE[g][0];
      }
      if (!f) sum = (nearby - mine) * 8;  // the other waves add up to nothing along the border
    }
    return sum;
  }

  void average(S16* b, const S16* up, const S16* left, const U16* q, int cc, int x, int y, int n, int cu, int cl,
               int co) {
    const int64_t unit = (int64_t)8 * 2896 * max<int>(1, q[0]);
    int est[2] = {}, k = 0;
    if (y) est[k++] = (int)(border(up, b, q, true) / unit);
    if (x) est[k++] = (int)(border(left, b, q, false) / unit);
    const int guess = k == 2 ? (est[0] + est[1]) / 2 : k ? est[0] : 0, un = k == 2 ? level(abs(est[0] - est[1])) : 15;
    U32* h = m.h;
    const int r = WRITE ? b[0] - guess : 0, a = abs(r);
    auto ask = [&](int bit, int nd) {
      const U32 g = (U32)nd << 1 | cc;
      h[0] = g | un << 8 | 24u << 24;
      h[1] = g | level(n) << 8 | 25u << 24;
      h[2] = g | un << 8 | level(n) << 12 | 26u << 24;
      h[3] = g | 27u << 24;
      h[4] = g | level(cu) << 8 | level(n) << 12 | 28u << 24;
      h[5] = g | un << 8 | level(co) << 12 | 29u << 24;
      h[6] = g | level(cl) << 8 | level(n) << 12 | 30u << 24;
      h[7] = g | level(cu + cl) << 8 | un << 12 | 31u << 24;
      h[8] = g | (k == 2 ? est[0] > est[1] : 2) << 8 | un << 10 | 44u << 24;
      h[9] = g | level(abs(guess - (y ? up[0] : x ? left[0] : 0))) << 8 | un << 12 | 45u << 24;
      h[10] = g | level(abs(b[1]) + abs(b[8])) << 8 | un << 12 | 46u << 24;
      h[11] = g | min(63, n) << 8 | 47u << 24;
      return B.bit(bit, 800 + min(nd, 63), 800 + un, 600 + min(nd, 63));
    };
    int len = 0;
    while (len < 17 && ask(a >> len != 0, len)) len++;
    int v = len ? 1 : 0;
    for (int i = len - 2; i >= 0; i--) v = v * 2 + ask(a >> i & 1, 20 + min(i, 7) + (i == len - 2 ? 8 : 0));
    const int neg = v ? ask(r < 0, 50) : 0;
    if (!WRITE) {
      const int d = guess + (neg ? -v : v);
      if (d < -32767 || d > 32767) throw Bad("range");
      b[0] = (S16)d;
    }
  }
};
}  // namespace jpg
