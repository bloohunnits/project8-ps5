// The Project 8 port's two frame timing fixes, on the plain layer. Adapted from Project8Native (BSD-3):
// build/src/frame_lock_wait.h (the lock's wait and the late-frame catch-up) and guest_frame_lock_interval.h (the cap).
#include <atomic>
#include <chrono>
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <thread>

#include "thps_p8_pch.h"

#include <rex/platform/perf.h>

#include "delay.h"

void p8_sample_role(int role);
void p8_tv_trace_begin();
void p8_tv_trace_end(FILE* to);
extern "C" uint32_t rex_ps5_texture_compare_stats[4];

/** Test switch (shots.cpp): bit 0 late-frame catch-up, bit 1 sleep instead of spin, bit 2 render thread's lock capped at 60,
 *  bit 3 show a late frame at once, bit 4 main thread's lock capped at 60, bit 5 the TV's refresh is the game's vertical blank
 *  (tv.cpp), bit 6 the render thread sleeps until its swap is done, bit 7 the main thread sleeps until its frame is taken,
 *  bits 8-10 guest_jobs.cpp, bits 11-13 guest_unpack.cpp, bit 14 both frame-rate locks wake at the refresh itself,
 *  bit 15 the render thread waits a moment for a late frame while a finished picture still waits for the TV. Off: measured 2026-12-27,
 *  the main thread's next frame is then late as well, so the lost picture only comes a few frames later. */
std::atomic<uint32_t> p8_timing{2015};
/** Waits for a late frame, and those that got it. */
std::atomic<uint64_t> p8_waits{0}, p8_rescued{0};
extern std::atomic<uint32_t> p8_tv_reserve;
/** Frames the swap gate would have held for one more refresh. */
std::atomic<uint64_t> p8_held{0};
/** Frames that missed their refresh. */
std::atomic<uint64_t> p8_late{0};

extern "C" REX_FUNC(__imp__sub_82397698);
extern "C" REX_FUNC(__imp__sub_82397688);
extern "C" REX_FUNC(__imp__sub_82327EE0);
extern "C" REX_FUNC(__imp__sub_823BB560);
extern "C" REX_FUNC(__imp__sub_823975B8);
extern "C" REX_FUNC(__imp__sub_8235E068);
extern "C" REX_FUNC(__imp__sub_82327E30);

