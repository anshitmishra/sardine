// Maths tables, bit-history states, the context language and the text/instruction tracker.
#pragma once
#include "plat.h"
#define BYTE OP_BYTE  // these two names are taken by Windows
#define WORD OP_WORD

// ============================ math tables ============================
#ifndef P_INIT  // tunable constants (chosen on development files only)
#define P_INIT 3
#endif
#ifndef P_KMAX
#define P_KMAX 32
#endif
#ifndef P_C0
#define P_C0 64
#endif
#ifndef P_C1
#define P_C1 64
#endif
#ifndef P_SMN0
#define P_SMN0 6
#endif
#ifndef P_BOOST
#define P_BOOST 6
#endif
#ifndef P_DECAY
#define P_DECAY 16384
#endif
#ifndef P_SMLIM
#define P_SMLIM 255
#endif
#ifndef P_TOP
#define P_TOP 60
#endif
#ifndef P_APM
#define P_APM 6
#endif
#ifndef P_LR
#define P_LR 2
#endif
#ifndef P_I1
#define P_I1 340
#endif
static const int SC = 170;  // stretch units per nat; +-2047 is +-12 nats
static U16 SQ[4096];
static S16 STR[4096];
static S32 RATE[1024];
static S32 CONF[128];
static double detExp(double x) {  // only + - * /, hence reproducible everywhere
  bool neg = x < 0;
  if (neg) x = -x;
  x /= 1024;
  double t = 1, s = 1;
  for (int i = 1; i < 12; i++) {
    t = t * x / i;
    s = s + t;
  }
  for (int i = 0; i < 10; i++) s = s * s;
  return neg ? 1 / s : s;
}

static inline int clampst(int x) {
  return x > 2047 ? 2047 : x < -2047 ? -2047 : x;
}

static inline int squash(int x) {
  return SQ[clampst(x) + 2048];
}  // -> 16-bit probability

static inline int stretch12(int p) {
  return STR[p];
}

static void initTables() {
  for (int i = 0; i < 4096; i++) {
    double e = detExp((i - 2048) / (double)SC);
    int v = (int)(65536 * (e / (1 + e)));
    SQ[i] = (U16)min(65535, max(1, v));
  }
  int k = 0;
  for (int p = 0; p < 4096; p++) {
    int t = p * 16 + 8;
    while (k < 4095 && SQ[k] < t) k++;
    STR[p] = (S16)clampst(k - 2048);
  }
  for (int i = 0; i < 1024; i++) RATE[i] = 655360 / (10 * i + 16);  // 1/(n+1.6) in 16 bits
  for (int i = 0; i < 128; i++) {
    int lg = 0;
    while ((2 << lg) <= i + 1) lg++;
    int f = ((i + 1) << 8 >> lg) - 256;
    CONF[i] = min(256, P_C0 + P_C1 * lg + f * P_C1 / 256);
  }
}

// ---- bit-history states: exact history up to 4 bits, then bounded counts (n0,n1,last bit) ----
static U8 NEXT[256][2];
static U8 DET[256];
static U32 SMINIT[256];
static int NSTATES;
static void initStates() {
  struct S {
    int n0, n1, last, seq, len;
  };
  vector<S> v;
  int id[64][64][2];
  memset(id, -1, sizeof id);
  int sid[5][16];
  auto P = [](int n0, int n1) { return (U32)(((U64)(n1 * 10 + 4) << 32) / ((n0 + n1) * 10 + 8) >> 10 << 10); };
  for (int l = 0; l <= 4; l++)
    for (int q = 0; q < (1 << l); q++) {
      int o = __builtin_popcount(q);
      sid[l][q] = (int)v.size();
      v.push_back({l - o, o, q & 1, q, l});
    }
  static const int B[6] = {40, 24, 10, 6, 5, 0};
  for (int a = 0; a < 6; a++)
    for (int c = a; c <= B[a]; c++)
      if (a + c >= 5)
        for (int side = 0; side < (a == c ? 1 : 2); side++)
          for (int last = 0; last < 2; last++) {
            int n0 = side ? c : a, n1 = side ? a : c;
            if ((last ? n1 : n0) == 0) continue;
            id[n0][n1][last] = (int)v.size();
            v.push_back({n0, n1, last, 0, 9});
          }
  NSTATES = (int)v.size();
  if (NSTATES > 256) throw runtime_error("too many states");
  for (int i = 0; i < NSTATES; i++) {
    SMINIT[i] = P(v[i].n0, v[i].n1);
    DET[i] = (U8)(i && (!v[i].n0 || !v[i].n1));
    for (int y = 0; y < 2; y++) {
      S s = v[i];
      if (s.len < 4) {
        NEXT[i][y] = (U8)sid[s.len + 1][s.seq * 2 + y];
        continue;
      }
      int me = (y ? s.n1 : s.n0) + 1, ot = y ? s.n0 : s.n1;
      if (s.len == 9 && ot > 2) ot = min(10, ot < 6 ? ot - 1 : (ot - 2) / 2 + 2);
      while (me + ot < 5) (me >= ot ? me : ot)++;
      for (;;) {
        int n0 = y ? ot : me, n1 = y ? me : ot;
        if (n0 < 64 && n1 < 64 && id[n0][n1][y] >= 0) {
          NEXT[i][y] = (U8)id[n0][n1][y];
          break;
        }
        if (me >= ot && me > 1)
          me--;
        else
          ot--;
      }
    }
  }
}

