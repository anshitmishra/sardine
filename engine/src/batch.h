// One batch: a set of file contents becomes one block of bytes, and back. Batches do not depend on each other.
#pragma once
#include "models.h"
#include "wrap.h"
#include "xfilt.h"
struct Mode {
  string name;
  int contexts, bits, groups, gens;
  size_t sample, starter, batch, piece;
  int slim;
  bool share;
  int grow;
  int photo;  // size of the tables of the photo coder
};  // grow: packed data may become at most this many times larger when taken apart   // starter: bytes of built-in
    // knowledge a group may read first; share: groups may copy from each other (then they are unpacked one after
    // another); piece: largest stream one worker handles, 0 = no limit
static const Mode MODES[3] = {{"fast", 16, 16, 3, -1, 12000, 0, 24u << 20, 2u << 20, 1, false, 6, 16},
                              {"normal", 64, 16, 4, 0, 24000, 120000, 32u << 20, 4u << 20, 1, false, 25, 18},
                              {"best", 128, 17, 4, 8, 170000, ~(size_t)0, 32u << 20, 0, 0, true, 100000, 20}};
struct Item {
  vector<U8> d;
  U32 stride = 0;
  U8 bpp = 0, xf = 0;
};

struct Group {
  vector<int> id;
  size_t tot = 0;
  Genome g;
  bool pic = false;
};

struct Builtin {
  vector<NamedGenome> lib;
  vector<Ctx> pl;
  vector<U8> st[2];
  Builtin() {
    lib = loadLibrary();
    pl = pool(lib);
    for (int k = 0; k < 2; k++) {
      string s = resource(2 + k);
      st[k].assign(s.begin(), s.end());
    }
  }
};

static const Builtin& builtin() {
  static const Builtin b;
  return b;
}

static void putId(vector<U8>& o, int id, int& last) {
  int d = id - last - 1;
  putV(o, (U32)(d >= 0 ? d * 2 : -d * 2 - 1));
  last = id;
}

static int getId(In& q, int& last, int n) {
  U32 v = getV(q);
  last += 1 + (v & 1 ? -(int)(v / 2) - 1 : (int)(v / 2));
  if (last < 0 || last >= n) throw runtime_error("bad index");
  return last;
}

// small blocks (index, rebuilding notes, file list): one ready-made model
static vector<U8> packBlob(const vector<U8>& d) {
  auto& L = builtin().lib;
  vector<U8> z;
  putV(z, (U32)d.size());
  if (d.empty()) return z;
  put4(z, ck32(d.data(), d.size()));
  vector<U8> s(d.begin(), d.begin() + min<size_t>(d.size(), 12000));
  int b = 0;
  double bc = 1e18;
  for (size_t k = 0; k < L.size(); k++) {
    Genome g = L[k].g;
    g.slim = 1;
    double c = trial(g, s);
    if (c < bc) {
      bc = c;
      b = (int)k;
    }
  }
  z.push_back((U8)b);
  Genome g = L[b].g;
  g.slim = 1;
  vector<U8> u = d;
  u.resize(d.size() + 16);
  Eng e(g, 14);
  e.ready(u.data());
  encE(e, 0, (int)d.size(), z);
  return z;
}

static vector<U8> unpackBlob(const vector<U8>& z) {
  auto& L = builtin().lib;
  In in{z};
  U32 n = getV(in);
  if (!n) return {};
  if (n > 1u << 30) throw runtime_error("bad archive");
  U32 c = get4(in);
  int b = in.get();
  if (b >= (int)L.size()) throw runtime_error("bad archive");
  Genome g = L[b].g;
  g.slim = 1;
  vector<U8> u((size_t)n + 16);
  Eng e(g, 14);
  e.ready(u.data());
  decE(e, u.data(), 0, (int)n, z.data() + in.p, z.size() - in.p);
  u.resize(n);
  if (ck32(u.data(), n) != c) throw runtime_error("the archive is damaged");
  return u;
}

