// What the TV shows, refresh by refresh, and the TV's own refresh as the game's frame clock.
//
// The PS5's display refreshes 59.94 times a second (16.683 ms; PS5_Mesa's wsi_common_videoout.c and PS5_Vulkan measured it), and the
// layer's timer ticked the game's vertical blank 60 times a second. The game then made one frame in a thousand that no refresh was left
// for, and pictures queued up waiting for the TV. With p8_timing bit 5 the game's blank is the TV's own, as it is on a 360.
// GoldenEye's PS5 port treats the same mismatch by running its clock at the display's rate (patches/rexglue-ps5.patch, vblank_rate_hz).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <thread>

#include <pthread.h>

#include "delay.h"

extern "C" int __real_sceVideoOutOpen(int, int, int, const void*);
extern "C" int __real_sceVideoOutSubmitFlip(int, int, unsigned, long long);
extern "C" int sceVideoOutWaitVblank(int);
extern "C" int sceVideoOutGetFlipStatus(int, void*);
extern "C" int __real_clock_gettime(clockid_t, timespec*);

extern std::atomic<uint32_t> p8_timing;
extern std::atomic<bool (*)()> rex_ps5_wait_refresh;

/** Refreshes seen, refreshes that showed the previous picture again, pictures that were never shown. */
std::atomic<uint64_t> p8_tv_refreshes{0}, p8_tv_repeats{0}, p8_tv_skipped{0};
/** For tests, since the reader last cleared them: the time between the first and last refresh (ns) and how many came between; refreshes
 *  that found 0, 1 and more pictures still waiting for the TV; game frames handed over, and pictures sent to the TV; from the game
 *  finishing a frame to the refresh that shows it: summed (ns), counted, and the longest. */
std::atomic<int64_t> p8_tv_span_ns{0}, p8_tv_delay_ns{0}, p8_tv_delay_max_ns{0};
std::atomic<uint64_t> p8_tv_spans{0}, p8_tv_waiting[3], p8_tv_frames{0}, p8_tv_flips{0}, p8_tv_delays{0};
/** Refreshes the game's blank was taken from, and rounds the timer paced instead. */
/** Finished pictures that waited for the TV at its latest refresh. */
std::atomic<uint32_t> p8_tv_reserve{0};
/** When the TV last changed to another picture, microseconds on the steady clock; for the black box (profile.cpp). */
std::atomic<int64_t> p8_tv_changed_us{0};
std::atomic<uint64_t> p8_tv_ticks{0}, p8_tv_declined{0};

/** For tests: blanks to leave out (the game waits one refresh more, once) or to add (the game runs one frame ahead, once), and how
 *  long after the TV's refresh the game's blank comes, in microseconds. */
std::atomic<int> p8_tv_adjust{0};
std::atomic<uint32_t> p8_tv_phase_us{0};

