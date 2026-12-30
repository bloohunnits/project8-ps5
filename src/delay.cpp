// Input delay. The frame aim follows the owner's THUG port (input_delay.c there, same author); Project 8 differs in having the game's
// step and its drawing on two threads, so a frame is one step older when drawn, and in sending its graphics work once a frame.
//
//   controller read, step (main) | waits for the render thread | drawing | graphics chip | waits for the TV | shown
//
// No system calls here, so that test_tools/delaysim.cpp can run it against a pretend game on the Mac.
#include "delay.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>
#include <vector>

namespace delay {
namespace {
constexpr int64_t kMs = 1000000;
constexpr int N = 64;
struct Frame { int64_t pad, handed, start, swap, present, flip, target; bool fresh; };

std::atomic<unsigned> g_mode{0};
std::atomic<bool> g_measure{false};
bool On() { return g_mode.load(std::memory_order_relaxed) || g_measure.load(std::memory_order_relaxed); }

std::mutex g_m;  // Everything below; each hold is a few stores
// The game's side
int64_t g_pad, g_let_go, g_handed_pad, g_handed_at, g_start, g_start_target;
bool g_fresh;
Frame g_taken{};
// Frames between the render thread's call and the swap being carried out; then the picture ready for the TV; then sent, not yet flipped
std::deque<Frame> g_called, g_sent;
Frame g_swapped{}, g_ready{};
Frame g_shown[N];  // By the driver's number
int64_t g_last_flip, g_last_shown, g_vblank, g_period = 16683350;
// What frames took lately
struct Last {
  int64_t v[N]; unsigned n;
  void Add(int64_t x) { v[n++ % N] = x; }
  bool Full() const { return n > N; }
  /** All but the two worst. */
  int64_t High() const {
    int64_t s[N]; const unsigned have = std::min(n, unsigned(N));
    if (have < 3) return 0;
    std::copy(v, v + have, s); std::nth_element(s, s + have - 3, s + have); return s[have - 3];
  }
} g_need, g_build;
// The aim
constexpr int64_t kDown = 20, kMargin = 3 * kMs, kBuildMargin = 5 * kMs / 2;
int64_t g_lead, g_target, g_aimed, g_ticked;
unsigned g_stuck, g_skips, g_rest;
bool g_skip;
// Heavy places: the short way leaves no picture in hand, so every late frame shows. After a few of those in a second the normal way takes
// over, with its one picture in hand; the short way comes back after a calm while, and later each time if that was too soon.
constexpr int kEaseShort = 240, kEaseLong = 1800;
uint64_t g_late;             // The latest 64 refreshes, 1: the TV showed the same picture again
int g_ease_left, g_ease_next = kEaseShort, g_since_ease;
unsigned g_eases;
std::atomic<bool> g_eased{false};
void Calm() { g_late = 0; g_ease_left = 0; g_ease_next = kEaseShort; g_since_ease = 0; g_eased = false; }
void WatchLate(bool repeat) {
  g_late = g_late << 1 | uint64_t(repeat);
  const int late = __builtin_popcountll(g_late);
  if (g_ease_left) {
    if (--g_ease_left == 0) {
      if (late) g_ease_left = 60;  // Not calm yet
      else { g_since_ease = 0; g_lead = g_target = 0; g_skip = false; g_stuck = 0; g_eased = false; }
    }
    return;
  }
  if (++g_since_ease > 1200) g_ease_next = kEaseShort;
  if (late < 3) return;
  g_ease_left = g_ease_next; g_ease_next = std::min(g_ease_next * 2, kEaseLong); g_target = 0; g_eases++; g_eased = true;
}
// The report
struct Sum {
  std::vector<int64_t> all; int64_t part[5]; int refreshes, repeats, lost, old, slept; int64_t sleep, waiting;
} g_sum{};

void Forget() {
  g_called.clear(); g_sent.clear(); g_need.n = g_build.n = 0; g_lead = g_target = g_aimed = 0; g_stuck = 0; g_skip = false;
  g_pad = g_let_go = g_handed_pad = g_handed_at = g_start = 0; g_taken = g_swapped = g_ready = {};
  for (Frame& f : g_shown) f = {};
}
}  // namespace

bool Eased() { return g_eased.load(std::memory_order_relaxed); }
unsigned Mode() { return g_mode.load(std::memory_order_relaxed); }
void SetMode(unsigned mode) {
  std::lock_guard lock(g_m);
  if (!On()) Forget();
  g_mode = mode; g_lead = g_target = 0; g_skip = false; g_stuck = 0; Calm();
}
void Measure(bool on) {
  std::lock_guard lock(g_m);
  if (!On()) Forget();
  g_measure = on;
}

void OnPad(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  if (!g_pad) g_pad = now;  // The first read of a round is the one its step sees
}
void OnHandOver(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  if (g_let_go && now - g_let_go < 100 * kMs) g_build.Add(now - g_let_go);
  g_handed_pad = g_pad; g_handed_at = now; g_pad = 0;
}
int64_t OnLetGo(int64_t now) {
  if (!On()) return 0;
  std::lock_guard lock(g_m);
  g_let_go = now;
  if (Eased() || !(Mode() & kLate) || !g_build.Full() || !g_need.Full() || !g_vblank) return 0;  // Far below 60 there is nothing to gain
  if (g_rest) { g_rest--; return 0; }  // A step came too late a moment ago: no waiting for a while
  // The render thread takes the step at the game's next clock tick.
  int64_t next = g_ticked + g_period;
  if (g_ticked == 0 || now - g_ticked > g_period || next < now) return 0;
  const int64_t until = next - g_build.High() - kBuildMargin;
  if (until <= now + kMs / 2) return 0;
  g_sum.slept++; g_sum.sleep += until - now; g_let_go = until;
  return until;
}

void OnFrameStart(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  g_start = now; g_start_target = Mode() & kAim ? g_aimed : 0;
}
void OnTake(bool fresh) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  g_fresh = fresh;
  if (fresh) { g_taken.pad = g_handed_pad; g_taken.handed = g_handed_at; }
  else { g_sum.old++; if (Mode() & kLate) g_rest = 180; }
}
void OnSwapCall(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  Frame f = g_taken; f.start = g_start; f.target = g_start_target; f.swap = now; f.fresh = g_fresh;
  g_called.push_back(f); g_fresh = false;
  if (g_called.size() > 16) g_called.pop_front();
}
void OnSwap() {
  if (!On()) return;
  std::lock_guard lock(g_m);
  if (g_called.empty()) { g_swapped = {}; return; }
  g_swapped = g_called.front(); g_called.pop_front();
}
void OnReady() {
  if (!On()) return;
  std::lock_guard lock(g_m);
  g_ready = g_swapped;
}
void OnPresent(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  Frame f = g_ready; f.present = now;
  g_sent.push_back(f);
  g_ready.fresh = false;  // Painted again without a new picture
  if (g_sent.size() > 16) g_sent.pop_front();
}
void OnFlip(int64_t now, int64_t picture) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  g_last_flip = picture;
  Frame f{};
  if (!g_sent.empty()) { f = g_sent.front(); g_sent.pop_front(); }
  f.flip = now;
  g_shown[picture & (N - 1)] = f;
  if (f.start && now - f.start < 100 * kMs) g_need.Add(now - f.start);
}
void OnRefresh(int64_t now, int64_t shown) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  if (g_vblank) if (const int64_t d = now - g_vblank; d > 16 * kMs && d < 174 * kMs / 10) g_period += (d - g_period) / 100;
  g_vblank = now;
  g_sum.refreshes++; g_sum.waiting += std::max<int64_t>(0, g_last_flip - shown);
  if (Mode() & kAim) WatchLate(shown == g_last_shown);
  if (shown == g_last_shown) { g_sum.repeats++; return; }
  if (g_last_shown && shown > g_last_shown + 1 && shown < g_last_shown + N) g_sum.lost += int(shown - g_last_shown - 1);
  g_last_shown = shown;
  const Frame f = g_shown[shown & (N - 1)];
  if (!f.flip) return;
  // Pictures keep coming half a refresh or more after the one they were made for: leave one tick out. One that is early is no reason.
  if (f.target) {
    if (now - f.target > g_period / 2) g_stuck++; else g_stuck = 0;
    if (g_stuck >= 4 && !g_skip) { g_skip = true; g_stuck = 0; }
  }
  if (!f.fresh || !f.pad || now - f.pad > 500 * kMs) return;
  if (g_sum.all.size() < 8192) {
    g_sum.all.push_back(now - f.pad);
    const int64_t at[6] = {f.pad, f.handed, f.start, f.present, f.flip, now};
    for (int i = 0; i < 5; i++) g_sum.part[i] += at[i + 1] - at[i];
  }
}