static vector<int> cluster(const vector<const vector<U8>*>& F, int G) {
  int n = (int)F.size();
  vector<vector<float>> f(n);
  for (int i = 0; i < n; i++) f[i] = F[i]->empty() ? vector<float>(NF) : blockFeat(*F[i], 0, F[i]->size());
  G = min(G, n);
  vector<vector<float>> c;
  mt19937 r(7);
  vector<float> best(n, 1e9f);
  c.push_back(f[r() % n]);
  while ((int)c.size() < G) {
    double s = 0;
    for (int i = 0; i < n; i++) {
      best[i] = min(best[i], featDist(f[i], c.back()));
      s += (double)best[i] * F[i]->size();
    }
    double x = (r() / 4294967296.0) * s;
    int k = 0;
    while (k < n - 1 && (x -= (double)best[k] * F[k]->size()) > 0) k++;
    c.push_back(f[k]);
  }
  vector<int> a(n);
  for (int it = 0; it < 12; it++) {
    for (int i = 0; i < n; i++) {
      float b = 1e9f;
      for (int k = 0; k < (int)c.size(); k++) {
        float d = featDist(f[i], c[k]);
        if (d < b) {
          b = d;
          a[i] = k;
        }
      }
    }
    for (int k = 0; k < (int)c.size(); k++) {
      vector<double> m(NF);
      double w = 0;
      for (int i = 0; i < n; i++)
        if (a[i] == k) {
          double z = (double)F[i]->size();
          w += z;
          for (int j = 0; j < NF; j++) m[j] += z * f[i][j];
        }
      if (w)
        for (int j = 0; j < NF; j++) c[k][j] = (float)(m[j] / w);
    }
  }
  return a;
}

static vector<U8> sampleOf(const vector<Item>& V, const vector<int>& id, size_t want, int seed) {
  mt19937 r(seed);
  vector<int> o(id);
  mixUp(o.begin(), o.end(), r);
  vector<U8> s;
  for (int i : o) {
    if (s.size() >= want) break;
    auto& f = V[i].d;
    size_t k = min(f.size(), max(want / 4, want / id.size())), a = f.size() > k ? (f.size() - k) / 2 : 0;
    s.insert(s.end(), f.begin() + a, f.begin() + a + k);
  }
  return s;
}

static double after(const Genome& g, const vector<U8>& s, size_t sn, const vector<U8>& x) {
  size_t k = min(sn, (size_t)(g.slim ? 60000 : 200000));
  vector<U8> u(s.end() - k, s.end());
  u.insert(u.end(), x.begin(), x.end());
  u.resize(u.size() + 16);
  Eng e(g, 15);
  e.ready(u.data());
  if (k) feedE(e, 0, (int)k);
  return feedE(e, (int)k, (int)(k + x.size()));
}

