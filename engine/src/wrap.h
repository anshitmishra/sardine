// Finds deflate data inside a file (gzip, zip, zlib, PNG), takes it out, and puts it back exactly. If anything does not
// come back exactly, the file is left alone.
#pragma once
#include "defl.h"
namespace wrapx {
using namespace defl;
struct Part {
  U32 pos;
  U8 kind;
  vector<U8> meta, raw, note;
  U32 stride = 0;
  U8 bpp = 0;
};  // pos: place in the remaining file; kind 0 zip, 1 gzip, 2 zlib, 3 PNG
struct Un {
  vector<U8> rest;
  vector<Part> part;
};

static U32 crcT[256];
static void initCrc() {
  for (U32 i = 0; i < 256; i++) {
    U32 c = i;
    for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
    crcT[i] = c;
  }
}

static U32 crc(const U8* p, size_t n, U32 c = 0) {
  c = ~c;
  for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 255] ^ c >> 8;
  return ~c;
}

static U32 adler(const vector<U8>& d) {
  U32 a = 1, b = 0;
  for (size_t i = 0; i < d.size();) {
    size_t e = std::min(d.size(), i + 4000);
    for (; i < e; i++) {
      a += d[i];
      b += a;
    }
    a %= 65521;
    b %= 65521;
  }
  return b << 16 | a;
}

static U32 le4(const U8* p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (U32)p[3] << 24;
}

