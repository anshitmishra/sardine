// Everything that differs between Windows and Linux.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <ctime>
#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <random>
#include <memory>
#include <stdexcept>
#include <map>
#include <unordered_map>
#include <set>
#include <numeric>
#include <atomic>
#include <thread>
#include <mutex>
#include <functional>
#include <filesystem>
#include <immintrin.h>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <io.h>
#include <fcntl.h>
#define __builtin_popcount(x) ((int)__popcnt((unsigned)(x)))
#else
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#endif
using namespace std;
namespace fs = std::filesystem;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int16_t S16;
typedef int32_t S32;

// ---- zeroed memory straight from the system ----
static void* pagesAlloc(size_t n) {
#ifdef _WIN32
  void* p = VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
  void* p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED)
    p = nullptr;
  else
    madvise(p, n, MADV_HUGEPAGE);
#endif
  if (!p) throw runtime_error("not enough memory; close other programs or use a lower --mem value");
  return p;
}

static void pagesFree(void* p, size_t n) {
#ifdef _WIN32
  (void)n;
  VirtualFree(p, 0, MEM_RELEASE);
#else
  munmap(p, n);
#endif
}

// ---- data built into the program: 1 = ready-made models, 2 = English starter, 3 = program starter ----
#ifdef _WIN32
static string resource(int id) {
  HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
  if (!r) throw runtime_error("the program file is damaged: built-in data is missing");
  HGLOBAL h = LoadResource(nullptr, r);
  return string((const char*)LockResource(h), SizeofResource(nullptr, r));
}
#else
#define BIN(n, f)                                                                                          \
  __asm__(".section .rodata\n.global res" #n "\nres" #n ":\n.incbin \"" f "\"\n.global res" #n "e\nres" #n \
          "e:\n.byte 0\n.previous\n");                                                                     \
  extern "C" const char res##n[], res##n##e[];
BIN(1, "engine/data/library.txt") BIN(2, "engine/data/start1.bin") BIN(3, "engine/data/start2.bin") static string resource(int id) {
  return id == 1 ? string(res1, res1e) : id == 2 ? string(res2, res2e) : string(res3, res3e);
}
#endif
static bool cpuOk() {
#ifdef _WIN32
  int r[4];
  __cpuid(r, 0);
  if (r[0] < 7) return false;
  __cpuidex(r, 7, 0);
  bool a = r[1] >> 5 & 1;
  __cpuid(r, 1);
  return a && (r[2] >> 27 & 1) && (_xgetbv(0) & 6) == 6;
#else
  return __builtin_cpu_supports("avx2");
#endif
}

// ---- memory and processors ----
static size_t freeMemory() {
#ifdef _WIN32
  MEMORYSTATUSEX m;
  m.dwLength = sizeof m;
  GlobalMemoryStatusEx(&m);
  return (size_t)m.ullAvailPhys;
#else
  FILE* h = fopen("/proc/meminfo", "r");
  char l[200];
  size_t v = 0;
  if (h) {
    while (fgets(l, 200, h))
      if (sscanf(l, "MemAvailable: %zu", &v) == 1) break;
    fclose(h);
  }
  return v * 1024;
#endif
}

static void lowPriority() {
#ifdef _WIN32
  SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
  if (nice(5)) {
  }
#endif
}

// ---- stopping cleanly on Ctrl+C ----
static atomic<bool> gStop(false);
struct Stopped : runtime_error {
  Stopped() : runtime_error("stopped") {}
};

#ifdef _WIN32
static BOOL WINAPI onCtrl(DWORD) {
  gStop = true;
  return TRUE;
}

static void catchStop() {
  SetConsoleCtrlHandler(onCtrl, TRUE);
}
#else
static void onCtrl(int) {
  gStop = true;
}

static void catchStop() {
  signal(SIGINT, onCtrl);
  signal(SIGTERM, onCtrl);
}
#endif
// ---- files ----
static string utf8(const fs::path& p) {
  auto s = p.generic_u8string();
  return string((const char*)s.data(), s.size());
}

static fs::path fromUtf8(const string& s) {
  return fs::path(u8string((const char8_t*)s.data(), s.size()));
}

#ifdef _WIN32
static wstring sysPath(const fs::path& p) {
  wstring s = fs::absolute(p).lexically_normal().make_preferred().wstring();
  if (s.rfind(L"\\\\?\\", 0) == 0) return s;
  return s.rfind(L"\\\\", 0) == 0 ? L"\\\\?\\UNC\\" + s.substr(2) : L"\\\\?\\" + s;
}  // paths longer than 260 characters

static FILE* openFile(const fs::path& p, const char* mode) {
  return _wfopen(sysPath(p).c_str(), wstring(mode, mode + strlen(mode)).c_str());
}

static bool seekTo(FILE* f, U64 at) {
  return !_fseeki64(f, (long long)at, SEEK_SET);
}
#else
static string sysPath(const fs::path& p) {
  return p.string();
}

