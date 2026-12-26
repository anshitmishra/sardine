// Picks the most useful 1 KB pieces of a pool of files, for engine/data/start1.bin and start2.bin.
//
//   choose_samples <pool.col> <yardstick.col> <KB> <output> [programs]
//
// The pool holds the only files that end up in the output. The yardstick is a collection of ordinary files that is
// only counted: a piece is useful if its 6-byte strings occur in many of them. A .col file is a count, the sizes
// (4 bytes each) and then the files, as written by make_samples.py.
#include "../src/core.h"
#include "../src/xfilt.h"
#include <queue>

typedef vector<vector<U8>> Col;

static Col load(const char* name) {
  FILE* f = fopen(name, "rb");
  if (!f) throw runtime_error(string("cannot open ") + name);
  U32 n = 0;
  if (fread(&n, 4, 1, f) != 1) throw runtime_error("not a collection");
  vector<U32> z(n);
  if (n && fread(z.data(), 4, n, f) != n) throw runtime_error("not a collection");
  Col c;
  for (U32 s : z) {
    vector<U8> v(s);
    if (s && fread(v.data(), 1, s, f) != s) throw runtime_error("the collection is cut short");
    c.push_back(move(v));
  }
  fclose(f);
  return c;
}

static U32 gram(const U8* p) {
  U64 v = 0;
  memcpy(&v, p, 6);
  return (U32)((v * 0x9E3779B97F4A7C15ull) >> 40);
}

// Copyright lines and e-mail addresses do not belong into the samples; the notices are in THIRD-PARTY-NOTICES.md.
static bool unwanted(const U8* p, size_t n) {
  const string s((const char*)p, n);
  if (s.find("ights Reserved") != string::npos || s.find("ights reserved") != string::npos) return true;
  if (s.find("opyright (") != string::npos || s.find("(c) ") != string::npos) return true;
  auto word = [](char c) { return isalnum((unsigned char)c) || c == '-' || c == '_'; };
  for (size_t i = s.find('@'); i != string::npos; i = s.find('@', i + 1)) {
    size_t j = i + 1;
    while (j < n && word(s[j])) j++;
    if (i && word(s[i - 1]) && j > i + 2 && j + 2 < n && s[j] == '.' && isalpha((unsigned char)s[j + 1]) &&
        isalpha((unsigned char)s[j + 2]))
      return true;
  }
  return false;
}

// The code and constants of a 64-bit program, prepared in the same way as the engine prepares programs.
static vector<U8> usefulSections(vector<U8> f) {
  if (!filterProgram(f, true)) return {};
  vector<U8> out;
  auto g4 = [&](size_t p) {
    return p + 4 <= f.size() ? f[p] | f[p + 1] << 8 | f[p + 2] << 16 | (U32)f[p + 3] << 24 : 0u;
  };
  const size_t pe = g4(60), count = g4(pe + 6) & 0xffff, first = pe + 24 + (g4(pe + 20) & 0xffff);
  for (size_t i = 0; i < count; i++) {
    const size_t s = first + 40 * i, size = g4(s + 16), at = g4(s + 20);
    const string name((const char*)&f[s], strnlen((const char*)&f[s], 8));
    if ((name == ".text" || name == ".rdata") && at + size <= f.size())
      out.insert(out.end(), f.begin() + at, f.begin() + at + size);
  }
  return out;
}

int main(int ac, char** av) {
  if (ac < 5) {
    fprintf(stderr, "choose_samples <pool.col> <yardstick.col> <KB> <output> [programs]\n");
    return 2;
  }
  const size_t PIECE = 1024, budget = (size_t)atoi(av[3]) * 1000;
  const bool programs = ac > 5;
  Col pool = load(av[1]), yard = load(av[2]);
  if (programs) {
    for (auto& f : pool) f = usefulSections(f);
    for (auto& f : yard) filterProgram(f, true);
  }
  vector<U16> files(1 << 24);
  vector<int> last(1 << 24, -1);
  for (int i = 0; i < (int)yard.size(); i++)
    for (size_t j = 0; j + 6 <= yard[i].size(); j++) {
      const U32 h = gram(&yard[i][j]);
      if (last[h] != i) {
        last[h] = i;
        if (files[h] < 65535) files[h]++;
      }
    }
  struct Piece {
    int file;
    size_t at, end;
  };
  vector<Piece> all;
  for (int i = 0; i < (int)pool.size(); i++)
    for (size_t a = 0; a + 64 < pool[i].size(); a += PIECE) {
      const size_t end = min(pool[i].size(), a + PIECE);
      // look a little further, so that an address across a border is seen too
      if (!unwanted(&pool[i][a], min(pool[i].size(), end + 60) - a)) all.push_back({i, a, end});
    }
  vector<bool> have(1 << 24);
  auto score = [&](const Piece& p) {
    double s = 0;
    vector<U32> mine;
    for (size_t j = p.at; j + 6 <= p.end; j++) {
      const U32 h = gram(&pool[p.file][j]);
      if (!have[h] && files[h] > 1) {
        s += log2((double)files[h]);
        have[h] = true;
        mine.push_back(h);
      }
    }
    for (U32 h : mine) have[h] = false;
    return s / (p.end - p.at);
  };
  // greedy: always the piece that adds the most new strings; old scores are upper bounds, so few need recounting
  priority_queue<pair<double, int>> q;
  for (int i = 0; i < (int)all.size(); i++) q.push({score(all[i]), i});
  vector<int> chosen;
  size_t got = 0;
  while (!q.empty() && got < budget) {
    const int i = q.top().second;
    q.pop();
    const double now = score(all[i]);
    if (!q.empty() && now < q.top().first) {
      q.push({now, i});
      continue;
    }
    if (now <= 0) break;
    chosen.push_back(i);
    for (size_t j = all[i].at; j + 6 <= all[i].end; j++) have[gram(&pool[all[i].file][j])] = true;
    got += all[i].end - all[i].at;
  }
  // the most useful pieces come last: small jobs read only the end
  FILE* o = fopen(av[4], "wb");
  for (size_t k = chosen.size(); k--;) {
    const Piece& p = all[chosen[k]];
    fwrite(&pool[p.file][p.at], 1, p.end - p.at, o);
  }
  fclose(o);
  printf("%zu pieces, %zu bytes, from %zu candidates\n", chosen.size(), got, all.size());
}