namespace {
// Two of the game's waits spin on a core of their own, as they could on a 360. The Project 8 port sleeps through both until the
// thread that ends the wait says so (build/src/guest_swap_wait.h and guest_ring_wait.h there, on in its launcher); so do these.
std::mutex g_swap_mutex, g_ring_mutex;
std::condition_variable g_swapped, g_taken;
// The vertical blank, which both frame-rate locks wait for.
std::mutex g_blank_mutex;
std::condition_variable g_blank;
/** Waits that slept, and waits that ran out of time before their signal. */
std::atomic<uint64_t> g_slept[2], g_timed_out[2];

}  // namespace
extern uint64_t rex_ps5_gates[8192][4];
extern std::atomic<uint32_t> rex_ps5_gate_count;
namespace {
// For tests ("trace <seconds>" in shots.cpp): when each step of a frame happened, in nanoseconds on the steady clock.
struct FrameTimes {
  int64_t start;       // the render thread left the frame-rate lock: the frame before this one is over
  int64_t main_ready;  // the main thread had its frame built and began to wait for it to be taken
  int64_t take;        // the render thread took that frame
  int64_t end;         // the render thread came to the frame's end with its drawing sent
  int64_t swap_call;   // it asked for the swap
  int64_t swap_cp;     // the graphics side carried the swap out
  int64_t swap_seen;   // the render thread saw that
  int64_t tick;        // the latest vertical blank before the frame's end was over
  uint32_t late;
  uint32_t fresh;      // 1: the main thread's new frame was there to draw; 0: the last picture is shown again
  // At the swap call, the layer's latest numbers: the GPU's time for a frame (microseconds), draws, shaders built, and the count of
  // textures loaded (shots.cpp clears it every two seconds).
  uint32_t gpu_us, draws, shaders, loaded;
  uint32_t waited;     // microseconds spent waiting for a late frame (bit 15)
};
// The main thread's rounds: when it handed its frame over (begin, end), reached the wait for the render thread, and was let go.
struct MainTimes { int64_t publish, published, ready, released; };
constexpr uint32_t kRounds = 16384;
MainTimes g_main_trace[kRounds];
std::atomic<uint32_t> g_main_count{0};
thread_local MainTimes t_main;
constexpr uint32_t kTrace = 16384;
FrameTimes g_trace[kTrace];
std::atomic<uint32_t> g_trace_count{0};
std::atomic<bool> g_tracing{false};
std::atomic<int64_t> g_main_ready{0}, g_swap_cp{0}, g_tick_at{0};
thread_local FrameTimes t_frame;
int64_t Steady() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace
void p8_mark_render_thread();
uint64_t p8_wait_count(int which, bool timed_out) { return (timed_out ? g_timed_out : g_slept)[which].exchange(0); }
namespace {
uint32_t Count(const char* name) {
  const auto id = rex::platform::FindCounter(name);
  return id ? uint32_t(std::max<long long>(0, static_cast<long long>(rex::platform::GetSnapshotCounter(*id)))) : 0;
}
}  // namespace
void p8_trace_swap_call() {
  if (!g_tracing.load(std::memory_order_relaxed)) return;
  t_frame.swap_call = Steady();
  t_frame.gpu_us = Count("gpu_frame_us");
  t_frame.draws = Count("draw_calls");
  t_frame.shaders = Count("pipeline_cache_misses");
  t_frame.loaded = rex_ps5_texture_compare_stats[3];
}
/** Records frames for the given time and writes them; blocks. */
void p8_trace(float seconds, const char* path) {
  g_trace_count = 0;
  g_main_ready = g_swap_cp = g_tick_at = 0;
  g_main_count = 0;
  rex_ps5_gate_count = 0;
  p8_tv_trace_begin();
  g_tracing = true;
  std::this_thread::sleep_for(std::chrono::duration<float>(seconds));
  g_tracing = false;
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (FILE* f = fopen(path, "w")) {
    const uint32_t n = std::min<uint32_t>(g_trace_count, kTrace);
    for (uint32_t i = 0; i < n; i++) {
      const FrameTimes& t = g_trace[i];
      const auto us = [&](int64_t v) { return v ? (long long)((v - t.start) / 1000) : -1ll; };
      fprintf(f, "%lld %lld %lld %lld %lld %lld %lld %lld %u %u %u %u %u %u %u\n", (long long)(t.start / 1000), us(t.main_ready), us(t.take), us(t.end), us(t.swap_call), us(t.swap_cp), us(t.swap_seen), us(t.tick), t.late, t.fresh, t.gpu_us, t.draws, t.shaders, t.loaded, t.waited);
    }
    const uint32_t rounds = std::min<uint32_t>(g_main_count, kRounds);
    for (uint32_t i = 0; i < rounds; i++) {
      const MainTimes& t = g_main_trace[i];
      fprintf(f, "main %lld %lld %lld %lld\n", (long long)(t.publish / 1000), (long long)(t.published / 1000), (long long)(t.ready / 1000), (long long)(t.released / 1000));
    }
    const uint32_t gates = std::min<uint32_t>(rex_ps5_gate_count.exchange(8192), 8192);
    for (uint32_t i = 0; i < gates; i++)
      fprintf(f, "gate %lld %lld %llx %llx\n", (long long)(rex_ps5_gates[i][0] / 1000), (long long)(rex_ps5_gates[i][1] / 1000), (unsigned long long)rex_ps5_gates[i][2], (unsigned long long)rex_ps5_gates[i][3]);
    p8_tv_trace_end(f);
    fprintf(f, "end\n");
    fclose(f);
  }
}

// The frame counter's reader. The frame-rate lock calls it in a loop until the frame's refresh arrives.
extern "C" REX_FUNC(sub_82397698) {
  REX_FUNC_PROLOGUE();
  constexpr uint32_t kCounter = 0x82970A08, kTarget = 0x82779BF8, kLockReturn = 0x823280D4, kLateReturn = 0x823280C8;
  const uint32_t on = p8_timing.load(std::memory_order_relaxed);
  const uint32_t from = uint32_t(ctx.lr);
  if ((on & 16384) && (from == kLockReturn || from == 0x8235DFDCu)) {
    const uint32_t target = from == kLockReturn ? kTarget : 0x827FB168u;
    std::unique_lock lock(g_blank_mutex);
    g_blank.wait_for(lock, std::chrono::microseconds(16667), [&] { return REX_LOAD_U64(kCounter) >= REX_LOAD_U64(target); });
  } else if (from == kLockReturn && (on & 2)) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(16667);
    while (REX_LOAD_U64(kCounter) < REX_LOAD_U64(kTarget) && std::chrono::steady_clock::now() < until)
      std::this_thread::sleep_for(std::chrono::microseconds(50));
  }
  // The main thread's own limiter (sub_8235DF50) has just copied the interval the scripts ask for: 2 in menus and level cutscenes.
  if (from == 0x8235DFACu && (on & 16) && REX_LOAD_U32(0x827FB170u) == 2) REX_STORE_U32(0x827FB170u, 1);
  __imp__sub_82397698(ctx, base);
  if (from == kLateReturn) {
    p8_late.fetch_add(1, std::memory_order_relaxed);
    t_frame.late = 1;
    if (on & 1) ctx.r3.u64 -= 1;  // the game then starts the next frame now, not a whole refresh later
  }
}