int64_t NextTick(int64_t now) {
  if (!(Mode() & kAim) || Eased()) return 0;
  std::lock_guard lock(g_m);
  if (!g_vblank || now - g_vblank > 100 * kMs || !g_need.Full()) { g_target = 0; return 0; }
  const int64_t p = g_period, want = std::min(g_need.High() + kMargin, 3 * p);
  // Earlier quickly, later slowly: the game's clock stays even.
  if (!g_lead) g_lead = want;
  else if (want > g_lead) g_lead += std::min(want - g_lead, kMs / 2);
  else g_lead -= std::min(g_lead - want, kMs / kDown);
  int64_t t = g_target + p;
  if (!g_target || t - now > 10 * p || now - t > 10 * p) t = g_vblank;
  int64_t off = (g_vblank - t) % p;  // Onto the TV's own grid
  t += off > p / 2 ? off - p : off < -p / 2 ? off + p : off;
  // Never two ticks closer than half a refresh; and after a pause, not a row of old ones.
  while (t - g_lead < std::max(now, g_ticked + p / 2)) t += p;
  while (t - g_lead > now + 2 * p) t -= p;
  // A turn left out makes room for the whole of a longer lead at once, and tight waiting would only cost another picture now.
  if (g_skip) { t += p; if (want > g_lead) g_lead = std::min(want, g_lead + p); g_skip = false; g_skips++; g_rest = 180; }
  g_target = t;
  return t - g_lead;
}
void Ticked(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  g_ticked = now; g_aimed = g_target;
}
void OnBlank(int64_t now) {
  if (!On()) return;
  std::lock_guard lock(g_m);
  if (!g_target) { g_ticked = now; g_aimed = 0; }
}

