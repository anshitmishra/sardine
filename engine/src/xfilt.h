// Program filter for x86/x64: turns distances into addresses, so the same target always looks the same. Code sections
// only; the header is never changed, so the way back finds the same sections.
#pragma once
struct Sec {
  size_t a, e;
  uint32_t va;
};

struct Prog {
  bool ok = false, x64 = false;
  vector<Sec> s;
};

static Prog program(const vector<U8>& f) {
  Prog r;
  const size_t n = f.size();
  if (n < 256) return r;
  auto l2 = [&](size_t a) -> U32 { return a + 2 <= n ? f[a] | f[a + 1] << 8 : 0; };
  auto l4 = [&](size_t a) -> U32 { return a + 4 <= n ? l2(a) | l2(a + 2) << 16 : 0; };
  size_t hdr = 0;
  if (f[0] == 'M' && f[1] == 'Z') {
    size_t p = l4(60);
    if (p > n - 200 || memcmp(&f[p], "PE\0\0", 4)) return r;
    U32 m = l2(p + 4), ns = l2(p + 6), os = l2(p + 20);
    if ((m != 0x14c && m != 0x8664) || ns > 96) return r;
    if (l4(p + 24 + (l2(p + 24) == 0x10b ? 96 : 112) + 112)) return r; /* .NET */
    size_t t = p + 24 + os;
    hdr = t + 40 * (size_t)ns;
    if (hdr > n) return r;
    r.x64 = m == 0x8664;
    for (U32 k = 0; k < ns; k++) {
      size_t q = t + 40 * k;
      if (l4(q + 36) & 0x20000000) r.s.push_back({l4(q + 20), (size_t)l4(q + 20) + l4(q + 16), l4(q + 12)});
    }
  } else if (!memcmp(&f[0],
                     "\x7f"
                     "ELF",
                     4) &&
             f[5] == 1) {
    U32 m = l2(18);
    if (m != 3 && m != 62) return r;
    r.x64 = m == 62;
    bool c6 = f[4] == 2;
    size_t po = c6 ? l4(32) : l4(28);
    U32 es = l2(c6 ? 54 : 42), en = l2(c6 ? 56 : 44);
    if (en > 64 || es < 32 || po > n) return r;
    hdr = po + (size_t)es * en;
    if (hdr > n) return r;
    for (U32 k = 0; k < en; k++) {
      size_t q = po + es * k;
      if (l4(q) == 1 && (l4(c6 ? q + 4 : q + 24) & 1)) {
        size_t o = l4(c6 ? q + 8 : q + 4), z = l4(c6 ? q + 32 : q + 16);
        r.s.push_back({o, o + z, l4(c6 ? q + 16 : q + 8)});
      }
    }
  } else
    return r;
  size_t last = hdr;
  for (auto& s : r.s) {
    if (s.a > n) s.a = n;
    s.e = min(s.e, n);
    if (s.a < last) {
      s.va += (U32)(last - s.a);
      s.a = last;
    }
    if (s.e < s.a) s.e = s.a;
    last = s.e;
  }
  r.ok = !r.s.empty();
  return r;
}

static void filterSec(U8* b, size_t n, U32 va, bool x64, bool enc) {
  static const auto OK = [] {
    array<bool, 256> o{};
    for (int c : {0x03, 0x2B, 0x33, 0x23, 0x0B, 0x3B, 0x39, 0x63, 0x85, 0x88, 0x89, 0x8A,
                  0x8B, 0x8D, 0xFF, 0x80, 0x81, 0x83, 0xC6, 0xC7, 0x38, 0x3A, 0x01, 0x29})
      o[c] = true;
    return o;
  }();
  if (n < 8) return;
  const size_t e = n - 7;
  auto go = [&](size_t i) {
    int at;
    if ((b[i] & 0xFE) == 0xE8)
      at = 1;
    else if (x64 && (b[i + 1] & 0xC7) == 5 && (OK[b[i]] || (i && b[i - 1] == 0x0F)))
      at = 2;
    else
      return;
    U8* p = b + i + at;
    if (p[3] != 0 && p[3] != 255) return;
    U32 v = p[0] | p[1] << 8 | p[2] << 16 | (U32)(p[3] & 1) << 24, d = va + (U32)i + at + 4;
    v = (enc ? v + d : v - d) & 0x1ffffff;
    p[0] = (U8)v;
    p[1] = (U8)(v >> 8);
    p[2] = (U8)(v >> 16);
    p[3] = v >> 24 ? 255 : 0;
  };
  // back to front one way, front to back the other: at each place both sides see the same bytes
  if (enc)
    for (size_t i = e; i--;) go(i);
  else
    for (size_t i = 0; i < e; i++) go(i);
}

static bool filterProgram(vector<U8>& f, bool enc) {
  Prog p = program(f);
  if (!p.ok) return false;
  for (auto& s : p.s) filterSec(f.data() + s.a, s.e - s.a, s.va, p.x64, enc);
  return true;
}
