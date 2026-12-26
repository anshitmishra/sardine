// brine: the engine and command line of Sardine. Packs folders into small archives. Every archive is unpacked and
// compared before it counts.
#include "media.h"
#include "lock.h"
#ifndef _WIN32
#include <termios.h>
#endif
static const char* VERSION = "1.3";
static const U8 FORMAT = 4;
static const char* HELP = R"(brine %s - the command line of Sardine. Packs folders and files into small archives

  brine pack   <folder or files...> <archive.ansh>  make an archive
  brine unpack <archive.ansh> [folder]              get the files back
  brine list   <archive.ansh>                       show what is inside
  brine test   <archive.ansh>                       check that everything can be unpacked

Options
  --fast        quicker, larger archives
  --normal      the default
  --best        smallest archives, very slow
  --password    protect the archive; you are asked for the password
  --mem <MB>    memory the program may use (default 1500)
  --threads <n> processor cores to use (default: as many as fit)
  --only <text> unpack: only files whose path contains this text
  --overwrite   replace an existing archive or existing files (otherwise nothing is replaced)

Your original files are never changed or deleted. Press Ctrl+C to stop; nothing half-finished is left behind.
)";
struct Usage : runtime_error {
  using runtime_error::runtime_error;
};

struct Entry {
  string path;
  U8 kind = 0, attr = 0;
  bool whole = false;  // never cut into pieces
  U64 size = 0;
  int64_t time = 0;
  U32 crc = 0;
  fs::path from;
};  // kind 0 file, 1 folder
struct Block {
  U64 at = 0;
  U32 len = 0, crc = 0, items = 0;
  U64 raw = 0;
};

struct Args {
  string cmd, only;
  vector<fs::path> paths;
  const Mode* mode = &MODES[1];
  size_t mem = 1500;
  int threads = 0;
  bool overwrite = false, lock = false;
  vector<string> picks;
  string strip;
};

struct NeedPassword : runtime_error {
  using runtime_error::runtime_error;
};

static string grouped(U64 n) {
  string s = to_string(n);
  for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
  return s;
}

static string lasting(double s) {
  char b[40];
  if (s < 90)
    sprintf(b, "%.0f s", s);
  else if (s < 5400)
    sprintf(b, "%.0f min", s / 60);
  else
    sprintf(b, "%.1f h", s / 3600);
  return b;
}

// ---- talking to the app (--ui): one line per message, fields separated by tabs, marked with @ ----
static bool gUi = false;
static mutex gOutLock;
static string field(string t) {
  for (auto& c : t)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return t;
}

static void tell(vector<string> v) {
  if (!gUi) return;
  string l = "@";
  for (size_t i = 0; i < v.size(); i++) l += (i ? "\t" : "") + field(v[i]);
  l += "\n";
  lock_guard<mutex> g(gOutLock);
  fwrite(l.data(), 1, l.size(), stdout);
  fflush(stdout);
}

static bool readLine(string& l) {
  l.clear();
  int c;
  while ((c = getchar()) != EOF && c != '\n')
    if (c != '\r') l += (char)c;
  return c != EOF || !l.empty();
}

static string gPassword;
static bool typed() {
#ifdef _WIN32
  return _isatty(_fileno(stdin));
#else
  return isatty(0);
#endif
}

static string askPassword(const char* text) {
  fprintf(stderr, "%s", text);
  fflush(stderr);
  string l;
  if (!typed()) {
    readLine(l);
    return l;
  }
#ifdef _WIN32
  HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
  DWORD m = 0;
  GetConsoleMode(h, &m);
  SetConsoleMode(h, m & ~ENABLE_ECHO_INPUT);
  wchar_t b[1000];
  DWORD n = 0;
  ReadConsoleW(h, b, 999, &n, nullptr);
  SetConsoleMode(h, m);
  while (n && (b[n - 1] == 13 || b[n - 1] == 10)) n--;
  b[n] = 0;
  char u[4000];
  int k = WideCharToMultiByte(CP_UTF8, 0, b, (int)n, u, 4000, nullptr, nullptr);
  l.assign(u, k);
#else
  termios t, o;
  tcgetattr(0, &o);
  t = o;
  t.c_lflag &= ~ECHO;
  tcsetattr(0, TCSANOW, &t);
  readLine(l);
  tcsetattr(0, TCSANOW, &o);
#endif
  fprintf(stderr, "\n");
  return l;
}

// ---- progress line ----
struct Progress {
  thread t;
  atomic<bool> stop{false};
  double t0 = nowS();
  U64 total;
  string what;
  bool tty;
  Progress(string w, U64 tot) : total(max<U64>(tot, 1)), what(w) {
    gDone = 0;
#ifdef _WIN32
    tty = _isatty(_fileno(stderr));
#else
    tty = isatty(2);
#endif
    if (gUi)
      t = thread([this] {
        while (!stop) {
          tell({"progress", to_string(min<U64>(gDone, total)), to_string(total), what});
          for (int i = 0; i < 3 && !stop; i++) this_thread::sleep_for(chrono::milliseconds(50));
        }
      });
    else if (tty)
      t = thread([this] {
        while (!stop) {
          for (int i = 0; i < 10 && !stop; i++) this_thread::sleep_for(chrono::milliseconds(100));
          show();
        }
      });
  }
  void show() {
    double f = min(0.999, (double)gDone / total), s = nowS() - t0;
    fprintf(stderr, "\r%s %5.1f%%  %s%s        ", what.c_str(), 100 * f, lasting(s).c_str(),
            f > 0.02 && s > 5 ? (", about " + lasting(s / f - s) + " left").c_str() : "");
    fflush(stderr);
  }
  void end() {
    if (t.joinable()) {
      stop = true;
      t.join();
      if (!gUi) fprintf(stderr, "\r%-70s\r", "");
    }
  }
  ~Progress() { end(); }
};

