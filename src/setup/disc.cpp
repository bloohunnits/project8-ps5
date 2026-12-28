#include "disc.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
namespace disc {
namespace {
struct Sha {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; uint8_t b[64]; uint64_t n = 0;
  static uint32_t rot(uint32_t v, int s) { return v >> s | v << (32 - s); }
  static const uint32_t* K() {
    static uint32_t k[64]; if (!k[0]) for (int p = 2, i = 0; i < 64; p++) { bool prime = true; for (int d = 2; d * d <= p; d++) prime &= p % d != 0; if (!prime) continue;
      // the first 32 bits of the cube root's fraction, found exactly: the largest x with x^3 <= p * 2^96
      unsigned __int128 lo = 0, hi = (unsigned __int128)7 << 32; while (hi - lo > 1) { const unsigned __int128 m = (lo + hi) / 2; const unsigned __int128 sq = m * m; /* < 2^70 */ const unsigned __int128 a = (sq >> 32) * m + (((sq & 0xffffffff) * m) >> 32); if (a >= (unsigned __int128)p << 64) hi = m; else lo = m; }
      k[i++] = uint32_t(lo); }
    return k;
  }
  void block(const uint8_t* p) {
    const uint32_t* k = K(); uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) w[i] = uint32_t(p[i * 4]) << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, h, 32); for (int i = 0; i < 64; i++) { const uint32_t a = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i], c = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); memmove(v + 1, v, 28); v[4] += a; v[0] = a + c; }
    for (int i = 0; i < 8; i++) h[i] += v[i];
  }
  void add(const uint8_t* p, size_t c) { while (c) { const size_t at = n % 64, m = std::min(c, 64 - at); memcpy(b + at, p, m); n += m; p += m; c -= m; if (n % 64 == 0) block(b); } }
  std::string end() { const uint64_t bits = n * 8; const uint8_t one = 0x80, zero = 0; add(&one, 1); while (n % 64 != 56) add(&zero, 1); uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = uint8_t(bits >> (56 - i * 8)); add(l, 8); char o[65]; for (int i = 0; i < 8; i++) snprintf(o + i * 8, 9, "%08x", h[i]); return o; }
};
struct File { std::string path; uint64_t at; uint32_t size; };
struct Image {
  int fd; uint64_t base = 0; std::string bad;
  explicit Image(const std::string& p) : fd(open(p.c_str(), O_RDONLY)) {}
  ~Image() { if (fd >= 0) close(fd); }
  bool read(uint64_t at, void* to, size_t n) { for (auto p = static_cast<char*>(to); n;) { const ssize_t r = pread(fd, p, n, off_t(at)); if (r <= 0) return false; p += r; at += uint64_t(r); n -= size_t(r); } return true; }
  bool walk(uint32_t sector, uint32_t size, const std::string& path, std::vector<File>& files, int depth) {
    if (depth > 20 || size > (64u << 20)) return false; std::vector<uint8_t> d(size); if (!read(base + uint64_t(sector) * 2048, d.data(), size)) return false;
    std::vector<uint32_t> todo{0}; std::set<uint32_t> seen;
    while (!todo.empty()) {
      const uint32_t o = todo.back(); todo.pop_back(); if (!seen.insert(o).second || uint64_t(o) + 14 > size) continue;
      uint16_t l, r; uint32_t s, z; memcpy(&l, &d[o], 2); memcpy(&r, &d[o + 2], 2); memcpy(&s, &d[o + 4], 4); memcpy(&z, &d[o + 8], 4); const uint8_t kind = d[o + 12], len = d[o + 13]; if (l == 0xffff) continue;
      if (uint64_t(o) + 14 + len > size) return false; const std::string name(reinterpret_cast<char*>(&d[o + 14]), len);
      if (name.empty() || name == "." || name == ".." || name.find_first_of(std::string("/\\\0", 3)) != std::string::npos) return false;
      if (l) todo.push_back(l * 4u); if (r) todo.push_back(r * 4u);
      if (kind & 16) { files.push_back({path + name + "/", 0, 0}); if (z && !walk(s, z, path + name + "/", files, depth + 1)) return false; } else files.push_back({path + name, base + uint64_t(s) * 2048, z});
    }
    return true;
  }
  bool list(std::vector<File>& files) {
    for (uint64_t b : {0ull, 0xFD90000ull, 0x2080000ull, 0x18300000ull}) { uint8_t v[28]; if (fd < 0 || !read(b + 0x10000, v, 28) || memcmp(v, "MICROSOFT*XBOX*MEDIA", 20)) continue; base = b; uint32_t s, z; memcpy(&s, v + 20, 4); memcpy(&z, v + 24, 4); if (!walk(s, z, "", files, 0)) return false;
      struct stat st; if (fstat(fd, &st)) return false; for (const File& f : files) if (f.at + f.size > uint64_t(st.st_size)) return false; return true; }  // all of it is there, not a copy that is still running
    return false;
  }
};
bool IsProgram(const File& f) { return !strcasecmp(f.path.c_str(), "default.xex"); }
}  // namespace
std::string Sha256(const std::string& path) {
  FILE* f = fopen(path.c_str(), "rb"); if (!f) return ""; Sha s; std::vector<uint8_t> b(1 << 20); size_t n; while ((n = fread(b.data(), 1, b.size(), f)) > 0) s.add(b.data(), n); const bool bad = ferror(f); fclose(f); return bad ? "" : s.end();
}
Found Look(const std::string& iso, const std::string& want) {
  Image i(iso); std::vector<File> files; if (!i.list(files)) return Found::kNothing;
  for (const File& f : files) if (IsProgram(f) && f.size < (64u << 20)) { std::vector<uint8_t> d(f.size); if (!i.read(f.at, d.data(), d.size())) return Found::kNothing; Sha s; s.add(d.data(), d.size()); return s.end() == want ? Found::kGood : Found::kWrongGame; }
  return Found::kWrongGame;
}
std::string Use(const std::string& iso, const std::string& folder) {
  Image i(iso); std::vector<File> files; if (!i.list(files)) return "The disc image can't be read.";
  mkdir(folder.c_str(), 0777); std::string list = iso + "\n"; const File* program = nullptr;
  for (const File& f : files) { if (f.path.back() == '/') continue; if (IsProgram(f)) program = &f; else list += std::to_string(f.at) + " " + std::to_string(f.size) + " " + f.path + "\n"; }
  if (!program) return "The disc image has no game program."; std::vector<char> b(program->size); if (!i.read(program->at, b.data(), b.size())) return "The disc image is damaged or incomplete.";
  const auto put = [&](const std::string& to, const char* d, size_t n) { const std::string part = to + ".part"; FILE* f = fopen(part.c_str(), "wb"); if (!f) return false; const bool ok = fwrite(d, 1, n, f) == n; return fclose(f) == 0 && ok && !rename(part.c_str(), to.c_str()); };
  if (!put(folder + "/image.txt", list.data(), list.size()) || !put(folder + "/default.xex", b.data(), b.size())) return "The PS5 can't write to the app's folder.";
  return "";
}
bool Read(const std::string& folder, const std::string& name, std::vector<uint8_t>& to) {
  const auto part = [&](const std::string& path, uint64_t at, uint64_t size) { Image i(path); struct stat st; if (i.fd < 0 || fstat(i.fd, &st)) return false; if (!size) size = uint64_t(st.st_size); if (size > (256u << 20)) return false; to.resize(size); return i.read(at, to.data(), size); };
  FILE* f = fopen((folder + "/image.txt").c_str(), "r"); if (!f) return part(folder + "/" + name, 0, 0);
  char l[1024]; std::string image; bool ok = false; if (fgets(l, sizeof l, f)) { image = l; while (!image.empty() && (image.back() == '\n' || image.back() == '\r')) image.pop_back(); }
  while (!ok && fgets(l, sizeof l, f)) { unsigned long long at, size; int n = 0; l[strcspn(l, "\r\n")] = 0; if (sscanf(l, "%llu %llu %n", &at, &size, &n) == 2 && n && size && !strcasecmp(l + n, name.c_str())) { fclose(f); return part(image, at, size); } }
  fclose(f); return false;
}
}  // namespace disc