// ============================ genome language ============================
enum Op : U8 {
  BYTE,
  COL,
  LIN,
  DIFF,
  WORD,
  ORD,
  AVG,
  LINECOL,
  ABOVE,
  W16,
  FIELD,
  X86,
  EXPECT,
  CLASS,
  TAG,
  MED,
  INDIR,
  TOKEN,
  NEST,
  FACT,
  NOPS
};

struct Term {
  U8 op = 0, q = 0;
  U16 a = 0, b = 0, c = 0;
};

struct Ctx {
  U8 n = 0, lim = 127;
  Term t[4];
};

static const int NSEL = 3, KMAX = P_KMAX;
struct Genome {
  vector<Ctx> ctx;
  Term sel[NSEL];
  U8 lr = P_LR, slim = 0;
};  // slim: smaller mixer for the fast mode
static bool operator==(const Ctx& x, const Ctx& y) {
  if (x.n != y.n || x.lim != y.lim) return false;
  for (int i = 0; i < x.n; i++) {
    auto &a = x.t[i], &b = y.t[i];
    if (a.op != b.op || a.q != b.q || a.a != b.a || a.b != b.b || a.c != b.c) return false;
  }
  return true;
}

// ---- x86 instruction tracker (approximate length decoder, 32- and 64-bit) ----
struct XTrack {
  U8 phase = 0, left = 0, imm = 0, op = 0, map = 0, modrm = 0, p66 = 0, rexw = 0;
  U32 hist = 0;
  // records of whole instructions: rec = opcode, map, modrm, size prefixes; ih = its exact bytes; cats = what kind of
  // instruction, 4 bits each
  U32 rec[3] = {}, ih = 0, ph[2] = {}, cats = 0;
  U8 sib = 0, since = 0, rex = 0;
  U16 wide = 0;
  static int kind(int op, int map) {
    if (map == 0) {
      if (op < 0x40) return (op & 7) < 6 ? ((op >> 3) == 7 ? 1 : 2) : 0;
      if (op < 0x50) return 2;
      if (op < 0x60) return 3;
      if (op >= 0x70 && op < 0x80) return 5;
      if (op == 0x84 || op == 0x85 || op == 0xA8 || op == 0xA9) return 1;
      if (op == 0x8D) return 6;
      if ((op >= 0x88 && op < 0x8C) || (op >= 0xA0 && op < 0xA4) || (op >= 0xB0 && op < 0xC0) || op == 0xC6 ||
          op == 0xC7)
        return 4;
      if (op == 0xE8) return 7;
      if (op == 0xE9 || op == 0xEB) return 8;
      if (op == 0xC2 || op == 0xC3) return 9;
      if (op == 0x80 || op == 0x81 || op == 0x83) return 10;
      if (op == 0xCC || op == 0x90) return 11;
      if (op >= 0xC0 && op < 0xD4) return 12;
      if (op == 0xFF) return 13;
      return 0;
    }
    if (map == 1) {
      if ((op & 0xF0) == 0x80) return 5;
      if ((op & 0xF0) == 0x40 || (op & 0xF0) == 0x90) return 14;
      if ((op & 0xF6) == 0xB6) return 4;
    }
    return 15;
  }
  enum { OPC, MODRM, SIB, DISP, IMM };
  static int info(int op, bool m64, bool p66, bool rexw) {  // bit 8: has modrm; low bits: immediate size
    int z = p66 ? 2 : 4;
    const int M = 256;
    if (op < 0x40) {
      int l = op & 7;
      return l < 4 ? M : l == 4 ? 1 : l == 5 ? z : 0;
    }
    if (op < 0x60) return 0;
    switch (op) {
      case 0x62:
      case 0x63:
        return M;
      case 0x68:
        return z;
      case 0x69:
        return M | z;
      case 0x6A:
        return 1;
      case 0x6B:
        return M | 1;
      case 0x9A:
      case 0xEA:
        return m64 ? 0 : 6;
      case 0xA0:
      case 0xA1:
      case 0xA2:
      case 0xA3:
        return m64 ? 8 : 4;
      case 0xA8:
        return 1;
      case 0xA9:
        return z;
      case 0xC0:
      case 0xC1:
      case 0xC6:
        return M | 1;
      case 0xC2:
      case 0xCA:
        return 2;
      case 0xC4:
      case 0xC5:
        return M;
      case 0xC7:
      case 0x81:
        return M | z;
      case 0xC8:
        return 3;
      case 0xCD:
      case 0xD4:
      case 0xD5:
      case 0xEB:
        return 1;
      case 0xE8:
      case 0xE9:
        return 4;
      case 0x80:
      case 0x82:
      case 0x83:
        return M | 1;
      case 0xF6:
      case 0xF7:
      case 0xFE:
      case 0xFF:
        return M;
    }
    if (op < 0x70) return 0;
    if (op < 0x80) return 1;
    if (op < 0x90) return M;
    if (op < 0xB0) return 0;
    if (op < 0xB8) return 1;
    if (op < 0xC0) return rexw ? 8 : z;
    if (op >= 0xD0 && op < 0xD4) return M;
    if (op >= 0xD8 && op < 0xE0) return M;
    if (op >= 0xE0 && op < 0xE8) return 1;
    return 0;
  }
  static int info0F(int op) {
    const int M = 256;
    if (op >= 0x80 && op < 0x90) return 4;
    if (op == 0x05 || op == 0x06 || op == 0x08 || op == 0x09 || op == 0x0B || (op >= 0x30 && op < 0x38) || op == 0x77 ||
        (op >= 0xA0 && op < 0xA3) || (op >= 0xA8 && op < 0xAB) || op >= 0xC8 && op < 0xD0)
      return 0;
    if (op == 0xA4 || op == 0xAC || op == 0xBA || op == 0xC2 || (op >= 0xC4 && op < 0xC7) || (op >= 0x70 && op < 0x74))
      return M | 1;
    return M;
  }
  void done() {
    rec[2] = rec[1];
    rec[1] = rec[0];
    rec[0] = op | map << 8 | modrm << 10 | p66 << 18 | rexw << 19;
    ph[1] = ph[0];
    ph[0] = ih;
    ih = 0;
    const int k = kind(op, map);
    cats = cats << 4 | (U32)k;
    since = k == 9 || k == 11 ? 0 : (U8)min(15, since + 1);
    sib = rex = 0;
    phase = OPC;
    map = 0;
    p66 = rexw = 0;
    left = 0;
  }
  void afterModrm(int disp) {
    if (disp) {
      phase = DISP;
      left = (U8)disp;
    } else
      toImm();
  }
  void toImm() {
    if (imm) {
      phase = IMM;
      left = imm;
    } else
      done();
  }
  void push(int c, bool m64) {
    ih = (ih + (U32)c + 1) * 0x9E3779B1u;
    if (phase == OPC) wide = (U16)(wide - (wide >> 6) + ((c & 0xFB) == 0x48 ? 1023 : 0));
    if (phase == SIB) sib = (U8)c;
    if (phase == OPC && m64 && c >= 0x40 && c < 0x50) rex = (U8)c;
    switch (phase) {
      case OPC: {
        if (!map) {
          if (c == 0x66) {
            p66 = 1;
            return;
          }
          if (c == 0x67 || c == 0xF0 || c == 0xF2 || c == 0xF3 || c == 0x64 || c == 0x65 || c == 0x2E || c == 0x36 ||
              c == 0x3E || c == 0x26)
            return;
          if (m64 && c >= 0x40 && c < 0x50) {
            rexw = (c >> 3) & 1;
            return;
          }
          if (c == 0x0F) {
            map = 1;
            return;
          }
        } else if (map == 1 && (c == 0x38 || c == 0x3A)) {
          map = c == 0x38 ? 2 : 3;
          return;
        }
        op = (U8)c;
        hist = hist << 8 | (U8)(c + map * 37);
        modrm = 0;
        int f = map == 0 ? info(c, m64, p66, rexw) : map == 1 ? info0F(c) : map == 2 ? 256 : 257;
        imm = (U8)(f & 15);
        if (f & 256)
          phase = MODRM;
        else
          toImm();
        return;
      }
      case MODRM: {
        modrm = (U8)c;
        int mod = c >> 6, rm = c & 7, reg = (c >> 3) & 7;
        if (map == 0 && reg < 2 && (op == 0xF6 || op == 0xF7)) imm = op == 0xF6 ? 1 : p66 ? 2 : 4;
        if (mod == 3) {
          toImm();
          return;
        }
        if (rm == 4) {
          phase = SIB;
          return;
        }
        afterModrm(mod == 0 ? (rm == 5 ? 4 : 0) : mod == 1 ? 1 : 4);
        return;
      }
      case SIB: {
        int mod = modrm >> 6;
        afterModrm(mod == 0 ? ((c & 7) == 5 ? 4 : 0) : mod == 1 ? 1 : 4);
        return;
      }
      case DISP:
        if (!--left) toImm();
        return;
      default:
        if (!--left) done();
    }
  }
};

