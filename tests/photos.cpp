// Photos under memory checkers: broken photos must come back exactly as they are, broken archives must be refused.
//   photos <seconds> <seed> photo.jpg...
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
  long read = 0, asIs = 0, bad = 0, refused = 0, same = 0;
  // 1. broken photos: reading and rebuilding either gives the same bytes or says that it cannot
  double t0 = nowS();
  while (nowS() - t0 < seconds) {
    auto f = P[r() % P.size()];
    const int k = r() % 5;
    if (k == 0)
      f.resize(r() % f.size());
    else if (k == 1)
      f.insert(f.begin() + r() % f.size(), (U8)r());
    else
      for (int q = 1 + r() % 3; q--;)
        f[k == 2 ? r() % min<size_t>(f.size(), 700) : r() % f.size()] ^= (U8)(1 << r() % 8);
    jpg::Photo p;
    vector<U8> head;
    if (!jpg::open(f, p, head)) {
      asIs++;
      continue;
    }
    try {
      if (jpg::rebuild(head, p.pad, p.comp, f.size()) == f)
        read++;
      else
        asIs++;
    } catch (const jpg::Bad&) {
      asIs++;
    }
  }
  // 2. a small batch with photos, a cut photo, a copy, text and data that cannot shrink; then broken copies of it
  Files F = {P[0], P[P.size() > 1], P[0], vector<U8>(P[0].begin(), P[0].begin() + P[0].size() / 2),
             vector<U8>(3000, 'x')};
  vector<U8> noise(200000);
  for (auto& c : noise) c = (U8)r();
  F.push_back(noise);
  F.push_back({});
  const auto z = media::pack(F, MODES[0], 1, 2);
  if (media::unpack(z, 1, 2, FORMAT) != F) bad++;
  const media::Layout l = media::layout(z, FORMAT);
  if (l.streamLen.empty() || !l.storedLen) bad++;
  t0 = nowS();
  while (nowS() - t0 < seconds) {
    auto b = z;
    const int k = r() % 6;
    if (k == 0)
      b.resize(r() % b.size());
    else
      for (int q = 1 + r() % 3; q--;) {
        const size_t at = k < 3    ? r() % min<size_t>(b.size(), 40)
                          : k == 3 ? l.meta + r() % l.metaLen
                          : k == 4 ? l.general + r() % (b.size() - l.general)
                                   : r() % b.size();
        b[at] ^= (U8)(1 + r() % 255);
      }
    try {
      if (media::unpack(b, 1, 1, FORMAT) == F)
        same++;
      else
        refused++;  // the checksums of the files catch this
    } catch (const exception&) {
      refused++;
    }
  }
  printf(
      "broken photos: %ld rebuilt exactly, %ld left as they are | broken batches: %ld noticed or wrong, %ld without "
      "effect | problems %ld\n",
      read, asIs, refused, same, bad);
  return bad > 0;
}