// a file that disappears again unless it is kept
struct TempFile {
  fs::path p;
  FILE* f = nullptr;
  bool keep = false;
  unique_ptr<lockx::Key> key;
  vector<U8> wait;
  U64 piece = 0;
  void lockWith(const string& pw) {
    key = make_unique<lockx::Key>();
    key->make(pw);
    raw(key->head, lockx::HEAD);
  }
  void sealed(size_t n, bool last) {
    U8 nn[12], tag[lockx::TAG];
    key->nonce(piece++, last, nn);
    lockx::seal(key->k, nn, key->head, lockx::HEAD, wait.data(), n, tag);
    raw(wait.data(), n);
    raw(tag, lockx::TAG);
    wait.erase(wait.begin(), wait.begin() + n);
  }
  TempFile(const fs::path& q) : p(q) {
    f = openFile(p, "wb");
    if (!f) throw runtime_error("cannot write " + utf8(p));
  }
  void put(const void* d, size_t n) {
    if (!key) return raw(d, n);
    for (const U8* q = (const U8*)d; n;) {
      size_t k = min(n, 2 * lockx::PIECE - wait.size());
      wait.insert(wait.end(), q, q + k);
      q += k;
      n -= k;
      while (wait.size() > lockx::PIECE) sealed(lockx::PIECE, false);
    }
  }
  void raw(const void* d, size_t n) {
    if (n && fwrite(d, 1, n, f) != n) throw runtime_error("cannot write " + utf8(p) + " (is the disk full?)");
  }
  void done() {
    if (key) sealed(wait.size(), true);
    bool ok = flushFile(f);
    ok = !fclose(f) && ok;
    f = nullptr;
    if (!ok) throw runtime_error("cannot write " + utf8(p) + " (is the disk full?)");
  }
  ~TempFile() {
    if (f) fclose(f);
    if (!keep) removeQuiet(p);
  }
};

struct Source {
  FILE* f;
  Source(const fs::path& p) : f(openFile(p, "rb")) {
    if (!f) throw runtime_error("cannot open " + utf8(p));
  }
  ~Source() { fclose(f); }
  vector<U8> read(U64 at, U64 n) {
    vector<U8> v((size_t)n);
    if (!seekTo(f, at) || fread(v.data(), 1, (size_t)n, f) != n)
      throw runtime_error("cannot read the file (it may be cut short)");
    return v;
  }
};

// an archive as plain bytes, whether it is protected or not
struct ArchiveIn {
  Source s;
  U64 size, whole;
  unique_ptr<lockx::Key> key;
  U64 have = ~0ull;
  vector<U8> now;
  ArchiveIn(const fs::path& p) : s(p), size(metaOf(p).size), whole(size) {
    if (size < lockx::HEAD + lockx::TAG) return;
    auto h = s.read(0, lockx::HEAD);
    if (memcmp(h.data(), "GNMX", 4)) return;
    if (gPassword.empty() && !gUi && typed()) gPassword = askPassword("Password: ");
    if (gPassword.empty()) throw NeedPassword("this archive is protected with a password");
    key = make_unique<lockx::Key>();
    key->open(h.data(), gPassword);
    const U64 r = whole - lockx::HEAD, one = lockx::PIECE + lockx::TAG, n = (r + one - 1) / one;
    if (r - (n - 1) * one < lockx::TAG) throw runtime_error("the archive is cut short or damaged");
    size = r - n * lockx::TAG;
    if (!load(0)) throw NeedPassword("the password is wrong, or the start of the archive is damaged");
    if (!load(n - 1)) throw runtime_error("the archive is cut short or damaged");
  }
  bool load(U64 i) {
    if (i == have) return true;
    const U64 one = lockx::PIECE + lockx::TAG, at = lockx::HEAD + i * one;
    const size_t n = (size_t)min<U64>(one, whole - at);
    auto d = s.read(at, n);
    U8 nn[12];
    key->nonce(i, at + n == whole, nn);
    if (!lockx::unseal(key->k, nn, key->head, lockx::HEAD, d.data(), n - lockx::TAG, &d[n - lockx::TAG])) return false;
    d.resize(n - lockx::TAG);
    now.swap(d);
    have = i;
    return true;
  }
  vector<U8> read(U64 at, U64 n) {
    if (!key) return s.read(at, n);
    if (at > size || n > size - at) throw runtime_error("the archive is damaged");
    vector<U8> v;
    v.reserve((size_t)n);
    while (n) {
      if (!load(at / lockx::PIECE)) throw runtime_error("the archive is damaged");
      const size_t o = (size_t)(at % lockx::PIECE), k = (size_t)min<U64>(n, now.size() - o);
      v.insert(v.end(), now.begin() + o, now.begin() + o + k);
      at += k;
      n -= k;
    }
    return v;
  }
};

static fs::path tempName(const fs::path& p) {
  fs::path q = p;
  q += ".part-" + to_string((unsigned)chrono::system_clock::now().time_since_epoch().count() % 1000000);
  return q;
}

// how many workers fit into the memory limit; lowers table size if even one does not fit
static int plan(Mode& m, const Args& a, size_t data, bool say) {
  const size_t MB = 1 << 20;
  size_t avail = freeMemory(), lim = a.mem * MB;
  int cores = a.threads ? a.threads : max(1, (int)thread::hardware_concurrency() / 2);
  const size_t own = 30 * MB + data * 4;
  int k = m.gens < 0 ? m.contexts : 192;
  auto one = [&] {
    return max(Eng::need(m.contexts, m.bits, m.slim), Eng::need(k, m.slim ? 14 : 15, m.slim)) +
           (m.piece ? m.piece * 2 : data);
  };
  while (m.bits > 14 &&
         ((size_t)1 << (m.bits + 1)) > (m.piece ? min(m.piece, data) : data) + min(m.starter, (size_t)1000000))
    m.bits--;
  while (m.bits > 14 && own + one() > lim) m.bits--;
  if (own + one() > lim + lim / 10)
    throw runtime_error("--mem " + to_string(a.mem) + " is too low for this mode; it needs about " +
                        to_string((own + one()) / MB + 1) + " MB");
  int t = 1;
  while (t < cores && own + one() * (t + 1) <= lim) t++;
  while (t > 1 && own + one() * t > avail) t--;
  if (own + one() > avail && say)
    fprintf(stderr,
            "Note: only %zu MB of memory are free now; this may be slow. Close other programs or use a lower --mem.\n",
            avail / MB);
  return t;
}

