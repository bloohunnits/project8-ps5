// See menu.h. The patch: "P8MENU1\n", then for each file its name, checksums and pieces, each (place in the disc's file, length) or (FFFFFFFF, length, new bytes).
#include "menu.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "disc.h"
namespace menu {
namespace {
using Bytes = std::vector<uint8_t>;
uint32_t Sum(const Bytes& b) { return uint32_t(crc32(0, b.data(), uInt(b.size()))); }
bool Inflate(const Bytes& in, Bytes& out) {
  z_stream z{}; if (inflateInit2(&z, -15) != Z_OK) return false;
  out.resize(16u << 20); z.next_in = const_cast<uint8_t*>(in.data()); z.avail_in = uInt(in.size()); z.next_out = out.data(); z.avail_out = uInt(out.size());
  const int r = inflate(&z, Z_FINISH); const size_t n = out.size() - z.avail_out; inflateEnd(&z); out.resize(n); return r == Z_STREAM_END;
}
/** The game unpacks in place: the packed file lies at the end of the room, so what comes out must never run past what is still to be read. */
bool FitsInPlace(const Bytes& packed, const Bytes& in) {
  if (packed.size() > in.size()) return false;
  z_stream z{}; if (inflateInit2(&z, -15) != Z_OK) return false;
  Bytes out(in.size() + 1); z.next_out = out.data(); z.avail_out = uInt(out.size()); const int64_t start = int64_t(in.size() - packed.size()); int64_t most = 0; int r = Z_OK;
  for (size_t i = 0; i < packed.size() && r == Z_OK; i++) {
    z.next_in = const_cast<uint8_t*>(&packed[i]); z.avail_in = 1; r = inflate(&z, Z_SYNC_FLUSH); if (r == Z_BUF_ERROR) r = Z_OK;
    most = std::max(most, int64_t(z.total_out) - start - int64_t(i));
  }
  const bool same = r == Z_STREAM_END && z.total_out == in.size() && !memcmp(out.data(), in.data(), in.size()); inflateEnd(&z);
  return same && most <= 277;
}
bool Pack(const Bytes& in, Bytes& out) {
  constexpr int kWays[4][2] = {{9, Z_DEFAULT_STRATEGY}, {8, Z_DEFAULT_STRATEGY}, {9, Z_FILTERED}, {8, Z_FILTERED}};
  for (const auto& w : kWays) {
    z_stream z{}; if (deflateInit2(&z, 9, Z_DEFLATED, -15, w[0], w[1]) != Z_OK) return false;
    out.resize(deflateBound(&z, uLong(in.size()))); z.next_in = const_cast<uint8_t*>(in.data()); z.avail_in = uInt(in.size()); z.next_out = out.data(); z.avail_out = uInt(out.size());
    const int r = deflate(&z, Z_FINISH); out.resize(z.total_out); deflateEnd(&z);
    if (r == Z_STREAM_END && FitsInPlace(out, in)) return true;
  }
  return false;
}
}  // namespace
std::string Make(const std::string& disc, const std::string& patch, const std::string& mods) {
  if (DIR* d = opendir(mods.c_str())) {
    std::string other;
    while (const dirent* e = readdir(d)) {
      const std::string n = e->d_name;
      if (n[0] != '.' && n != "zz_hdmenu" && access((mods + "/" + n + "/DATA/COMPRESSED/PAK/qb.pab.xen").c_str(), F_OK) == 0) other = n;
    }
    closedir(d);
    if (!other.empty()) return "left out, the mod " + other + " has its own menus";
  }
  Bytes p; { FILE* f = fopen(patch.c_str(), "rb"); if (!f) return "no menu.patch"; p.resize(1u << 20); p.resize(fread(p.data(), 1, p.size(), f)); fclose(f); }
  if (p.size() < 8 || memcmp(p.data(), "P8MENU1\n", 8)) return "menu.patch is damaged";
  size_t at = 8; const auto num = [&](uint32_t& v) { if (p.size() - at < 4) return false; memcpy(&v, &p[at], 4); at += 4; return true; };
  struct File { std::string name; Bytes data; uint32_t said; }; std::vector<File> made;
  while (at < p.size()) {
    uint32_t h[8]; for (uint32_t& v : h) if (!num(v)) return "menu.patch is damaged";
    const auto [length, packed, from_sum, size, sum, packed_size, unused, pieces] = h;
    if (length > 200 || p.size() - at < length || size > (16u << 20)) return "menu.patch is damaged";
    const std::string name(reinterpret_cast<const char*>(&p[at]), length); at += length;
    Bytes raw, from, to; if (!disc::Read(disc, "DATA/COMPRESSED/" + name, raw)) return "cannot read " + name;
    if (!packed) from = raw; else if (!Inflate(raw, from)) return "cannot unpack " + name;
    if (Sum(from) != from_sum) return name + " is another version";
    to.reserve(size);
    for (uint32_t i = 0; i < pieces; i++) {
      uint32_t place, n; if (!num(place) || !num(n)) return "menu.patch is damaged";
      const bool fresh = place == 0xFFFFFFFF; const Bytes& b = fresh ? p : from; const size_t begin = fresh ? at : place;
      if (begin > b.size() || n > b.size() - begin || n > size - to.size()) return "menu.patch is damaged";
      to.insert(to.end(), b.begin() + ptrdiff_t(begin), b.begin() + ptrdiff_t(begin + n)); if (fresh) at += n;
    }
    if (to.size() != size || Sum(to) != sum) return name + " came out wrong";
    if (packed) { Bytes z; if (!Pack(to, z)) return name + " cannot be packed"; to = std::move(z); }
    made.push_back({name, std::move(to), packed_size});
  }
  // The index is the last file: every entry is a name, the size, the packed size and one more number. The packed sizes are this console's own.
  Bytes& index = made.back().data;
  for (size_t f = 0; f + 1 < made.size(); f++) {
    int found = 0;
    for (size_t i = 32; i + 16 <= index.size(); i += 16) {
      uint8_t* e = &index[i]; const auto be = [](const uint8_t* q) { return uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3]; };
      if (be(e) != (f == 0 ? 3529899635u : 3749026818u) || be(e + 8) != made[f].said) continue;
      const uint32_t n = uint32_t(made[f].data.size()); for (int k = 0; k < 4; k++) e[8 + k] = uint8_t(n >> (24 - 8 * k)); found++;
    }
    if (found != 1) return "the index has no place for " + made[f].name;
  }
  std::string dir = mods; mkdir(dir.c_str(), 0777); for (const char* d : {"/zz_hdmenu", "/DATA", "/COMPRESSED", "/PAK"}) mkdir((dir += d).c_str(), 0777);
  for (const File& f : made) {
    const std::string to = mods + "/zz_hdmenu/DATA/COMPRESSED/" + f.name, part = to + ".part"; FILE* o = fopen(part.c_str(), "wb");
    bool good = o && fwrite(f.data.data(), 1, f.data.size(), o) == f.data.size(); if (o) good &= fclose(o) == 0; if (!good || rename(part.c_str(), to.c_str())) return "cannot write " + f.name;
  }
  return "";
}
}  // namespace menu
