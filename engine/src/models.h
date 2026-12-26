// Choosing a model for a group of files: ready-made ones, a hand-made one for pictures, and evolution by blame.
#pragma once
#include "coder.h"
#include "themes.h"
static Genome picture() {
  Genome g;
  auto AB = [](int a) { return T(ABOVE, a); };
  auto BY = [](int a, int q = 0) { return T(BYTE, a, 0, 0, q); };
  for (int o : {0, 1, 2, 3, 4, 6}) g.ctx.push_back(C({T(ORD, o)}));
  g.ctx.push_back(C({AB(1)}));
  g.ctx.push_back(C({AB(1), BY(1)}));
  g.ctx.push_back(C({AB(1), BY(3)}));
  g.ctx.push_back(C({AB(1), BY(4)}));
  g.ctx.push_back(C({AB(1), AB(2)}));
  g.ctx.push_back(C({AB(1), AB(0)}));
  g.ctx.push_back(C({AB(1), AB(2), AB(3), AB(4)}));
  g.ctx.push_back(C({AB(1), AB(2), BY(1), BY(2)}));
  g.ctx.push_back(C({AB(1), AB(0), BY(1)}));
  g.ctx.push_back(C({AB(1), AB(4), BY(3)}));
  g.ctx.push_back(C({AB(1), AB(5), BY(4)}));
  for (int d : {3, 4}) {
    g.ctx.push_back(C({BY(d)}));
    g.ctx.push_back(C({BY(d), BY(2 * d)}));
    g.ctx.push_back(C({BY(1), BY(d)}));
    g.ctx.push_back(C({BY(1), BY(2), BY(d)}));
    g.ctx.push_back(C({BY(d, 2), BY(1, 2), AB(1)}));
  }
  g.ctx.push_back(C({T(LINECOL)}));
  g.ctx.push_back(C({T(LINECOL), AB(1)}));
  g.ctx.push_back(C({BY(1, 3), BY(2, 3), BY(3, 3), BY(4, 3)}));
  g.ctx.push_back(C({AB(1), T(ORD, 3)}));
  g.ctx.push_back(C({AB(1), T(ORD, 6)}));
  while (g.ctx.size() < 32) g.ctx.push_back(C({AB((int)g.ctx.size() - 28), T(ORD, 1)}, 30));
  g.sel[0] = AB(1);
  g.sel[1] = BY(4);
  g.sel[2] = BY(3);
  return g;
}

static double trial(const Genome& g, const vector<U8>& d) {
  Eng m(g, 14);
  m.ready(d.data());
  return feedE(m, 0, (int)d.size());
}

// Evolution by blame: one run over a sample scores every context of a large pool by the extra cost each prediction
// would have had without it.
static double blame(const Genome& g, const vector<U8>& d, int n, int bits, vector<double>* val) {
  Eng e(g, bits);
  const int NIe = e.ni, NXe = e.nx, L = e.ls;
  e.ready(d.data());
  const int K = e.K;
  if (val) val->assign(K, 0);
  double cost = 0;
  vector<float> con(NXe), c(K);
  vector<int> map(NXe);
  {
    for (int q = 0; q < NXe / 16; q++)
      for (int z = 0; z < 16; z++) {
        int l = z / 8, i = z % 8;
        map[q * 16 + z] = q * 16 + (i < 4 ? l * 4 + i : 8 + l * 4 + i - 4);
      }
  }
  for (int i = 0; i < n; i++) {
    e.startByte(i);
    if (!(i & 1023) && gStop) throw Stopped();
    int c0 = 1;
    const bool look = val && i % 4 == 0 && i > n / 10;
    for (int k = 0; k < 8; k++) {
      int y = d[i] >> (7 - k) & 1, p = e.predict(c0, k);
      cost += COST[y ? p : 65536 - p];
      if (look) {
        float g1[24] = {};
        const S32* T = e.top;
        if (e.small)
          for (int j = 0; j < L; j++) g1[j] = (float)T[48 + e.topS * 24 + j];
        else {
          for (int j = 0; j < L; j++) g1[j] = T[24 + j];
          for (int s = 0; s < L; s++) {
            const S32* m = e.top + 48 + (size_t)e.cs[s] * 24;
            const float t = (T[s] - T[24 + s]) / 65536.f;
            for (int j = 0; j < L; j++) g1[j] += t * m[j];
          }
        }
        fill(con.begin(), con.end(), 0.f);
        fill(c.begin(), c.end(), 0.f);
        const int m = NIe * K, NV = min(NXe, (m + 15) & ~15);
        float st = 0;
        for (int j = 0; j < L; j++) {
          st += g1[j] / 65536.f * e.o[j];
          const S16* w = e.cur[j];
          const float t = g1[j] / 65536.f / 16384.f;
          for (int z = 0; z < NV; z++) con[z] += t * w[z];
        }
        for (int z = 0; z < NV; z++) {
          int q = map[z];
          if (q < m) c[q % K] += con[z] * e.xs[z];
        }
        const int b0 = clampst((int)st), base = SQ[b0 + 2048];
        const float L0 = COST[y ? base : 65536 - base];
        for (int q = 0; q < K; q++) {
          int p2 = SQ[clampst((int)(st - c[q])) + 2048];
          (*val)[q] += COST[y ? p2 : 65536 - p2] - L0;
        }
      }
      e.update(y);
      c0 = c0 * 2 + y;
    }
  }
  return cost;
}