// ---- features of the text/instruction position, updated once per byte ----
struct PosTab {
  vector<U16> t1, t2, t3, t4;
  vector<S32> lp;
  PosTab() : t1(256), t2(65536), t3(65536), t4(65536), lp(65536 + 4096) {}
};  // last two bytes seen after each short context
struct Pos {
  U32 k0 = 0, k1 = 0, k2 = 0, lw = 0;
  U16 i1 = 0, i2 = 0, i3 = 0;
  U32 nest = 0;
  U8 indent = 0, quote = 0, punct = 0, atStart = 1;
  U32 w0 = 0, w1 = 0, w2 = 0, cls = 0, tag = 0, tagTmp = 0;
  S32 lineStart = 0, prevLine = 0, stride = 0;
  // facts about the text and data so far (used by FACT)
  U32 lineH = 0, key = 0, gap0 = 0, gap1 = 0, k3 = 0, e0 = 0, e1 = 0, e2 = 0, follow = 0, zeros = 0, eq4 = 0, eq8 = 0,
      eq2 = 0, first = 0;
  U64 al = 0;
  U8 pc = 0, age = 0, amatch = 0, lastWasWord = 0;
  S32 ap = 0, fs = 0, refEnd = 0, lastZero = 0;
  struct G {
    U32 pre = 0, body = 0;
    S32 at = 0;
    U16 items = 0;
    U8 type = 0;
  } st[8];
  U8 dep = 0;
  // "here": where the present paragraph (or function) began; and the last line that began with the same word
  S32 para = 0, kp = 0, kf = 0, up2 = 0, plen = 0;
  U32 lw0 = 0;
  U8 kon = 0, km = 0;
  template <class PT>
  void facts(const U8* b, int i, PT& T, int k) {
    const int c = b[i];
    const int lc = c >= 'A' && c <= 'Z' ? c + 32 : c;
    const bool word = k <= 3 || k == 6 || c == '_';
    const bool nl = lineStart == i + 1;  // push() has already moved to the new line
    // the line so far, its first word, and the place we are aligned with in the line before
    if (nl) {
      lineH = 0;
      first = 0;
      ap = fs = prevLine;
      refEnd = i + 1;
      amatch = 0;
    } else {
      lineH = (lineH + (U32)c + 1) * 0x2F0B4C47u;
      if (!first && word) first = (U32)k;
      if (refEnd) {
        const bool hit = ap < refEnd && b[ap] == c;
        int np = ap + 1;
        if (!word) {
          int e = min(refEnd, fs + 200), q = fs;
          while (q < e && b[q] != c) q++;
          if (q < e) {
            np = q + 1;
            fs = q + 1;
          }
        }
        amatch = hit ? (U8)min(15, amatch + 1) : 0;
        ap = np;
      }
    }
    // words, the punctuation between them, and the name before = or :
    if (word) {
      if (!lastWasWord) {
        gap1 = gap0;
        gap0 = 0;
      }
      al = al << 8 | (U64)lc;
    } else {
      if (lastWasWord && (c == '=' || c == ':')) key = k1n;
      if (!(c == ' ' && pc == ' ')) gap0 = (gap0 + (U32)c + 1) * 0x3D4D51CBu;
    }
    if (word) k1n = k0;
    if (!word && lastWasWord) {
      k3 = k2p;
      k2p = k2;
    }
    // words joined by single spaces only
    if (k == 1 || k == 2 || k == 6)
      e0 = (e0 + (U32)lc + 1) * 0x9E3779B1u;
    else if ((c == ' ' || c == '\n') && lastWasWord) {
      e2 = e1;
      e1 = e0;
      e0 = 0;
    } else if (c != '\'' && !(c == '\n' && pc == ' '))
      e0 = e1 = e2 = 0;
    // the same key: align with the last line that began with the same first word
    if (nl) {
      if (i > 0 && b[i - 1] == '\n') para = i + 1;
      plen = lineStart - prevLine;
      kon = 0;
      km = 0;
      lw0 = 0;
    } else if (!lw0 && !word && lastWasWord) {
      lw0 = k1n | 1;
      S32& e = T.lp[65536 + (lw0 * 0x9E3779B1u >> 20)];
      if (e) {
        kp = e - 1 + (i + 1 - lineStart);
        kf = kp;
        kon = kp < lineStart;
      }
      e = lineStart + 1;
    } else if (kon) {
      const bool hit = b[kp] == c;
      int np = kp + 1;
      if (!word) {
        int e = min(lineStart, kf + 200), q = kf;
        while (q < e && b[q] != c && b[q] != '\n') q++;
        if (q < e && b[q] == c) {
          np = q + 1;
          kf = q + 1;
        }
      }
      km = hit ? (U8)min(15, km + 1) : 0;
      kp = np;
      if (kp >= lineStart || b[kp - 1] == '\n') kon = 0;
    }
    if (code().phase == XTrack::OPC && code().since == 0 && x64.wide + x32.rec[0] > 0 && !lastWasWord &&
        (c == 0xC3 || c == 0xCC))
      para = i + 1;
    // brackets and quotes: what stood before the opening one, what came since
    G& g = st[dep];
    g.body = (g.body + (U32)c + 1) * 0x9E3779B1u;
    if (c == ',' || c == ';') g.items++;
    const bool q = c == '"' || c == '\'' || c == '`';
    if (k == 8 || (q && g.type != c)) {
      if (dep == 7) {
        for (int j = 1; j < 7; j++) st[j] = st[j + 1];
        dep--;
      }
      G n;
      n.at = i;
      n.type = (U8)c;
      n.pre = lastWasWord ? k1n * 31 + (U32)c : (U32)g.items * 256 + pc + 7;
      st[++dep] = n;
    } else if ((k == 9 || (q && g.type == c)) && dep) {
      dep--;
      st[dep].body = (st[dep].body + 77) * 0x9E3779B1u;
    }
    // what followed this word the last time, and how long ago that was
    {
      U32 h = tokH >> 16;
      if (tokH) T.t4[h] = (U16)(T.t4[h] << 8 | c);
      tokH = word ? (k0 ? k0 : 1) * 0x85EBCA6Bu : (gap0 ^ k1 * 31) * 0x85EBCA6Bu;
      h = tokH >> 16;
      follow = T.t4[h];
      int a = i - T.lp[h], l = 0;
      while (a > 3 && l < 15) {
        a >>= 1;
        l++;
      }
      age = (U8)l;
      T.lp[h] = i;
    }
    // structure of binary data
    zeros = zeros << 1 | (c == 0);
    if (!c) lastZero = i;
    auto B = [&](int d) { return i >= d ? b[i - d] : 0; };
    eq2 = eq2 << 1 | (c == B(2));
    eq4 = eq4 << 1 | (c == B(4));
    eq8 = eq8 << 1 | (c == B(8));
    pc = (U8)c;
    lastWasWord = word;
  }
  U32 k1n = 0, k2p = 0, tokH = 0;
  const XTrack& code() const { return x64.wide > 3000 ? x64 : x32; }
  U32 fact(int a, const U8* b, int i) const {
    const G& g = st[dep];
    const int up = refEnd && ap < refEnd ? b[ap] : 256;
    switch (a) {
      case 0:
        return lineH;
      case 1:
        return key;
      case 2:
        return gap0;
      case 3:
        return gap0 * 31 + gap1;
      case 4:
        return (U32)(al & 0xffffff);
      case 5:
        return (U32)al;
      case 6:
        return (U32)((al & 0xffffffffffull) * 0x9E3779B97F4A7C15ull >> 32);
      case 7:
        return k3;
      case 8:
        return e0 * 31 + e1;
      case 9:
        return (e0 * 31 + e1) * 31 + e2;
      case 10:
        return (U32)up;
      case 11:
        return (U32)up << 4 | amatch;
      case 12:
        return g.pre;
      case 13:
        return g.body;
      case 14:
        return (U32)min<int>(g.items, 255) << 8 | g.type;
      case 15:
        return follow;
      case 16:
        return follow & 255;
      case 17:
        return age;
      case 18:
        return zeros & 0xffff;
      case 19:
        return zeros & 255;
      case 20:
        return eq4 & 0xff;
      case 21:
        return eq8 & 0xff;
      case 22:
        return eq2 & 0xff;
      case 23:
        return (U32)min(31, i - 1 - lastZero);
      case 24:
        return first << 8 | (U32)min(255, i - lineStart);
      case 25:
        return dep ? st[dep - 1].pre : 0;
      case 26:
        return e0;
      case 27:
        return (eq4 & 15) << 8 | (zeros & 255);
      case 28:
        return (U32)lineStart + 1;
      case 29:
        return (U32)i >> 10;
      case 30:
        return (U32)i >> 8;
      case 31:
        return (U32)i >> 12;
      case 32:
        return (U32)g.at + 1;
      case 33:
        return (U32)para + 1;
      case 34:
        return lw0;
      case 35:
        return kon ? b[kp] + 1u : 0;
      case 36:
        return kon ? (b[kp] + 1u) << 4 | km : 0;
      case 37:
        return kon && kp + 1 < lineStart ? (b[kp] | b[kp + 1] << 8) + 1u : 0;
      case 38:
        return (U32)min(255, plen) << 8 | (U32)min(255, i - lineStart);
      default:
        return 0;
    }
  }
  U8 field = 0, inTag = 0;
  XTrack x32, x64;
  static int klass(int c) {
    if (c >= 'a' && c <= 'z') return 1;
    if (c >= 'A' && c <= 'Z') return 2;
    if (c >= '0' && c <= '9') return 3;
    if (c == ' ') return 4;
    if (c == '\n' || c == '\r') return 5;
    if (c >= 128) return 6;
    if (c < 32) return 7;
    if (c == '<' || c == '(' || c == '[' || c == '{') return 8;
    if (c == '>' || c == ')' || c == ']' || c == '}') return 9;
    if (c == '"' || c == '\'') return 10;
    if (c == ',' || c == ';' || c == ':' || c == '.') return 11;
    if (c == '/' || c == '\\') return 12;
    if (c == '=' || c == '-' || c == '_') return 13;
    return 14;
  }
  template <class PT>
  void push(const U8* b, int i, PT& T) {
    int c = b[i], k = klass(c);
    int p1 = i > 0 ? b[i - 1] : 0, p2 = i > 1 ? b[i - 2] : 0, p3 = i > 2 ? b[i - 3] : 0;
    auto H3 = [](int x, int y, int z) { return ((U32)(x | y << 8 | z << 16) * 0x9E3779B1u) >> 16; };
    auto put = [&](U16& v) { v = (U16)(v << 8 | c); };
    put(T.t1[p1]);
    put(T.t2[p1 | p2 << 8]);
    put(T.t3[H3(p1, p2, p3)]);
    i1 = T.t1[c];
    i2 = T.t2[c | p1 << 8];
    i3 = T.t3[H3(c, p1, p2)];
    if (k <= 3 || k == 6 || c == '_')
      k0 = (k0 + (U32)c + 1) * 0x3D4D51CBu;
    else if (k0) {
      k2 = k1;
      k1 = k0;
      k0 = 0;
      if (!lw) lw = k1;
    }
    if (c == '\n') {
      lw = 0;
      indent = 0;
      atStart = 1;
      quote = 0;
    } else if (atStart) {
      if (c == ' ')
        indent++;
      else if (c == '\t')
        indent += 8;
      else
        atStart = 0;
    }
    if (k == 8)
      nest = nest << 4 | (U32)((c >> 3) & 15);
    else if (k == 9)
      nest >>= 4;
    else if (k == 10)
      quote = quote == c ? 0 : quote ? quote : (U8)c;
    if (k >= 8 || k == 5) punct = (U8)c;
    cls = cls << 4 | (U32)k;
    if (k == 1 || k == 2 || k == 6)
      w0 = (w0 + (U32)(c | 32) + 1) * 0x2F0B4C47u;
    else if (w0) {
      w2 = w1;
      w1 = w0;
      w0 = 0;
    }
    if (stride ? i + 1 - lineStart >= stride : c == '\n') {
      prevLine = lineStart;
      lineStart = i + 1;
      field = 0;
    } else if (c == ',' || c == '\t' || c == ' ' || c == '|' || c == ';')
      field++;
    if (c == '<') {
      inTag = 1;
      tagTmp = 0;
    } else if (inTag) {
      if (c == '>' || c == ' ') {
        inTag = 0;
        tag = tagTmp;
      } else
        tagTmp = (tagTmp + (U32)c + 1) * 0x3D4D51CBu;
    }
    x32.push(c, false);
    x64.push(c, true);
    facts(b, i, T, k);
  }
};

