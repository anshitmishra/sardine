// Hostile and damaged archives, under memory checkers. Uses the program's own code to build archives with dangerous
// names.
#define main realMain
#include "../engine/src/main.cpp"
#undef main
static int quiet(vector<string> v) {
  return guarded(v);
}
int main(int ac, char** av) {
  string W = av[1];
  int seed = atoi(av[2]);
  double lim = atof(av[3]);
  fs::create_directories(W);
  initTables();
  initStates();
  initCost();
  wrapx::initCrc();
  long bad = 0;
  auto make = [&](const string& file, vector<Entry> E, const Files& F) {
    Mode m = MODES[0];
    auto z = media::pack(F, m, 1, 1);
    vector<U8> o{'G', 'N', 'M', 'A', FORMAT, 0};
    Block b;
    b.len = (U32)z.size();
    b.items = (U32)F.size();
    for (auto& f : F) b.raw += f.size();
    b.crc = wrapx::crc(z.data(), z.size());
    o.insert(o.end(), z.begin(), z.end());
    U64 at = o.size();
    auto L = packList(E, {b}, 1 << 20);
    o.insert(o.end(), L.begin(), L.end());
    put4(o, (U32)at);
    put4(o, 0);
    put4(o, (U32)L.size());
    put4(o, wrapx::crc(L.data(), L.size()));
    o.insert(o.end(), {'G', 'N', 'M', 'Z'});
    FILE* h = fopen(file.c_str(), "wb");
    fwrite(o.data(), 1, o.size(), h);
    fclose(h);
    return o;
  };
  vector<U8> c{'h', 'i', '!'};
  if (seed == 1)
    for (string n :
         {"../up.txt", "/abs.txt", "a/../../up.txt", "C:evil.txt", "a\\..\\up.txt", "ok/./x", "a//b", "..", "x\ny"}) {
      Entry e;
      e.path = n;
      e.size = 3;
      e.crc = wrapx::crc(c.data(), 3);
      make(W + "/evil.ansh", {e}, {c});
      int r = quiet({"unpack", W + "/evil.ansh", W + "/evilout"});
      bool ok = r == 3 && !fs::exists(W + "/evilout") && !fs::exists(W + "/up.txt");
      printf("  name %-16s %s\n", n.c_str(), ok ? "refused" : "ACCEPTED");
      bad += !ok;
    }
  // a normal small archive, then thousands of damaged copies
  mt19937 r(seed);
  Files F;
  vector<Entry> E;
  FILE* h = fopen(av[4], "rb");
  vector<U8> d(60000);
  d.resize(fread(d.data(), 1, d.size(), h));
  fclose(h);
  for (int i = 0; i < 6; i++) {
    Entry e;
    e.path = "d/f" + to_string(i);
    size_t a = r() % (d.size() - 700), n = 300 + r() % 400;
    vector<U8> f(d.begin() + a, d.begin() + a + n);
    e.size = f.size();
    e.crc = wrapx::crc(f.data(), f.size());
    E.push_back(e);
    F.push_back(f);
  }
  string A = W + "/n" + av[2] + ".ansh";
  auto good = make(A, E, F);
  if (quiet({"test", A})) bad++;
  auto part = media::pack(F, MODES[0], 1, 1);
  long tries = 0, caught = 0, harmless = 0, blk = 0, blkBad = 0;
  double t0 = nowS();
  while (nowS() - t0 < lim) {
    auto g = good;
    int k = r() % 4;
    if (k == 0)
      g.resize(r() % g.size());
    else
      for (int q = 1 + r() % 3; q--;) g[r() % g.size()] ^= (U8)(1 + r() % 255);
    if (k == 3) {
      size_t a = r() % g.size();
      g.insert(g.begin() + a, (U8)r());
    }
    h = fopen((A + "x").c_str(), "wb");
    fwrite(g.data(), 1, g.size(), h);
    fclose(h);
    tries++;
    try {
      Opened O(A + "x");
      size_t i = 0;
      bool same = true;
      readAll(O, 1, nullptr, [&](size_t e, const vector<U8>& x, bool, bool) {
        same = same && x == F[e];
        i++;
      });
      if (same && i == 6)
        harmless++;
      else {
        bad++;
        printf("  damaged archive gave WRONG data\n");
      }
    } catch (const exception&) {
      caught++;
    }
    // the same without the outer checksums, straight into the unpacker
    auto p = part;
    for (int q = 1 + r() % 4; q--;) p[r() % min<size_t>(p.size(), r() % 2 ? 60 : p.size())] ^= (U8)(1 + r() % 255);
    blk++;
    try {
      auto x = media::unpack(p, 1, 1, FORMAT);
      if (x != F) blkBad++;
    } catch (const exception&) {
    }
  }
  printf(
      "seed %d: damaged archives %ld: refused %ld, damage without effect %ld | damaged parts %ld, wrong data slipping "
      "past inner checks %ld (caught later by the file checksums) | problems %ld\n",
      seed, tries, caught, harmless, blk, blkBad, bad);
  return bad > 0;
}