static Term rterm(mt19937& r) {
  auto R = [&](int n) { return (int)(r() % n); };
  switch (R(18)) {
    case 0:
    case 1:
      return T(ORD, 1 + R(6));
    case 2:
    case 3:
      return T(BYTE, 1 + (R(3) ? R(6) : R(16)), 0, 0, R(3) ? 0 : R(6));
    case 4:
    case 5:
    case 6:
    case 7:
      return T(FACT, R(28));
    case 8:
    case 9:
      return T(TOKEN, R(6));
    case 10:
      return T(WORD, R(5));
    case 11:
      return T(CLASS, 1 + R(8));
    case 12:
      return T(INDIR, R(5));
    case 13:
      return T(NEST, R(5));
    case 14:
      return R(2) ? T(EXPECT, 1 + R(24)) : T(LINECOL);
    case 15:
      return T(X86, R(22), R(4) ? 2 : R(2));
    case 16:
      return R(2) ? T(ABOVE, R(4)) : T(COL, 2 << R(4));
    default:
      return R(3) ? T(DIFF, 1 + R(4), 1 + R(8)) : T(TAG);
  }
}

static Ctx child(const Genome& g, const vector<int>& good, mt19937& r) {
  auto pick = [&] {
    size_t a = r() % good.size(), b = r() % good.size();
    return g.ctx[good[min(a, b)]];
  };
  Ctx c = pick();
  switch (r() % 6) {
    case 0: {
      Ctx d = pick();
      if (d.n) {
        if (c.n < 4)
          c.t[c.n++] = d.t[r() % d.n];
        else
          c.t[r() % 4] = d.t[r() % d.n];
      }
      break;
    }
    case 1:
    case 2:
      if (c.n < 4)
        c.t[c.n++] = rterm(r);
      else
        c.t[r() % 4] = rterm(r);
      break;
    case 3:
      if (c.n > 1) {
        int k = r() % c.n;
        c.t[k] = c.t[--c.n];
      } else
        c.t[0] = rterm(r);
      break;
    case 4:
      if (c.n) c.t[r() % c.n] = rterm(r);
      break;
    default:
      c.n = 1 + r() % 3;
      for (int k = 0; k < c.n; k++) c.t[k] = rterm(r);
  }
  if (r() % 8 == 0) c.lim = c.lim == 127 ? 30 : 127;
  for (int k = c.n; k < 4; k++) c.t[k] = Term();
  return c;
}

static string ckey(const Ctx& c) {
  string s(1, (char)c.lim);
  vector<string> t;
  for (int k = 0; k < c.n; k++) {
    char b[60];
    sprintf(b, "%d,%d,%d,%d,%d;", c.t[k].op, c.t[k].q, c.t[k].a, c.t[k].b, c.t[k].c);
    t.push_back(b);
  }
  sort(t.begin(), t.end());
  for (auto& x : t) s += x;
  return s;
}

