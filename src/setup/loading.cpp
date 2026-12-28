// See loading.h. The text part follows MochiBuilder's draw.c (GPL-3.0). GPL-3.0-or-later.
#include "loading.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
namespace {
constexpr int W = SCREEN_WIDTH, H = SCREEN_HEIGHT, kBox = 720, kFire = kBox / 2, kX = 500, kY = 345;  // the wheel's square and its center
constexpr float kR = 165;                                                                              // the wheel's radius
struct Font { int32_t width, height, baseline, advance[95]; std::vector<uint8_t> cells; } fonts[3];
std::vector<uint32_t> back(size_t(W) * H), out(size_t(W) * H); std::vector<float> wheel;  // wheel: r, g, b, alpha of the resting wheel, 2 x size
float ember = 1, angle = 0; double last = 0;
constexpr int kTex = 720;
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
float smooth(float a, float b, float x) { x = clamp01((x - a) / (b - a)); return x * x * (3 - 2 * x); }
uint32_t rgb(float r, float g, float b) { return 0xff000000u | uint32_t(clamp01(b) * 255 + .5f) << 16 | uint32_t(clamp01(g) * 255 + .5f) << 8 | uint32_t(clamp01(r) * 255 + .5f); }
uint32_t hash(int x, int y) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u; h = (h ^ h >> 13) * 1274126177u; return h ^ h >> 16; }
float noise(float x, float y) {
  const float fx = std::floor(x), fy = std::floor(y); const int ix = int(fx), iy = int(fy); x -= fx; y -= fy; x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y);
  auto v = [&](int a, int b) { return float(hash(ix + a, iy + b) & 0xffff) / 65535.f; };
  return (v(0, 0) * (1 - x) + v(1, 0) * x) * (1 - y) + (v(0, 1) * (1 - x) + v(1, 1) * x) * y;
}
float fbm(float x, float y) { return .5f * noise(x, y) + .27f * noise(x * 2.1f + 5, y * 2.1f) + .15f * noise(x * 4.3f, y * 4.3f + 9) + .08f * noise(x * 8.7f + 3, y * 8.7f); }
// The wheel seen from its side, once: rubber, a printed ring, the core with its spokes, the bearing with its balls, the axle nut.
void paint_wheel() {
  wheel.assign(size_t(kTex) * kTex * 4, 0); constexpr int S = 3; const float unit = kTex / 2.f / kR / 1.02f;
  for (int y = 0; y < kTex; y++) for (int x = 0; x < kTex; x++) {
    float c[4] = {};
    for (int s = 0; s < S * S; s++) {
      const float px = (x + (s % S + .5f) / S - kTex / 2.f) / unit / kR, py = (y + (s / S + .5f) / S - kTex / 2.f) / unit / kR, r = std::hypot(px, py), a = std::atan2(py, px);
      if (r > 1) continue;
      float R = .93f, G = .90f, B = .84f;                                               // rubber
      const float edge = smooth(.80f, 1.f, r); R *= 1 - .42f * edge; G *= 1 - .47f * edge; B *= 1 - .52f * edge;
      if (r > .60f && r < .80f) {                                                       // the print: three red blocks and thin lines
        const float k = std::fmod(a + 6.2831853f, 2.0943951f) / 2.0943951f; if (k < .56f && r > .635f && r < .765f) { R = .72f; G = .12f; B = .13f; if (k > .06f && k < .5f && r > .685f && r < .715f) R = G = B = .95f; }
        else if (k >= .62f && k <= .94f && std::fabs(r - .70f) < .012f) { R = .15f; G = .15f; B = .17f; }
      }
      if (r < .56f) { const float k = .5f + .5f * std::cos(a * 6); R = .10f; G = .11f; B = .13f; if (k > .72f || r > .51f) { R = .72f; G = .13f; B = .14f; } }  // core
      if (r < .36f) { R = G = B = .62f + .16f * std::cos(r * 60); B += .03f;                                                                                     // bearing
        if (r > .20f && r < .31f) { R = G = B = .13f; const float k = std::fmod(a + 6.2831853f, .7853982f) - .3926991f; const float dx = r * std::cos(k) - .255f, dy = r * std::sin(k), d = std::hypot(dx, dy); if (d < .048f) R = G = B = .95f - 7 * d; } }
      if (r < .15f) { const float k = std::fmod(a + 6.2831853f, 1.0471976f) - .5235988f; const float hex = r * std::cos(k); R = G = B = hex < .115f ? .78f : .30f; if (r < .06f) R = G = B = .22f; }
      const float shade = 1 + .10f * (r > .56f ? 1 - std::fabs(r - .80f) * 4 : 0); c[0] += R * shade; c[1] += G * shade; c[2] += B * shade; c[3] += 1;
    }
    float* o = &wheel[(size_t(y) * kTex + x) * 4]; for (int i = 0; i < 3; i++) o[i] = c[3] ? c[i] / c[3] : 0; o[3] = c[3] / (S * S);
  }
}
void sample(float u, float v, float* o) {
  if (u < 0 || v < 0 || u >= kTex - 1 || v >= kTex - 1) return; const int x = int(u), y = int(v); const float a = u - x, b = v - y, *p = &wheel[(size_t(y) * kTex + x) * 4], *q = p + size_t(kTex) * 4;
  const float w[4] = {(1 - a) * (1 - b), a * (1 - b), (1 - a) * b, a * b}; const float* s[4] = {p, p + 4, q, q + 4};
  for (int k = 0; k < 4; k++) { const float m = w[k] * s[k][3]; o[0] += s[k][0] * m; o[1] += s[k][1] * m; o[2] += s[k][2] * m; o[3] += m; }
}
uint32_t mix(uint32_t under, uint32_t over, int a) { uint32_t o = 0xff000000; for (int s = 0; s < 24; s += 8) o |= uint32_t((int(under >> s & 255) * (255 - a) + int(over >> s & 255) * a + 127) / 255) << s; return o; }
void box(int x, int y, int w, int h, int radius, uint32_t color, int opacity) {
  if (w <= 0) return; radius = std::min({radius, w / 2, h / 2});
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
    if (x + i < 0 || x + i >= W || y + j < 0 || y + j >= H) continue;
    const float dx = i < radius ? radius - i - .5f : i >= w - radius ? i - (w - radius) + .5f : 0, dy = j < radius ? radius - j - .5f : j >= h - radius ? j - (h - radius) + .5f : 0;
    const float cover = dx > 0 && dy > 0 ? clamp01(radius - std::hypot(dx, dy) + .5f) : 1; uint32_t* p = &out[size_t(y + j) * W + x + i]; *p = mix(*p, color, int(cover * opacity));
  }
}
int width(int size, const char* t) { int w = 0; for (; *t; t++) w += fonts[size].advance[*t >= 32 && *t < 127 ? *t - 32 : '?' - 32]; return w; }
void text(int x, int base, int size, uint32_t color, const char* t) {
  const Font& f = fonts[size];
  for (; *t; t++) {
    const int c = *t >= 32 && *t < 127 ? *t - 32 : '?' - 32; const uint8_t* cell = f.cells.data() + size_t(c) * f.width * f.height;
    for (int j = 0; j < f.height; j++) for (int i = 0; i < f.width; i++) { const int X = x + i - 4, Y = base - f.baseline + j; if (X < 0 || X >= W || Y < 0 || Y >= H || !cell[j * f.width + i]) continue; uint32_t* p = &out[size_t(Y) * W + X]; *p = mix(*p, color, cell[j * f.width + i]); }
    x += f.advance[c];
  }
}
void draw_wheel(double now, bool stopped) {
  const float dt = float(std::min(now - last, .1)); last = now; ember += ((stopped ? 0.f : 1.f) - ember) * std::min(1.f, dt * 2); const float speed = 7.5f * ember; angle = std::fmod(angle + speed * dt, 6.2831853f);
  static std::vector<float> fire(size_t(kFire) * kFire); const float t = float(std::fmod(now, 3600.));
  for (int y = 0; y < kFire; y++) for (int x = 0; x < kFire; x++) {             // it rolls to the right, so the fire streams to the upper left
    const float px = (x - kFire / 2 + .5f) * 2 / kR, py = (y - kFire / 2 + .5f) * 2 / kR, r = std::hypot(px, py); float& o = fire[size_t(y) * kFire + x]; o = 0; if (r < .72f || r > 2.18f || ember < .02f) continue;
    constexpr float wx = -.80f, wy = -.60f; const float along = px * wx + py * wy, side = -px * wy + py * wx, tail = clamp01(along / r * .5f + .5f);
    const float reach = .07f + .95f * tail * tail * tail, d = (r - 1) / reach; if (d > 1.5f) continue;
    const float swirl = (fbm(px * 2.2f - t * wx * 1.2f, py * 2.2f - t * wy * 1.2f + 40) - .5f) * .9f, n = fbm(side * 3.6f + swirl * 1.6f + 20, along * 1.7f - t * 3.1f + swirl);
    const float body = 1 - d * .95f; float v = d < 0 ? smooth(-.24f, 0, r - 1) * (.35f + .65f * tail) * n * 1.7f : (body + (n - .5f) * 2.1f) * smooth(1.5f, .75f, d) * (.25f + .75f * smooth(.05f, .5f, tail));
    o = clamp01(v * smooth(2.16f, 1.7f, r)) * ember;
  }
  const int blur = 5; const float ca[blur] = {0, .25f, .5f, .75f, 1}; float C[blur], N[blur]; for (int i = 0; i < blur; i++) { const float a = angle - ca[i] * speed * .016f; C[i] = std::cos(a); N[i] = std::sin(a); }
  const float unit = kTex / 2.f / kR / 1.02f;
  for (int y = 0; y < kBox; y++) {
    const int Y = kY - kBox / 2 + y; if (Y < 0 || Y >= H) continue; const float fy = std::clamp((y - .5f) / 2, 0.f, kFire - 1.001f); const int iy = std::min(int(fy), kFire - 2); const float by = fy - iy;
    for (int x = 0; x < kBox; x++) {
      const int X = kX - kBox / 2 + x; const float px = x - kBox / 2 + .5f, py = y - kBox / 2 + .5f, r = std::hypot(px, py); if (r > kR * 2.2f) continue;
      uint32_t& P = out[size_t(Y) * W + X]; float c[3] = {(P & 255) / 255.f, (P >> 8 & 255) / 255.f, (P >> 16 & 255) / 255.f};
      if (r > kR - 2) { const float g = ember * .55f * std::exp(-(r - kR) / 80) * smooth(kR * 2.15f, kR * 1.25f, r) * (.92f + .08f * std::sin(t * 9)); c[0] += (1 - c[0]) * g * .9f; c[1] += (.35f - c[1]) * g * .8f; c[2] += (.05f - c[2]) * g; }
      if (r < kR + 2) {
        float o[4] = {}; for (int i = 0; i < blur; i++) sample((px * C[i] + py * N[i]) * unit + kTex / 2.f, (-px * N[i] + py * C[i]) * unit + kTex / 2.f, o); const float a = o[3] / blur;
        if (a > 0) { const float light = .80f + .28f * (-px * .4f - py * .8f) / kR, warm = ember * .35f * smooth(.55f, 1, r / kR); const float s[3] = {o[0] / o[3] * light + warm * .55f, o[1] / o[3] * light + warm * .18f, o[2] / o[3] * light}; for (int i = 0; i < 3; i++) c[i] += (s[i] - c[i]) * a; }
      }
      const float fx = std::clamp((x - .5f) / 2, 0.f, kFire - 1.001f); const int ix = std::min(int(fx), kFire - 2); const float bx = fx - ix, *q = &fire[size_t(iy) * kFire + ix];
      const float f = (q[0] * (1 - bx) + q[1] * bx) * (1 - by) + (q[kFire] * (1 - bx) + q[kFire + 1] * bx) * by;
      if (f > .004f) { const float a = clamp01(f * 2.6f), hot[3] = {1, clamp01(.12f + f * 1.25f), clamp01((f - .52f) * 1.9f)}; for (int i = 0; i < 3; i++) c[i] += (hot[i] - c[i]) * a; }
      P = rgb(c[0], c[1], c[2]);
    }
  }
}
}  // namespace
int loading_begin(const char* folder) {
  const std::string d(folder); FILE* f = fopen((d + "/background.raw").c_str(), "rb"); if (!f) return 0; std::vector<uint8_t> b(size_t(W) * H * 3); bool ok = fread(b.data(), 1, b.size(), f) == b.size(); fclose(f);
  for (size_t i = 0; i < back.size(); i++) back[i] = 0xff000000u | uint32_t(b[i * 3 + 2]) << 16 | uint32_t(b[i * 3 + 1]) << 8 | b[i * 3];
  f = fopen((d + "/font.raw").c_str(), "rb"); if (!f) return 0;
  for (Font& t : fonts) { ok = ok && fread(&t, 4, 98, f) == 98 && t.width > 0 && t.width < 256 && t.height > 0 && t.height < 256; if (ok) { t.cells.resize(size_t(t.width) * t.height * 95); ok = fread(t.cells.data(), 1, t.cells.size(), f) == t.cells.size(); } }
  fclose(f); if (ok) paint_wheel(); return ok;
}
const uint32_t* loading_draw(double now, const LoadingText* t) {
  out = back; draw_wheel(now, t->stopped); constexpr int x = 905, w = 900; const uint32_t white = 0xffffffff, soft = 0xffd6d6f2;
  text(x, 790, 2, white, t->title);
  if (t->done >= 0) {
    char p[16]; snprintf(p, sizeof p, "%d%%", int(t->done * 100)); text(x + w - width(2, p), 790, 2, white, p);
    box(x, 822, w, 26, 13, 0xff1a0f38, 170); const int n = std::max(26, int(w * clamp01(t->done))); box(x, 822, n, 26, 13, 0xffffffff, 245);
  }
  const int y = t->done >= 0 ? 902 : 850; text(x, y, 1, white, t->line); text(x, y + 46, 0, soft, t->note);
  return out.data();
}
