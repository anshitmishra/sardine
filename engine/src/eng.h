// Fast engine core: 8 contexts at a time (AVX2), and ALL state in one flat block ("arena") so that a trained engine can
// be saved to disk and mapped back.
#pragma once
#include "core.h"
typedef __m256i V;
#ifndef KM
#define KM 192
#endif
#ifndef ETH
#define ETH 64
#endif
static S32 NEXT32[512];  // next state, [state*2+bit]
static void initFast() {
  for (int s = 0; s < 256; s++)
    for (int y = 0; y < 2; y++) NEXT32[s * 2 + y] = s < NSTATES ? NEXT[s][y] : 0;
}

alignas(64) static S16 STRP[4098];  // stretch with padding for 4-byte gathers
#ifndef P_MID
#define P_MID 35
#endif
#ifndef P_LAST
#define P_LAST 15
#endif
#ifndef P_SMB
#define P_SMB 0
#endif
#define P_SMN (P_SMB ? 8 : 1)
struct View {
  U16 *t1, *t2, *t3, *t4;
  S32* lp;
};

struct Small {
  U32 v1[KM][256], v2[KM][2048];
  U32 sm[KM][256 * P_SMN];
  U16 rm[KM][128];
  U16 mp[2][160][2];
  Pos pos;
  S32 mptr[2], mlen[2];
  U8 mmiss[2];
  S32 t;
};  // copied whole at every mark
#ifndef P_IN5
#define P_IN5 1
#endif
#define NI 7
static const int NX = (NI * KM + 8 + 15) & ~15, L1S = 24, SCAP = 2048, NX_MAX = NX;

