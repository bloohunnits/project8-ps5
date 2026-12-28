// Time without a system call. On the PS5 every clock_gettime enters the kernel (over a microsecond), and the
// layer, the driver and the game read the clock thousands of times a frame. The monotonic clocks are answered from
// the processor's cycle counter here, and steered back to the kernel's clock ten times a second.
#include <atomic>
#include <cstdint>
#include <ctime>

#include <x86intrin.h>

extern "C" int __real_clock_gettime(clockid_t, timespec*);
extern "C" uint64_t sceKernelGetTscFrequency(void);

namespace {
constexpr int64_t kSecond = 1000000000, kSteer = kSecond / 10, kJump = kSecond / 50;

// One line from cycles to nanoseconds: guarded by g_version, odd while it changes.
std::atomic<uint32_t> g_version{0};
std::atomic<uint64_t> g_cycles{0};
std::atomic<int64_t> g_ns{0};
std::atomic<double> g_rate{0};
std::atomic_flag g_steering = ATOMIC_FLAG_INIT;

int64_t Kernel() {
  timespec t;
  __real_clock_gettime(CLOCK_MONOTONIC, &t);
  return int64_t(t.tv_sec) * kSecond + t.tv_nsec;
}

void Set(uint64_t cycles, int64_t ns, double rate) {
  g_version.fetch_add(1, std::memory_order_acq_rel);
  std::atomic_thread_fence(std::memory_order_seq_cst);
  g_cycles.store(cycles, std::memory_order_relaxed);
  g_ns.store(ns, std::memory_order_relaxed);
  g_rate.store(rate, std::memory_order_relaxed);
  g_version.fetch_add(1, std::memory_order_release);
}

int64_t Now() {
  for (;;) {
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version & 1) { _mm_pause(); continue; }
    const uint64_t from = g_cycles.load(std::memory_order_relaxed);
    const int64_t base = g_ns.load(std::memory_order_relaxed);
    const double rate = g_rate.load(std::memory_order_relaxed);
    unsigned cpu;
    const uint64_t cycles = __rdtscp(&cpu);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (g_version.load(std::memory_order_relaxed) != version) continue;
    const int64_t passed = cycles > from ? int64_t(double(cycles - from) * rate) : 0;
    if (version && passed < kSteer) return base + passed;
    if (g_steering.test_and_set(std::memory_order_acquire)) {
      if (version) return base + passed;
      _mm_pause();
      continue;
    }
    if (g_version.load(std::memory_order_relaxed) == version) {
      const double nominal = 1e9 / double(sceKernelGetTscFrequency());
      const int64_t real = Kernel();
      const uint64_t at = __rdtscp(&cpu);
      const int64_t ours = base + int64_t(double(at - from) * rate);
      // Never backwards: ahead of the kernel, run a little slower until level; far behind (rest mode), jump.
      if (!version || real - ours > kJump) Set(at, version && real < ours ? ours : real, nominal);
      else {
        double nudge = double(real - ours) / double(2 * kSteer);
        nudge = nudge < -0.05 ? -0.05 : nudge > 0.05 ? 0.05 : nudge;
        Set(at, ours, nominal * (1 + nudge));
      }
    }
    g_steering.clear(std::memory_order_release);
  }
}
}  // namespace

extern "C" __attribute__((visibility("hidden"))) int __wrap_clock_gettime(clockid_t id, timespec* out) {
  if ((id != CLOCK_MONOTONIC && id != CLOCK_MONOTONIC_PRECISE && id != CLOCK_MONOTONIC_FAST) || !out) return __real_clock_gettime(id, out);
  const int64_t ns = Now();
  out->tv_sec = time_t(ns / kSecond);
  out->tv_nsec = long(ns % kSecond);
  return 0;
}

/** How far the fast clock is from the kernel's, in nanoseconds. */
extern "C" __attribute__((visibility("hidden"))) long long p8_clock_error() { const int64_t a = Now(); return a - Kernel(); }