// The swap counter's reader. Its last call in the frame's end (sub_82327EE0) comes just before the interval is read. The main thread
// rewrites that request every frame, so capping it any earlier (as the port does) loses the race, and D3D's own interval stays 2.
extern "C" REX_FUNC(sub_82397688) {
  // The frame's end waits here for the graphics thread to finish the swap it has just sent (0x82327FCC: until the swap counter
  // reaches the frame's deadline).
  if (uint32_t(ctx.lr) == 0x82327FD0u && (p8_timing.load(std::memory_order_relaxed) & 64)) {
    const auto done = [base] { return REX_LOAD_U64(0x82970A10u) >= REX_LOAD_U32(0x82779C04u); };
    std::unique_lock lock(g_swap_mutex);
    if (!done()) {
      g_slept[0].fetch_add(1, std::memory_order_relaxed);
      if (!g_swapped.wait_for(lock, std::chrono::milliseconds(5), done)) g_timed_out[0].fetch_add(1, std::memory_order_relaxed);
    }
  }
  __imp__sub_82397688(ctx, base);
  if (uint32_t(ctx.lr) != 0x82327FE0u) return;
  if (g_tracing.load(std::memory_order_relaxed)) { t_frame.swap_seen = Steady(); t_frame.swap_cp = g_swap_cp.load(std::memory_order_relaxed); }
  if ((p8_timing.load(std::memory_order_relaxed) & 4) && REX_LOAD_U32(0x826E4F68u) == 2) REX_STORE_U32(0x826E4F68u, 1);
}

// The end of a frame. Menus and cutscenes ask for 30 frames a second (2); their clocks go by time, so 60 is safe.
extern "C" REX_FUNC(sub_82327EE0) {
  REX_FUNC_PROLOGUE();
  const bool cap = p8_timing.load(std::memory_order_relaxed) & 4;
  const bool tracing = g_tracing.load(std::memory_order_relaxed);
  p8_mark_render_thread();
  p8_sample_role(1);
  if (tracing) t_frame.end = Steady();
  if (cap && REX_LOAD_U32(0x826E4F68u) == 2) REX_STORE_U32(0x826E4F68u, 1);
  __imp__sub_82327EE0(ctx, base);
  if (cap && REX_LOAD_U32(0x82779C00u) == 2) {
    REX_STORE_U32(0x82779C00u, 1);
    REX_STORE_U64(0x82779BF8u, REX_LOAD_U64(0x82779BF8u) - 1);
  }
  delay::OnFrameStart(Steady());
  if (tracing) {
    const int64_t now = Steady();
    t_frame.tick = g_tick_at.load(std::memory_order_relaxed);
    if (t_frame.start && now - t_frame.start < 1000000000)  // not one left over from an earlier recording
      if (const uint32_t n = g_trace_count.fetch_add(1, std::memory_order_relaxed); n < kTrace) g_trace[n] = t_frame;
    t_frame = {};
    t_frame.start = now;
  }
}

