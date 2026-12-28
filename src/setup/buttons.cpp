// The game keeps each picture file packed (raw deflate) at a size its index knows, so a new file is packed to exactly the old size. GPL-3.0-or-later.
#include "buttons.h"
#include <sys/stat.h>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <vector>
#include "disc.h"
namespace buttons {
namespace {
using Bytes = std::vector<uint8_t>; using Px = std::array<double, 4>;
struct Drawing { int w = 0, h = 0; std::vector<float> p; };
using Drawings = std::map<std::array<int, 3>, Drawing>;   // picture number, width, height
uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
float BeFloat(const uint8_t* p) { const uint32_t v = Be32(p); float f; memcpy(&f, &v, 4); return f; }
int Round(double v) { return int(std::nearbyint(v)); }
bool Inflate(const Bytes& in, Bytes& out) {
  z_stream z{}; if (inflateInit2(&z, -15) != Z_OK) return false; z.next_in = const_cast<uint8_t*>(in.data()); z.avail_in = uInt(in.size()); int r = Z_OK; size_t n = 0; out.resize(std::max<size_t>(in.size() * 9, 1 << 16));
  while (r == Z_OK && n < (64u << 20)) { if (n == out.size()) out.resize(out.size() * 2); z.next_out = out.data() + n; z.avail_out = uInt(out.size() - n); r = inflate(&z, Z_NO_FLUSH); n = out.size() - z.avail_out; if (r == Z_OK && z.avail_in == 0 && z.avail_out) break; }
  inflateEnd(&z); out.resize(n); return r == Z_STREAM_END;
}
bool Pack(const Bytes& in, size_t size, Bytes& out) {
  for (const auto& [level, way] : {std::pair{8, 0}, {9, 0}, {9, 1}, {8, 1}}) {
    z_stream z{}; if (deflateInit2(&z, 9, Z_DEFLATED, -15, level, way) != Z_OK) return false; out.assign(size, 0); z.next_in = const_cast<uint8_t*>(in.data()); z.avail_in = uInt(in.size()); z.next_out = out.data(); z.avail_out = uInt(size);
    const int r = deflate(&z, Z_FINISH); deflateEnd(&z); if (r != Z_STREAM_END) continue;   // did not fit
    Bytes again; if (Inflate(out, again) && again == in) return true;
  }
  return false;
}
std::array<double, 3> Colour(int c) { return {(c >> 11) * 255 / 31.0, ((c >> 5) & 63) * 255 / 63.0, (c & 31) * 255 / 31.0}; }
// DXT5, 4x4 pixels in 16 bytes (little endian)
void Decode(const uint8_t* b, Px* p) {
  double a[8] = {double(b[0]), double(b[1])}; for (int i = 1; i < 7; i++) a[i + 1] = b[0] > b[1] ? ((7 - i) * a[0] + i * a[1]) / 7 : i < 5 ? ((5 - i) * a[0] + i * a[1]) / 5 : i == 5 ? 0 : 255;
  uint64_t bits = 0; for (int i = 0; i < 6; i++) bits |= uint64_t(b[2 + i]) << (8 * i); uint32_t ci; memcpy(&ci, b + 12, 4);
  const auto e0 = Colour(b[8] | b[9] << 8), e1 = Colour(b[10] | b[11] << 8);
  for (int i = 0; i < 16; i++) { const int k = (ci >> (2 * i)) & 3; for (int c = 0; c < 3; c++) p[i][c] = std::nearbyint(k == 0 ? e0[c] : k == 1 ? e1[c] : k == 2 ? (2 * e0[c] + e1[c]) / 3 : (e0[c] + 2 * e1[c]) / 3); p[i][3] = std::nearbyint(a[(bits >> (3 * i)) & 7]); }
}
// The direction in which the colours of a block spread the most (largest eigenvector, Jacobi's method)
std::array<double, 3> Axis(double m[3][3]) {
  double v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  for (int turn = 0; turn < 60; turn++) {
    int p = 0, q = 1; if (std::fabs(m[0][2]) > std::fabs(m[p][q])) q = 2; if (std::fabs(m[1][2]) > std::fabs(m[p][q])) { p = 1; q = 2; }
    if (std::fabs(m[p][q]) <= 1e-15 * (std::fabs(m[0][0]) + std::fabs(m[1][1]) + std::fabs(m[2][2]))) break;
    const double o = (m[q][q] - m[p][p]) / (2 * m[p][q]), t = (o >= 0 ? 1 : -1) / (std::fabs(o) + std::sqrt(o * o + 1)), c = 1 / std::sqrt(t * t + 1), s = t * c;
    for (int k = 0; k < 3; k++) { const double x = m[k][p], y = m[k][q]; m[k][p] = c * x - s * y; m[k][q] = s * x + c * y; }
    for (int k = 0; k < 3; k++) { const double x = m[p][k], y = m[q][k]; m[p][k] = c * x - s * y; m[q][k] = s * x + c * y; }
    for (int k = 0; k < 3; k++) { const double x = v[k][p], y = v[k][q]; v[k][p] = c * x - s * y; v[k][q] = s * x + c * y; }
  }
  int k = 2; for (int i : {1, 0}) if (m[i][i] > m[k][k]) k = i; return {v[0][k], v[1][k], v[2][k]};
}
void Encode(const Px* p, uint8_t* out) {
  double hi = 0, lo = 255; for (int i = 0; i < 16; i++) { hi = std::max(hi, p[i][3]); lo = std::min(lo, p[i][3]); } const double a0 = std::nearbyint(hi), a1 = std::nearbyint(lo);
  double lev[8] = {a0, a1}; for (int i = 1; i < 7; i++) lev[i + 1] = ((7 - i) * a0 + i * a1) / 7; uint64_t bits = 0;
  if (a0 > a1) for (int i = 0; i < 16; i++) { int k = 0; for (int j = 1; j < 8; j++) if (std::fabs(p[i][3] - lev[j]) < std::fabs(p[i][3] - lev[k])) k = j; bits |= uint64_t(k) << (3 * i); }
  out[0] = uint8_t(a0); out[1] = uint8_t(a1); for (int i = 0; i < 6; i++) out[2 + i] = uint8_t(bits >> (8 * i));
  double mu[3] = {}, all = 0; for (int i = 0; i < 16; i++) { const double w = p[i][3] + .01; all += w; for (int c = 0; c < 3; c++) mu[c] += p[i][c] * w; } for (double& x : mu) x /= all;
  double m[3][3] = {}; for (int i = 0; i < 16; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) m[j][k] += (p[i][j] - mu[j]) * (p[i][k] - mu[k]) * (p[i][3] + .01);
  const auto ax = Axis(m); double tn = DBL_MAX, tx = -DBL_MAX; for (int i = 0; i < 16; i++) if (p[i][3] > 2) { double t = 0; for (int c = 0; c < 3; c++) t += (p[i][c] - mu[c]) * ax[c]; tn = std::min(tn, t); tx = std::max(tx, t); } if (tx < tn) tn = tx = 0;
  const auto pick = [&](double t) { double e[3]; for (int c = 0; c < 3; c++) e[c] = std::clamp(mu[c] + ax[c] * t, 0.0, 255.0); return Round(e[0] * 31 / 255) << 11 | Round(e[1] * 63 / 255) << 5 | Round(e[2] * 31 / 255); };
  int c0 = pick(tx), c1 = pick(tn); if (c0 < c1) std::swap(c0, c1); const auto e0 = Colour(c0), e1 = Colour(c1); uint32_t w = 0;
  for (int i = 0; i < 16; i++) { int best = 0; double least = DBL_MAX; for (int k = 0; k < 4; k++) { double d = 0; for (int c = 0; c < 3; c++) { const double x = p[i][c] - (k == 0 ? e0[c] : k == 1 ? e1[c] : k == 2 ? (2 * e0[c] + e1[c]) / 3 : (e0[c] + 2 * e1[c]) / 3); d += x * x; } if (d < least) { least = d; best = k; } } w |= uint32_t(best) << (2 * i); }
  out[8] = uint8_t(c0); out[9] = uint8_t(c0 >> 8); out[10] = uint8_t(c1); out[11] = uint8_t(c1 >> 8); memcpy(out + 12, &w, 4);
}
// Where block x, y of a tiled Xbox 360 texture is, in blocks of 16 bytes
size_t Tiled(uint32_t x, uint32_t y, uint32_t w) {
  const uint32_t l = 4, macro = ((x >> 5) + (y >> 5) * (((w + 31) & ~31u) >> 5)) << (l + 7), micro = ((x & 7) + ((y & 6) << 2)) << l, off = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 8) << (3 + l)) + ((y & 1) << 4);
  return (((off & ~511u) << 3) + ((off & 448) << 2) + (off & 63) + ((y & 16) << 7) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6)) >> l;
}
// A DXT5 texture inside a file: read it, draw on it, and write back only the blocks that changed
struct Texture {
  uint8_t* raw; int W, H; bool tiled; std::vector<Px> px, was;
  uint8_t* at(int x, int y) const { return raw + 16 * (tiled ? Tiled(uint32_t(x), uint32_t(y), uint32_t(W)) : size_t(y) * size_t(W) + size_t(x)); }
  static void swap(const uint8_t* from, uint8_t* to) { for (int i = 0; i < 16; i += 2) { to[i] = from[i + 1]; to[i + 1] = from[i]; } }
  Texture(uint8_t* r, int w, int h, bool t) : raw(r), W(w / 4), H(h / 4), tiled(t), px(size_t(w) * size_t(h)) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint8_t b[16]; Px p[16]; swap(at(x, y), b); Decode(b, p); for (int i = 0; i < 16; i++) pixel(x * 4 + i % 4, y * 4 + i / 4) = p[i]; }
    was = px;
  }
  Px& pixel(int x, int y) { return px[size_t(y) * size_t(W) * 4 + size_t(x)]; }
  bool draw(const Drawing& d, int x0, int y0, double alpha) {
    if (x0 < 0 || y0 < 0 || x0 + d.w > W * 4 || y0 + d.h > H * 4) return false;
    for (int y = 0; y < d.h; y++) for (int x = 0; x < d.w; x++) { const float* s = &d.p[size_t(y * d.w + x) * 4]; pixel(x0 + x, y0 + y) = {s[0], s[1], s[2], s[3] * alpha}; } return true;
  }
  void save() {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { Px p[16]; bool changed = false; for (int i = 0; i < 16; i++) { const size_t k = size_t(y * 4 + i / 4) * size_t(W) * 4 + size_t(x * 4 + i % 4); p[i] = px[k]; changed |= px[k] != was[k]; } if (changed) { uint8_t b[16]; Encode(p, b); swap(b, at(x, y)); } }
  }
};
const Drawing* Find(const Drawings& all, int k, int w, int h) { const auto i = all.find({k, w, h}); return i == all.end() ? nullptr : &i->second; }
// The strip of button pictures (font ButtonsXenon) in a language's global zone
bool Strip(Bytes& b, const Bytes& pak, const Drawings& all) {
  if (pak.size() < 384 || Be32(&pak[368]) != 0x0D53096F) return false; const size_t f = size_t(Be32(&pak[356])) + 352 - pak.size(); if (f > b.size() || b.size() - f < 0x22000 + 0x80000) return false;
  uint8_t* font = &b[f]; Texture t(font + 0x22000, 4096, 128, false); int drawn = 0;
  for (int i = 0; i < 23; i++) {
    const uint8_t* r = font + 0x2009c + i * 24; const int x = Round(double(BeFloat(r)) * 4096), y = Round(double(BeFloat(r + 4)) * 53), w = r[16] << 8 | r[17], h = r[18] << 8 | r[19]; const Drawing* d = Find(all, i, w, h); if (!d) continue;
    for (int v = 0; v < 53; v++) for (int u = std::max(0, x - 1); u < std::min(4096, x + w + 1); u++) t.pixel(u, v) = {0, 0, 0, 0}; if (!t.draw(*d, x, y, .5)) return false; drawn++;
  }
  t.save(); return drawn == 15;
}
struct Language { const char* name; int x1, y1, x2, y2; bool big; };   // the middle of the two painted sticks in the loading tips
constexpr Language kLanguages[] = {{"", 52, 51, 110, 51, true}, {"_f", 157, 51, 212, 51, true}, {"_g", 225, 52, 277, 52, false}, {"_i", 477, 51, 534, 51, true}, {"_s", 174, 51, 232, 51, false}};
bool Tip(Bytes& b, const Language& l, const Drawings& all) {
  if (b.size() < 4096 + 0x40000) return false; Texture t(&b[4096], 1024, 256, true); int x0 = 9999, x1 = -1, y0 = 9999, y1 = -1;
  for (int y = 0; y < 256; y++) for (int x = 0; x < 1024; x++) { const Px& p = t.pixel(x, y); if (p[1] - p[0] > 40 && p[3] > 100) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } } if (x1 < 0) return false;   // the green A
  const int q = l.big ? 34 : 31, s = l.big ? 38 : 35;
  const auto put = [&](int k, double x, double y, int w) { const Drawing* d = Find(all, k, w, w); return d && t.draw(*d, Round(x - w / 2.0), Round(y - w / 2.0), 1); };
  if (!put(3, (x0 + x1 + 1) / 2.0, (y0 + y1 + 1) / 2.0, q) || !put(19, l.x1, l.y1, s) || !put(22, l.x2, l.y2, s)) return false; t.save(); return true;
}
bool Load(const std::string& path, Drawings& all) {
  FILE* f = fopen(path.c_str(), "rb"); if (!f) return false; uint32_t h[3]; char m[8]; bool ok = fread(m, 1, 8, f) == 8 && !memcmp(m, "P8BTN1\n", 8);
  while (ok && fread(h, 4, 3, f) == 3) { if (h[1] == 0 || h[2] == 0 || h[1] > 512 || h[2] > 512) { ok = false; break; } Drawing d{int(h[1]), int(h[2]), std::vector<float>(size_t(h[1]) * h[2] * 4)}; ok = fread(d.p.data(), 4, d.p.size(), f) == d.p.size(); all[{int(h[0]), d.w, d.h}] = std::move(d); }
  fclose(f); return ok && !all.empty();
}
}  // namespace
Result Make(const std::string& from, const std::string& drawings, const std::string& mod) {
  Drawings all; Result r; if (!Load(drawings, all)) { r.bad = "A file of the app is missing."; return r; }
  struct Job { std::string name; const Language* l; bool tip; }; std::vector<Job> jobs;
  for (const auto& l : kLanguages) jobs.push_back({std::string("ZONES/global") + l.name + ".pab.xen", &l, false}); for (const char* n : {"06", "10"}) for (const auto& l : kLanguages) jobs.push_back({std::string("IMAGES/LOADINGSCREENS/load_tip_") + n + l.name + ".img.xen", &l, true});
  r.all = int(jobs.size()); std::string dir = mod; mkdir(dir.c_str(), 0777); for (const char* d : {"/DATA", "/COMPRESSED"}) mkdir((dir += d).c_str(), 0777); for (const char* d : {"/ZONES", "/IMAGES", "/IMAGES/LOADINGSCREENS"}) mkdir((dir + d).c_str(), 0777);
  std::atomic<size_t> next{0}; std::mutex lock;
  const auto work = [&] {
    for (size_t i; (i = next++) < jobs.size();) {
      const Job& j = jobs[i]; Bytes packed, b, out; bool ok = disc::Read(from, "DATA/COMPRESSED/" + j.name, packed) && Inflate(packed, b);
      if (ok && j.tip) ok = Tip(b, *j.l, all);
      else if (ok) { Bytes p, pak; ok = disc::Read(from, std::string("DATA/COMPRESSED/ZONES/global") + j.l->name + ".pak.xen", p) && Inflate(p, pak) && Strip(b, pak, all); }
      if (!ok || !Pack(b, packed.size(), out)) { std::lock_guard k(lock); r.left += " " + j.name; continue; }
      const std::string to = dir + "/" + j.name, part = to + ".part"; FILE* f = fopen(part.c_str(), "wb"); bool good = f && fwrite(out.data(), 1, out.size(), f) == out.size(); if (f) good &= fclose(f) == 0; good = good && !rename(part.c_str(), to.c_str());
      std::lock_guard k(lock); if (good) r.made++; else r.bad = "The PS5 can't write to the app's folder.";
    }
  };
  std::vector<std::thread> t; for (int i = 0; i < 5; i++) t.emplace_back(work); for (auto& x : t) x.join(); return r;
}
}  // namespace buttons