static Genome evolveBlame(Genome g, const vector<NamedGenome>& lib, const vector<U8>& smp, int gens, int seed, int KEEP,
                          int slim) {
  vector<U8> d(smp);
  const int n = (int)d.size();
  d.resize(n + 16);
  vector<U8> t(d.begin(), d.begin() + min(n, 60000));
  vector<pair<double, int>> r;
  for (size_t i = 0; i < lib.size(); i++) {
    Genome q = lib[i].g;
    q.slim = (U8)slim;
    r.push_back({trial(q, t), (int)i});
  }
  sort(r.begin(), r.end());
  g = lib[r[0].second].g;
  g.lr = 2;
  g.slim = (U8)slim;
  set<string> seen;
  Genome h = g;
  h.ctx.clear();
  auto add = [&](const Ctx& c, int cap) {
    if ((int)h.ctx.size() < cap && seen.insert(ckey(c)).second) h.ctx.push_back(c);
  };
  for (auto& q : r)
    for (auto& c : lib[q.second].g.ctx) add(c, 64);
  for (auto& x : themes())
    for (auto& c : x.second) add(c, KM);
  g = h;
  mt19937 rn(seed);
  auto grow = [&] {
    vector<int> good(g.ctx.size());
    iota(good.begin(), good.end(), 0);
    Genome p = g;
    for (int k = 0; (int)g.ctx.size() < KM && k < 5000; k++) {
      Ctx c = child(p, good, rn);
      if (seen.insert(ckey(c)).second) g.ctx.push_back(c);
    }
  };
  for (int it = 0; it <= gens; it++) {
    if (it) grow();
    while (g.ctx.size() & 7) g.ctx.pop_back();
    vector<double> v;
    blame(g, d, n, slim ? 14 : 15, &v);
    vector<int> o(g.ctx.size());
    iota(o.begin(), o.end(), 0);
    stable_sort(o.begin(), o.end(), [&](int a, int b) { return v[a] > v[b]; });
    Genome k = g;
    k.ctx.clear();
    for (int i = 0; i < min<int>(KEEP, (int)o.size()); i++) k.ctx.push_back(g.ctx[o[i]]);
    g = k;
  }
  return g;
}

// contexts known to the program are stored as a number, the rest in full
static vector<Ctx> pool(const vector<NamedGenome>& lib) {
  vector<Ctx> P;
  set<string> s;
  for (auto& l : lib)
    for (auto& c : l.g.ctx)
      if (s.insert(ckey(c)).second) P.push_back(c);
  for (auto& x : themes())
    for (auto& c : x.second)
      if (s.insert(ckey(c)).second) P.push_back(c);
  return P;
}

static void putModel(vector<U8>& o, const Genome& g, const vector<Ctx>& P) {
  o.push_back((U8)(g.lr | g.slim << 6));
  for (auto& s : g.sel) putTerm(o, s);
  o.push_back((U8)g.ctx.size());
  map<string, int> id;
  for (size_t i = 0; i < P.size(); i++) id[ckey(P[i])] = (int)i + 1;
  for (auto& c : g.ctx) {
    auto it = id.find(ckey(c));
    int v = it == id.end() ? 0 : it->second;
    o.push_back((U8)v);
    o.push_back((U8)(v >> 8));
    if (!v) {
      o.push_back((U8)(c.n | (c.lim == 30 ? 8 : 0)));
      for (int k = 0; k < c.n; k++) putTerm(o, c.t[k]);
    }
  }
}

static Genome getModel(In& in, const vector<Ctx>& P) {
  Genome g;
  g.lr = in.get();
  g.slim = g.lr >> 6;
  g.lr &= 3;
  if (g.slim > 2) throw runtime_error("the archive is damaged");
  for (auto& s : g.sel) s = getTerm(in);
  int n = in.get();
  if (n < 1 || n > KM) throw runtime_error("bad archive: model");
  for (int i = 0; i < n; i++) {
    int v = in.get();
    v |= in.get() << 8;
    if (v) {
      if (v > (int)P.size()) throw runtime_error("bad archive: model");
      g.ctx.push_back(P[v - 1]);
      continue;
    }
    Ctx c;
    int f = in.get();
    c.n = f & 7;
    c.lim = f & 8 ? 30 : 127;
    if (c.n > 4) throw runtime_error("bad archive: model");
    for (int k = 0; k < c.n; k++) c.t[k] = getTerm(in);
    g.ctx.push_back(c);
  }
  return g;
}
