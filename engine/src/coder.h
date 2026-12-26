// Arithmetic coder over the engine, threads, progress and small number helpers.
#pragma once
#include "eng.h"
typedef vector<vector<U8>> Files;
static atomic<U64> gDone(0);  // bytes coded, for the progress line
static atomic<bool> gPause(false);
static inline void tick(int i) {
  if (!(i & 1023)) {
    gDone += 1024;
    while (gPause && !gStop) this_thread::sleep_for(chrono::milliseconds(50));
    if (gStop) throw Stopped();
  }
}

static void encE(Eng& m, int from, int to, vector<U8>& o) {
  m.started = false;
  U32 lo = 0, hi = ~0u;
  for (int i = from; i < to; i++) {
    m.startByte(i);
    tick(i);
    int c0 = 1;
    for (int k = 0; k < 8; k++) {
      int y = (m.b[i] >> (7 - k)) & 1;
      U32 mid = split(lo, hi, (U32)m.predict(c0, k));
      if (y)
        hi = mid;
      else
        lo = mid + 1;
      m.update(y);
      c0 = c0 * 2 + y;
      while (!((lo ^ hi) >> 24)) {
        o.push_back((U8)(hi >> 24));
        lo <<= 8;
        hi = hi << 8 | 255;
      }
    }
  }
  o.push_back((U8)(hi >> 24));
  if ((lo >> 24) == (hi >> 24) || (U32)(hi >> 24 << 24) < lo) o.push_back((U8)(hi >> 16));
}

static void decE(Eng& m, U8* b, int from, int to, const U8* z, size_t n) {
  m.started = false;
  size_t ip = 0;
  U32 lo = 0, hi = ~0u, v = 0;
  auto G = [&]() -> U32 { return ip < n ? z[ip++] : 0; };
  for (int k = 0; k < 4; k++) v = v << 8 | G();
  for (int i = from; i < to; i++) {
    m.startByte(i);
    tick(i);
    int c0 = 1;
    for (int k = 0; k < 8; k++) {
      U32 mid = split(lo, hi, (U32)m.predict(c0, k));
      int y = v <= mid;
      if (y)
        hi = mid;
      else
        lo = mid + 1;
      m.update(y);
      c0 = c0 * 2 + y;
      while (!((lo ^ hi) >> 24)) {
        lo <<= 8;
        hi = hi << 8 | 255;
        v = v << 8 | G();
      }
    }
    b[i] = (U8)c0;
  }
}

static void putV(vector<U8>& o, U32 v) {
  while (v > 127) {
    o.push_back((U8)(v | 128));
    v >>= 7;
  }
  o.push_back((U8)v);
}

static U32 getV(In& in) {
  U32 v = 0;
  for (int s = 0; s < 35; s += 7) {
    U8 c = in.get();
    v |= (U32)(c & 127) << s;
    if (c < 128) return v;
  }
  throw runtime_error("bad number");
}

static void put4(vector<U8>& o, U32 v) {
  for (int k = 0; k < 4; k++) o.push_back((U8)(v >> 8 * k));
}

static U32 get4(In& in) {
  U32 v = 0;
  for (int k = 0; k < 4; k++) v |= (U32)in.get() << 8 * k;
  return v;
}

static U32 ck32(const U8* p, size_t n) {
  U32 h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h ^ h >> 15;
}

// run f(0..n-1) on several threads; the first error is passed on
template <class F>
static void parallel(int threads, int n, F f) {
  atomic<int> nx(0);
  exception_ptr err;
  mutex m;
  auto work = [&] {
    for (int i; (i = nx++) < n;) {
      try {
        f(i);
      } catch (...) {
        lock_guard<mutex> g(m);
        if (!err) err = current_exception();
        nx = n;
      }
    }
  };
  if (threads <= 1 || n <= 1)
    work();
  else {
    vector<thread> T;
    for (int t = 0; t < min(threads, n); t++) T.emplace_back(work);
    for (auto& t : T) t.join();
  }
  if (err) rethrow_exception(err);
}

template <class It>
static void mixUp(It a, It b, mt19937& r) {
  for (size_t n = b - a; n > 1; n--) swap(a[n - 1], a[r() % n]);
}  // same order on every system
