// The on-screen performance display. A click on the right half of the touchpad shows or hides it (or: touchpad + D-pad up); the choice is kept.
#include "hud.h"

#include <imgui.h>
#include <rex/platform/perf.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>

extern std::atomic<unsigned> rex_ps5_output_size;
extern "C" int ps5_touch_right_clicks;
namespace hud {
namespace {
constexpr unsigned kFrames = 180;
std::atomic<float> g_ms[kFrames];
std::atomic<unsigned> g_count{0}, g_size{0};
std::atomic<bool> g_visible{true};
std::mutex g_line_mutex;
std::string g_line;

double Now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** The counter's value for the last frame, or -1. */
long long Counter(const char* name) {
  const auto id = rex::platform::FindCounter(name);
  return id ? static_cast<long long>(rex::platform::GetSnapshotCounter(*id)) : -1;
}

class Dialog final : public rex::ui::DialogBase {
 public:
  explicit Dialog(int scale) : scale_(scale) {}
  // The game's own frames already repaint the screen.
  bool NeedsContinuousPaint() const override { return false; }
  bool Draw(ImGuiIO& io) override {
    if (!g_visible) return true;
    const unsigned count = g_count, have = std::min(count, kFrames);
    const float unit = io.DisplaySize.y / 1080.0f;
    float ms[kFrames] = {}, second = 0, worst = 0;
    unsigned in_second = 0;
    for (unsigned i = 0; i < have; i++) {
      const float v = g_ms[(count - 1 - i) % kFrames];
      ms[kFrames - 1 - i] = v;
      if (second < 1000) { second += v; worst = std::max(worst, v); in_second++; }
    }
    // The two graphics threads report at different moments, so a single reading can be half a frame: keep the highest.
    gpu_peak_ = std::max(gpu_peak_, Counter("gpu_frame_us"));
    draws_peak_ = std::max(draws_peak_, Counter("draw_calls"));
    unsigned slow = 0;
    for (const float v : ms) slow += v >= 26;
    const double now = Now();
    if (now - shown_at_ >= 0.5 && second > 0) {
      // Twice a second, so the numbers can be read.
      shown_at_ = now;
      fps_ = 1000.0f * in_second / second;
      average_ = second / in_second;
      worst_ = worst;
      gpu_ = gpu_peak_ / 1000.0f;
      draws_ = draws_peak_;
      gpu_peak_ = draws_peak_ = 0;
      char line[200];
      snprintf(line, sizeof line, "%.1f fps, average %.1f worst %.1f ms, slow %u, gpu %.1f ms, draws %lld, new shaders %lld", fps_, average_, worst_, slow, gpu_, draws_, shaders_);
      std::lock_guard lock(g_line_mutex);
      g_line = line;
    }
    if (const long long made = Counter("pipeline_cache_misses"); made > 0 && count != seen_) shaders_ += made;
    seen_ = count;

    ImDrawList* d = ImGui::GetForegroundDrawList();
    const float s = 22 * unit, w = 480 * unit, x = io.DisplaySize.x - w - 30 * unit;
    float y = 24 * unit;
    d->AddRectFilled({x, y}, {x + w, y + 250 * unit}, IM_COL32(8, 10, 16, 190), 10 * unit);
    const auto text = [&](float size, ImU32 color, const char* format, auto... values) {
      char line[160];
      snprintf(line, sizeof line, format, values...);
      d->AddText(nullptr, size, {x + 16 * unit, y}, color, line);
      y += size * 1.2f;
    };
    const ImU32 white = IM_COL32(235, 238, 245, 255), good = IM_COL32(120, 230, 150, 255), fair = IM_COL32(250, 210, 90, 255), bad = IM_COL32(255, 110, 100, 255);
    y += 8 * unit;
    text(s * 1.7f, fps_ >= 57 ? good : fps_ >= 40 ? fair : bad, "%.0f FPS", fps_);
    text(s, white, "Frame %.1f ms   worst %.0f ms", average_, worst_);
    text(s, white, "GPU %.1f ms   slow frames %u of %u", gpu_, slow, kFrames);
    text(s, white, "Drawing %ux%u   TV %ux%u", (g_size >> 16) * scale_, (g_size & 0xFFFF) * scale_, rex_ps5_output_size >> 16, rex_ps5_output_size & 0xFFFF);
    text(s, white, "Draws %lld   new shaders %lld", draws_, shaders_);
    // The last 180 new pictures (three seconds at full speed); the line marks 16.7 ms, 60 frames a second.
    const float h = 58 * unit, top = y + 4 * unit, step = (w - 32 * unit) / kFrames;
    for (unsigned i = 0; i < kFrames; i++) {
      const float v = std::min(ms[i], 50.0f) / 50 * h, left = x + 16 * unit + i * step;
      d->AddRectFilled({left, top + h - v}, {left + std::max(step, 1.0f), top + h}, ms[i] < 18 ? good : ms[i] < 26 ? fair : bad);
    }
    const float line = top + h - 16.7f / 50 * h;
    d->AddLine({x + 16 * unit, line}, {x + w - 16 * unit, line}, IM_COL32(255, 255, 255, 120));
    return true;
  }

 private:
  int scale_;
  double shown_at_ = 0;
  float fps_ = 0, average_ = 0, worst_ = 0, gpu_ = 0;
  long long gpu_peak_ = 0, draws_peak_ = 0, draws_ = 0, shaders_ = 0;
  unsigned seen_ = 0;
};
}  // namespace

void Add(rex::ui::IUISystem& ui, int scale) { ui.AddDialog(std::make_unique<Dialog>(scale)); }

std::string Line() {
  std::lock_guard lock(g_line_mutex);
  return g_line;
}

void OnFrame(unsigned width, unsigned height, bool repeat) {
  static double last = 0;
  g_size = width << 16 | height;
  if (repeat) return;  // The picture before it stays up that much longer, which the next new frame's time shows.
  const double now = Now();
  if (last > 0) {
    g_ms[g_count % kFrames] = float((now - last) * 1000);
    g_count++;
  }
  last = now;
}

void OnButtons(unsigned buttons) {
  static bool held = false, begun = false;
  static int clicks = 0;
  constexpr const char* kChoice = "/app0/hud.txt";
  if (!begun) {
    begun = true;
    if (FILE* f = fopen(kChoice, "r")) { g_visible = fgetc(f) != '0'; fclose(f); }
  }
  const bool both = (buttons & 0x21) == 0x21;
  const int now = __atomic_load_n(&ps5_touch_right_clicks, __ATOMIC_RELAXED);
  if ((both && !held) || now != clicks) {
    g_visible = !g_visible;
    if (FILE* f = fopen(kChoice, "w")) { fputc(g_visible ? '1' : '0', f); fclose(f); }
  }
  held = both; clicks = now;
}
}  // namespace hud
