// Old-style videos under memory checkers: broken videos must come back exactly, broken archives must be refused.
//   films <seconds> <seed> video.mp4...
#define main realMain
#include "../engine/src/main.cpp"
#undef main

static vector<U8> slurp(const char* name) {
  vector<U8> f((size_t)fs::file_size(name));
  FILE* h = fopen(name, "rb");
  if (fread(f.data(), 1, f.size(), h) != f.size()) f.clear();
  fclose(h);
  return f;
}

int main(int ac, char** av) {
  initTables();
  initStates();
  initCost();
  wrapx::initCrc();
  const double seconds = atof(av[1]);
  mt19937 r(atoi(av[2]));
  Files P;
  for (int i = 3; i < ac; i++) P.push_back(slurp(av[i]));
  long tried = 0, slices = 0, exact = 0, refused = 0, same = 0, bad = 0;
  // 1. every video as it is
  for (size_t i = 0; i < P.size(); i++) {
    avc::Movie m;
    avc::Picture p;
    long n = 0;
    if (avc::open(P[i], m))
      for (auto& u : m.units) {
        avc::Slice s;
        vector<U8> h;
        n += avc::understand(m.params, &P[i][u.at], u.len, s, h, p);
      }
    if (atoi(av[2]) == 1)
      printf("  %s: %ld of %zu slices understood\n", strrchr(av[i + 3], '/') + 1, n, m.units.size());
  }
  // 2. broken videos: whatever is understood must be the same bytes, the rest stays
  double t0 = nowS();
  while (nowS() - t0 < seconds) {
    auto f = P[r() % P.size()];
    const int k = r() % 4;
    if (k == 0)
      f.resize(r() % f.size());
    else
      for (int q = 1 + r() % 6; q--;)
        f[k == 1 ? f.size() - 1 - r() % min<size_t>(f.size(), 6000) : r() % f.size()] ^= (U8)(1 << r() % 8);
    tried++;
    avc::Movie m;
    if (!avc::open(f, m)) continue;
    avc::Picture p;
    for (auto& u : m.units) {
      if (u.at + u.len > f.size()) bad++;
      avc::Slice s;
      vector<U8> h;
      slices++;
      exact += avc::understand(m.params, &f[u.at], u.len, s, h, p);
    }
  }
  printf("broken videos: %ld, slices %ld, understood %ld, problems %ld\n", tried, slices, exact, bad);
  fflush(stdout);
  // 3. pack and unpack broken videos, then broken archives
  Files small;  // so that many archives can be tried
  for (auto& f : P) {
    avc::Movie m;
    if (f.size() < 60000 && avc::open(f, m)) small.push_back(f);
  }
  if (small.empty()) small.push_back(P[0]);
  Files F = {small[r() % small.size()], vector<U8>(2000, 'x'), small[r() % small.size()]};
  for (int q = 0; q < 8; q++) F[2][r() % F[2].size()] ^= 4;
  const auto z = media::pack(F, MODES[0], 1, 2);
  if (media::unpack(z, 1, 2, FORMAT) != F) bad++;
  const media::Layout l = media::layout(z, FORMAT);
  if (l.film.empty()) bad++;
  double slowest = 0, normal = nowS();
  media::unpack(z, 1, 1, FORMAT);
  normal = nowS() - normal;
  t0 = nowS();
  while (nowS() - t0 < seconds) {
    const double t1 = nowS();
    auto b = z;
    const int k = r() % 5;
    if (k == 0)
      b.resize(r() % b.size());
    else
      for (int q = 1 + r() % 3; q--;)
        b[k == 1                      ? r() % min<size_t>(b.size(), 40)
          : k == 2 && !l.film.empty() ? l.film[0] + r() % 3000
                                      : r() % b.size()] ^= (U8)(1 + r() % 255);
    try {
      if (media::unpack(b, 1, 1, FORMAT) == F)
        same++;
      else
        refused++;  // the checksums of the files catch this
    } catch (const exception&) {
      refused++;
    }
    slowest = max(slowest, nowS() - t1);
  }
  printf("broken archives: %ld noticed or wrong, %ld without effect; unbroken %.1f s, slowest %.1f s; problems %ld\n",
         refused, same, normal, slowest, bad);
  // 4. the same on the video part alone, which allows many more tries
  sort(small.begin(), small.end(), [](const vector<U8>& a, const vector<U8>& b) { return a.size() < b.size(); });
  Files one = {small[0]};
  vector<U8> kind(1, media::GENERAL);
  vector<avc::Film> films;
  const auto streams = media::packFilms(one, kind, films, 2);
  const auto about = avc::describe(films[0], one[0]);
  auto restore = [&](const vector<U8>& d, const vector<vector<U8>>& st) {
    vector<avc::Plan> plan;
    plan.push_back(avc::understandPlan(d));
    vector<U8> all;
    vector<size_t> at, len;
    for (auto& x : st) {
      at.push_back(all.size());
      len.push_back(x.size());
      all.insert(all.end(), x.begin(), x.end());
    }
    for (auto& g : plan[0].segments)
      if (g.stream >= st.size()) throw avc::Bad("stream");
    media::unpackFilms(plan, all, at, len, 1);
    return avc::assemble(plan[0], one[0].size());
  };
  if (restore(about, streams) != one[0]) bad++;
  long plans = 0, noticed = 0;
  t0 = nowS();
  slowest = 0;
  while (nowS() - t0 < seconds) {
    const double t1 = nowS();
    auto d = about;
    auto st = streams;
    const int k = r() % 4;
    if (k == 0) d.resize(r() % d.size());
    if (k == 1)
      for (int q = 1 + r() % 3; q--;)
        d[r() % min<size_t>(d.size(), 1500)] ^= (U8)(q & 1 ? 1 << r() % 8 : 1 + r() % 255);
    if (k == 2)
      for (int q = 1 + r() % 3; q--;) st[0][r() % min<size_t>(st[0].size(), 2000)] ^= (U8)(1 + r() % 255);
    if (k == 3) st[0].resize(r() % st[0].size());
    plans++;
    try {
      restore(d, st);
    } catch (const exception&) {
      noticed++;
    }
    slowest = max(slowest, nowS() - t1);
  }
  printf(
      "broken video parts: %ld, %ld refused at once, the rest is left to the checksums; slowest %.1f s; problems %ld\n",
      plans, noticed, slowest, bad);
  return bad > 0;
}