static inline int rd16(const U8* b, int i) {
  return i < 0 ? 0 : (S16)(b[i] | b[i + 1] << 8);
}

struct Exp {
  U8 byte = 0, len = 0;
};  // expected next byte from the match models, len 0 = none
static inline U32 evalTerm(const Term& t, const U8* b, int i, const Pos& p, const Exp& e) {
  auto B = [&](int l) -> int { return i >= l && l > 0 ? b[i - l] : 0; };
  switch (t.op) {
    case BYTE:
      return (U32)B(t.a) >> t.q;
    case COL:
      return (U32)(i % max<int>(1, t.a));
    case LIN:
      return (U32)((B(t.a) + B(t.b) - B(t.c)) & 255) >> t.q;
    case DIFF:
      return (U32)((B(t.a) - B(t.b)) & 255) >> t.q;
    case WORD:
      return t.a == 0   ? p.w0
             : t.a == 1 ? p.w1
             : t.a == 2 ? p.w0 * 31 + p.w1
             : t.a == 3 ? p.w0 * 31 + p.w2
                        : (p.w0 * 31 + p.w1) * 31 + p.w2;
    case ORD: {
      U32 h = 0;
      for (int k = 1; k <= t.a; k++) h = (h + (U32)B(k) + 1) * 0x9E3779B1u;
      return h;
    }
    case AVG:
      return (U32)((B(t.a) + B(t.b)) >> 1) >> t.q;
    case LINECOL:
      return (U32)min(255, i - p.lineStart);
    case ABOVE: {
      int j = p.prevLine + (i - p.lineStart) + (int)t.a - 1;
      return j < p.lineStart && j >= 0 ? b[j] : 256u;
    }
    case W16: {
      int o = i & 1, k = i - o;
      auto S = [&](int l) { return rd16(b, k - 2 * l); };
      int v =
          t.b ? S(max<int>(1, t.a)) + S(t.b) - S(max<int>(1, t.c)) : 2 * S(max<int>(1, t.a)) - S(2 * max<int>(1, t.a));
      return ((U32)(v + 131072) >> t.q) * 2 + (U32)o + (o ? (U32)(B(1) >> 4) << 20 : 0);
    }
    case FIELD:
      return p.field;
    case X86: {
      const XTrack& x = t.b == 2 ? p.code() : t.b ? p.x64 : p.x32;
      U32 s = x.phase | (U32)x.left << 3 | (U32)x.map << 7;
      U32 op = x.phase == XTrack::OPC ? 0 : x.op;
      const U32 so = s << 8 | op;
      auto H = [](U32 a, U32 b) { return (a ^ b * 0x9E3779B1u) * 0x2F0B4C47u; };
      const U32 OP = 0x3ff, OR_ = 0x3ff | 0xF8 << 10, last = x.phase >= XTrack::DISP && i ? b[i - 1] + 1 : 0;
      switch (t.a) {
        case 0:
          return s << 8 | op;
        case 1:
          return (s << 8 | op) << 8 | x.modrm;
        case 2:
          return (s << 16) + (x.hist & 0xffff);
        case 3:
          return (s * 0x2F0B4C47u) ^ (x.hist & 0xffffff) * 0x9E3779B1u ^ x.modrm;
        case 4:
          return s << 8 | x.modrm;
        case 5:
          return s * 0x3D4D51CBu + x.hist;
        case 6:
          return H(s, x.ih);
        case 7:
          return H(H(s, x.ih), x.rec[0] & OP);
        case 8:
          return H(H(so, x.modrm >> 3), x.rec[0]);
        case 9:
          return H(H(so, x.rec[0] & OR_), x.rec[1] & OR_);
        case 10:
          return H(so, x.cats & 0xfff);
        case 11:
          return H(s, x.cats & 0xfffff);
        case 12:
          return H(H(so, x.rec[0]), x.rec[1]);
        case 13:
          return H(H(H(s, x.ih), x.rec[0] & OP), x.rec[1] & OP);
        case 14:
          return H(H(so, x.modrm), last);
        case 15:
          return H(H(so, x.modrm & 0xC7), (U32)x.sib | (U32)x.rex << 8);
        case 16:
          return H(so, (x.rec[0] >> 13 & 7) | (x.rec[0] >> 10 & 7) << 3 | (U32)x.modrm << 6);
        case 17:
          return s << 8 | (U32)x.since << 4 | (x.cats & 15);
        case 18:
          return H(H(s, x.ih), x.ph[0]);
        case 19:
          return H(H(H(s, x.ih), x.ph[0]), x.ph[1]);
        case 20:
          return H(H(so, last), x.rec[0] & OP);
        default:
          return H(H(H(so, x.rec[0] & OP), x.rec[1] & OP), x.rec[2] & OP);
      }
    }
    case EXPECT:
      return e.len ? (U32)e.byte << 8 | min<int>(e.len, t.a) : 0;
    case CLASS:
      return t.a >= 8 ? p.cls : p.cls & ((1u << (4 * t.a)) - 1);
    case TAG:
      return p.tag;
    case INDIR:
      return t.a == 0   ? p.i1 | (U32)B(1) << 16
             : t.a == 1 ? p.i2
             : t.a == 2 ? p.i2 | (U32)B(1) << 16
             : t.a == 3 ? p.i3
                        : (p.i2 & 255u) | (p.i3 & 255u) << 8 | (p.i1 & 255u) << 16;
    case NEST:
      return t.a == 0   ? p.nest
             : t.a == 1 ? p.indent
             : t.a == 2 ? p.punct
             : t.a == 3 ? p.punct | (U32)p.quote << 8 | (p.nest & 15) << 16
                        : (p.nest & 255) | (U32)p.indent << 8;
    case TOKEN:
      return t.a == 0   ? p.k0
             : t.a == 1 ? p.k1
             : t.a == 2 ? p.k0 * 31 + p.k1
             : t.a == 3 ? p.k0 * 31 + p.k2
             : t.a == 4 ? p.k0 * 31 + p.lw
                        : (p.k0 * 31 + p.k1) * 31 + p.k2;
    case FACT:
      return p.fact(t.a, b, i);
    case MED: {
      int x = B(t.a), y = B(t.b), z = B(t.c), v = z >= max(x, y) ? min(x, y) : z <= min(x, y) ? max(x, y) : x + y - z;
      return (U32)v >> t.q;
    }
  }
  return 0;
}