namespace {
std::atomic<bool> g_watching{false};
std::atomic<int64_t> g_last_swap_ns{0}, g_flip_swap_ns[64], g_decline_until{0};
std::mutex g_tick_mutex;
std::condition_variable g_tick;
uint64_t g_ticks = 0, g_taken = 0;  // Under g_tick_mutex

int64_t Now() {
  timespec t;
  __real_clock_gettime(CLOCK_MONOTONIC, &t);
  return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

// For tests ("trace" in shots.cpp), on the clock the frame times in guest_timing.cpp use: each refresh with the picture it showed and how
// many waited, and each picture sent to the TV with the time of the game's swap before it. A full list records nothing.
constexpr uint32_t kSeen = 16384;
struct Seen { int64_t at; uint64_t shown; uint32_t waiting; };
struct Sent { int64_t at, swap; uint64_t argument; };
Seen g_seen[kSeen];
Sent g_sent[kSeen];
std::atomic<uint32_t> g_seen_count{kSeen}, g_sent_count{kSeen};  // one writer each: the watcher, and the driver's flip thread
int64_t Steady() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

void* WatchTv(void* p) {
  const int handle = int(reinterpret_cast<intptr_t>(p));
  uint64_t last = 0;
  int64_t before = 0, period = 16683000;
  bool second = false;
  while (sceVideoOutWaitVblank(handle) == 0) {
    const int64_t now = Now();
    if (before) period += (now - before - period) / 8;
    // A 119.88 Hz output refreshes twice for each of the game's blanks.
    second = !second;
    if (period >= 12500000 || second) {
      int add = 1;
      if (int adjust = p8_tv_adjust.load(std::memory_order_relaxed); adjust != 0 && p8_tv_adjust.compare_exchange_strong(adjust, adjust - (adjust > 0 ? 1 : -1)))
        add += adjust > 0 ? 1 : -1;
      if (add) {
        { std::lock_guard lock(g_tick_mutex); g_ticks += add; }
        g_tick.notify_one();
      }
    }
    if (before) { p8_tv_span_ns += now - before; p8_tv_spans++; }
    before = now;
    uint64_t s[16] = {};
    if (sceVideoOutGetFlipStatus(handle, s) != 0) continue;
    p8_tv_refreshes++;
    delay::OnRefresh(Steady(), int64_t(s[3]));
    const uint64_t waiting = s[6] >> 32;
    p8_tv_reserve.store(uint32_t(waiting), std::memory_order_relaxed);
    if (const uint32_t n = g_seen_count.load(std::memory_order_relaxed); n < kSeen) {
      g_seen[n] = {Steady(), s[3], uint32_t(waiting)};
      g_seen_count.store(n + 1, std::memory_order_relaxed);
    }
    p8_tv_waiting[waiting > 2 ? 2 : waiting]++;
    if (s[3] == last) p8_tv_repeats++;
    else {
      p8_tv_changed_us.store(Steady() / 1000, std::memory_order_relaxed);
      if (last && s[3] > last + 1 && s[3] < last + 100) p8_tv_skipped += s[3] - last - 1;
      if (const int64_t swapped = g_flip_swap_ns[s[3] & 63].load(std::memory_order_relaxed); swapped && now > swapped) {
        const int64_t delay = now - swapped;
        p8_tv_delay_ns += delay;
        p8_tv_delays++;
        if (delay > p8_tv_delay_max_ns.load(std::memory_order_relaxed)) p8_tv_delay_max_ns = delay;
      }
    }
    last = s[3];
  }
  g_watching = false;
  return nullptr;
}

// On the layer's vertical blank thread: true when the TV has refreshed, false for the layer's timer to pace this round.
bool WaitRefresh() {
  if (const int64_t due = g_watching.load(std::memory_order_relaxed) ? delay::NextTick(Steady()) : 0) {
    if (const int64_t left = due - Steady(); left > 0) std::this_thread::sleep_for(std::chrono::nanoseconds(left));
    delay::Ticked(Steady());
    return true;
  }
  if (!(p8_timing.load(std::memory_order_relaxed) & 32) || !g_watching.load(std::memory_order_relaxed)) return false;
  if (g_decline_until.load(std::memory_order_relaxed) > Now()) return false;
  std::unique_lock lock(g_tick_mutex);
  if (!g_tick.wait_for(lock, std::chrono::milliseconds(25), [] { return g_ticks != g_taken; })) {
    // No refresh for longer than one should take: the output is off or the system has it. The timer keeps the game going meanwhile.
    g_decline_until = Now() + 1000000000;
    p8_tv_declined++;
    return false;
  }
  // One blank for each refresh; after a long stall, not the whole backlog.
  g_taken = g_ticks - g_taken > 4 ? g_ticks : g_taken + 1;
  const bool more = g_taken != g_ticks;
  lock.unlock();
  p8_tv_ticks++;
  if (const uint32_t phase = p8_tv_phase_us.load(std::memory_order_relaxed); phase && !more) std::this_thread::sleep_for(std::chrono::microseconds(phase));
  return true;
}
}  // namespace

/** The game has finished a frame (VdSwap). */
void p8_ease_delay();
void p8_tv_frame() {
  delay::OnSwapCall(Steady());
  p8_ease_delay();
  g_last_swap_ns.store(Now(), std::memory_order_relaxed);
  p8_tv_frames++;
}

/** Starts the lists of refreshes and of pictures sent. */
void p8_tv_trace_begin() {
  g_seen_count = 0;
  g_sent_count = 0;
}
/** Ends them and writes them: "tv <microseconds> <picture shown> <waiting>" and "flip <microseconds> <picture> <its swap, microseconds>". */
void p8_tv_trace_end(FILE* to) {
  const uint32_t seen = std::min(g_seen_count.exchange(kSeen), kSeen), sent = std::min(g_sent_count.exchange(kSeen), kSeen);
  for (uint32_t i = 0; i < seen; i++) fprintf(to, "tv %lld %llu %u\n", (long long)(g_seen[i].at / 1000), (unsigned long long)g_seen[i].shown, g_seen[i].waiting);
  for (uint32_t i = 0; i < sent; i++) fprintf(to, "flip %lld %llu %lld\n", (long long)(g_sent[i].at / 1000), (unsigned long long)g_sent[i].argument, (long long)(g_sent[i].swap / 1000));
}

extern "C" __attribute__((visibility("hidden"))) int __wrap_sceVideoOutOpen(int user, int bus, int index, const void* parameter) {
  const int handle = __real_sceVideoOutOpen(user, bus, index, parameter);
  pthread_t t;
  if (handle > 0 && !g_watching.exchange(true)) {
    if (pthread_create(&t, nullptr, WatchTv, reinterpret_cast<void*>(intptr_t(handle))) == 0) rex_ps5_wait_refresh = WaitRefresh;
    else g_watching = false;
  }
  return handle;
}

// The driver sends each finished picture to the TV with this; the argument counts up by one.
extern "C" __attribute__((visibility("hidden"))) int __wrap_sceVideoOutSubmitFlip(int handle, int buffer, unsigned mode, long long argument) {
  delay::OnFlip(Steady(), argument);
  g_flip_swap_ns[argument & 63].store(g_last_swap_ns.load(std::memory_order_relaxed), std::memory_order_relaxed);
  p8_tv_flips++;
  if (const uint32_t n = g_sent_count.load(std::memory_order_relaxed); n < kSeen) {
    g_sent[n] = {Steady(), g_last_swap_ns.load(std::memory_order_relaxed), uint64_t(argument)};
    g_sent_count.store(n + 1, std::memory_order_relaxed);
  }
  return __real_sceVideoOutSubmitFlip(handle, buffer, mode, argument);
}