static FILE* openFile(const fs::path& p, const char* mode) {
  return fopen(p.c_str(), mode);
}

static bool seekTo(FILE* f, U64 at) {
  return !fseeko(f, (off_t)at, SEEK_SET);
}
#endif
struct Meta {
  bool ok = false, dir = false, link = false;
  U64 size = 0;
  int64_t time = 0;
  U8 attr = 0;
};  // time: 100 ns since 1970; attr: 1 read-only, 2 hidden, 4 executable
static Meta metaOf(const fs::path& p) {
  Meta m;
#ifdef _WIN32
  WIN32_FILE_ATTRIBUTE_DATA d;
  if (!GetFileAttributesExW(sysPath(p).c_str(), GetFileExInfoStandard, &d)) return m;
  m.ok = true;
  m.dir = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
  m.link = d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT;
  if (m.link) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(sysPath(p).c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) {
      FindClose(h);
      m.link = f.dwReserved0 == IO_REPARSE_TAG_SYMLINK || f.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT;
    }
  }
  m.size = (U64)d.nFileSizeHigh << 32 | d.nFileSizeLow;
  m.time =
      (int64_t)((U64)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime) - 116444736000000000ll;
  m.attr =
      (d.dwFileAttributes & FILE_ATTRIBUTE_READONLY ? 1 : 0) | (d.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN ? 2 : 0);
#else
  struct stat s;
  if (lstat(p.c_str(), &s)) return m;
  m.ok = S_ISREG(s.st_mode) || S_ISDIR(s.st_mode) || S_ISLNK(s.st_mode);
  m.dir = S_ISDIR(s.st_mode);
  m.link = S_ISLNK(s.st_mode);
  m.size = (U64)s.st_size;
  m.time = (int64_t)s.st_mtim.tv_sec * 10000000 + s.st_mtim.tv_nsec / 100;
  m.attr = (s.st_mode & S_IWUSR ? 0 : 1) | (!m.dir && (s.st_mode & S_IXUSR) ? 4 : 0);
#endif
  return m;
}

static bool setMeta(const fs::path& p, const Meta& m) {
#ifdef _WIN32
  HANDLE h = CreateFileW(sysPath(p).c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  U64 t = (U64)(m.time + 116444736000000000ll);
  FILETIME f{(DWORD)t, (DWORD)(t >> 32)};
  bool ok = SetFileTime(h, nullptr, nullptr, &f);
  CloseHandle(h);
  DWORD a = GetFileAttributesW(sysPath(p).c_str());
  DWORD b = a | (m.attr & 1 && !m.dir ? FILE_ATTRIBUTE_READONLY : 0) | (m.attr & 2 ? FILE_ATTRIBUTE_HIDDEN : 0);
  return ok && (a == b || SetFileAttributesW(sysPath(p).c_str(), b));
#else
  int64_t s = m.time / 10000000, r = m.time % 10000000;
  if (r < 0) {
    r += 10000000;
    s--;
  }
  struct timespec t[2] = {{(time_t)s, (long)r * 100}, {(time_t)s, (long)r * 100}};
  bool ok = !utimensat(AT_FDCWD, p.c_str(), t, 0);
  struct stat st;
  if (!m.dir && !lstat(p.c_str(), &st)) {
    mode_t w = st.st_mode;
    if (m.attr & 4) w |= S_IXUSR | S_IXGRP | S_IXOTH;
    if (m.attr & 1) w &= ~(mode_t)(S_IWUSR | S_IWGRP | S_IWOTH);
    if (w != st.st_mode) ok = !chmod(p.c_str(), w & 07777) && ok;
  }
  return ok;
#endif
}

// give a finished file its real name; never replaces an existing file unless told to
static bool moveInto(const fs::path& from, const fs::path& to, bool replace) {
#ifdef _WIN32
  if (replace) {
    DWORD a = GetFileAttributesW(sysPath(to).c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
      SetFileAttributesW(sysPath(to).c_str(), a & ~FILE_ATTRIBUTE_READONLY);
  }
  return MoveFileExW(sysPath(from).c_str(), sysPath(to).c_str(),
                     MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0));
#else
  if (!replace) {
    if (link(from.c_str(), to.c_str())) return false;
    unlink(from.c_str());
    return true;
  }
  return !rename(from.c_str(), to.c_str());
#endif
}

static void removeQuiet(const fs::path& p) {
#ifdef _WIN32
  DeleteFileW(sysPath(p).c_str());
#else
  unlink(p.c_str());
#endif
}

static bool flushFile(FILE* f) {
  if (fflush(f)) return false;
#ifdef _WIN32
  return FlushFileBuffers((HANDLE)_get_osfhandle(_fileno(f)));
#else
  return !fsync(fileno(f));
#endif
}