struct Eng {
  Genome g;
  int K, G8, bits, hb;
  const U8* b = nullptr;
  U8* base = nullptr;
  size_t bytes = 0;
  bool mapped = false;
  U32* tab;
  U32* vot;
  S16* w;
  S32* top;
  U16* apm;
  S32* ht[2];
  Small* sm;
  View pv;
  size_t oTab, oVote, oW, oTop, oApm, oHt, oPos, oSm;
  static void pad(Genome& g) {
    while (g.ctx.size() & 7) {
      Ctx c;
      c.n = 1;
      c.lim = 30;
      c.t[0].op = ORD;
      c.t[0].a = (U16)(1 + (g.ctx.size() & 3));
      g.ctx.push_back(c);
    }
    if (g.ctx.size() > KM) g.ctx.resize(KM);
  }
  // engine sizes: 0 = full (best), 1 = small (fast): no middle layer, one correction table, 2 = medium (normal)
  static constexpr int LS[3] = {24, 6, 10};
  bool vote, small;
  int ls, ni, nx, nv;  // three-byte votes, weight sets, hints per context, weights per set
  static size_t need(int K, int bits, int slim) {
    const int ni = slim == 1 ? 5 : 7, ls = LS[slim];
    K = (K + 7) & ~7;
    return ((size_t)K * 68 << bits) + (size_t)ls * SCAP * (((ni * K + 23) & ~15) * 2 + 96) + ((size_t)8 << 22) +
           sizeof(Small) + 9500000;
  }
  Eng(const Genome& g_, int bits_) : g(g_), bits(bits_) {
    pad(g);
    small = g.slim == 1;
    vote = !small;
    ls = LS[g.slim];
    ni = small ? 5 : 7;
    K = (int)g.ctx.size();
    G8 = K / 8;
    hb = 22;
    nx = (ni * K + 8 + 15) & ~15;
    nv = nx / 16;
    const size_t sets = (size_t)ls * SCAP;
    size_t o = 0;
    auto take = [&](size_t n) {
      size_t a = o;
      o += (n + 4095) & ~(size_t)4095;
      return a;
    };
    oSm = take(sizeof(Small));
    oW = take(sets * nx * 2);
    oTop = take((size_t)48 * 4 + sets * 24 * 4);
    oApm = take((size_t)(small ? 1024 : 1024 + 65536 * 2) * 33 * 2);
    oPos = take((256 + 65536 * 3) * 2 + (65536 + 4096) * 4 + 64);
    oHt = take((size_t)8 << hb);
    if (vote) oVote = take((size_t)K * 4 << bits);
    oTab = take((size_t)K * 64 << bits);
    bytes = o;
    base = (U8*)pagesAlloc(bytes);
    sm = (Small*)(base + oSm);
    w = (S16*)(base + oW);
    top = (S32*)(base + oTop);
    apm = (U16*)(base + oApm);
    pv.t1 = (U16*)(base + oPos);
    pv.t2 = pv.t1 + 256;
    pv.t3 = pv.t2 + 65536;
    pv.t4 = pv.t3 + 65536;
    pv.lp = (S32*)(pv.t4 + 65536);
    ht[0] = (S32*)(base + oHt);
    ht[1] = ht[0] + ((size_t)1 << hb);
    tab = (U32*)(base + oTab);
    vot = vote ? (U32*)(base + oVote) : nullptr;
    fresh();
    static const int R[4] = {50, 100, 200, 400};
    lmin = max(10, R[g.lr & 3] * 32 / K);
  }
  ~Eng() { pagesFree(base, bytes); }
  Eng(const Eng&) = delete;
  int lmin;
  // vote pattern: base-3 digits of the last three bytes seen after this context (0 = no vote, 1 = votes 0, 2 = votes
  // 1), newest weighs most
  static U32 startVote(int c) {
    static const int W[3] = {4, 2, 1};
    int s = 0;
    for (int j = 0; j < 3; j++, c /= 3) {
      int t = c % 3;
      s += t == 2 ? W[j] : t == 1 ? -W[j] : 0;
    }
    return (U32)(((s * 2 + 18) * 65536ll / 36) << 16) | 6;
  }
  alignas(32) U32 hist[KM];
  alignas(32) S32 vi1[KM], vi2[KM];
  void fresh() {
    new (sm) Small();
    for (int k = 0; k < KM; k++) {
      for (int i = 0; i < 256; i++) sm->v1[k][i] = startVote(i >> 3);
      for (int i = 0; i < 2048; i++) sm->v2[k][i] = startVote(i >> 6);
    }
    for (int k = 0; k < KM; k++) {
      for (int i = 0; i < 256 * P_SMN; i++)
        sm->sm[k][i] = (SMINIT[i & 255] & ~1023u) | (DET[i & 255] ? 512 : 0) | P_SMN0;
      for (int i = 0; i < 128; i++) sm->rm[k][i] = (U16)(65536 - 65536 / (3 + 2 * (i >> 3)));
    }
    for (auto& a : sm->mp)
      for (int i = 0; i < 160; i++) a[i][0] = a[i][1] = (U16)(i ? 65535 - 24000 / (1 + ((i - 1) & 31)) : 32768);
    int in = 65536 * P_INIT / (ni * K);
    for (size_t i = 0; i < (size_t)ls * SCAP * nx; i++) w[i] = (S16)(in >> 2);
    for (int i = 0; i < 48; i++) top[i] = i < ls ? 65536 / ls : 0;
    for (size_t i = 0; i < (size_t)ls * SCAP * 24; i++) top[48 + i] = (int)(i % 24) < ls ? 65536 / ls : 0;
    for (size_t i = 0; i < (size_t)(small ? 1024 : 1024 + 131072) * 33; i++)
      apm[i] = SQ[min<int>(4095, max<int>(1, (int)(i % 33) * 128))];
    for (int k = 0; k < K; k += 8) clear8(k);
  }
  void clear8(int k0) {
    U32* t = tab + ((size_t)k0 << bits) * 16;
    size_t n = ((size_t)8 << bits) * 16;
    V e = _mm256_set1_epi32((int)(65536u << 15)), f = _mm256_insert_epi32(e, 0, 0);
    for (size_t i = 0; i < n; i += 16) {
      _mm256_store_si256((V*)(t + i), f);
      _mm256_store_si256((V*)(t + i + 8), e);
    }
  }
  // ---- per byte ----
  alignas(32) S32 line[KM], line0[KM], runE[KM], runC[KM], smI[KM], smQ[KM], cellV[KM], rmI[KM], rmM[KM];
  alignas(32) S32 x[NX + 16] = {};
  U32 hs[KM];
  MatchIn mi;
  ByteCx cx;
  int node = 1;
  S16* cur[L1S];
  int cs[L1S];
  alignas(32) S16 xs[NX] = {};
  int pr[L1S];
  alignas(32) S32 o[24] = {}, o2[24] = {}, zz[48] = {};
  int pr2[24];
  int tP = 0, topS = 0;
  inline S32 topw(int i) const { return top[i < 24 ? i : i]; }
  int lr = 0, ai[3], mbit[2], pf = 0;
  int seen = 0;
  inline U32 lineOf(int k, U32 h, U32& chk) const {
    U64 m = h * 0x9E3779B97F4A7C15ull;
    chk = (U32)(m >> 20) & 0xffff;
    return ((U32)(m >> 40) & ((1u << bits) - 1)) + ((U32)k << bits);
  }
  inline U32 find(int k, U32 h) {
    U32 chk;
    U32 i = lineOf(k, h, chk);
    U32* a = tab + (size_t)i * 16;
    if ((a[0] & 0xffff) == chk) {
      return i;
    }
    U32* c = tab + (size_t)(i ^ 1) * 16;
    if ((c[0] & 0xffff) == chk) {
      return i ^ 1;
    }
    if (((a[1] >> 8) & 127) > ((c[1] >> 8) & 127)) {
      a = c;
      i ^= 1;
    }
    V e = _mm256_set1_epi32((int)(65536u << 15));
    _mm256_store_si256((V*)a, e);
    _mm256_store_si256((V*)(a + 8), e);
    a[0] = chk;
    return i;
  }
  inline void pre(int k, U32 h) const {
    U32 c;
    _mm_prefetch((const char*)(tab + (size_t)lineOf(k, h, c) * 16), _MM_HINT_T0);
  }
  void match(int j, int mn, int i) {
    S32 &ptr = sm->mptr[j], &len = sm->mlen[j];
    U8& miss = sm->mmiss[j];
    if (ptr) {
      if (b[ptr] == b[i - 1]) {
        len = min(len + 1, 65535);
        miss = (U8)(miss << 1);
      } else {
        len = 0;
        miss = (U8)(miss << 1 | 1);
        if (__builtin_popcount(miss) > 4) ptr = 0;
      }
      if (ptr) ptr++;
    }
    if (i >= mn) {
      U32 h = 0;
      for (int k = 1; k <= mn; k++) h = (h + b[i - k] + 1) * 0x2F0B4C47u;
      h ^= h >> 15;
      h *= 0x9E3779B1u;
      h >>= 32 - hb;
      S32* e = ht[j] + h;
      if (len < mn) {
        int c = *e;
        if (c) {
          int l = 0;
          while (l < 48 && l < c && b[c - 1 - l] == b[i - 1 - l]) l++;
          if (l >= mn && l > len) {
            ptr = c;
            len = l;
            miss = 0;
          }
        }
      }
      *e = i;
    }
  }
  int bucket(int j) const {
    int ptr = sm->mptr[j];
    if (!ptr) return 0;
    int l = sm->mlen[j], k;
    if (l < 16)
      k = l;
    else if (l < 32)
      k = 16 + (l - 16) / 4;
    else if (l < 512)
      k = 20 + min(7, (l - 32) / 64);
    else
      k = 28 + min(3, (l - 512) / 4096);
    return 1 + k + 32 * min(3, __builtin_popcount(sm->mmiss[j]));
  }
  const vector<pair<int, int>>* seg = nullptr;
  size_t sg = 0;  // picture rows: from position first on, rows are second bytes long (0 = text lines)
  int sb[15] = {};
  int i_ = 0;
  void startByte(int i) {
    i_ = i;
    if (i) {
      int c = b[i - 1];
      int p1 = i > 1 ? b[i - 2] : 0, p2 = i > 2 ? b[i - 3] : 0, p3 = i > 3 ? b[i - 4] : 0;
      sm->pos.push(b, i - 1, pv);
      if (started)
        for (int k = 0; k < K; k++) {
          U32* l = tab + (size_t)(U32)line0[k] * 16;
          U32 v = l[0], cnt = v >> 24;
          if (cnt && ((v >> 16) & 255) == (U32)c) {
            if (cnt < 255) cnt++;
          } else
            cnt = 1;
          l[0] = (v & 0xffff) | (U32)c << 16 | cnt << 24;
          if (vote) {
            U32 h = hist[k], n = min(3u, (h >> 24) + 1);
            vot[(U32)line0[k]] = (h & 0xffff) << 8 | (U32)c | n << 24;
          }
        }
      match(0, 5, i);
      match(1, 20, i);
    }
    if (seg)
      while (sg < seg->size() && (*seg)[sg].first <= i) {
        int v = (*seg)[sg++].second;
        if (v || sm->pos.stride) {
          sm->pos.stride = v;
          sm->pos.lineStart = sm->pos.prevLine = i;
        }
      }
    started = true;
    mi = MatchIn();
    for (int j = 0; j < 2; j++) {
      mi.bk[j] = (U8)bucket(j);
      if (mi.bk[j]) {
        if (sm->mptr[j] >= i) {
          throw runtime_error("internal error: match model points ahead");
        }
        mi.e[j] = b[sm->mptr[j]];
      }
    }
    if (sm->mptr[1] && sm->mlen[1] >= 16)
      mi.ex = {mi.e[1], (U8)min(255, sm->mlen[1])};
    else if (sm->mptr[0] && sm->mlen[0])
      mi.ex = {mi.e[0], (U8)min(255, sm->mlen[0])};
    for (int k = 0; k < K; k++) {
      hs[k] = ctxHash(g.ctx[k], b, i, sm->pos, mi.ex);
      pre(k, hs[k]);
    }
    for (int k = 0; k < K; k++) {
      U32 l = find(k, hs[k]);
      line[k] = line0[k] = (S32)l;
      U32 r = tab[(size_t)l * 16], cnt = r >> 24;
      if (vote) hist[k] = cnt ? vot[l] : 0;
      runE[k] = cnt ? (int)((r >> 16) & 255) | 256 : 0;
      runC[k] = k * 128 + (int)min(cnt, 15u) * 8;
    }
    cx = byteCx(g, b, i, sm->pos, mi);
  }
  bool started = false;
  static inline V gs16(const S16* t, V i) {
    return _mm256_srai_epi32(_mm256_slli_epi32(_mm256_i32gather_epi32((const int*)t, i, 2), 16), 16);
  }
  static inline V clampV(V v) {
    return _mm256_max_epi32(_mm256_min_epi32(v, _mm256_set1_epi32(2047)), _mm256_set1_epi32(-2047));
  }
  static inline S32 dot8(const S32* c, const S32* x, int n) {
    V a = _mm256_setzero_si256();
    for (int i = 0; i < n; i++)
      a = _mm256_add_epi32(a, _mm256_srai_epi32(_mm256_mullo_epi32(_mm256_load_si256((const V*)(c + i * 8)),
                                                                   _mm256_load_si256((const V*)(x + i * 8))),
                                                10));
    __m128i h = _mm_add_epi32(_mm256_castsi256_si128(a), _mm256_extracti128_si256(a, 1));
    h = _mm_add_epi32(h, _mm_shuffle_epi32(h, 78));
    h = _mm_add_epi32(h, _mm_shuffle_epi32(h, 177));
    return _mm_cvtsi128_si32(h);
  }
  int predict(int c0, int bp) {
    if (bp == 4) {
      U32 q[KM];
      for (int k = 0; k < K; k++) {
        q[k] = hs[k] + (U32)c0 * 0x9E3779B1u;
        pre(k, q[k]);
      }
      for (int k = 0; k < K; k++) line[k] = (S32)find(k, q[k]);
    }
    node = nodeOf(c0, bp);
    seen = 0;
    const V z = _mm256_setzero_si256(), m127 = _mm256_set1_epi32(127), m255 = _mm256_set1_epi32(255),
            vn = _mm256_set1_epi32(node);
    for (int q = 0; q < G8; q++) {
      int k = q * 8;
      V li = _mm256_load_si256((V*)(line + k));
      V v = _mm256_i32gather_epi32((const int*)tab, _mm256_add_epi32(_mm256_slli_epi32(li, 4), vn), 4);
      _mm256_store_si256((V*)(cellV + k), v);
      V n = _mm256_and_si256(_mm256_srli_epi32(v, 8), m127), has = _mm256_cmpgt_epi32(n, z),
        si = _mm256_add_epi32(
            _mm256_and_si256(v, m255),
            _mm256_add_epi32(_mm256_set1_epi32(k * 256 * P_SMN + (P_SMB ? bp * 256 : 0)),
                             _mm256_mullo_epi32(_mm256_setr_epi32(0, 256, 512, 768, 1024, 1280, 1536, 1792),
                                                _mm256_set1_epi32(P_SMN))));
      _mm256_store_si256((V*)(smI + k), si);
      V a = gs16(STRP, _mm256_srli_epi32(v, 20));
      a = _mm256_srai_epi32(_mm256_mullo_epi32(a, _mm256_i32gather_epi32(CONF, n, 4)), 8);
      V s = _mm256_i32gather_epi32((const int*)&sm->sm[0][0], si, 4);
      _mm256_store_si256((V*)(smQ + k), s);
      V c = gs16(STRP, _mm256_srli_epi32(s, 20));
      c = _mm256_and_si256(c, has);
      _mm256_store_si256((V*)(x + k), _mm256_and_si256(a, has));
      _mm256_store_si256((V*)(x + K + k), _mm256_and_si256(c, _mm256_srai_epi32(_mm256_slli_epi32(s, 22), 31)));
      _mm256_store_si256((V*)(x + 2 * K + k), c);
      if (P_IN5)
        _mm256_store_si256(
            (V*)(x + 4 * K + k),
            _mm256_and_si256(_mm256_srai_epi32(_mm256_sub_epi32(_mm256_srli_epi32(s, 16), _mm256_set1_epi32(32768)), 6),
                             has));
      seen += 8 - __builtin_popcount((unsigned)_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpeq_epi32(c, z))));
      V e = _mm256_load_si256((V*)(runE + k)),
        ok = _mm256_cmpeq_epi32(_mm256_srl_epi32(e, _mm_cvtsi32_si128(8 - bp)), _mm256_set1_epi32(c0));
      V ri = _mm256_add_epi32(_mm256_load_si256((V*)(runC + k)), _mm256_set1_epi32(bp));
      V bit = _mm256_and_si256(_mm256_srl_epi32(e, _mm_cvtsi32_si128(7 - bp)), _mm256_set1_epi32(1));
      _mm256_store_si256((V*)(rmI + k), ri);
      _mm256_store_si256((V*)(rmM + k),
                         _mm256_or_si256(_mm256_and_si256(ok, _mm256_add_epi32(bit, _mm256_set1_epi32(1))), z));
      if (_mm256_testz_si256(ok, ok))
        _mm256_store_si256((V*)(x + 3 * K + k), z);
      else {
        V r = _mm256_and_si256(_mm256_i32gather_epi32((const int*)&sm->rm[0][0], ri, 2), _mm256_set1_epi32(65535));
        V t = gs16(STRP, _mm256_srli_epi32(r, 4));
        t = _mm256_sign_epi32(t, _mm256_sub_epi32(_mm256_add_epi32(bit, bit), _mm256_set1_epi32(1)));
        _mm256_store_si256((V*)(x + 3 * K + k), _mm256_and_si256(t, ok));
      }
    }
    if (vote) {
      S32 *a = x + (4 + P_IN5) * K, *b2 = a + K;
      const int sh = 8 - bp, bs = 7 - bp;
      for (int k = 0; k < K; k++) {
        U32 h = hist[k];
        int n = h >> 24;
        if (!n) {
          vi1[k] = -1;
          a[k] = b2[k] = 0;
          continue;
        }
        int code = 0, m3 = 1;
        for (int j = 0; j < 3; j++, m3 *= 3)
          if (j < n) {
            int q = (h >> 8 * j & 255) | 256;
            if (q >> sh == c0) code += m3 * (1 + (q >> bs & 1));
          }
        U32 v = (U32)cellV[k];
        int s0 = v & 255, cn = (v >> 8) & 127,
            cls = !cn       ? 0
                  : DET[s0] ? (v >> 31 ? 2 : 1)
                            : 3,
            nb = cn < 4    ? cn
                 : cn < 8  ? 4
                 : cn < 16 ? 5
                 : cn < 40 ? 6
                           : 7;
        vi1[k] = code << 3 | bp;
        vi2[k] = code << 6 | cls << 4 | nb << 1 | (bp > 3);
        a[k] = STR[sm->v1[k][vi1[k]] >> 20];
        b2[k] = STR[sm->v2[k][vi2[k]] >> 20];
      }
    }
    S32* y = x + ni * K;
    for (int j = 0; j < 2; j++) {
      mbit[j] = -1;
      y[2 * j] = y[2 * j + 1] = 0;
      if (mi.bk[j]) {
        int e = mi.e[j] | 256;
        if ((e >> (8 - bp)) == c0) {
          int t = (e >> (7 - bp)) & 1;
          mbit[j] = t;
          int q = sm->mp[j][mi.bk[j]][0], s = STR[q >> 4], l = (q - 32768) >> 6;
          y[2 * j] = t ? s : -s;
          y[2 * j + 1] = t ? l : -l;
        }
      }
    }
    y[4] = 64;
    int hit = mbit[1] >= 0 ? 2 + mbit[1] : mbit[0] >= 0 ? mbit[0] : 4;
    const Pos& ps = sm->pos;
    if (bp == 0) {
      sb[0] = cx.c2 * 8;
      sb[1] = (cx.he ? cx.eb : 0) * 8;
      sb[2] = (int)(ps.cls & 255) * 8;
      sb[3] = min(31, max(0, i_ - ps.lineStart)) * 8;
      sb[4] = ps.st[ps.dep].type * 8;
      sb[5] = (int)(ps.zeros & 255) * 8;
      sb[6] = (int)(ps.eq4 & 255) * 8;
      const XTrack& xc = ps.code();
      sb[7] = (int)(xc.phase | min<int>(7, xc.left) << 3 | (xc.map & 3) << 6) * 8;
      sb[12] = (xc.phase ? xc.op : 0) * 8;
      sb[13] = (int)(xc.cats & 255) * 8;
      sb[14] = (int)(xc.phase | (xc.modrm >> 6) << 3 | (xc.cats & 7) << 5) * 8;
      sb[8] = (int)(ps.cls >> 4 & 255) * 8;
      sb[9] = (int)(ps.age * 16 + ps.amatch) * 8;
      sb[10] = (int)(ps.follow & 255) * 8;
      sb[11] = (int)(ps.tokH >> 24) * 8;
    }
    const int sel[L1S] = {min(15, cx.mk) * 64 + bp * 8 + hit,
                          cx.sel[0] * 8 + bp,
                          c0,
                          cx.c1,
                          cx.sel[1],
                          cx.sel[2],
                          min(31, seen * 32 / (K + 1)) * 8 + bp + (hit < 4 ? 256 : 0),
                          sb[0] + bp,
                          sb[1] + bp,
                          sb[2] + bp,
                          sb[3] + bp,
                          sb[4] + bp,
                          sb[5] + bp,
                          sb[6] + bp,
                          sb[7] + bp,
                          sb[8] + bp,
                          sb[9] + bp,
                          sb[10] + bp,
                          cx.c1 >> 5 | (cx.c2 >> 5) << 3 | bp << 6,
                          sb[11] + bp,
                          c0 | (cx.c1 >> 5) << 8,
                          sb[12] + bp,
                          sb[13] + bp,
                          sb[14] + bp};
    lr = lmin + (int)((int64_t)lmin * P_BOOST * P_DECAY / (P_DECAY + sm->t));
    if (sm->t < (1 << 28)) sm->t++;
    for (int i = 0; i < nv; i++)
      _mm256_store_si256((V*)(xs + i * 16), _mm256_packs_epi32(_mm256_load_si256((V*)(x + i * 16)),
                                                               _mm256_load_si256((V*)(x + i * 16 + 8))));
    for (int j = 0; j < ls; j++) {
      const S16* c = cur[j] = w + (size_t)(cs[j] = j * SCAP + (sel[j] & (SCAP - 1))) * nx;
      V s = z;
      for (int i = 0; i < nv; i++)
        s = _mm256_add_epi32(
            s, _mm256_srai_epi32(
                   _mm256_madd_epi16(_mm256_load_si256((V*)(c + i * 16)), _mm256_load_si256((V*)(xs + i * 16))), 8));
      __m128i h = _mm_add_epi32(_mm256_castsi256_si128(s), _mm256_extracti128_si256(s, 1));
      h = _mm_add_epi32(h, _mm_shuffle_epi32(h, 78));
      h = _mm_add_epi32(h, _mm_shuffle_epi32(h, 177));
      int r = clampst(_mm_cvtsi128_si32(h) >> 6);
      o[j] = r;
      pr[j] = squash(r);
    }
    if (small) {
      const V* c = (const V*)(top + 48 + c0 * 24);
      V a = _mm256_setzero_si256();
      for (int i = 0; i < 1; i++)
        a = _mm256_add_epi32(
            a, _mm256_srai_epi32(_mm256_mullo_epi32(_mm256_load_si256(c + i), _mm256_load_si256((const V*)(o + i * 8))),
                                 10));
      alignas(32) S32 t[8];
      _mm256_store_si256((V*)t, a);
      int f0 = 0;
      for (int i = 0; i < 8; i++) f0 += t[i];
      const int st = clampst(f0 >> 6);
      tP = squash(st);
      const int cx0 = c0 | (hit == 4 ? 0 : 256 + 256 * (hit & 1)), u = st + 2048, k = u >> 7, f = u & 127;
      const size_t at = (size_t)cx0 * 33 + k;
      ai[0] = (int)at + (f >> 6);
      topS = c0;
      pf = (tP + ((apm[at] * (128 - f) + apm[at + 1] * f) >> 7) + 1) >> 1;
      return pf = min(65535 - 2, max(3, pf));
    }
    for (int s2 = 0; s2 < ls; s2++) {
      const S32* c = top + 48 + (size_t)cs[s2] * 24;
      const S32 a = dot8(c, o, 3);
      o2[s2] = clampst(a >> 6);
      pr2[s2] = squash(o2[s2]);
      zz[s2] = o2[s2];
      zz[24 + s2] = o[s2] - o2[s2];
    }
    const S32 fs = dot8(top, zz, 6);
    int st = clampst(fs >> 6);
    tP = squash(st);
    int q[3];
    const U32 ac[3] = {(U32)(c0 | (hit == 4 ? 0 : 256 + 256 * (hit & 1))), 1024u + (U32)(c0 | cx.c1 << 8),
                       1024u + 65536 + (((U32)(c0 | cx.c1 << 8 | cx.c2 << 16) * 0x9E3779B1u) >> 16)};
    for (int j = 0; j < 3; j++) {
      int u = st + 2048, k = u >> 7, f = u & 127;
      size_t at = (size_t)ac[j] * 33 + k;
      ai[j] = (int)at + (f >> 6);
      q[j] = (apm[at] * (128 - f) + apm[at + 1] * f) >> 7;
    }
    pf = (2 * tP + 2 * q[0] + 2 * q[1] + 2 * q[2] + 4) >> 3;
    return pf = min(65535 - 2, max(3, pf));
  }
  void update(int y) {
    const V sh1 = _mm256_set1_epi32(y ? 131071 : 0), t22 = _mm256_set1_epi32((y << 22) - y),
            m127 = _mm256_set1_epi32(127), m255 = _mm256_set1_epi32(255), m511 = _mm256_set1_epi32(511),
            one = _mm256_set1_epi32(1);
    alignas(32) S32 cv[KM], sq[KM];
    for (int q = 0; q < G8; q++) {
      int k = q * 8;
      V v = _mm256_load_si256((V*)(cellV + k)), s = _mm256_load_si256((V*)(smQ + k));
      V p = _mm256_srli_epi32(v, 15), n = _mm256_and_si256(_mm256_srli_epi32(v, 8), m127),
        st = _mm256_and_si256(v, m255);
      V sn = _mm256_and_si256(s, m511), sp = _mm256_srli_epi32(s, 10);
      V d = _mm256_srai_epi32(
          _mm256_mullo_epi32(_mm256_srai_epi32(_mm256_sub_epi32(t22, sp), 7), _mm256_i32gather_epi32(RATE, sn, 4)), 9);
      sp = _mm256_add_epi32(sp, d);
      sn = _mm256_min_epi32(_mm256_add_epi32(sn, one), _mm256_set1_epi32(P_SMLIM));
      _mm256_store_si256((V*)(sq + k), _mm256_or_si256(_mm256_or_si256(_mm256_slli_epi32(sp, 10), sn),
                                                       _mm256_and_si256(s, _mm256_set1_epi32(512))));
      d = _mm256_srai_epi32(_mm256_add_epi32(_mm256_mullo_epi32(_mm256_srai_epi32(_mm256_sub_epi32(sh1, p), 2),
                                                                _mm256_i32gather_epi32(RATE, n, 4)),
                                             _mm256_set1_epi32(8192)),
                            14);
      p = _mm256_add_epi32(p, d);
      n = _mm256_min_epi32(_mm256_add_epi32(n, one), _mm256_load_si256((V*)(lims + k)));
      st = _mm256_i32gather_epi32(NEXT32, _mm256_add_epi32(_mm256_slli_epi32(st, 1), _mm256_set1_epi32(y)), 4);
      _mm256_store_si256((V*)(cv + k),
                         _mm256_or_si256(_mm256_or_si256(_mm256_slli_epi32(p, 15), _mm256_slli_epi32(n, 8)), st));
    }
    U32* S = &sm->sm[0][0];
    U16* R = &sm->rm[0][0];
    for (int k = 0; k < K; k++) {
      tab[(size_t)(U32)line[k] * 16 + node] = (U32)cv[k];
      S[smI[k]] = (U32)sq[k];
      if (rmM[k]) {
        U16& r = R[rmI[k]];
        r = (U16)(r + (((rmM[k] - 1 == y ? 65535 : 0) - r) >> 6));
      }
    }
    if (vote) {
      const int t = (y << 22) - y;
      auto up = [&](U32& q) {
        int n = q & 1023, p = (int)(q >> 10);
        p += ((t - p) >> 7) * RATE[n] >> 9;
        if (n < 255) n++;
        q = (U32)p << 10 | n;
      };
      for (int k = 0; k < K; k++)
        if (vi1[k] >= 0) {
          up(sm->v1[k][vi1[k]]);
          up(sm->v2[k][vi2[k]]);
        }
    }
    for (int j = 0; j < ls; j++) {
      int e = (((y << 16) - y - pr[j]) * lr) >> 10;
      if (e < ETH && e > -ETH) continue;
      e = min(32767, max(-32767, e));
      S16* c = cur[j];
      V ve = _mm256_set1_epi16((S16)e);
      for (int i = 0; i < nv; i++)
        _mm256_store_si256((V*)(c + i * 16),
                           _mm256_adds_epi16(_mm256_load_si256((V*)(c + i * 16)),
                                             _mm256_mulhrs_epi16(ve, _mm256_load_si256((V*)(xs + i * 16)))));
    }
    if (small) {
      S32* c = top + 48 + topS * 24;
      const int e = (((y << 16) - y - tP) * 60) >> 10;
      if (e >= 4 || e <= -4)
        for (int i = 0; i < 8; i++) {
          S32 v = c[i] + ((e * o[i] + 4096) >> 13);
          c[i] = v > 524287 ? 524287 : v < -524288 ? -524288 : v;
        }
      U16& a = apm[ai[0]];
      a = (U16)(a + (((y << 16) - y - a) >> P_APM));
      for (int j = 0; j < 2; j++)
        if (mbit[j] >= 0) {
          U16& q = sm->mp[j][mi.bk[j]][0];
          q = (U16)(q + (((mbit[j] == y ? 65535 : 0) - q) >> 7));
        }
      return;
    }
    {
      auto step = [&](S32* c, const S32* in, int n, int e) {
        if (e < 4 && e > -4) return;
        const V ve = _mm256_set1_epi32(e), rd = _mm256_set1_epi32(4096), hi = _mm256_set1_epi32(524287),
                lo = _mm256_set1_epi32(-524288);
        for (int i = 0; i < n; i += 8) {
          V v = _mm256_add_epi32(
              _mm256_load_si256((V*)(c + i)),
              _mm256_srai_epi32(_mm256_add_epi32(_mm256_mullo_epi32(ve, _mm256_load_si256((const V*)(in + i))), rd),
                                13));
          _mm256_store_si256((V*)(c + i), _mm256_max_epi32(_mm256_min_epi32(v, hi), lo));
        }
      };
      const int l2 = P_MID + (int)((int64_t)P_MID * P_BOOST * P_DECAY / (P_DECAY + sm->t));
      for (int s2 = 0; s2 < ls; s2++) {
        S32* c = top + 48 + (size_t)cs[s2] * 24;
        int e = (((y << 16) - y - pr2[s2]) * l2) >> 10;
        step(c, o, 24, e);
      }
      int e = (((y << 16) - y - tP) * P_LAST) >> 10;
      step(top, zz, 48, e);
    }
    int gl = (y << 16) - y;
    for (int j = 0; j < 3; j++) {
      U16& a = apm[ai[j]];
      a = (U16)(a + ((gl - a) >> P_APM));
    }
    for (int j = 0; j < 2; j++)
      if (mbit[j] >= 0) {
        U16& q = sm->mp[j][mi.bk[j]][0];
        q = (U16)(q + (((mbit[j] == y ? 65535 : 0) - q) >> 7));
      }
  }
  // Other data the match model may copy from; the predictor does not learn it.
  void index(int from, int to) {
    for (int j = 0; j < 2; j++) {
      int mn = j ? 20 : 5;
      for (int i = max(from, mn); i < to; i++) {
        U32 h = 0;
        for (int k = 1; k <= mn; k++) h = (h + b[i - k] + 1) * 0x2F0B4C47u;
        h ^= h >> 15;
        h *= 0x9E3779B1u;
        ht[j][h >> (32 - hb)] = i;
      }
    }
  }
  alignas(32) S32 lims[KM] = {};
  void ready(const U8* buf) {
    b = buf;
    for (int k = 0; k < K; k++) lims[k] = g.ctx[k].lim;
    started = false;
  }
};

// Every run of bytes (memory or a file) starts with started=false: line0 does not cross a boundary, so a saved state
// needs no pointers.
static float COST[65536];
static void initCost() {
  for (int i = 1; i < 65536; i++) COST[i] = (float)(-log2(i / 65536.0) / 8);
  COST[0] = 2;
  for (int i = 0; i < 4096; i++) STRP[i] = STR[i];
  initFast();
}

static double feedE(Eng& m, int from, int to, float* cost = nullptr) {
  double s = 0;
  m.started = false;
  for (int i = from; i < to; i++) {
    m.startByte(i);
    if (!(i & 1023) && gStop) throw Stopped();
    int c0 = 1;
    float c = 0;
    for (int k = 0; k < 8; k++) {
      int y = (m.b[i] >> (7 - k)) & 1, p = m.predict(c0, k);
      c += COST[y ? p : 65536 - p];
      m.update(y);
      c0 = c0 * 2 + y;
    }
    s += c;
    if (cost) cost[i - from] = c;
  }
  return s;
}