// workers for photos; they need far less memory than the general engine
static int photoWorkers(const Args& a, int bits, size_t own) {
  const int cores = a.threads ? a.threads : max(1, (int)thread::hardware_concurrency() / 2);
  const size_t one = media::photoMemory(bits), lim = min((size_t)a.mem << 20, freeMemory());
  return (int)max<size_t>(1, min<size_t>(cores, lim > own ? (lim - own) / one : 1));
}

// reads only the index of a video file
static bool oldStyleMovie(Source& s, U64 size) {
  try {
    for (U64 at = 0; at + 16 <= size;) {
      auto h = s.read(at, 16);
      U64 n = avc::be(&h[0]), skip = 8;
      if (n == 1) {
        n = (U64)avc::be(&h[8]) << 32 | avc::be(&h[12]);
        skip = 16;
      } else if (!n)
        n = size - at;
      if (n < skip || n > size - at) return false;
      if (!memcmp(&h[4], "moov", 4)) {
        if (n > (64u << 20)) return false;
        const auto f = s.read(at, n);
        avc::Movie m;
        vector<avc::Box> t;
        int k;
        return avc::track(f, {0, (size_t)skip, f.size()}, m, t, k);
      }
      at += n;
    }
  } catch (const runtime_error&) {
  }
  return false;
}

// ---- the file list at the end of an archive ----
static vector<U8> packList(const vector<Entry>& E, const vector<Block>& K, U64 batch) {
  vector<U8> a, n;
  putV(a, (U32)K.size());
  for (auto& b : K) {
    putV(a, b.len);
    putV(a, b.items);
    putV(a, (U32)b.raw);
    put4(a, b.crc);
  }
  putV(a, (U32)batch);
  putV(a, (U32)E.size());
  int64_t t = 0;
  for (auto& e : E) {
    a.push_back((U8)(e.kind | e.attr << 1 | e.whole << 4));
  }
  for (auto& e : E)
    if (!e.kind) {
      putV(a, (U32)e.size);
      putV(a, (U32)(e.size >> 32));
    }
  for (auto& e : E) {
    int64_t d = e.time - t;
    t = e.time;
    U64 z = (U64)(d << 1) ^ (U64)(d >> 63);
    putV(a, (U32)(z & 0xfffffff));
    z >>= 28;
    putV(a, (U32)(z & 0xfffffff));
    putV(a, (U32)(z >> 28));
  }
  vector<U8> c;
  for (auto& e : E) {
    if (!e.kind) put4(c, e.crc);
    n.insert(n.end(), e.path.begin(), e.path.end());
    n.push_back(0);
  }
  auto za = packBlob(a), zn = packBlob(n);
  vector<U8> o;
  putV(o, (U32)za.size());
  putV(o, (U32)zn.size());
  o.insert(o.end(), za.begin(), za.end());
  o.insert(o.end(), zn.begin(), zn.end());
  o.insert(o.end(), c.begin(), c.end());
  return o;
}