static inline U32 ctxHash(const Ctx& c, const U8* b, int i, const Pos& p, const Exp& e) {
  U32 h = c.n * 0x3D4D51CBu;
  for (int k = 0; k < c.n; k++) {
    h = (h ^ evalTerm(c.t[k], b, i, p, e)) * 0x9E3779B1u;
    h ^= h >> 15;
  }
  return h * 0x85EBCA6Bu;
}

struct MatchIn {
  U8 e[2] = {0, 0}, bk[2] = {0, 0};
  Exp ex;
};  // everything the mixer needs from the match models
struct ByteCx {
  int c1, c2, sel[NSEL], mk;
  U8 eb;
  bool he;
};  // mixer/APM selectors fixed for one byte
static inline ByteCx byteCx(const Genome& g, const U8* b, int i, const Pos& p, const MatchIn& m) {
  ByteCx c;
  c.c1 = i > 0 ? b[i - 1] : 0;
  c.c2 = i > 1 ? b[i - 2] : 0;
  for (int k = 0; k < NSEL; k++) {
    U32 s = evalTerm(g.sel[k], b, i, p, m.ex);
    s ^= s >> 16;
    c.sel[k] = (int)((s ^ (s >> 8)) & 255);
  }
  int l = m.ex.len;
  c.mk = l < 8 ? l : l < 16 ? 8 + (l - 8) / 4 : l < 32 ? 10 + (l - 16) / 8 : l < 255 ? 12 + (l >= 96) : 14;
  c.eb = m.ex.byte;
  c.he = l > 0;
  return c;
}