static U32 be4(const U8* p) {
  return (U32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static void ple(vector<U8>& o, U32 v) {
  for (int k = 0; k < 4; k++) o.push_back((U8)(v >> 8 * k));
}

static void pbe(vector<U8>& o, U32 v) {
  for (int k = 3; k >= 0; k--) o.push_back((U8)(v >> 8 * k));
}

static const size_t MAXRAW = (size_t)64 << 20;
static bool take(const U8* p, size_t n, Part& t, size_t& used, size_t grow) {
  try {
    Stream s = parse(p, n, std::min(MAXRAW, n * std::min<size_t>(grow, 1040) + 1000));
    if (s.raw.size() > s.used * grow + 1000) return false;
    if (s.raw.size() < 48 || s.used < 24) return false;
    t.note = notes(s);
    if (t.note.size() > s.used / 8 + 16) return false;
    if (rebuild(s.raw, t.note) != vector<U8>(p, p + s.used)) return false;
    used = s.used;
    t.raw = std::move(s.raw);
    return true;
  } catch (const Bad&) {
    return false;
  }
}

static vector<U8> putBack(const Part& t) {
  vector<U8> z = rebuild(t.raw, t.note), o;
  if (t.kind == 0) return z;
  if (t.kind == 1) {
    ple(z, crc(t.raw.data(), t.raw.size()));
    ple(z, (U32)t.raw.size());
    return z;
  }
  if (t.kind == 2) {
    pbe(z, adler(t.raw));
    return z;
  }
  Rd r{t.meta};
  vector<U8> d;
  d.push_back(r.get());
  d.push_back(r.get());
  d.insert(d.end(), z.begin(), z.end());
  pbe(d, adler(t.raw));
  U32 n = r.v(), len = 0;
  size_t at = 0;
  for (U32 k = 0; k < n; k++) {
    U32 l = r.v();
    if (l) len = l - 1;
    if (k + 1 == n) len = (U32)(d.size() - at);
    if (at + len > d.size()) throw Bad("bad picture notes");
    pbe(o, len);
    size_t a = o.size();
    o.insert(o.end(), {'I', 'D', 'A', 'T'});
    o.insert(o.end(), d.begin() + at, d.begin() + at + len);
    pbe(o, crc(&o[a], len + 4));
    at += len;
  }
  if (at != d.size()) throw Bad("bad picture notes");
  return o;
}

static vector<U8> join(const Un& u) {
  vector<U8> o;
  size_t at = 0;
  for (auto& t : u.part) {
    if (t.pos < at || t.pos > u.rest.size()) throw Bad("bad position");
    o.insert(o.end(), u.rest.begin() + at, u.rest.begin() + t.pos);
    at = t.pos;
    auto z = putBack(t);
    o.insert(o.end(), z.begin(), z.end());
  }
  o.insert(o.end(), u.rest.begin() + at, u.rest.end());
  return o;
}

// length of one picture row, from the picture's own header; 0 if it does not fit the contents
static void rows(const vector<U8>& rest, Part& t) {
  for (size_t k = rest.size(); k-- > 4;)
    if (k + 17 <= rest.size() && !memcmp(&rest[k], "IHDR", 4)) {
      U32 w = be4(&rest[k + 4]), h = be4(&rest[k + 8]);
      int bd = rest[k + 12], ct = rest[k + 13], il = rest[k + 16];
      static const int CH[7] = {1, 0, 3, 1, 2, 0, 4};
      if (il || ct > 6 || !CH[ct] || w > 1u << 24 || h > 1u << 24) return;
      uint64_t s = 1 + ((uint64_t)w * bd * CH[ct] + 7) / 8;
      if (s * h == t.raw.size() && s < 1u << 24) {
        t.stride = (U32)s;
        t.bpp = (U8)std::max(1, bd * CH[ct] / 8);
      }
      return;
    }
}

static Un split(const vector<U8>& f, size_t grow) {
  Un u;
  const U8* d = f.data();
  size_t n = f.size(), i = 0;
  auto keep = [&](size_t e) {
    u.rest.insert(u.rest.end(), f.begin() + i, f.begin() + e);
    i = e;
  };
  while (i < n) {
    Part t;
    size_t used = 0;
    const U8* p = d + i;
    size_t m = n - i;
    if (m > 40 && p[0] == 0x1f && p[1] == 0x8b && p[2] == 8 && !(p[3] & 0xe0)) {
      size_t h = 10;
      if (p[3] & 4) h += 2 + (p[10] | p[11] << 8);
      for (int b : {8, 16})
        if (p[3] & b) {
          while (h < m && p[h]) h++;
          h++;
        }
      if (p[3] & 2) h += 2;
      if (h < m && take(p + h, m - h, t, used, grow) && h + used + 8 <= m &&
          le4(p + h + used) == crc(t.raw.data(), t.raw.size()) && le4(p + h + used + 4) == (U32)t.raw.size()) {
        keep(i + h);
        t.kind = 1;
        t.pos = (U32)u.rest.size();
        i += used + 8;
        u.part.push_back(std::move(t));
        continue;
      }
    } else if (m > 50 && p[0] == 'P' && p[1] == 'K' && p[2] == 3 && p[3] == 4 && p[8] == 8 && p[9] == 0) {
      size_t h = 30 + (p[26] | p[27] << 8) + (size_t)(p[28] | p[29] << 8);
      if (h < m && take(p + h, m - h, t, used, grow)) {
        keep(i + h);
        t.kind = 0;
        t.pos = (U32)u.rest.size();
        i += used;
        u.part.push_back(std::move(t));
        continue;
      }
    } else if (m > 60 && !memcmp(p + 4, "IDAT", 4) && i >= 8) {
      vector<U8> z;
      vector<U32> ls;
      size_t a = i;
      while (a + 12 <= n && !memcmp(d + a + 4, "IDAT", 4)) {
        U32 l = be4(d + a);
        if (a + 12 + (size_t)l > n || be4(d + a + 8 + l) != crc(d + a + 4, l + 4)) break;
        z.insert(z.end(), d + a + 8, d + a + 8 + l);
        ls.push_back(l);
        a += 12 + (size_t)l;
      }
      if (z.size() > 60 && (z[0] & 15) == 8 && take(z.data() + 2, z.size() - 2, t, used, grow) &&
          used + 6 == z.size() && be4(&z[z.size() - 4]) == adler(t.raw)) {
        t.kind = 3;
        t.meta = {z[0], z[1]};
        pv(t.meta, (U32)ls.size());
        U32 pr = ~0u;
        for (size_t k = 0; k < ls.size(); k++) {
          bool last = k + 1 == ls.size();
          pv(t.meta, ls[k] == pr || last ? 0 : ls[k] + 1);
          pr = ls[k];
        }
        rows(u.rest, t);
        t.pos = (U32)u.rest.size();
        i = a;
        u.part.push_back(std::move(t));
        continue;
      }
    } else if (m > 30 && (p[0] & 15) == 8 && p[0] >> 4 <= 7 && !(p[1] & 32) && !((p[0] << 8 | p[1]) % 31) &&
               take(p + 2, m - 2, t, used, grow) && used + 6 <= m && be4(p + 2 + used) == adler(t.raw)) {
      keep(i + 2);
      t.kind = 2;
      t.pos = (U32)u.rest.size();
      i += used + 4;
      u.part.push_back(std::move(t));
      continue;
    }
    u.rest.push_back(f[i++]);
  }
  if (!u.part.empty()) {
    bool ok = false;
    try {
      ok = join(u) == f;
    } catch (const Bad&) {
    }
    if (!ok) {
      u.part.clear();
      u.rest = f;
    }
  }
  return u;
}
}  // namespace wrapx
