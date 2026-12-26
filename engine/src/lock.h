// Password protection: scrypt turns the password into a key, ChaCha20-Poly1305 encrypts and protects every 64 KB piece.
// Standard constructions (RFC 7914, RFC 8439); tests/lock.cpp checks them against the published examples.
#pragma once
#include "plat.h"
#ifdef _WIN32
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#endif
namespace lockx {
static inline U32 rl(U32 v, int n) {
  return v << n | v >> (32 - n);
}

static inline U32 g4(const U8* p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (U32)p[3] << 24;
}

static inline void s4(U8* p, U32 v) {
  for (int i = 0; i < 4; i++) p[i] = (U8)(v >> 8 * i);
}

static void wipe(void* p, size_t n) {
  volatile U8* q = (volatile U8*)p;
  while (n--) *q++ = 0;
}

static void randomBytes(U8* p, size_t n) {
#ifdef _WIN32
  if (BCryptGenRandom(nullptr, p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
    throw runtime_error("the system gives no random numbers");
#else
  FILE* f = fopen("/dev/urandom", "rb");
  bool ok = f && fread(p, 1, n, f) == n;
  if (f) fclose(f);
  if (!ok) throw runtime_error("the system gives no random numbers");
#endif
}

struct Sha {
  U32 h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  U8 b[64];
  size_t n = 0;
  U64 all = 0;
  void block(const U8* p) {
    static const U32 K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    U32 w[64];
    for (int i = 0; i < 16; i++) w[i] = (U32)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    auto rr = [](U32 v, int k) { return v >> k | v << (32 - k); };
    for (int i = 16; i < 64; i++)
      w[i] = w[i - 16] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
             (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ w[i - 2] >> 10);
    U32 v[8];
    memcpy(v, h, 32);
    for (int i = 0; i < 64; i++) {
      U32 a = v[7] + (rr(v[4], 6) ^ rr(v[4], 11) ^ rr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i],
          c = (rr(v[0], 2) ^ rr(v[0], 13) ^ rr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      for (int q = 7; q; q--) v[q] = v[q - 1];
      v[4] += a;
      v[0] = a + c;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
  }
  void add(const U8* p, size_t k) {
    all += k;
    while (k--) {
      b[n++] = *p++;
      if (n == 64) {
        block(b);
        n = 0;
      }
    }
  }
  void end(U8* o) {
    U64 bits = all * 8;
    U8 x = 0x80;
    add(&x, 1);
    x = 0;
    while (n != 56) add(&x, 1);
    U8 l[8];
    for (int i = 0; i < 8; i++) l[i] = (U8)(bits >> (56 - 8 * i));
    add(l, 8);
    for (int i = 0; i < 32; i++) o[i] = (U8)(h[i / 4] >> (24 - 8 * (i & 3)));
  }
};

struct Hmac {
  Sha in, out;
  Hmac(const U8* k, size_t n) {
    U8 b[64] = {}, x[64];
    if (n > 64) {
      Sha s;
      s.add(k, n);
      s.end(b);
    } else if (n)
      memcpy(b, k, n);
    for (int i = 0; i < 64; i++) x[i] = b[i] ^ 0x36;
    in.add(x, 64);
    for (int i = 0; i < 64; i++) x[i] = b[i] ^ 0x5c;
    out.add(x, 64);
  }
  void of(const U8* a, size_t an, U32 i, U8* o) const {
    Sha s = in, t = out;
    s.add(a, an);
    U8 e[4] = {(U8)(i >> 24), (U8)(i >> 16), (U8)(i >> 8), (U8)i};
    s.add(e, 4);
    U8 m[32];
    s.end(m);
    t.add(m, 32);
    t.end(o);
  }
};

static void pbkdf1(const string& pw, const U8* salt, size_t sn, U8* o, size_t on) {
  Hmac h((const U8*)pw.data(), pw.size());
  for (U32 i = 1; on; i++) {
    U8 t[32];
    h.of(salt, sn, i, t);
    size_t k = min<size_t>(32, on);
    memcpy(o, t, k);
    o += k;
    on -= k;
  }
}  // one round, as scrypt needs it

static void salsa8(U32* B) {
  U32 x[16];
  memcpy(x, B, 64);
  for (int i = 0; i < 4; i++) {
    auto q = [&](int a, int b, int c, int d) {
      x[b] ^= rl(x[a] + x[d], 7);
      x[c] ^= rl(x[b] + x[a], 9);
      x[d] ^= rl(x[c] + x[b], 13);
      x[a] ^= rl(x[d] + x[c], 18);
    };
    q(0, 4, 8, 12);
    q(5, 9, 13, 1);
    q(10, 14, 2, 6);
    q(15, 3, 7, 11);
    q(0, 1, 2, 3);
    q(5, 6, 7, 4);
    q(10, 11, 8, 9);
    q(15, 12, 13, 14);
  }
  for (int i = 0; i < 16; i++) B[i] += x[i];
}

static void blockMix(const U32* B, U32* Y, int r) {
  U32 X[16];
  memcpy(X, B + (2 * r - 1) * 16, 64);
  for (int i = 0; i < 2 * r; i++) {
    for (int j = 0; j < 16; j++) X[j] ^= B[i * 16 + j];
    salsa8(X);
    memcpy(Y + (i / 2 + (i & 1) * r) * 16, X, 64);
  }
}

static void scrypt(const string& pw, const U8* salt, size_t sn, int logN, int r, int p, U8* o, size_t on) {
  const size_t N = (size_t)1 << logN, w = 32 * r;
  vector<U8> B(128 * r * p);
  pbkdf1(pw, salt, sn, B.data(), B.size());
  const size_t bytes = N * w * 4;
  U32* V = (U32*)pagesAlloc(bytes);
  vector<U32> X(w), Y(w);
  for (int q = 0; q < p; q++) {
    U8* b = &B[128 * r * q];
    for (size_t i = 0; i < w; i++) X[i] = g4(b + i * 4);
    for (size_t i = 0; i < N; i++) {
      memcpy(V + i * w, X.data(), w * 4);
      blockMix(X.data(), Y.data(), r);
      X.swap(Y);
    }
    for (size_t i = 0; i < N; i++) {
      const U32* v = V + (X[(2 * r - 1) * 16] & (N - 1)) * w;
      for (size_t k = 0; k < w; k++) X[k] ^= v[k];
      blockMix(X.data(), Y.data(), r);
      X.swap(Y);
    }
    for (size_t i = 0; i < w; i++) s4(b + i * 4, X[i]);
  }
  pagesFree(V, bytes);
  pbkdf1(pw, B.data(), B.size(), o, on);
}

static void chachaBlock(const U8* key, U32 ctr, const U8* nonce, U8* o) {
  U32 s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574}, x[16];
  for (int i = 0; i < 8; i++) s[4 + i] = g4(key + 4 * i);
  s[12] = ctr;
  for (int i = 0; i < 3; i++) s[13 + i] = g4(nonce + 4 * i);
  memcpy(x, s, 64);
  for (int i = 0; i < 10; i++) {
    auto q = [&](int a, int b, int c, int d) {
      x[a] += x[b];
      x[d] = rl(x[d] ^ x[a], 16);
      x[c] += x[d];
      x[b] = rl(x[b] ^ x[c], 12);
      x[a] += x[b];
      x[d] = rl(x[d] ^ x[a], 8);
      x[c] += x[d];
      x[b] = rl(x[b] ^ x[c], 7);
    };
    q(0, 4, 8, 12);
    q(1, 5, 9, 13);
    q(2, 6, 10, 14);
    q(3, 7, 11, 15);
    q(0, 5, 10, 15);
    q(1, 6, 11, 12);
    q(2, 7, 8, 13);
    q(3, 4, 9, 14);
  }
  for (int i = 0; i < 16; i++) s4(o + 4 * i, x[i] + s[i]);
}

static void chacha(const U8* key, U32 ctr, const U8* nonce, U8* d, size_t n) {
  U8 k[64];
  for (size_t i = 0; i < n; i++) {
    if (!(i & 63)) chachaBlock(key, ctr++, nonce, k);
    d[i] ^= k[i & 63];
  }
}

struct Poly {
  U64 r[5], h[5] = {};
  U8 pad[16];
  Poly(const U8* k) {
    r[0] = g4(k) & 0x3ffffff;
    r[1] = g4(k + 3) >> 2 & 0x3ffff03;
    r[2] = g4(k + 6) >> 4 & 0x3ffc0ff;
    r[3] = g4(k + 9) >> 6 & 0x3f03fff;
    r[4] = g4(k + 12) >> 8 & 0x00fffff;
    memcpy(pad, k + 16, 16);
  }
  void block(const U8* m, U64 hi) {
    h[0] += g4(m) & 0x3ffffff;
    h[1] += g4(m + 3) >> 2 & 0x3ffffff;
    h[2] += g4(m + 6) >> 4 & 0x3ffffff;
    h[3] += g4(m + 9) >> 6;
    h[4] += g4(m + 12) >> 8 | hi << 24;
    U64 s[5];
    for (int i = 1; i < 5; i++) s[i] = r[i] * 5;
    U64 d[5] = {h[0] * r[0] + h[1] * s[4] + h[2] * s[3] + h[3] * s[2] + h[4] * s[1],
                h[0] * r[1] + h[1] * r[0] + h[2] * s[4] + h[3] * s[3] + h[4] * s[2],
                h[0] * r[2] + h[1] * r[1] + h[2] * r[0] + h[3] * s[4] + h[4] * s[3],
                h[0] * r[3] + h[1] * r[2] + h[2] * r[1] + h[3] * r[0] + h[4] * s[4],
                h[0] * r[4] + h[1] * r[3] + h[2] * r[2] + h[3] * r[1] + h[4] * r[0]};
    U64 c = 0;
    for (int i = 0; i < 5; i++) {
      d[i] += c;
      c = d[i] >> 26;
      h[i] = d[i] & 0x3ffffff;
    }
    h[0] += c * 5;
    c = h[0] >> 26;
    h[0] &= 0x3ffffff;
    h[1] += c;
  }
  void padded(const U8* m, size_t n) {
    while (n >= 16) {
      block(m, 1);
      m += 16;
      n -= 16;
    }
    if (n) {
      U8 b[16] = {};
      memcpy(b, m, n);
      block(b, 1);
    }
  }  // zero-filled to 16, as RFC 8439 asks
  void end(U8* o) {
    U64 c = 0;
    for (int q = 0; q < 2; q++) {
      for (int i = 0; i < 5; i++) {
        h[i] += c;
        c = h[i] >> 26;
        h[i] &= 0x3ffffff;
      }
      c *= 5;
    }
    h[0] += c;
    U64 g[5];
    c = 5;
    for (int i = 0; i < 5; i++) {
      g[i] = h[i] + c;
      c = g[i] >> 26;
      g[i] &= 0x3ffffff;
    }
    const U64 m = 0 - c;
    for (int i = 0; i < 5; i++) h[i] = (h[i] & ~m) | (g[i] & m);
    U32 w[4] = {(U32)(h[0] | h[1] << 26), (U32)(h[1] >> 6 | h[2] << 20), (U32)(h[2] >> 12 | h[3] << 14),
                (U32)(h[3] >> 18 | h[4] << 8)};
    U64 f = 0;
    for (int i = 0; i < 4; i++) {
      f += (U64)w[i] + g4(pad + 4 * i);
      s4(o + 4 * i, (U32)f);
      f >>= 32;
    }
  }
};

static void tagOf(const U8* key, const U8* nonce, const U8* aad, size_t an, const U8* c, size_t n, U8* tag) {
  U8 k[64];
  chachaBlock(key, 0, nonce, k);
  Poly p(k);
  p.padded(aad, an);
  p.padded(c, n);
  U8 l[16];
  s4(l, (U32)an);
  s4(l + 4, (U32)((U64)an >> 32));
  s4(l + 8, (U32)n);
  s4(l + 12, (U32)((U64)n >> 32));
  p.block(l, 1);
  p.end(tag);
  wipe(k, 64);
}

static void seal(const U8* key, const U8* nonce, const U8* aad, size_t an, U8* d, size_t n, U8* tag) {
  chacha(key, 1, nonce, d, n);
  tagOf(key, nonce, aad, an, d, n, tag);
}

static bool unseal(const U8* key, const U8* nonce, const U8* aad, size_t an, U8* d, size_t n, const U8* tag) {
  U8 t[16];
  tagOf(key, nonce, aad, an, d, n, t);
  U8 x = 0;
  for (int i = 0; i < 16; i++) x |= t[i] ^ tag[i];
  if (x) return false;
  chacha(key, 1, nonce, d, n);
  return true;
}

// File layout: 32-byte head ("GNMX", version, log2 N, r, p, 16 bytes salt, 8 zero), then pieces of up to 64 KB, each
// followed by its 16-byte tag. The nonce is the piece number plus a mark on the last piece, so pieces cannot be moved,
// dropped or cut off unnoticed. Every file has its own salt and so its own key.
static const size_t PIECE = 65536, TAG = 16, HEAD = 32;
struct Key {
  U8 k[32];
  U8 head[HEAD];
  ~Key() { wipe(k, 32); }
  void make(const string& pw) {
    memset(head, 0, HEAD);
    memcpy(head, "GNMX", 4);
    head[4] = 1;
    head[5] = 16;
    head[6] = 8;
    head[7] = 2;
    randomBytes(head + 8, 16);
    scrypt(pw, head + 8, 16, 16, 8, 2, k, 32);
  }
  void open(const U8* h, const string& pw) {
    memcpy(head, h, HEAD);
    if (h[4] != 1) throw runtime_error("this archive was made by a newer version");
    if (h[5] < 10 || h[5] > 18 || h[6] != 8 || h[7] < 1 || h[7] > 4) throw runtime_error("the archive is damaged");
    scrypt(pw, h + 8, 16, h[5], h[6], h[7], k, 32);
  }
  void nonce(U64 i, bool last, U8* n) const {
    s4(n, (U32)i);
    s4(n + 4, (U32)(i >> 32));
    s4(n + 8, last);
  }
};
}  // namespace lockx