static inline int nodeOf(int c0, int bp) {
  return bp < 4 ? c0 : (c0 & ((1 << (bp - 4)) - 1)) | 1 << (bp - 4);
}

static inline U32 split(U32 lo, U32 hi, U32 p) {
  return lo + (U32)(((U64)(hi - lo) * p) >> 16);
}

static void putTerm(vector<U8>& o, const Term& t) {
  o.push_back((U8)(t.op | (t.a > 255 || t.b > 255 || t.c > 255 ? 128 : 0)));
  auto P = [&](int v) {
    o.push_back((U8)v);
    if (o.size() && (t.a > 255 || t.b > 255 || t.c > 255)) o.push_back((U8)(v >> 8));
  };
  static const U8 F[NOPS] = {9, 1, 15, 11, 1, 1, 11, 0, 1, 15, 0, 3, 1, 1, 0, 15, 1, 1, 1, 1};
  U8 f = F[t.op];
  if (f & 1) P(t.a);
  if (f & 2) P(t.b);
  if (f & 4) P(t.c);
  if (f & 8) o.push_back(t.q);
}

struct In {
  const vector<U8>& z;
  size_t p = 0;
  U8 get() {
    if (p >= z.size()) throw runtime_error("archive is truncated");
    return z[p++];
  }
};