static vector<U8> packBatch(const Files& F, const Mode& m, int threads) {
  auto& B = builtin();
  // 1. equal contents once; take packed data (gzip, zip, zlib, PNG) apart; turn distances in program code into
  // addresses
  struct H {
    size_t operator()(const vector<U8>* v) const {
      U64 h = 14695981039346656037ull;
      for (U8 c : *v) h = (h ^ c) * 1099511628211ull;
      return (size_t)(h ^ h >> 29);
    }
  };
  struct Q {
    bool operator()(const vector<U8>* a, const vector<U8>* b) const { return *a == *b; }
  };
  vector<int> ref, uq;
  {
    unordered_map<const vector<U8>*, int, H, Q> seen;
    for (size_t i = 0; i < F.size(); i++) {
      auto it = seen.emplace(&F[i], (int)uq.size());
      if (it.second) uq.push_back((int)i);
      ref.push_back(it.first->second);
    }
  }
  vector<wrapx::Un> un(uq.size());
  parallel(threads, (int)uq.size(), [&](int i) {
    if (gStop) throw Stopped();
    un[i] = wrapx::split(F[uq[i]], m.grow);
  });
  vector<Item> V;
  vector<int> rest;
  vector<vector<int>> raw(un.size());
  {
    unordered_map<string, int> seen;
    auto add = [&](vector<U8>& d, U32 st, U8 bpp) {
      string key((const char*)d.data(), min<size_t>(d.size(), 64));
      key += to_string(d.size()) + "/" + to_string(H()(&d));
      Item x;
      x.stride = st;
      x.bpp = bpp;
      x.d = move(d);
      x.xf = !st && filterProgram(x.d, true);
      auto it = seen.find(key);
      if (it != seen.end() && V[it->second].d == x.d && V[it->second].xf == x.xf) return it->second;
      int id = (int)V.size();
      seen[key] = id;
      V.push_back(move(x));
      return id;
    };
    for (size_t i = 0; i < un.size(); i++) {
      rest.push_back(add(un[i].rest, 0, 0));
      for (auto& p : un[i].part) raw[i].push_back(add(p.raw, p.stride, p.bpp));
    }
  }
  // 2. groups of similar contents, largest first; pictures on their own
  vector<int> pic, oth;
  vector<const vector<U8>*> O;
  for (int i = 0; i < (int)V.size(); i++)
    if (V[i].stride)
      pic.push_back(i);
    else {
      oth.push_back(i);
      O.push_back(&V[i].d);
    }
  vector<Group> G;
  if (!O.empty()) {
    size_t all = 0;
    for (auto* o : O) all += o->size();
    auto a = cluster(O, (int)min<size_t>(m.groups, 1 + all / 500000)); /* small inputs are not worth splitting */
    G.resize(1 + *max_element(a.begin(), a.end()));
    for (size_t i = 0; i < O.size(); i++) {
      auto& x = G[a[i]];
      x.id.push_back(oth[i]);
      x.tot += O[i]->size();
    }
    G.erase(remove_if(G.begin(), G.end(), [](auto& x) { return x.id.empty(); }), G.end());
    stable_sort(G.begin(), G.end(), [](const Group& a, const Group& b) { return a.tot > b.tot; });
  }
  if (!pic.empty()) {
    stable_sort(pic.begin(), pic.end(),
                [&](int a, int b) { return V[a].bpp != V[b].bpp ? V[a].bpp < V[b].bpp : V[a].stride < V[b].stride; });
    Group x;
    x.id = pic;
    x.pic = true;
    for (int i : pic) x.tot += V[i].d.size();
    G.push_back(x);
  }
  if (m.piece) {
    vector<Group> H;
    for (auto& x : G) {
      const size_t k = max<size_t>(1, (x.tot + m.piece - 1) / m.piece), each = x.tot / k + 1;
      Group y;
      y.pic = x.pic;
      for (int i : x.id) {
        if (y.tot && y.tot + V[i].d.size() / 2 > each) {
          H.push_back(y);
          y = Group();
          y.pic = x.pic;
        }
        y.id.push_back(i);
        y.tot += V[i].d.size();
      }
      if (!y.id.empty()) H.push_back(y);
    }
    G = move(H);
  }
  if (G.size() > 250) throw runtime_error("internal error: too many groups");
  const int n = (int)G.size();
  vector<size_t> begin(n + 1);
  for (int k = 0; k < n; k++) begin[k + 1] = begin[k] + G[k].tot;
  // 3. each group: choose a model, perhaps read a built-in starter, code everything as one stream
  vector<vector<U8>> out(n);
  parallel(threads, n, [&](int q) {
    auto& x = G[q];
    vector<U8> u;
    const size_t w = m.share ? begin[q] : 0;
    u.reserve(w + x.tot + 16);
    if (w)
      for (int k = 0; k < q; k++)
        for (int i : G[k].id) u.insert(u.end(), V[i].d.begin(), V[i].d.end());
    vector<pair<int, int>> seg;
    const size_t dn = x.tot;
    auto s = sampleOf(V, x.id, m.sample, 5);
    if (x.pic) {
      x.g = picture();
      if ((int)x.g.ctx.size() > m.contexts && m.slim == 1) {
        Genome p = x.g;
        p.ctx.clear();
        for (int i : {1, 2, 3, 6, 7, 8, 9, 10, 12, 13, 14, 17, 18, 22, 23, 27}) p.ctx.push_back(x.g.ctx[i]);
        x.g = p;
      }
      set<string> h;
      for (auto& c : x.g.ctx) h.insert(ckey(c));
      if (!m.slim)
        for (auto& l : B.lib)
          for (auto& c : l.g.ctx)
            if (x.g.ctx.size() < 64 && h.insert(ckey(c)).second) x.g.ctx.push_back(c);
    } else if (m.gens < 0) {
      double bc = 1e18;
      for (auto& l : B.lib) {
        Genome g = l.g;
        if ((int)g.ctx.size() > m.contexts) g.ctx.resize(m.contexts);
        g.slim = m.slim;
        double c = trial(g, s);
        if (c < bc) {
          bc = c;
          x.g = g;
        }
      }
    } else
      x.g = evolveBlame(B.lib[0].g, B.lib, s, m.gens, 3 + q, m.contexts, m.slim);
    x.g.slim = (U8)m.slim;
    Eng::pad(x.g);
    {
      vector<U8> gm;
      putModel(gm, x.g, B.pl);
      In gi{gm};
      x.g = getModel(gi, B.pl);
    }  // use the model exactly as the unpacker will read it
    int use = 0;
    size_t sn = 0;
    const size_t may = min(m.starter, (size_t)300000 + dn * 8);
    if (may && !x.pic && dn > 4000) {
      vector<U8> sm(s.begin(), s.begin() + min<size_t>(s.size(), 60000));
      double b = after(x.g, {}, 0, sm) * 0.985;
      for (int k = 0; k < 2; k++) {
        double c = after(x.g, B.st[k], min(may, B.st[k].size()), sm);
        if (c < b) {
          b = c;
          use = k + 1;
        }
      }
      if (use) sn = min(may, B.st[use - 1].size());
    }
    int bt = m.bits;
    while (bt > 14 && ((size_t)1 << (bt + 1)) > dn + sn) bt--;
    if (use) u.insert(u.end(), B.st[use - 1].end() - sn, B.st[use - 1].end());
    for (int i : x.id) {
      if (V[i].stride) seg.push_back({(int)u.size(), (int)V[i].stride});
      u.insert(u.end(), V[i].d.begin(), V[i].d.end());
    }
    u.resize(u.size() + 16);
    auto& z = out[q];
    z.push_back((U8)bt);
    z.push_back((U8)(use | (x.pic ? 4 : 0)));
    putV(z, (U32)sn);
    putModel(z, x.g, B.pl);
    putV(z, (U32)dn);
    put4(z, ck32(&u[w + sn], dn));
    Eng e(x.g, bt);
    e.ready(u.data());
    e.seg = &seg;
    if (w) e.index(0, (int)w);
    if (sn) feedE(e, (int)w, (int)(w + sn));
    encE(e, (int)(w + sn), (int)(w + sn + dn), z);
  });
  // 4. index
  vector<int> id(V.size());
  int c = 0;
  vector<U8> ix, nt;
  putV(ix, (U32)F.size());
  putV(ix, (U32)un.size());
  putV(ix, (U32)V.size());
  for (auto& x : G) {
    putV(ix, (U32)x.id.size());
    for (int i : x.id) id[i] = c++;
  }
  int last = -1;
  for (int r : ref) putId(ix, r, last);
  last = -1;
  for (int r : rest) putId(ix, id[r], last);
  for (auto& p : un) putV(ix, (U32)p.part.size());
  last = -1;
  for (size_t i = 0; i < un.size(); i++) {
    U32 p0 = 0;
    for (size_t k = 0; k < un[i].part.size(); k++) {
      auto& p = un[i].part[k];
      ix.push_back(p.kind);
      putV(ix, p.pos - p0);
      p0 = p.pos;
      putId(ix, id[raw[i][k]], last);
      putV(ix, (U32)p.meta.size());
      putV(ix, (U32)p.note.size());
      nt.insert(nt.end(), p.meta.begin(), p.meta.end());
      nt.insert(nt.end(), p.note.begin(), p.note.end());
    }
  }
  for (auto& x : G)
    for (int i : x.id) putV(ix, (U32)V[i].d.size());
  for (auto& x : G)
    for (int i : x.id) ix.push_back(V[i].xf);
  for (auto& x : G)
    for (int i : x.id) putV(ix, V[i].stride);
  auto zi = packBlob(ix), zn = packBlob(nt);
  vector<U8> z;
  z.push_back((U8)n);
  z.push_back((U8)(m.share ? 2 : 0));
  putV(z, (U32)zi.size());
  putV(z, (U32)zn.size());
  for (auto& o : out) putV(z, (U32)o.size());
  z.insert(z.end(), zi.begin(), zi.end());
  z.insert(z.end(), zn.begin(), zn.end());
  for (auto& o : out) z.insert(z.end(), o.begin(), o.end());
  return z;
}

