// Counts the game's frames for the display, and lets a test on the Mac steer the game.
// Steering is on only when /app0/test.txt exists. The computer it names then sends (remote.cpp) lines of
//   press <seconds from now> <360 buttons in hex> <stick x> <stick y> <seconds held>
//   shot                      the next picture on the TV goes to /app0/tv.raw
//   set <setting> <value>    (setting "timing": the bits in guest_timing.cpp)
#include "hud.h"
#include "remote.h"

#include <rex/kernel/title_runtime.h>
#include <rex/logging/logger.h>
#include <rex/ppc/context.h>
#include <rex/settings_registry.h>

#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

extern "C" long long p8_clock_error();
extern std::atomic<uint32_t> p8_timing;
extern "C" void rex_ps5_set_sweep_spread(bool on);
extern std::atomic<uint64_t> p8_late, p8_held, p8_tv_refreshes, p8_tv_repeats, p8_tv_skipped;
extern std::atomic<int64_t> p8_tv_span_ns, p8_tv_delay_ns, p8_tv_delay_max_ns;
extern std::atomic<uint64_t> p8_tv_spans, p8_tv_waiting[3], p8_tv_frames, p8_tv_flips, p8_tv_delays, p8_tv_ticks, p8_tv_declined;
uint64_t p8_wait_count(int which, bool timed_out);
void p8_tv_frame();
extern std::atomic<uint64_t> rex_ps5_gate_stats[3];
extern std::atomic<uint64_t> p8_fresh, p8_stale;
extern std::atomic<int> p8_take;
uint64_t p8_job_count(int which);
void p8_trace(float seconds, const char* path);
void p8_trace_swap_call();
int p8_pin(const char* text, uint64_t mask);
extern std::atomic<int> p8_tv_adjust;
extern std::atomic<uint32_t> p8_tv_phase_us;
void p8_profile(float seconds);
void p8_sample(float seconds, int period_us, std::string words);
extern "C" uint32_t rex_ps5_texture_compare_stats[4];
extern "C" void rex_ps5_set_invalidate_bytes(uint32_t bytes);
extern "C" void rex_ps5_page_census_run(float seconds, const char* path);
void p8_load_zone(const std::string& zone, PPCContext& caller, uint8_t* base);
extern std::atomic<bool> rex_ps5_capture_request;