static Term getTerm(In& in) {
  Term t;
  U8 o = in.get();
  bool w = o & 128;
  t.op = o & 127;
  if (t.op >= NOPS) throw runtime_error("bad archive: unknown operation");
  auto G = [&]() -> U16 {
    U16 v = in.get();
    if (w) v = (U16)(v | in.get() << 8);
    return v;
  };
  static const U8 F[NOPS] = {9, 1, 15, 11, 1, 1, 11, 0, 1, 15, 0, 3, 1, 1, 0, 15, 1, 1, 1, 1};
  U8 f = F[t.op];
  if (f & 1) t.a = G();
  if (f & 2) t.b = G();
  if (f & 4) t.c = G();
  if (f & 8) t.q = in.get() & 31;
  return t;
}

static Term T(Op o, int a = 0, int b = 0, int c = 0, int q = 0) {
  Term t;
  t.op = o;
  t.q = (U8)q;
  t.a = (U16)a;
  t.b = (U16)b;
  t.c = (U16)c;
  return t;
}

static Ctx C(initializer_list<Term> l, int lim = 127) {
  Ctx c;
  c.lim = (U8)lim;
  for (auto& t : l) c.t[c.n++] = t;
  return c;
}

struct NamedGenome {
  string name;
  Genome g;
  vector<float> fp;
};