// Runs when the GPU reaches a swap, and decides when the picture may be shown. r3 is the present interval in refreshes (high half) and
// D3D's present immediate threshold (low half): a late frame whose refresh is already further down the screen than that percentage
// waits for one more refresh, so that a 360 would not tear. Here the PS5 flips between refreshes by itself, so 100 costs nothing.
extern "C" REX_FUNC(sub_823BB560) {
  const uint32_t threshold = ctx.r3.u32 & 0xFFFF;
  const uint32_t device = REX_LOAD_U32(REX_LOAD_U32(0x8200056Cu));
  const int32_t early = int32_t(ctx.r3.u32 >> 16) - int32_t(REX_LOAD_U32(device + 15124) - REX_LOAD_U32(device + 15128));
  if (early <= 0 && threshold < 100) p8_held.fetch_add(1, std::memory_order_relaxed);
  if (p8_timing.load(std::memory_order_relaxed) & 8) ctx.r3.u64 = (ctx.r3.u32 & 0xFFFF0000u) | 100;
  __imp__sub_823BB560(ctx, base);
}

// Runs on the graphics side when a swap has been carried out, and advances the swap counter that the frame's end waits for.
extern "C" REX_FUNC(sub_823975B8) {
  p8_sample_role(2);
  if (g_tracing.load(std::memory_order_relaxed)) g_swap_cp.store(Steady(), std::memory_order_relaxed);
  if (!(p8_timing.load(std::memory_order_relaxed) & 64)) return __imp__sub_823975B8(ctx, base);
  {
    std::lock_guard lock(g_swap_mutex);
    __imp__sub_823975B8(ctx, base);
  }
  g_swapped.notify_all();
}

// The render thread takes the main thread's frame: it advances the ring's write index (+20), which the main thread waits for.
extern "C" REX_FUNC(sub_8235E068) {
  if (g_tracing.load(std::memory_order_relaxed) && !t_frame.take) { t_frame.take = Steady(); t_frame.main_ready = g_main_ready.load(std::memory_order_relaxed); }
  if (!(p8_timing.load(std::memory_order_relaxed) & 128)) return __imp__sub_8235E068(ctx, base);
  {
    std::lock_guard lock(g_ring_mutex);
    __imp__sub_8235E068(ctx, base);
  }
  g_taken.notify_all();
}

// The last call in the main thread's wait (sub_8235DF50) before it spins until the ring's two indices differ. In play it has no frame
// limit of its own to wait out in between (0x827FB170 is 0), so the sleep goes here and the spin ends at its first look. Menus and
// cutscenes set a limit; they keep the game's own order.
extern "C" REX_FUNC(sub_82327E30) {
  const bool from_wait = uint32_t(ctx.lr) == 0x8235DF9Cu;
  __imp__sub_82327E30(ctx, base);
  if (from_wait && g_tracing.load(std::memory_order_relaxed)) g_main_ready.store(Steady(), std::memory_order_relaxed);
  if (!from_wait || !(p8_timing.load(std::memory_order_relaxed) & 128) || REX_LOAD_U32(0x827FB170u) != 0) return;
  const uint32_t ring = ctx.r28.u32;
  const auto taken = [base, ring] { return REX_LOAD_U32(ring + 24) != REX_LOAD_U32(ring + 20); };
  std::unique_lock lock(g_ring_mutex);
  if (taken()) return;
  g_slept[1].fetch_add(1, std::memory_order_relaxed);
  // In slices, so a missed signal costs little; and not for ever, so the game's own loop still decides.
  for (int slice = 0; slice < 20; slice++)
    if (g_taken.wait_for(lock, std::chrono::milliseconds(5), taken)) return;
  g_timed_out[1].fetch_add(1, std::memory_order_relaxed);
}

