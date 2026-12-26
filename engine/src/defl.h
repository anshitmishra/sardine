// Takes a deflate stream apart into (contents + small notes) and rebuilds it bit for bit.
// It replays zlib's own decisions; the notes hold only the places where the real compressor decided differently.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <stdexcept>
#include <algorithm>
namespace defl {
using std::vector;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
struct Bad : std::runtime_error {
  using runtime_error::runtime_error;
};

static const int LB[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                           31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258},
                 LE[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const int DB[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                           193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577},
                 DE[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                           6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const int BLO[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
static inline int lsym(int len) {
  int s = 28;
  while (LB[s] > len) s--;
  return s;
}

static inline int dsym(int d) {
  int s = 29;
  while (DB[s] > d) s--;
  return s;
}

struct Tok {
  U16 len, dist;
};  // len 0 = literal
struct Block {
  int type;
  U32 n;
  vector<U8> hdr;
};  // n = tokens (or bytes if stored); hdr = header bits of a dynamic block, one per entry
struct BR {
  const U8* p;
  size_t n, b = 0;
  int bit() {
    if (b >> 3 >= n) throw Bad("truncated");
    int v = p[b >> 3] >> (b & 7) & 1;
    b++;
    return v;
  }
  int bits(int k) {
    int v = 0;
    for (int i = 0; i < k; i++) v |= bit() << i;
    return v;
  }
};

struct BW {
  vector<U8> o;
  int k = 0;
  void bit(int v) {
    if (!k) o.push_back(0);
    o.back() |= v << k;
    k = (k + 1) & 7;
  }
  void bits(int v, int n) {
    for (int i = 0; i < n; i++) bit(v >> i & 1);
  }
};

struct Huff {
  U16 cnt[16], sym[320];
  void make(const U8* len, int n) {
    memset(cnt, 0, sizeof cnt);
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    int left = 1;
    for (int l = 1; l < 16; l++) {
      left = left * 2 - cnt[l];
      if (left < 0) throw Bad("bad code");
    }
    U16 of[16];
    of[1] = 0;
    for (int l = 1; l < 15; l++) of[l + 1] = of[l] + cnt[l];
    for (int i = 0; i < n; i++)
      if (len[i]) sym[of[len[i]]++] = (U16)i;
    cnt[0] = 0;
  }
  int get(BR& r) const {
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l < 16; l++) {
      code |= r.bit();
      int c = cnt[l];
      if (code - c < first) return sym[idx + (code - first)];
      idx += c;
      first = (first + c) << 1;
      code <<= 1;
    }
    throw Bad("bad code");
  }
};

struct Codes {
  U16 c[320];
  void make(const U8* len, int n) {
    int cnt[16] = {}, nx[16] = {};
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    cnt[0] = 0;
    int code = 0;
    for (int l = 1; l < 16; l++) {
      code = (code + cnt[l - 1]) << 1;
      nx[l] = code;
    }
    for (int i = 0; i < n; i++)
      if (len[i]) {
        int v = nx[len[i]]++, r = 0;
        for (int k = 0; k < len[i]; k++) r |= (v >> k & 1) << (len[i] - 1 - k);
        c[i] = (U16)r;
      }
  }
};

static void fixedLens(U8* l, U8* d) {
  for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
  for (int i = 0; i < 32; i++) d[i] = 5;
}

struct Stream {
  vector<U8> raw;
  vector<Tok> tok;
  vector<Block> blk;
  size_t used = 0;
};

// read code lengths from header bits (after the 3 block bits)
static void readHeader(BR& r, U8* l, U8* d) {
  int nl = r.bits(5) + 257, nd = r.bits(5) + 1, nc = r.bits(4) + 4;
  if (nl > 286 || nd > 30) throw Bad("bad header");
  U8 cl[19] = {};
  for (int i = 0; i < nc; i++) cl[BLO[i]] = (U8)r.bits(3);
  Huff h;
  h.make(cl, 19);
  U8 a[320] = {};
  int i = 0;
  while (i < nl + nd) {
    int s = h.get(r);
    if (s < 16)
      a[i++] = (U8)s;
    else {
      int v = 0, k;
      if (s == 16) {
        if (!i) throw Bad("bad header");
        v = a[i - 1];
        k = 3 + r.bits(2);
      } else
        k = s == 17 ? 3 + r.bits(3) : 11 + r.bits(7);
      if (i + k > nl + nd) throw Bad("bad header");
      while (k--) a[i++] = (U8)v;
    }
  }
  if (!a[256]) throw Bad("no end code");
  memset(l, 0, 288);
  memset(d, 0, 32);
  memcpy(l, a, nl);
  memcpy(d, a + nl, nd);
}

static Stream parse(const U8* p, size_t n, size_t maxRaw) {
  Stream s;
  BR r{p, n};
  for (bool last = false; !last;) {
    last = r.bit();
    int ty = r.bits(2);
    Block b;
    b.type = ty;
    b.n = 0;
    if (ty == 3) throw Bad("bad block");
    if (ty == 0) {
      while (r.b & 7)
        if (r.bit()) throw Bad("odd padding");
      int len = r.bits(16), inv = r.bits(16);
      if ((len ^ 65535) != inv) throw Bad("bad stored block");
      size_t at = r.b >> 3;
      if (at + len > n) throw Bad("truncated");
      s.raw.insert(s.raw.end(), p + at, p + at + len);
      r.b += (size_t)len * 8;
      b.n = len;
    } else {
      U8 l[288], d[32];
      if (ty == 1)
        fixedLens(l, d);
      else {
        size_t a = r.b;
        readHeader(r, l, d);
        for (size_t i = a; i < r.b; i++) b.hdr.push_back(p[i >> 3] >> (i & 7) & 1);
      }
      Huff hl, hd;
      hl.make(l, 288);
      hd.make(d, 32);
      for (;;) {
        int c = hl.get(r);
        if (c == 256) break;
        b.n++;
        if (c < 256) {
          s.raw.push_back((U8)c);
          s.tok.push_back({0, 0});
        } else {
          c -= 257;
          if (c > 28) throw Bad("bad length");
          int len = LB[c] + r.bits(LE[c]);
          if (len == 258 && c != 28) throw Bad("unusual length code");
          int q = hd.get(r);
          if (q > 29) throw Bad("bad distance");
          int ds = DB[q] + r.bits(DE[q]);
          if ((size_t)ds > s.raw.size()) throw Bad("distance too far");
          size_t at = s.raw.size() - ds;
          for (int i = 0; i < len; i++) s.raw.push_back(s.raw[at + i]);
          s.tok.push_back({(U16)len, (U16)ds});
        }
        if (s.raw.size() > maxRaw) throw Bad("too large");
      }
    }
    s.blk.push_back(std::move(b));
  }
  while (r.b & 7)
    if (r.bit()) throw Bad("odd padding");
  s.used = r.b >> 3;
  return s;
}

// ---- the Huffman header zlib would write for these token counts ----
struct Tree {
  int freq[573], dad[573], len[573], depth[573], heap[574], hl, hm, mc;
  bool sm(int n, int m) const { return freq[n] < freq[m] || (freq[n] == freq[m] && depth[n] <= depth[m]); }
  void down(int k) {
    int v = heap[k], j = k * 2;
    while (j <= hl) {
      if (j < hl && sm(heap[j + 1], heap[j])) j++;
      if (sm(v, heap[j])) break;
      heap[k] = heap[j];
      k = j;
      j *= 2;
    }
    heap[k] = v;
  }
  void build(const U32* f, int el, int ml) {
    hl = 0;
    hm = 573;
    mc = -1;
    for (int i = 0; i < 573; i++) len[i] = dad[i] = depth[i] = freq[i] = 0;
    for (int n = 0; n < el; n++)
      if ((freq[n] = (int)f[n])) heap[++hl] = mc = n;
    while (hl < 2) {
      int nd = heap[++hl] = mc < 2 ? ++mc : 0;
      freq[nd] = 1;
    }
    for (int n = hl / 2; n >= 1; n--) down(n);
    int nd = el;
    do {
      int n = heap[1];
      heap[1] = heap[hl--];
      down(1);
      int m = heap[1];
      heap[--hm] = n;
      heap[--hm] = m;
      freq[nd] = freq[n] + freq[m];
      depth[nd] = std::max(depth[n], depth[m]) + 1;
      dad[n] = dad[m] = nd;
      heap[1] = nd++;
      down(1);
    } while (hl >= 2);
    heap[--hm] = heap[1];
    int bc[17] = {}, ov = 0, h;
    len[heap[hm]] = 0;
    for (h = hm + 1; h < 573; h++) {
      int n = heap[h], b = len[dad[n]] + 1;
      if (b > ml) {
        b = ml;
        ov++;
      }
      len[n] = b;
      if (n <= mc) bc[b]++;
    }
    if (ov) {
      do {
        int b = ml - 1;
        while (!bc[b]) b--;
        bc[b]--;
        bc[b + 1] += 2;
        bc[ml]--;
        ov -= 2;
      } while (ov > 0);
      for (int b = ml; b; b--) {
        int n = bc[b];
        while (n) {
          int m = heap[--h];
          if (m > mc) continue;
          len[m] = b;
          n--;
        }
      }
    }
    for (int i = 0; i < el; i++)
      if (!freq[i]) len[i] = 0;
  }
};

static void runs(const Tree& t, vector<std::pair<int, int>>& o) {
  int prev = -1, next = t.len[0], c = 0, mx = 7, mn = 4;
  if (!next) {
    mx = 138;
    mn = 3;
  }
  for (int n = 0; n <= t.mc; n++) {
    int cur = next;
    next = n == t.mc ? 0xffff : t.len[n + 1];
    if (++c < mx && cur == next) continue;
    if (c < mn)
      while (c--) o.push_back({cur, 0});
    else if (cur) {
      if (cur != prev) {
        o.push_back({cur, 0});
        c--;
      }
      o.push_back({16, c - 3});
    } else if (c <= 10)
      o.push_back({17, c - 3});
    else
      o.push_back({18, c - 11});
    c = 0;
    prev = cur;
    if (!next) {
      mx = 138;
      mn = 3;
    } else if (cur == next) {
      mx = 6;
      mn = 3;
    } else {
      mx = 7;
      mn = 4;
    }
  }
}

static vector<U8> zlibHeader(const Tok* t, const U8* lit, U32 n) {
  U32 fl[286] = {}, fd[30] = {}, fb[19] = {};
  fl[256] = 1;
  for (U32 i = 0; i < n; i++)
    if (t[i].len) {
      fl[257 + lsym(t[i].len)]++;
      fd[dsym(t[i].dist)]++;
      lit += t[i].len;
    } else
      fl[*lit++]++;
  static thread_local Tree L, D, B;
  L.build(fl, 286, 15);
  D.build(fd, 30, 15);
  vector<std::pair<int, int>> r;
  runs(L, r);
  runs(D, r);
  for (auto& x : r) fb[x.first]++;
  B.build(fb, 19, 7);
  int m = 18;
  while (m >= 3 && !B.len[BLO[m]]) m--;
  BW w;
  vector<U8> o;
  auto P = [&](int v, int k) {
    for (int i = 0; i < k; i++) o.push_back(v >> i & 1);
  };
  P(L.mc - 256, 5);
  P(D.mc, 5);
  P(m - 3, 4);
  for (int i = 0; i <= m; i++) P(B.len[BLO[i]], 3);
  U8 bl[19];
  for (int i = 0; i < 19; i++) bl[i] = (U8)B.len[i];
  Codes c;
  c.make(bl, 19);
  for (auto& x : r) {
    P(c.c[x.first], bl[x.first]);
    if (x.first == 16)
      P(x.second, 2);
    else if (x.first == 17)
      P(x.second, 3);
    else if (x.first == 18)
      P(x.second, 7);
  }
  return o;
}

// ---- zlib's match search, replayed ----
struct Par {
  U8 level = 6, mem = 8;
};

static const int CF[10][4] = {{0, 0, 0, 0},         {4, 4, 8, 4},        {4, 5, 16, 8},     {4, 6, 32, 32},
                              {4, 4, 16, 16},       {8, 16, 32, 32},     {8, 16, 128, 128}, {8, 32, 128, 256},
                              {32, 128, 258, 1024}, {32, 258, 258, 4096}};  // good, lazy, nice, chain
struct Sim {
  const U8* b;
  int n;
  int good, lazy, nice, chain;
  bool slow;
  int sh, mask;
  vector<int> head, prev;
  int ins = 0;
  int cp = -1;
  Tok cm{};  // cp/cm: match already found for the next position while looking ahead
  Sim(const U8* b_, size_t n_, Par p) : b(b_), n((int)n_) {
    const int* c = CF[p.level];
    good = c[0];
    lazy = c[1];
    nice = c[2];
    chain = c[3];
    slow = p.level > 3;
    int hb = p.mem + 7;
    mask = (1 << hb) - 1;
    sh = (hb + 2) / 3;
    head.assign((size_t)1 << hb, -1);
    prev.assign(32768, -1);
  }
  int hash(int i) const { return ((((b[i] << sh) ^ b[i + 1]) << sh) ^ b[i + 2]) & mask; }
  void upto(int i) {
    for (; ins < i; ins++)
      if (ins + 2 < n) {
        int h = hash(ins);
        prev[ins & 32767] = head[h];
        head[h] = ins;
      }
  }
  void skip(int i) { ins = std::max(ins, i); }  // fast levels do not index long matches
  Tok find(int i, int best) {
    if (i + 2 >= n) return {0, 0};
    int c = head[hash(i)], lim = std::max(0, i - 32506), ch = best >= good && slow ? chain >> 2 : chain,
        mx = std::min(258, n - i), nc = std::min(nice, mx);
    int bd = 0;
    if (best >= mx) return {0, 0};
    while (c >= lim && c >= 0 && ch-- > 0) {
      if (c < i) {
        if (b[c + best] == b[i + best] && b[c] == b[i] && b[c + 1] == b[i + 1]) {
          int l = 0;
          while (l < mx && b[c + l] == b[i + l]) l++;
          if (l > best) {
            best = l;
            bd = i - c;
            if (l >= nc) break;
          }
        }
      }
      int q = prev[c & 32767];
      if (q >= c) break;
      c = q;
    }
    return bd && best >= 3 ? Tok{(U16)best, (U16)bd} : Tok{0, 0};
  }
  Tok guess(int i) {
    upto(i);
    Tok m = cp == i ? cm : find(i, 2);
    cp = -1;
    if (slow && m.len == 3 && m.dist > 4096) m = {0, 0};
    if (!slow || !m.len) return m;
    if (m.len < lazy && i + 1 < n) {
      upto(i + 1);
      Tok k = find(i + 1, m.len);
      if (k.len > m.len) {
        cp = i + 1;
        cm = k;
        return {0, 0};
      }
    }
    return m;
  }
  void take(int i, Tok t) {
    int l = t.len ? t.len : 1;
    if (!slow && t.len) {
      upto(i + 1);
      if (t.len > lazy) skip(i + l);
    }
    if (t.len) cp = -1;
  }
};

static void pv(vector<U8>& o, U32 v) {
  while (v > 127) {
    o.push_back((U8)(v | 128));
    v >>= 7;
  }
  o.push_back((U8)v);
}

struct Rd {
  const vector<U8>& z;
  size_t p = 0;
  U8 get() {
    if (p >= z.size()) throw Bad("notes end early");
    return z[p++];
  }
  U32 v() {
    U32 x = 0;
    for (int s = 0; s < 35; s += 7) {
      U8 c = get();
      x |= (U32)(c & 127) << s;
      if (c < 128) return x;
    }
    throw Bad("bad number");
  }
};

// token positions skip stored blocks; seg = list of (start in raw, tokens) handled through the block list
static size_t differ(const Stream& s, Par p, size_t cap, vector<U8>* o) {
  Sim m(s.raw.data(), s.raw.size(), p);
  size_t miss = 0, t = 0;
  int i = 0;
  U32 run = 0;
  for (auto& b : s.blk) {
    if (!b.type) {
      i += b.n;
      m.cp = -1;
      continue;
    }
    for (U32 k = 0; k < b.n; k++, t++) {
      if (t >= cap) return miss;
      Tok g = m.guess(i), a = s.tok[t];
      if (g.len == a.len && g.dist == a.dist)
        run++;
      else {
        miss++;
        if (o) {
          pv(*o, run);
          if (!a.len)
            pv(*o, 0);
          else {
            pv(*o, a.len - 2);
            if (g.len && g.dist == a.dist)
              pv(*o, 0);
            else
              pv(*o, a.dist);
          }
        }
        run = 0;
      }
      m.take(i, a);
      i += a.len ? a.len : 1;
    }
  }
  if (o) pv(*o, run);
  return miss;
}

static vector<U8> notes(const Stream& s) {
  Par best;
  size_t bm = ~(size_t)0;
  for (int l : {6, 9, 1, 5, 7, 8, 4, 3, 2})
    for (int mm : {8, 9}) {
      Par p;
      p.level = (U8)l;
      p.mem = (U8)mm;
      size_t d = differ(s, p, 6000, nullptr);
      if (d < bm) {
        bm = d;
        best = p;
      }
      if (!bm) break;
    }
  vector<U8> o;
  o.push_back(best.level | best.mem << 4);
  pv(o, (U32)s.blk.size());
  size_t t = 0, at = 0;
  const U32 def = (1u << (best.mem + 6)) - 1;
  for (size_t k = 0; k < s.blk.size(); k++) {
    auto& b = s.blk[k];
    bool dn = b.n == def || (k + 1 == s.blk.size() && b.n < def && b.type);
    vector<U8> h;
    if (b.type == 2) h = zlibHeader(s.tok.data() + t, s.raw.data() + at, b.n);
    bool same = b.type != 2 || h == b.hdr;
    o.push_back((U8)(b.type | (same ? 0 : 4) | (dn ? 8 : 0)));
    if (!dn) pv(o, b.n);
    if (!same) {
      pv(o, (U32)b.hdr.size());
      for (size_t i = 0; i < b.hdr.size(); i += 8) {
        int v = 0;
        for (size_t j = i; j < i + 8 && j < b.hdr.size(); j++) v |= b.hdr[j] << (j - i);
        o.push_back((U8)v);
      }
    }
    if (!b.type)
      at += b.n;
    else
      for (U32 j = 0; j < b.n; j++, t++) at += s.tok[t].len ? s.tok[t].len : 1;
  }
  differ(s, best, ~(size_t)0, &o);
  return o;
}

static vector<U8> rebuild(const vector<U8>& raw, const vector<U8>& note) {
  Rd r{note};
  int c = r.get();
  Par p;
  p.level = c & 15;
  p.mem = (U8)(c >> 4);
  if (p.level < 1 || p.level > 9 || p.mem < 8 || p.mem > 9) throw Bad("bad notes");
  U32 nb = r.v();
  if (nb > 1u << 24) throw Bad("bad notes");
  struct B {
    int type;
    U32 n;
    bool dn, own;
    vector<U8> h;
  };
  vector<B> bl;
  for (U32 k = 0; k < nb; k++) {
    int f = r.get();
    B b;
    b.type = f & 3;
    b.own = f & 4;
    b.dn = f & 8;
    if (b.type == 3) throw Bad("bad notes");
    b.n = b.dn ? (1u << (p.mem + 6)) - 1 : r.v();
    if (b.own) {
      U32 q = r.v();
      if (q > 4000) throw Bad("bad notes");
      for (U32 i = 0; i < q; i += 8) {
        int v = r.get();
        for (U32 j = i; j < i + 8 && j < q; j++) b.h.push_back(v >> (j - i) & 1);
      }
    }
    bl.push_back(std::move(b));
  }
  Sim m(raw.data(), raw.size(), p);
  BW w;
  size_t at = 0, n = raw.size();
  U32 run = r.v();
  vector<Tok> t;
  for (U32 k = 0; k < nb; k++) {
    auto& b = bl[k];
    w.bit(k + 1 == nb);
    w.bits(b.type, 2);
    if (!b.type) {
      while (w.k) w.bit(0);
      if (at + b.n > n || b.n > 65535) throw Bad("bad notes");
      w.bits(b.n, 16);
      w.bits(b.n ^ 65535, 16);
      w.o.insert(w.o.end(), raw.begin() + at, raw.begin() + at + b.n);
      at += b.n;
      m.cp = -1;
      continue;
    }
    t.clear();
    size_t a0 = at;
    for (U32 j = 0; j < b.n; j++) {
      if (at >= n) {
        if (b.dn) break;
        throw Bad("bad notes");
      }
      Tok g = m.guess((int)at), a = g;
      if (run)
        run--;
      else {
        U32 l = r.v();
        if (!l)
          a = {0, 0};
        else {
          if (l > 256) throw Bad("bad notes");
          a.len = (U16)(l + 2);
          if (a.len > 258) throw Bad("bad notes");
          U32 d = r.v();
          if (d)
            a.dist = (U16)d;
          else
            a.dist = g.dist;
          if (!a.dist || a.dist > at || d > 32768) throw Bad("bad notes");
        }
        run = r.v();
      }
      if (at + (a.len ? a.len : 1) > n) throw Bad("bad notes");
      m.take((int)at, a);
      t.push_back(a);
      at += a.len ? a.len : 1;
    }
    U8 l[288], d[32];
    if (b.type == 1)
      fixedLens(l, d);
    else {
      vector<U8> h = b.own ? b.h : zlibHeader(t.data(), raw.data() + a0, (U32)t.size());
      BW hw;
      for (U8 x : h) {
        hw.bit(x);
        w.bit(x);
      }
      BR hr{hw.o.data(), hw.o.size()};
      readHeader(hr, l, d);
    }
    Codes cl, cd;
    cl.make(l, 288);
    cd.make(d, 32);
    size_t q = a0;
    auto need = [](int x) {
      if (!x) throw Bad("bad notes");
      return x;
    };
    for (auto& a : t)
      if (!a.len) {
        int s = raw[q++];
        w.bits(cl.c[s], need(l[s]));
      } else {
        int s = lsym(a.len);
        w.bits(cl.c[257 + s], need(l[257 + s]));
        w.bits(a.len - LB[s], LE[s]);
        int e = dsym(a.dist);
        w.bits(cd.c[e], need(d[e]));
        w.bits(a.dist - DB[e], DE[e]);
        q += a.len;
      }
    w.bits(cl.c[256], need(l[256]));
  }
  if (at != n) throw Bad("bad notes");
  return w.o;
}
}  // namespace defl