// version: of the archive. Version 1 was used before the first release and had other built-in samples.
static Files unpackBatch(const vector<U8>& z, int threads, int version = 2) {
  auto& B = builtin();
  In in{z};
  const int n = in.get(), fl = in.get();
  const bool share = fl & 2;
  size_t zi = getV(in), zn = getV(in);
  vector<size_t> at, len;
  size_t p = 0;
  for (int k = 0; k < n; k++) len.push_back(getV(in));
  p = in.p;
  auto cutZ = [&](size_t k) {
    if (k > z.size() - p) throw runtime_error("the archive is damaged");
    vector<U8> v(z.begin() + p, z.begin() + p + k);
    p += k;
    return v;
  };
  auto ix = unpackBlob(cutZ(zi)), nt = unpackBlob(cutZ(zn));
  for (size_t l : len) {
    at.push_back(p);
    if (l > z.size() - p) throw runtime_error("the archive is damaged");
    p += l;
  }
  if (p != z.size()) throw runtime_error("the archive is damaged");
  In q{ix};
  U32 nf = getV(q), nu = getV(q), nv = getV(q);
  if (max({nf, nu, nv}) > ix.size()) throw runtime_error("bad index");
  vector<U32> cnt;
  U64 tot = 0;
  for (int k = 0; k < n; k++) {
    cnt.push_back(getV(q));
    tot += cnt[k];
  }
  if (tot != nv) throw runtime_error("bad index");
  vector<int> ref, rest;
  int last = -1;
  for (U32 i = 0; i < nf; i++) ref.push_back(getId(q, last, (int)nu));
  last = -1;
  for (U32 i = 0; i < nu; i++) rest.push_back(getId(q, last, (int)nv));
  vector<U32> pc;
  for (U32 i = 0; i < nu; i++) {
    pc.push_back(getV(q));
    if (pc[i] > ix.size()) throw runtime_error("bad index");
  }
  vector<wrapx::Un> un(nu);
  vector<vector<int>> raw(nu);
  last = -1;
  size_t na = 0;
  auto cut = [&](U32 k) {
    if (k > nt.size() - na) throw runtime_error("bad index");
    vector<U8> v(nt.begin() + na, nt.begin() + na + k);
    na += k;
    return v;
  };
  for (U32 i = 0; i < nu; i++) {
    U32 p0 = 0;
    for (U32 k = 0; k < pc[i]; k++) {
      wrapx::Part t;
      t.kind = q.get();
      if (t.kind > 3) throw runtime_error("bad index");
      t.pos = p0 += getV(q);
      raw[i].push_back(getId(q, last, (int)nv));
      U32 a = getV(q), b = getV(q);
      t.meta = cut(a);
      t.note = cut(b);
      un[i].part.push_back(move(t));
    }
  }
  vector<U32> size;
  vector<size_t> gs(n), off, begin(n + 1);
  size_t all = 0;
  U32 v = 0;
  for (int k = 0; k < n; k++) {
    for (U32 i = 0; i < cnt[k]; i++) {
      size.push_back(getV(q));
      off.push_back(all);
      all += size[v];
      gs[k] += size[v++];
    }
    begin[k + 1] = all;
  }
  if (all > (size_t)1900 << 20) throw runtime_error("bad index");
  vector<U8> xf;
  for (U32 i = 0; i < nv; i++) xf.push_back(q.get());
  vector<U32> stride(nv);
  for (U32 i = 0; i < nv; i++) stride[i] = getV(q) & 0xffffff;
  vector<U32> firstItem(n + 1);
  for (int k = 0; k < n; k++) firstItem[k + 1] = firstItem[k] + cnt[k];
  vector<U8> b(all + 16);
  parallel(share ? 1 : threads, n, [&](int k) {
    vector<U8> s(z.begin() + at[k], z.begin() + at[k] + len[k]);
    In h{s};
    int bt = h.get(), use = h.get();
    const bool isPic = use & 4;
    use &= ~4;
    size_t sn = getV(h);
    if (bt < 12 || bt > 20 || use > 2 || (use ? sn > B.st[use - 1].size() : sn))
      throw runtime_error("the archive is damaged");
    if (use && version < 2)
      throw runtime_error(
          "this archive was made by a test version from before the first release; only that version can open it");
    Genome g = getModel(h, B.pl);
    U32 dn = getV(h), c = get4(h);
    if (dn != gs[k]) throw runtime_error("the archive is damaged");
    const size_t w = share ? begin[k] : 0;
    vector<U8> u(b.begin(), b.begin() + w);
    if (use) u.insert(u.end(), B.st[use - 1].end() - sn, B.st[use - 1].end());
    u.resize(w + sn + dn + 16);
    vector<pair<int, int>> seg;
    if (isPic)
      for (U32 i = firstItem[k]; i < firstItem[k + 1]; i++)
        seg.push_back({(int)(off[i] - begin[k] + w + sn), (int)stride[i]});
    Eng e(g, bt);
    e.ready(u.data());
    e.seg = &seg;
    if (w) e.index(0, (int)w);
    if (sn) feedE(e, (int)w, (int)(w + sn));
    decE(e, u.data(), (int)(w + sn), (int)(w + sn + dn), s.data() + h.p, s.size() - h.p);
    if (ck32(&u[w + sn], dn) != c) throw runtime_error("the archive is damaged");
    memcpy(&b[begin[k]], &u[w + sn], dn);
  });
  auto item = [&](int i) {
    vector<U8> d(b.begin() + off[i], b.begin() + off[i] + size[i]);
    if (xf[i] && !filterProgram(d, false)) throw runtime_error("the archive is damaged");
    return d;
  };
  Files U(nu);
  parallel(threads, (int)nu, [&](int i) {
    un[i].rest = item(rest[i]);
    for (size_t k = 0; k < raw[i].size(); k++) un[i].part[k].raw = item(raw[i][k]);
    try {
      U[i] = wrapx::join(un[i]);
    } catch (const defl::Bad&) {
      throw runtime_error("the archive is damaged");
    }
    un[i] = {};
  });
  Files F;
  for (int r : ref) F.push_back(U[r]);
  return F;
}