static bool safePath(const string& p) {
  if (p.empty() || p.size() > 32000 || p[0] == '/' || p.find('\\') != string::npos || p.find(':') != string::npos)
    return false;
  size_t a = 0;
  while (a <= p.size()) {
    size_t b = min(p.find('/', a), p.size());
    string s = p.substr(a, b - a);
    if (s.empty() || s == "." || s == "..") return false;
    for (unsigned char c : s)
      if (c < 32 || strchr("<>\"|?*", c)) return false;
#ifdef _WIN32
    if (s.back() == '.' || s.back() == ' ') return false;
    string u = s.substr(0, s.find('.'));
    for (auto& c : u) c = (char)toupper((unsigned char)c);
    static const set<string> R{"CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
                               "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    if (R.count(u)) return false;
#endif
    a = b + 1;
  }
  return true;
}

struct Opened {
  ArchiveIn s;
  vector<Entry> E;
  vector<Block> K;
  U64 batch = 0, total = 0;
  int version = 0, photoThreads = 1;
  Opened(const fs::path& p) : s(p) {
    struct {
      U64 size;
    } m{s.size};
    if (m.size < 30) throw runtime_error("this is not a Sardine archive");
    auto h = s.read(0, 6);
    if (memcmp(h.data(), "GNMA", 4)) throw runtime_error("this is not a Sardine archive");
    version = h[4];
    if (h[4] > FORMAT) throw runtime_error("this archive was made by a newer version of Sardine");
    auto t = s.read(m.size - 20, 20);
    auto g = [&](int i) { return (U32)(t[i] | t[i + 1] << 8 | t[i + 2] << 16 | (U32)t[i + 3] << 24); };
    if (memcmp(&t[16], "GNMZ", 4)) throw runtime_error("the archive is cut short or damaged");
    U64 at = g(0) | (U64)g(4) << 32;
    U32 len = g(8);
    if (at < 6 || at + len + 20 != m.size) throw runtime_error("the archive is damaged");
    auto L = s.read(at, len);
    if (wrapx::crc(L.data(), L.size()) != g(12)) throw runtime_error("the archive is damaged (file list)");
    In q{L};
    size_t za = getV(q), zn = getV(q);
    if (za > L.size() - q.p || zn > L.size() - q.p - za) throw runtime_error("the archive is damaged");
    auto a = unpackBlob(vector<U8>(L.begin() + q.p, L.begin() + q.p + za)),
         n = unpackBlob(vector<U8>(L.begin() + q.p + za, L.begin() + q.p + za + zn));
    size_t cp = q.p + za + zn;
    In i{a};
    U32 nb = getV(i);
    U64 pos = 6;
    for (U32 k = 0; k < nb; k++) {
      Block b;
      b.at = pos;
      b.len = getV(i);
      b.items = getV(i);
      b.raw = getV(i);
      b.crc = get4(i);
      pos += b.len;
      K.push_back(b);
    }
    if (pos != at) throw runtime_error("the archive is damaged");
    batch = getV(i);
    U32 ne = getV(i);
    if (ne > a.size() || !batch) throw runtime_error("the archive is damaged");
    E.resize(ne);
    for (auto& e : E) {
      U8 f = i.get();
      e.kind = f & 1;
      e.attr = f >> 1 & 7;
      e.whole = f >> 4 & 1;
    }
    for (auto& e : E)
      if (!e.kind) {
        U64 lo = getV(i);
        e.size = lo | (U64)getV(i) << 32;
        total += e.size;
      }
    int64_t tm = 0;
    for (auto& e : E) {
      U64 z = getV(i);
      z |= (U64)getV(i) << 28;
      z |= (U64)getV(i) << 56;
      tm += (int64_t)(z >> 1) ^ -(int64_t)(z & 1);
      e.time = tm;
    }
    size_t np = 0;
    for (auto& e : E) {
      size_t b = np;
      while (np < n.size() && n[np]) np++;
      if (np >= n.size()) throw runtime_error("the archive is damaged");
      e.path.assign(n.begin() + b, n.begin() + np++);
      if (!e.kind) {
        if (cp + 4 > L.size()) throw runtime_error("the archive is damaged");
        e.crc = L[cp] | L[cp + 1] << 8 | L[cp + 2] << 16 | (U32)L[cp + 3] << 24;
        cp += 4;
      }
    }
    U64 want = 0;
    for (auto& b : K) want += b.raw;
    if (want != total) throw runtime_error("the archive is damaged");
  }
  vector<U8> block(size_t k) {
    auto z = s.read(K[k].at, K[k].len);
    if (wrapx::crc(z.data(), z.size()) != K[k].crc)
      throw runtime_error("the archive is damaged (part " + to_string(k + 1) + " of " + to_string(K.size()) + ")");
    return z;
  }
};

// hands every file's bytes, in order, to put(entry, data, first, last)
template <class P>
static void readAll(Opened& A, int threads, const vector<U8>* want, P put) {
  size_t e = 0;
  U64 done = 0;
  auto skip = [&] {
    while (e < A.E.size() && (A.E[e].kind || (A.E[e].size == 0))) {
      if (!A.E[e].kind) put(e, vector<U8>(), true, true);
      e++;
      done = 0;
    }
  };
  skip();
  vector<bool> need(A.K.size(), !want);
  if (want) {
    size_t x = 0;
    U64 left = 0;
    auto nextF = [&] {
      while (x < A.E.size() && (A.E[x].kind || !A.E[x].size)) x++;
      if (x < A.E.size()) left = A.E[x].size;
    };
    nextF();
    for (size_t k = 0; k < A.K.size(); k++)
      for (U32 i = 0; i < A.K[k].items; i++) {
        if (x >= A.E.size()) throw runtime_error("the archive is damaged");
        if ((*want)[x]) need[k] = true;
        left -= A.E[x].whole ? left : min(left, A.batch);
        if (!left) {
          x++;
          nextF();
        }
      }
  }
  for (size_t k = 0; k < A.K.size(); k += threads) {
    size_t n = min<size_t>(threads, A.K.size() - k);
    vector<vector<U8>> z(n);
    vector<Files> F(n);
    for (size_t i = 0; i < n; i++)
      if (need[k + i]) z[i] = A.block(k + i);
    parallel((int)n, (int)n, [&](int i) {
      if (need[k + i]) {
        F[i] = media::unpack(z[i], n == 1 ? threads : 1, n == 1 ? A.photoThreads : 1, A.version);
        if (F[i].size() != A.K[k + i].items) throw runtime_error("the archive is damaged");
      }
    });
    for (size_t i = 0; i < n; i++)
      for (U32 j = 0; j < A.K[k + i].items; j++) {
        if (e >= A.E.size()) throw runtime_error("the archive is damaged");
        U64 part = A.E[e].whole ? A.E[e].size : min(A.batch, A.E[e].size - done);
        if (need[k + i]) {
          if (F[i][j].size() != part) throw runtime_error("the archive is damaged");
          put(e, F[i][j], done == 0, done + part == A.E[e].size);
          vector<U8>().swap(F[i][j]);
        }
        done += part;
        if (done == A.E[e].size) {
          e++;
          done = 0;
          skip();
        }
      }
  }
  if (e != A.E.size()) throw runtime_error("the archive is damaged");
}

// ---- pack ----
static int doPack(Args& a) {
  if (a.lock && gPassword.empty()) {
    gPassword = askPassword("Password for the new archive: ");
    if (typed() && !gPassword.empty() && askPassword("The same again: ") != gPassword)
      throw Usage("the two passwords are different");
    if (gPassword.empty()) throw Usage("the password is empty");
  }
  if (a.paths.size() < 2) throw Usage("pack needs at least one folder or file, and the archive name last");
  fs::path out = a.paths.back();
  a.paths.pop_back();
  if (utf8(out.extension()) != ".gnm" && utf8(out.extension()) != ".ansh") out += ".ansh";
  if (metaOf(out).ok) {
    if (metaOf(out).dir) throw runtime_error(utf8(out) + " is a folder");
    if (!a.overwrite)
      throw runtime_error(utf8(out) +
                          " already exists; nothing was done. Use another name, or --overwrite to replace it");
  }
  double t0 = nowS();
  vector<Entry> E;
  vector<string> skipped;
  error_code ec;
  const fs::path outAbs = fs::absolute(out).lexically_normal();
  set<string> names;
  function<void(const fs::path&, string)> walk = [&](const fs::path& p, string name) {
    if (gStop) throw Stopped();
    Meta m = metaOf(p);
    if (!m.ok) {
      skipped.push_back(utf8(p) + " (cannot be read)");
      return;
    }
    if (m.link) {
      skipped.push_back(utf8(p) + " (a link, not followed)");
      return;
    }
    if (fs::absolute(p).lexically_normal() == outAbs) return;
    Entry e;
    e.path = name;
    e.kind = m.dir;
    e.attr = m.attr;
    e.time = m.time;
    e.size = m.dir ? 0 : m.size;
    e.from = p;
    if (!safePath(name)) {
      skipped.push_back(utf8(p) + " (the name cannot be stored safely)");
      return;
    }
    if (!names.insert(name).second) throw runtime_error("two inputs would both be stored as " + name);
    E.push_back(e);
    if (m.dir) {
      vector<pair<string, fs::path>> L;
      fs::directory_iterator it(sysPath(p), ec), end;
      if (ec) {
        skipped.push_back(utf8(p) + " (folder cannot be opened)");
        return;
      }
      for (; it != end; it.increment(ec)) {
        if (ec) break;
        auto f = it->path().filename();
        L.push_back({utf8(f), p / f});
      }
      sort(L.begin(), L.end());
      for (auto& x : L) walk(x.second, name + "/" + x.first);
    }
  };
  for (auto& p : a.paths) {
    fs::path q = fs::absolute(p).lexically_normal();
    if (q.filename().empty()) q = q.parent_path();
    if (!metaOf(q).ok) throw runtime_error("cannot find " + utf8(p));
    string nm = utf8(q.filename());
    if (nm.empty()) throw runtime_error("a whole drive cannot be packed; choose a folder");
    walk(q, nm);
  }
  if (E.empty()) throw runtime_error("nothing to pack");
  Mode m = *a.mode;
  if (const char* t = getenv("GNM_TUNE")) {
    int sl = m.slim, sh = m.share;
    unsigned long long pc = m.piece, st = m.starter;
    sscanf(t, "%d,%d,%d,%d,%d,%d,%llu,%llu", &m.contexts, &m.bits, &m.groups, &m.gens, &sl, &sh, &pc, &st);
    m.slim = sl;
    m.share = sh;
    m.piece = (size_t)pc;
    m.starter = (size_t)st;
  }
  U64 total = 0;
  for (auto& e : E) total += e.size;
  const size_t lim = (size_t)min<U64>(m.batch, a.mem * (1ull << 20) / 24);
  const size_t data = (size_t)min<U64>(lim, total), piece = m.piece ? min(m.piece, lim) : lim;
  m.batch = lim;
  int th = plan(m, a, data, true);
  const int photoTh = photoWorkers(a, m.photo, data * 4);
  fprintf(stderr, "Packing %s files, %s bytes, mode %s, %d worker%s\n",
          grouped(count_if(E.begin(), E.end(), [](auto& e) { return !e.kind; })).c_str(), grouped(total).c_str(),
          m.name.c_str(), th, th > 1 ? "s" : "");
  TempFile T(tempName(out));
  if (a.lock) T.lockWith(gPassword);
  vector<U8> head{'G', 'N', 'M', 'A', FORMAT, 0};
  T.put(head.data(), head.size());
  vector<Block> K;
  U64 written = head.size();
  {
    Progress P("Packing and checking", total * 2);
    Files F;
    struct Ref {
      size_t e;
      U64 at;
    };
    vector<Ref> R;
    U64 fill = 0;
    int retries = 0;
    auto flush = [&] {
      if (F.empty()) return;
      const U64 base = gDone;
      vector<U8> z;
      for (int t = 1;; t++) {
        z = media::pack(F, m, th, photoTh);
        if (const char* tst = getenv("GNM_TEST_FLIP")) {
          if (t == 1) z[z.size() * 2 / 3] ^= (U8)atoi(tst);
        }
        // the check: unpack this part again and compare it with the files as they are on disk now
        bool ok = false;
        try {
          auto G = media::unpack(z, th, photoTh, FORMAT);
          ok = G.size() == F.size();
          for (size_t i = 0; ok && i < G.size(); i++) ok = G[i] == F[i];
        } catch (const Stopped&) {
          throw;
        } catch (const bad_alloc&) {
          throw;
        } catch (const runtime_error&) {
        }
        if (ok) break;
        retries++;
        fprintf(stderr,
                "\nWarning: a part did not unpack correctly and is packed again. If you see this more than once, test "
                "this computer's memory.\n");
        if (t == 3) throw runtime_error("could not make a correct archive; nothing was kept");
      }
      for (size_t i = 0; i < R.size(); i++) {
        bool same = false;
        try {
          Source s(E[R[i].e].from);
          same = s.read(R[i].at, F[i].size()) == F[i];
        } catch (const runtime_error&) {
        }
        if (!same)
          throw runtime_error(utf8(E[R[i].e].from) +
                              " changed while it was being packed; nothing was kept. Please try again");
      }
      Block b;
      b.at = written;
      b.len = (U32)z.size();
      b.crc = wrapx::crc(z.data(), z.size());
      b.items = (U32)F.size();
      b.raw = fill;
      T.put(z.data(), z.size());
      written += z.size();
      K.push_back(b);
      gDone = base + fill * 2;
      F.clear();
      R.clear();
      fill = 0;
    };
    for (size_t i = 0; i < E.size(); i++) {
      auto& e = E[i];
      if (e.kind) continue;
      if (gStop) throw Stopped();
      unique_ptr<Source> s;
      try {
        s = make_unique<Source>(e.from);
        if (e.size) s->read(e.size - 1, 1);
      } catch (const runtime_error&) {
        skipped.push_back(utf8(e.from) + " (cannot be opened)");
        e.kind = 2;
        total -= e.size;
        continue;
      }
      if (e.size > piece && e.size > 64 && e.size <= max<U64>(lim, (U64)a.mem << 17)) {  // an old-style video is only understood as a whole
        auto top = s->read(0, 40);
        e.whole = avc::isMovie(top.data(), top.size()) && oldStyleMovie(*s, e.size);
      }
      if (!e.whole && e.size > piece && e.size <= lim) {  // and so is a photo
        auto s3 = s->read(0, 3);
        e.whole = s3[0] == 0xFF && s3[1] == 0xD8 && s3[2] == 0xFF;
      }
      for (U64 at = 0; at < e.size;) {
        size_t n = (size_t)(e.whole ? e.size : min<U64>(piece, e.size - at));
        if (fill + n > lim) flush();
        auto d = s->read(at, n);
        e.crc = wrapx::crc(d.data(), d.size(), e.crc);
        F.push_back(move(d));
        R.push_back({i, at});
        fill += n;
        at += n;
      }
    }
    flush();
  }
  E.erase(remove_if(E.begin(), E.end(), [](auto& e) { return e.kind == 2; }), E.end());
  auto L = packList(E, K, piece);
  T.put(L.data(), L.size());
  vector<U8> t;
  put4(t, (U32)written);
  put4(t, (U32)(written >> 32));
  put4(t, (U32)L.size());
  put4(t, wrapx::crc(L.data(), L.size()));
  t.insert(t.end(), {'G', 'N', 'M', 'Z'});
  T.put(t.data(), t.size());
  T.done();
  {
    Opened A(T.p);
    if (A.E.size() != E.size())
      throw runtime_error("the written archive does not read back correctly; nothing was kept");
    for (size_t i = 0; i < E.size(); i++)
      if (A.E[i].path != E[i].path || A.E[i].size != E[i].size || A.E[i].time != E[i].time || A.E[i].crc != E[i].crc ||
          A.E[i].kind != E[i].kind)
        throw runtime_error("the written archive does not read back correctly; nothing was kept");
    for (size_t k = 0; k < A.K.size(); k++) A.block(k);
  }
  if (!moveInto(T.p, out, a.overwrite)) throw runtime_error("cannot create " + utf8(out));
  T.keep = true;
  U64 z = metaOf(out).size;
  for (auto& x : skipped) tell({"skip", x});
  tell({"packed", to_string(total), to_string(z), utf8(out)});
  printf("Done: %s bytes -> %s bytes (%.1f%% of the original) in %s. Checked: everything unpacks exactly.\n",
         grouped(total).c_str(), grouped(z).c_str(), 100.0 * z / max<U64>(total, 1), lasting(nowS() - t0).c_str());
  if (!skipped.empty()) {
    printf("NOT in the archive (%zu):\n", skipped.size());
    for (auto& s : skipped) printf("  %s\n", s.c_str());
    return 1;
  }
  return 0;
}

// ---- unpack, test, list ----
static int readThreads(const Args& a, Opened& A) {
  U64 big = 0;
  for (auto& b : A.K) big = max(big, b.raw);
  size_t one = Eng::need(128, 17, false) + (size_t)big * 5, lim = a.mem << 20;
  int t = 1, c = a.threads ? a.threads : max(1, (int)thread::hardware_concurrency() / 2);
  bool share = true;
  if (A.K.empty()) return 1;
  {
    auto z = A.block(0);
    if (A.version >= 3) {
      const media::Layout l = media::layout(z, A.version);
      if (l.flags & 1) A.photoThreads = photoWorkers(a, l.bits, (size_t)big * 3);
      z.erase(z.begin(), z.begin() + l.general);
      if (!(l.flags & 2)) return A.K.size() == 1 ? 1 : A.photoThreads;
    }
    In q{z};
    int n = q.get(), f = q.get();
    size_t x = getV(q), y = getV(q);
    vector<size_t> l;
    for (int i = 0; i < n; i++) l.push_back(getV(q));
    if (n && q.p + x + y + 2 < z.size()) {
      int bits = z[q.p + x + y];
      share = f & 2;
      one = Eng::need(f & 2 ? 128 : 64, bits, f & 2 ? 0 : 1) + (size_t)(A.K.size() == 1 && !share ? 5000000 : big * 5);
    }
  }
  if (A.K.size() == 1 && share) return 1;
  while (t < c && one * (t + 1) <= lim && one * (t + 1) <= freeMemory()) t++;
  return t;
}

static int doTest(Args& a) {
  if (a.paths.size() != 1) throw Usage("test needs one archive");
  Opened A(a.paths[0]);
  double t0 = nowS();
  size_t n = 0;
  {
    Progress P("Checking", A.total);
    U32 c = 0;
    readAll(A, readThreads(a, A), nullptr, [&](size_t e, const vector<U8>& d, bool first, bool last) {
      if (first) c = 0;
      c = wrapx::crc(d.data(), d.size(), c);
      if (last) {
        if (c != A.E[e].crc) throw runtime_error("damaged file in the archive: " + A.E[e].path);
        n++;
      }
    });
  }
  tell({"tested", to_string(n), to_string(A.total)});
  printf("OK: %s files, %s bytes, all unpack exactly (%s).\n", grouped(n).c_str(), grouped(A.total).c_str(),
         lasting(nowS() - t0).c_str());
  return 0;
}

static int doList(Args& a) {
  if (a.paths.size() != 1) throw Usage("list needs one archive");
  Opened A(a.paths[0]);
  size_t n = 0;
  if (gUi) {
    string o;
    for (auto& e : A.E) {
      if (!safePath(e.path)) throw runtime_error("the archive holds an unsafe file name");
      o += "@e\t" + to_string(e.kind) + "\t" + to_string(e.size) + "\t" + to_string(e.time) + "\t" + e.path + "\n";
      n += !e.kind;
    }
    fwrite(o.data(), 1, o.size(), stdout);
    tell({"listed", to_string(n), to_string(A.total), to_string(A.s.whole), A.s.key ? "1" : "0"});
    return 0;
  }
  for (auto& e : A.E) {
    time_t t = (time_t)(e.time / 10000000);
    char b[40] = "?";
    if (auto* g = localtime(&t)) strftime(b, 40, "%Y-%m-%d %H:%M", g);
    if (e.kind)
      printf("%16s  %15s  %s/\n", b, "folder", e.path.c_str());
    else {
      printf("%16s  %15s  %s\n", b, grouped(e.size).c_str(), e.path.c_str());
      n++;
    }
  }
  printf("%s files, %s bytes, stored in %s bytes\n", grouped(n).c_str(), grouped(A.total).c_str(),
         grouped(metaOf(a.paths[0]).size).c_str());
  return 0;
}

static int doUnpack(Args& a) {
  if (a.paths.empty() || a.paths.size() > 2) throw Usage("unpack needs an archive and, if you like, a folder");
  Opened A(a.paths[0]);
  fs::path to = a.paths.size() == 2 ? a.paths[1] : fs::path(".");
  const bool all = a.only.empty() && a.picks.empty();
  set<string> pick(a.picks.begin(), a.picks.end());
  auto picked = [&](const string& p) {
    for (size_t k = p.size(); k != string::npos && k; k = p.rfind('/', k - 1))
      if (pick.count(p.substr(0, k))) return true;
    return false;
  };
  double t0 = nowS();
  vector<U8> want(A.E.size(), 1);
  size_t files = 0;
  U64 bytes = 0;
  for (size_t i = 0; i < A.E.size(); i++) {
    auto& e = A.E[i];
    if (!safePath(e.path)) throw runtime_error("the archive holds an unsafe file name; nothing was written");
    want[i] =
        all || (!pick.empty() && picked(e.path)) || (!a.only.empty() && !e.kind && e.path.find(a.only) != string::npos);
    if (want[i] && !a.strip.empty()) {
      if (e.path.rfind(a.strip + "/", 0)) throw runtime_error("the chosen files are not all in that folder");
      e.path.erase(0, a.strip.size() + 1);
    }
    if (want[i] && !e.kind) {
      files++;
      bytes += e.size;
    }
  }
  if (!a.only.empty() && !files) throw runtime_error("no file in the archive matches \"" + a.only + "\"");
  if (!pick.empty() && !count(want.begin(), want.end(), 1))
    throw runtime_error("the chosen files are not in this archive");
  // look first, write later: existing files stop everything, and nothing is written through a link
  size_t clash = 0;
  string ex;
  set<string> lower;
  for (size_t i = 0; i < A.E.size(); i++)
    if (want[i]) {
      auto& e = A.E[i];
      string l = e.path;
#ifdef _WIN32
      {
        wstring w = fromUtf8(l).wstring();
        CharLowerBuffW(w.data(), (DWORD)w.size());
        l = utf8(fs::path(w));
      }
#endif
      if (!lower.insert(l).second)
        throw runtime_error("two entries have the same name here: " + e.path + "; nothing was written");
      Meta m = metaOf(to / fromUtf8(e.path));
      if (m.ok && (m.link || m.dir != (e.kind == 1)))
        throw runtime_error(utf8(to / fromUtf8(e.path)) + " exists as something else; nothing was written");
      if (m.ok && !e.kind) {
        clash++;
        if (ex.empty()) ex = utf8(to / fromUtf8(e.path));
      }
      for (fs::path p = fromUtf8(e.path).parent_path(); !p.empty(); p = p.parent_path()) {
        if (!lower.insert("|" + utf8(p)).second) break;
        Meta d = metaOf(to / p);
        if (d.ok && (d.link || !d.dir)) throw runtime_error(utf8(to / p) + " is a link or a file; nothing was written");
      }
    }
  if (clash && !a.overwrite)
    throw runtime_error(to_string(clash) + " file(s) already exist, for example " + ex +
                        "; nothing was written. Choose another folder, or use --overwrite to replace them");
  {
    error_code ec;
    fs::path s = fs::absolute(to);
    while (!s.empty() && !metaOf(s).ok && s != s.parent_path()) s = s.parent_path();
    auto sp = fs::space(s, ec);
    if (!ec && sp.available < bytes)
      throw runtime_error("not enough free disk space: " + grouped(bytes) + " bytes are needed");
  }
  error_code ec;
  auto mk = [&](const fs::path& p) {
    fs::create_directories(sysPath(p), ec);
    Meta m = metaOf(p);
    if (!m.ok || !m.dir) throw runtime_error("cannot create the folder " + utf8(p));
  };
  mk(to);
  for (size_t i = 0; i < A.E.size(); i++)
    if (want[i] && A.E[i].kind) mk(to / fromUtf8(A.E[i].path));
  size_t n = 0, meta = 0;
  {
    Progress P("Unpacking", all ? A.total : bytes);
    unique_ptr<TempFile> T;
    U32 c = 0;
    readAll(A, readThreads(a, A), all ? nullptr : &want, [&](size_t i, const vector<U8>& d, bool first, bool last) {
      if (!want[i]) return;
      auto& e = A.E[i];
      fs::path p = to / fromUtf8(e.path);
      if (first) {
        if (!all) mk(p.parent_path());
        T = make_unique<TempFile>(tempName(p));
        c = 0;
      }
      T->put(d.data(), d.size());
      c = wrapx::crc(d.data(), d.size(), c);
      if (last) {
        if (c != e.crc) throw runtime_error("damaged file in the archive: " + e.path);
        if (fclose(T->f)) {
          T->f = nullptr;
          throw runtime_error("cannot write " + utf8(p) + " (is the disk full?)");
        }
        T->f = nullptr;
        if (!moveInto(T->p, p, a.overwrite)) throw runtime_error("cannot create " + utf8(p));
        T->keep = true;
        Meta m;
        m.time = e.time;
        m.attr = e.attr;
        meta += !setMeta(p, m);
        n++;
      }
    });
  }
  for (size_t i = A.E.size(); i--;)
    if (want[i] && A.E[i].kind) {
      Meta m;
      m.dir = true;
      m.time = A.E[i].time;
      m.attr = A.E[i].attr;
      meta += !setMeta(to / fromUtf8(A.E[i].path), m);
    }
  tell({"unpacked", to_string(n), to_string(bytes), to_string(meta)});
  printf("Done: %s files, %s bytes in %s. All checksums match.\n", grouped(n).c_str(), grouped(bytes).c_str(),
         lasting(nowS() - t0).c_str());
  if (meta) printf("Note: dates or attributes of %zu items could not be set.\n", meta);
  return 0;
}

static int run(vector<string> v) {
  Args a;
  bool end = false;
  for (size_t i = 0; i < v.size(); i++) {
    string s = v[i];
    auto val = [&] {
      if (++i >= v.size()) throw Usage(s + " needs a value");
      return v[i];
    };
    auto num = [&](int lo, int hi) {
      string t = val();
      char* e;
      long x = strtol(t.c_str(), &e, 10);
      if (*e || t.empty() || x < lo || x > hi)
        throw Usage(s + " needs a number from " + to_string(lo) + " to " + to_string(hi));
      return (int)x;
    };
    if (end || s.rfind("--", 0)) {
      if (a.cmd.empty())
        a.cmd = s;
      else
        a.paths.push_back(fromUtf8(s));
    } else if (s == "--")
      end = true;
    else if (s == "--fast")
      a.mode = &MODES[0];
    else if (s == "--normal")
      a.mode = &MODES[1];
    else if (s == "--best")
      a.mode = &MODES[2];
    else if (s == "--mem")
      a.mem = num(150, 1000000);
    else if (s == "--threads")
      a.threads = num(1, 256);
    else if (s == "--only")
      a.only = val();
    else if (s == "--overwrite")
      a.overwrite = true;
    else if (s == "--password")
      a.lock = true;
    else if (s == "--ui")
      gUi = true;
    else if (s == "--help")
      a.cmd = "help";
    else
      throw Usage("unknown option " + s);
  }
  if (a.cmd.empty() || a.cmd == "help") {
    printf(HELP, VERSION);
    return a.cmd.empty() ? 2 : 0;
  }
  if (!cpuOk()) throw runtime_error("this processor is too old for Sardine (AVX2 is needed)");
  catchStop();
  if (gUi) {  // the app first sends what cannot go on a command line, then "start"; afterwards it can pause and stop.
              // If the app disappears, the work stops.
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    string l;
    bool go = false;
    while (!go && readLine(l)) {
      size_t t = l.find('\t');
      string k = l.substr(0, t), v = t == string::npos ? "" : l.substr(t + 1);
      if (k == "password")
        gPassword = v;
      else if (k == "pick")
        a.picks.push_back(v);
      else if (k == "strip")
        a.strip = v;
      else if (k == "start")
        go = true;
    }
    if (!go) throw Stopped();
    thread([] {
      string l;
      while (readLine(l)) {
        if (l == "pause")
          gPause = true;
        else if (l == "go")
          gPause = false;
        else if (l == "stop")
          break;
      }
      gStop = true;
    }).detach();
  } else if (a.lock && a.cmd != "pack")
    gPassword = askPassword("Password: ");
  lowPriority();
  initTables();
  initStates();
  initCost();
  wrapx::initCrc();
  if (a.cmd == "pack") return doPack(a);
  if (a.cmd == "unpack") return doUnpack(a);
  if (a.cmd == "list") return doList(a);
  if (a.cmd == "test") return doTest(a);
  throw Usage("unknown command " + a.cmd);
}

static int guarded(vector<string> v) {
  auto say = [](const char* kind, string t, int code) {
    tell({"error", kind, t});
    if (!gUi) fprintf(stderr, "brine: %s\n", t.c_str());
    return code;
  };
  try {
    return run(v);
  } catch (const Usage& e) {
    say("usage", e.what(), 2);
    if (!gUi) fprintf(stderr, "Type  brine --help  for how to use it.\n");
    return 2;
  } catch (const Stopped&) {
    if (!gUi) fprintf(stderr, "\nStopped. Nothing half-finished was left behind.\n");
    tell({"error", "stopped", ""});
    return 130;
  } catch (const NeedPassword& e) {
    return say("password", e.what(), 3);
  } catch (const bad_alloc&) {
    return say("memory", "not enough memory; close other programs or use a lower --mem value", 3);
  } catch (const exception& e) {
    return say("error", e.what(), 3);
  }
}

// the reading thread may still wait for input, so leave without waiting for it
static int leave(int c) {
  fflush(stdout);
  fflush(stderr);
  if (gUi) _Exit(c);
  return c;
}

#ifdef _WIN32
int wmain(int ac, wchar_t** av) {
  SetConsoleOutputCP(CP_UTF8);
  vector<string> v;
  for (int i = 1; i < ac; i++)
    v.push_back(utf8(fs::path(av[i])).empty() ? "" : [&] {
      int n = WideCharToMultiByte(CP_UTF8, 0, av[i], -1, nullptr, 0, nullptr, nullptr);
      string s(n ? n - 1 : 0, 0);
      WideCharToMultiByte(CP_UTF8, 0, av[i], -1, s.data(), n, nullptr, nullptr);
      return s;
    }());
  return leave(guarded(v));
}
#else
int main(int ac, char** av) {
  return leave(guarded(vector<string>(av + 1, av + ac)));
}
#endif