// The game's handler for a vertical blank: it advances the frame counter that the frame-rate lock waits for.
extern "C" REX_FUNC(__imp__sub_82397570);
extern "C" REX_FUNC(sub_82397570) {
  delay::OnBlank(Steady());
  if (g_tracing.load(std::memory_order_relaxed)) g_tick_at.store(Steady(), std::memory_order_relaxed);
  {
    std::lock_guard lock(g_blank_mutex);
    __imp__sub_82397570(ctx, base);
  }
  g_blank.notify_all();
}

// The render thread asks whether the main thread's next frame is there. Counted: frames drawn fresh, and frames with nothing new.
std::atomic<uint64_t> p8_fresh{0}, p8_stale{0};
/** The latest answer since the last swap: 1 a new frame, 0 none (the old picture is shown again), -1 not asked. */
std::atomic<int> p8_take{-1};
extern "C" REX_FUNC(__imp__sub_8235A888);
namespace {
std::mutex g_handed_mutex;
std::condition_variable g_handed;
constexpr auto kLateWait = std::chrono::milliseconds(8);
}  // namespace
extern "C" REX_FUNC(sub_8235A888) {
  // A late frame is mostly a few milliseconds late. While a finished picture still waits for the TV, that one covers the next refresh and
  // there is time to wait; showing the old picture again would lose a refresh for certain. Only after a new frame, so a main thread that
  // is away for long (loading) is not waited for over and over. The game's list of the new frame is the word at +96, 0 while there is none.
  const uint32_t list = ctx.r3.u32 + 96;
  static bool last_fresh = false;  // the render thread's own
  if ((p8_timing.load(std::memory_order_relaxed) & 32768) && last_fresh && p8_tv_reserve.load(std::memory_order_relaxed) && !REX_LOAD_U32(list)) {
    const int64_t from = Steady();
    std::unique_lock lock(g_handed_mutex);
    const bool came = g_handed.wait_for(lock, kLateWait, [&] { return REX_LOAD_U32(list) != 0; });
    lock.unlock();
    p8_waits.fetch_add(1, std::memory_order_relaxed);
    if (came) p8_rescued.fetch_add(1, std::memory_order_relaxed);
    t_frame.waited = uint32_t((Steady() - from) / 1000);
  }
  __imp__sub_8235A888(ctx, base);
  const bool fresh = ctx.r3.u32 != 0;
  delay::OnTake(fresh);
  (fresh ? p8_fresh : p8_stale).fetch_add(1, std::memory_order_relaxed);
  p8_take.store(fresh, std::memory_order_relaxed);
  t_frame.fresh = fresh;
  last_fresh = fresh;
}

// The main thread hands its finished frame to the render thread.
extern "C" REX_FUNC(__imp__sub_8235C798);
extern "C" REX_FUNC(sub_8235C798) {
  const bool tracing = g_tracing.load(std::memory_order_relaxed);
  p8_sample_role(0);
  if (tracing) t_main.publish = Steady();
  delay::OnHandOver(Steady());
  __imp__sub_8235C798(ctx, base);
  { std::lock_guard lock(g_handed_mutex); }
  g_handed.notify_all();
  if (tracing) t_main.published = Steady();
}

// The main thread's wait for the render thread, whole.
extern "C" REX_FUNC(__imp__sub_8235DF50);
extern "C" REX_FUNC(sub_8235DF50) {
  __imp__sub_8235DF50(ctx, base);
  // The next thing this thread does is read the controller. In menus and cutscenes the game has its own limit: no waiting there.
  if (const int64_t until = delay::OnLetGo(Steady()); until && REX_LOAD_U32(0x827FB170u) == 0)
    if (const int64_t left = until - Steady(); left > 0 && left < 16000000) std::this_thread::sleep_for(std::chrono::nanoseconds(left));
  if (g_tracing.load(std::memory_order_relaxed)) {
    t_main.released = Steady();
    t_main.ready = g_main_ready.load(std::memory_order_relaxed);
    if (const uint32_t n = g_main_count.fetch_add(1, std::memory_order_relaxed); n < kRounds) g_main_trace[n] = t_main;
  }
}