namespace {
using rex::u32;
using Clock = std::chrono::steady_clock;
struct Press { float at; u32 buttons; int x, y; float hold; };
std::mutex g_mutex;
std::vector<Press> g_presses;  // Under g_mutex, with g_start
Clock::time_point g_start;
std::string g_zone;  // Under g_mutex: the map to load
std::atomic<bool> g_testing{false};

u32 Guest(const rex::u8* base, u32 at) { u32 v; std::memcpy(&v, base + at, 4); return __builtin_bswap32(v); }

/** Carries out control lines. */
void Run(const std::string& text) {
  std::vector<Press> presses;
  std::istringstream lines(text);
  for (std::string one; std::getline(lines, one);) {
    const char* line = one.c_str();
    Press p;
    char name[128], value[96];
    float seconds;
    int every;
    if (sscanf(line, "press %f %x %d %d %f", &p.at, &p.buttons, &p.x, &p.y, &p.hold) == 5) presses.push_back(p);
    else if (float s; sscanf(line, "profile %f", &s) == 1) std::thread(p8_profile, s).detach();
    else if (float s; sscanf(line, "trace %f", &s) == 1) std::thread(p8_trace, s, "/app0/trace.txt").detach();
    else if (sscanf(line, "sample %f %d %127s", &seconds, &every, name) == 3) std::thread(p8_sample, seconds, every, std::string(name)).detach();
    else if (unsigned long long m; sscanf(line, "pin %127s %llx", name, &m) == 2) REXLOG_INFO("test: pin {} {:x}: {} threads", name, m, p8_pin(name, m));
    else if (int k; sscanf(line, "tv adjust %d", &k) == 1) p8_tv_adjust = k;
    else if (int k; sscanf(line, "tv phase %d", &k) == 1) p8_tv_phase_us = uint32_t(k);
    else if (float s; sscanf(line, "pages %f", &s) == 1) std::thread(rex_ps5_page_census_run, s, "/app0/pages.txt").detach();
    else if (int k; sscanf(line, "around %d", &k) == 1) rex_ps5_set_invalidate_bytes(uint32_t(k) * 1024);
    else if (sscanf(line, "zone %127s", name) == 1) { std::lock_guard lock(g_mutex); g_zone = name; }
    else if (!strncmp(line, "shot", 4)) rex_ps5_capture_request = true;
    else if (int k; sscanf(line, "sweep %d", &k) == 1) rex_ps5_set_sweep_spread(k != 0);
    else if (sscanf(line, "set timing %95s", value) == 1) p8_timing = strtoul(value, nullptr, 0);
    else if (sscanf(line, "set %127s %95s", name, value) == 2) {
      const auto set = REX_SETTINGS().SetText(rex::SettingLayer::kTitle, name, value);
      REXLOG_INFO("test: {} = {}{}", name, value, set ? "" : " refused");
    }
  }
  std::lock_guard lock(g_mutex);
  g_presses = std::move(presses);
  g_start = Clock::now();
}

void WritePerf() {
  using namespace std::chrono_literals;
  for (unsigned round = 0;; round += 8) {
    if (FILE* f = fopen("/app0/perf.txt", round ? "a" : "w")) {
      const uint64_t spans = p8_tv_spans.exchange(0), delays = p8_tv_delays.exchange(0);
      const double period = spans ? double(p8_tv_span_ns.exchange(0)) / double(spans) / 1000.0 : 0, delay = delays ? double(p8_tv_delay_ns.exchange(0)) / double(delays) / 1e6 : 0;
      fprintf(f, "%s | clock off by %lld ns, late %llu held %llu, tv %llu repeats %llu skipped %llu, textures compared %u (%u KB, changed %u) loaded %u", hud::Line().c_str(), p8_clock_error(), (unsigned long long)p8_late.exchange(0), (unsigned long long)p8_held.exchange(0), (unsigned long long)p8_tv_refreshes.exchange(0), (unsigned long long)p8_tv_repeats.exchange(0), (unsigned long long)p8_tv_skipped.exchange(0), rex_ps5_texture_compare_stats[0], std::exchange(rex_ps5_texture_compare_stats[1], 0) / 1024, std::exchange(rex_ps5_texture_compare_stats[2], 0), std::exchange(rex_ps5_texture_compare_stats[3], 0));
      // Refresh period in microseconds; game frames and pictures sent to the TV; refreshes that found 0, 1, more pictures waiting;
      // from frame end to the refresh that shows it; sleeping waits (swap, ring) and those that ran out of time; where the blank came from.
      fprintf(f, " | refresh %.1f us, frames %llu flips %llu, waiting %llu/%llu/%llu, shown after %.1f ms (longest %.1f), swap sleeps %llu (%llu out) ring sleeps %llu (%llu out), tv ticks %llu timer rounds %llu, timing %u, gates %llu polls %llu %.1f ms, fresh %llu stale %llu, jobs %llu worker waits %llu (%llu out) job sleeps %llu/%llu (%llu out)\n", period, (unsigned long long)p8_tv_frames.exchange(0), (unsigned long long)p8_tv_flips.exchange(0), (unsigned long long)p8_tv_waiting[0].exchange(0), (unsigned long long)p8_tv_waiting[1].exchange(0), (unsigned long long)p8_tv_waiting[2].exchange(0), delay, double(p8_tv_delay_max_ns.exchange(0)) / 1e6, (unsigned long long)p8_wait_count(0, false), (unsigned long long)p8_wait_count(0, true), (unsigned long long)p8_wait_count(1, false), (unsigned long long)p8_wait_count(1, true), (unsigned long long)p8_tv_ticks.exchange(0), (unsigned long long)p8_tv_declined.exchange(0), p8_timing.load(), (unsigned long long)rex_ps5_gate_stats[0].exchange(0), (unsigned long long)rex_ps5_gate_stats[1].exchange(0), double(rex_ps5_gate_stats[2].exchange(0)) / 1e6, (unsigned long long)p8_fresh.exchange(0), (unsigned long long)p8_stale.exchange(0), (unsigned long long)p8_job_count(0), (unsigned long long)p8_job_count(1), (unsigned long long)p8_job_count(2), (unsigned long long)p8_job_count(3), (unsigned long long)p8_job_count(4), (unsigned long long)p8_job_count(5));
      fclose(f);
    }
    std::this_thread::sleep_for(2s);
  }
}

void Listen() {
  std::thread(WritePerf).detach();
  if (!p8_remote(Run)) REXLOG_INFO("test: no connection to the computer in test.txt");
}
}  // namespace

extern "C" REX_FUNC(__real___imp__VdSwap);
extern "C" REX_FUNC(__wrap___imp__VdSwap) {
  if (const u32 fetch = ctx.r4.u32) {
    const u32 size = Guest(base, fetch + 8);
    // A swap that shows the last picture again (the main thread's next frame was not ready) is not a new frame.
    hud::OnFrame((size & 0x1FFF) + 1, ((size >> 13) & 0x1FFF) + 1, p8_take.exchange(-1, std::memory_order_relaxed) == 0);
  }
  static const bool once = [] {
    if (access("/app0/test.txt", F_OK) == 0) { g_testing = true; std::thread(Listen).detach(); }
    return true;
  }();
  (void)once;
  p8_tv_frame();
  p8_trace_swap_call();
  __real___imp__VdSwap(ctx, base);
}

extern "C" REX_FUNC(__real___imp__XamInputGetState);
extern "C" REX_FUNC(__wrap___imp__XamInputGetState) {
  const u32 user = ctx.r3.u32, state = ctx.r5.u32;
  __real___imp__XamInputGetState(ctx, base);
  if (!state || ctx.r3.u32 || (user != 0 && user != 0xFF)) return;
  if (g_testing) {
    std::string zone;
    { std::lock_guard lock(g_mutex); zone.swap(g_zone); }
    if (!zone.empty()) p8_load_zone(zone, ctx, base);
    std::lock_guard lock(g_mutex);
    const float now = std::chrono::duration<float>(Clock::now() - g_start).count();
    for (size_t i = 0; i < g_presses.size(); i++) {
      const Press& p = g_presses[i];
      if (now < p.at || now > p.at + p.hold) continue;
      const u32 words[3] = {__builtin_bswap32(0x40000000u + u32(now * 60)), __builtin_bswap32(p.buttons << 16),
                            __builtin_bswap32(u32(rex::u16(p.x)) << 16 | rex::u16(p.y))};
      std::memcpy(base + state, words, sizeof words);
    }
  }
  hud::OnButtons(Guest(base, state + 4) >> 16);
}