std::string Report() {
  std::lock_guard lock(g_m);
  Sum s; std::swap(s, g_sum); g_sum = {};
  const unsigned skips = g_skips, eases = g_eases; g_skips = g_eases = 0;
  if (s.all.empty()) return {};
  const double n = double(s.all.size()), ms = 1e6 * n;
  double mean = 0; for (const int64_t v : s.all) mean += double(v);
  std::sort(s.all.begin(), s.all.end());
  char line[420];
  snprintf(line, sizeof line, "delay mode %u: controller to TV %.1f ms (95%% %.1f, longest %.1f) = game's step %.1f + waits to be drawn %.1f + drawing %.1f + graphics chip %.1f + waits for TV %.1f; "
           "pictures %.0f repeats %d old again %d never shown %d in line %.2f, slept %.1f ms, clock %.1f ms early, ticks left out %u, eased off %u%s",
           Mode(), mean / ms, double(s.all[size_t(double(s.all.size() - 1) * 0.95)]) / 1e6, double(s.all.back()) / 1e6, double(s.part[0]) / ms, double(s.part[1]) / ms, double(s.part[2]) / ms, double(s.part[3]) / ms,
           double(s.part[4]) / ms, n, s.repeats, s.old, s.lost, s.refreshes ? double(s.waiting) / s.refreshes : 0.0, s.slept ? double(s.sleep) / 1e6 / s.slept : 0.0, double(g_lead) / 1e6, skips, eases, Eased() ? " now" : "");
  return line;
}
}  // namespace delay
