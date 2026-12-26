// The layer around a batch: photos go to the photo coder, data that cannot shrink (videos, music) is stored as it is,
// everything else goes to the general engine.
#pragma once
#include "batch.h"
#include "jpeg.h"

namespace media {
enum Kind { GENERAL, PHOTO, STORED };

static size_t photoMemory(int bits) {  // for one worker: the counters, and the numbers of a photo of 24 megapixels
  return ((size_t)jpg::Model::N * 4 << bits) + (80u << 20);
}

struct Picture {
  size_t item = 0, size = 0;  // position in the batch, bytes of the original
  int stream = 0;
  vector<U8> pad, head;
};

// Does the engine gain nothing here? Asks a small engine about three samples.
static bool hopeless(const vector<U8>& f, const Mode& m) {
  const size_t part = 16384;
  if (f.size() < 8 * part) return false;  // the samples must not overlap
  vector<U8> s;
  for (int k = 0; k < 3; k++) {
    const size_t at = (f.size() - part) / 4 * (k + 1);
    s.insert(s.end(), f.begin() + at, f.begin() + at + part);
  }
  U32 count[256] = {};
  for (U8 c : s) count[c]++;
  double bits = 0;
  for (U32 c : count)
    if (c) bits -= c * log2((double)c / s.size());
  if (bits < 7.8 * s.size()) return false;
  Genome g = builtin().lib[0].g;
  if (g.ctx.size() > 16) g.ctx.resize(16);
  g.slim = 1;
  if (trial(g, s) < s.size() * (m.gens > 0 ? 0.998 : 0.994)) return false;
  return wrapx::split(f, m.grow).part.empty();  // packed data that can be taken apart is not hopeless
}

template <bool WRITE>
static void countRows(jpg::Numbers<WRITE>& n, const jpg::Photo& P, size_t size) {
  size_t rows = 0;
  for (auto& c : P.comp) rows += c.bh;
  n.perRow = size / max<size_t>(1, rows);
}

static vector<U8> pack(const Files& F, const Mode& m, int threads, int photoThreads) {
  vector<U8> kind(F.size(), GENERAL);
  vector<int> which(F.size(), 0);
  vector<Picture> pics;
  // equal photos are kept once
  vector<size_t> cand;
  for (size_t i = 0; i < F.size(); i++)
    if (F[i].size() >= 200 && F[i][0] == 0xFF && F[i][1] == 0xD8 && F[i][2] == 0xFF) cand.push_back(i);
  vector<int> first(F.size(), -1);
  {
    unordered_map<U64, vector<size_t>> seen;
    vector<size_t> unique;
    for (size_t i : cand) {
      auto& l = seen[(U64)wrapx::crc(F[i].data(), F[i].size()) << 32 | (U32)F[i].size()];
      for (size_t j : l)
        if (F[j] == F[i]) first[i] = (int)j;
      if (first[i] < 0) {
        l.push_back(i);
        unique.push_back(i);
      }
    }
    // streams of about 4 MB work side by side; the first photos of a stream teach the later ones
    size_t total = 0;
    for (size_t i : unique) total += F[i].size();
    const int S = (int)min<size_t>(8, 1 + total / (4u << 20));
    stable_sort(unique.begin(), unique.end(), [&](size_t a, size_t b) { return F[a].size() > F[b].size(); });
    vector<size_t> load(S);
    for (size_t i : unique) {
      Picture p;
      p.item = i;
      p.size = F[i].size();
      p.stream = (int)(min_element(load.begin(), load.end()) - load.begin());
      load[p.stream] += p.size;
      pics.push_back(move(p));
    }
    reverse(pics.begin(), pics.end());
  }
  int S = 0;
  for (auto& p : pics) S = max(S, p.stream + 1);
  vector<vector<U8>> out(S);
  vector<char> good(pics.size(), 0);
  parallel(photoThreads, S, [&](int s) {
    jpg::Model M(m.photo);
    jpg::Bits<true> B(M, out[s]);
    jpg::Numbers<true> W(B);
    for (size_t i = 0; i < pics.size(); i++) {
      Picture& p = pics[i];
      if (p.stream != s) continue;
      jpg::Photo P;
      const auto& f = F[p.item];
      if (!jpg::open(f, P, p.head)) continue;
      try {
        if (jpg::rebuild(p.head, P.pad, P.comp, f.size()) != f) continue;
      } catch (const jpg::Bad&) {
        continue;
      }
      countRows(W, P, p.size);
      W.photo(P);
      p.pad = P.pad;
      good[i] = 1;
    }
    B.end();
  });
  {  // photos that cannot be rebuilt exactly go the usual way
    vector<Picture> keep;
    for (size_t i = 0; i < pics.size(); i++)
      if (good[i]) keep.push_back(move(pics[i]));
    pics = move(keep);
  }
  for (size_t i = 0; i < pics.size(); i++) {
    kind[pics[i].item] = PHOTO;
    which[pics[i].item] = (int)i;
  }
  for (size_t i : cand)
    if (first[i] >= 0 && kind[first[i]] == PHOTO) {
      kind[i] = PHOTO;
      which[i] = which[first[i]];
    }
  parallel(threads, (int)F.size(), [&](int i) {
    if (gStop) throw Stopped();
    if (kind[i] == GENERAL && hopeless(F[i], m)) kind[i] = STORED;
  });

  Files rest(F.size());
  vector<U8> meta, stored;
  bool special = false, general = false;
  putV(meta, (U32)F.size());
  putV(meta, (U32)pics.size());
  for (size_t i = 0; i < F.size(); i++) {
    meta.push_back(kind[i]);
    if (kind[i] == GENERAL)
      rest[i] = F[i];
    else
      special = true;
    if (kind[i] == PHOTO) {
      putV(meta, (U32)which[i]);
      rest[i] = pics[which[i]].head;
    }
    if (kind[i] == STORED) {
      putV(meta, (U32)F[i].size());
      stored.insert(stored.end(), F[i].begin(), F[i].end());
      gDone += F[i].size();
    }
    general = general || !rest[i].empty();
  }
  vector<U8> z;
  if (!special) {
    z.push_back(0);
    auto in = packBatch(F, m, threads);
    z.insert(z.end(), in.begin(), in.end());
    return z;
  }
  for (auto& p : pics) {
    putV(meta, (U32)p.size);
    putV(meta, (U32)p.stream);
    putV(meta, (U32)p.pad.size());
    for (U8 b : p.pad) meta.push_back(b);
  }
  z.push_back((U8)(general ? 3 : 1));
  z.push_back((U8)m.photo);
  auto zm = packBlob(meta);
  putV(z, (U32)zm.size());
  putV(z, (U32)out.size());
  for (auto& o : out) putV(z, (U32)o.size());
  putV(z, (U32)stored.size());
  z.insert(z.end(), zm.begin(), zm.end());
  for (auto& o : out) z.insert(z.end(), o.begin(), o.end());
  z.insert(z.end(), stored.begin(), stored.end());
  if (general) {
    auto in = packBatch(rest, m, threads);
    z.insert(z.end(), in.begin(), in.end());
  }
  return z;
}

struct Layout {
  int flags = 0, bits = 0;
  size_t meta = 0, metaLen = 0, stored = 0, storedLen = 0, general = 0;
  vector<size_t> stream, streamLen;
};

static Layout layout(const vector<U8>& z) {
  Layout l;
  In q{z};
  l.flags = q.get();
  if (l.flags & ~3) throw runtime_error("the archive is damaged");
  if (!(l.flags & 1)) {
    if (l.flags) throw runtime_error("the archive is damaged");
    l.general = 1;
    return l;
  }
  l.bits = q.get();
  if (l.bits < 12 || l.bits > 22) throw runtime_error("the archive is damaged");
  l.metaLen = getV(q);
  const U32 n = getV(q);
  if (n > 8) throw runtime_error("the archive is damaged");
  for (U32 i = 0; i < n; i++) l.streamLen.push_back(getV(q));
  l.storedLen = getV(q);
  size_t p = q.p;
  auto take = [&](size_t k) {
    if (k > z.size() - p) throw runtime_error("the archive is damaged");
    const size_t a = p;
    p += k;
    return a;
  };
  l.meta = take(l.metaLen);
  for (size_t k : l.streamLen) l.stream.push_back(take(k));
  l.stored = take(l.storedLen);
  l.general = p;
  if (!(l.flags & 2) && p != z.size()) throw runtime_error("the archive is damaged");
  return l;
}

static Files unpack(const vector<U8>& z, int threads, int photoThreads, int version) {
  if (version < 3) return unpackBatch(z, threads, version);
  const Layout l = layout(z);
  if (!l.flags) return unpackBatch(vector<U8>(z.begin() + 1, z.end()), threads, version);
  const runtime_error damaged("the archive is damaged");
  auto meta = unpackBlob(vector<U8>(z.begin() + l.meta, z.begin() + l.meta + l.metaLen));
  In q{meta};
  const U32 n = getV(q), np = getV(q);
  if (n > meta.size() || np > meta.size()) throw damaged;
  vector<U8> kind(n);
  vector<U32> which(n);
  size_t sum = 0;
  for (U32 i = 0; i < n; i++) {
    kind[i] = q.get();
    if (kind[i] > STORED) throw damaged;
    if (kind[i] != GENERAL) which[i] = getV(q);
    if (kind[i] == PHOTO && which[i] >= np) throw damaged;
    if (kind[i] == STORED) sum += which[i];
  }
  if (sum != l.storedLen) throw damaged;
  vector<Picture> pics(np);
  for (auto& p : pics) {
    p.size = getV(q);
    p.stream = (int)getV(q);
    const U32 k = getV(q);
    if (p.stream >= (int)l.stream.size() || k > 100 || p.size > (256u << 20)) throw damaged;
    for (U32 i = 0; i < k; i++) p.pad.push_back(q.get());
  }
  Files F(n);
  if (l.flags & 2) {
    F = unpackBatch(vector<U8>(z.begin() + l.general, z.end()), threads, version);
    if (F.size() != n) throw damaged;
  }
  vector<char> named(np, 0);
  for (U32 i = 0; i < n; i++)
    if (kind[i] == PHOTO && !named[which[i]]) {
      pics[which[i]].head = F[i];
      named[which[i]] = 1;
    }
  Files done(np);
  parallel(photoThreads, (int)l.stream.size(), [&](int s) {
    jpg::Model M(l.bits);
    jpg::Bits<false> B(M, &z[l.stream[s]], l.streamLen[s]);
    jpg::Numbers<false> R(B);
    for (U32 i = 0; i < np; i++) {
      Picture& p = pics[i];
      if (p.stream != s) continue;
      try {
        jpg::Photo P;
        jpg::openHead(p.head, P);
        countRows(R, P, p.size);
        R.photo(P);
        done[i] = jpg::rebuild(p.head, p.pad, P.comp, p.size);
      } catch (const jpg::Bad&) {
        throw damaged;
      }
      if (done[i].size() != p.size) throw damaged;
    }
  });
  size_t at = l.stored;
  for (U32 i = 0; i < n; i++) {
    if (kind[i] == PHOTO) F[i] = done[which[i]];
    if (kind[i] == STORED) {
      F[i].assign(z.begin() + at, z.begin() + at + which[i]);
      at += which[i];
      gDone += which[i];
    }
  }
  return F;
}
}  // namespace media