static const int NF =
    256 + 24;  // content fingerprint: byte histogram + how often bytes repeat / nearly repeat at 12 distances
static vector<float> blockFeat(const vector<U8>& d, size_t a, size_t e) {
  vector<float> f(NF);
  size_t n = e - a;
  vector<int> h(256);
  int eq[12] = {}, nr[12] = {};
  static const int L[12] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 28, 32, 64};
  for (size_t i = a; i < e; i++) {
    h[d[i]]++;
    for (int l = 0; l < 12; l++)
      if (i >= a + L[l]) {
        int x = abs(d[i] - d[i - L[l]]);
        eq[l] += !x;
        nr[l] += x < 8;
      }
  }
  for (int c = 0; c < 256; c++) f[c] = sqrtf((float)h[c] / n);
  for (int l = 0; l < 12; l++) {
    f[256 + l] = (float)eq[l] / n;
    f[268 + l] = 0.5f * nr[l] / n;
  }
  return f;
}

static float featDist(const vector<float>& a, const vector<float>& b) {
  float s = 0;
  for (int i = 0; i < NF; i++) s += (a[i] - b[i]) * (a[i] - b[i]);
  return s;
}

// ready-made models, from the text built into the program
static vector<NamedGenome> loadLibrary() {
  vector<NamedGenome> L;
  string t = resource(1);
  const char* p = t.c_str();
  auto word = [&] {
    while (*p && (unsigned char)*p <= 32) p++;
    const char* a = p;
    while ((unsigned char)*p > 32) p++;
    return string(a, p);
  };
  auto num = [&] {
    string w = word();
    if (w.empty()) throw runtime_error("the built-in library is damaged");
    return atoi(w.c_str());
  };
  auto rt = [&] {
    int o = num(), q = num(), a = num(), b = num(), c = num();
    if (o < 0 || o >= NOPS) throw runtime_error("the built-in library is damaged");
    return T((Op)o, a, b, c, q);
  };
  for (;;) {
    string w = word();
    if (w.empty()) break;
    if (w != "G") throw runtime_error("the built-in library is damaged");
    NamedGenome n;
    n.name = word();
    n.g.lr = (U8)num();
    int K = num();
    for (auto& s : n.g.sel) s = rt();
    while (K--) {
      Ctx c;
      int cn = num();
      c.lim = (U8)num();
      while (cn--) c.t[c.n++] = rt();
      n.g.ctx.push_back(c);
    }
    const char* back = p;
    string f = word();
    if (!f.empty() && f[0] == 'F') {
      for (int i = 0; i < NF; i++) num();
    } else
      p = back;
    L.push_back(n);
  }
  return L;
}

static double nowS() {
  return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count();
}
