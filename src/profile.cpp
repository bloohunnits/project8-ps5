// For tests: where every thread is and which processor it is on, many times a second, written to /app0/prof.txt
// (shots.cpp, "profile <seconds>"); read it with test_tools/prof.py. What the TV shows is in tv.cpp.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>

#include <pthread.h>
#include <signal.h>
#include <sys/ucontext.h>
#include <unistd.h>
#include <x86intrin.h>

extern "C" char __executable_start[];
extern "C" int pthread_getname_np(pthread_t, char*, size_t);

namespace {
// Not SIGUSR1 or SIGUSR2: the layer suspends threads and runs their callbacks with those (threading_posix.cpp).
constexpr int kSignal = SIGPROF, kThreads = 256, kSamples = 60000;
constexpr uint64_t kText = 0xA000000;
struct Slot { std::atomic<int> state{0}; pthread_t thread; uint64_t stack_top = 0; };  // 0 free, 1 being filled, 2 running
Slot g_slots[kThreads];
constexpr int kChain = 8;
// outside: where it was, when in a system library. chain: addresses of ours found on its stack, nearest first (callers, with stale ones among them).
struct Sample { uint32_t slot, at, caller, cpu; uint64_t outside; uint32_t chain[kChain]; };
Sample g_samples[kSamples];
std::atomic<uint32_t> g_sample_count{0};
std::atomic<bool> g_running{false};
thread_local int t_slot = -1;

// The second recorder ("sample" in shots.cpp): the same sample with the processor's cycle count on it, of chosen threads only, so that
// samples can be laid over the frames of trace.txt and a late frame's own samples picked out.
constexpr uint32_t kStamps = 600000;
struct Stamp { uint64_t cycles; uint32_t slot, at, caller, cpu; uint64_t outside; uint32_t chain[kChain]; };
static_assert(sizeof(Stamp) == 64);
std::atomic<Stamp*> g_stamps{nullptr};
std::atomic<uint32_t> g_stamp_count{0};
// What a thread is to the game (p8_sample_role), plus one; 0 for none.
std::atomic<uint8_t> g_slot_role[kThreads];

void Leave(void* slot) {
  g_slot_role[static_cast<Slot*>(slot) - g_slots] = 0;
  static_cast<Slot*>(slot)->state = 0;
}

template <typename S>
void Take(S& sample, const mcontext_t& m, unsigned cpu) {
  const uint64_t base = reinterpret_cast<uint64_t>(__executable_start), at = uint64_t(m.mc_rip) - base;
  // The stack is read up to the top the thread recorded for itself, and not at all where that is unknown or the thread is above it
  // (just started, or in its outermost function): a blind read there once ran off the end of a new thread's stack and closed the game.
  const uint64_t top = t_slot >= 0 ? g_slots[t_slot].stack_top : 0, sp = uint64_t(m.mc_rsp);
  const int words = top > sp && top - sp < (256ull << 20) ? int(std::min<uint64_t>((top - sp) / 8, 2000)) : 0;
  int found = 0;
  for (int i = 0; i < words && found < kChain; i++)
    if (const uint64_t v = reinterpret_cast<const uint64_t*>(sp)[i] - base; v > 0x4000 && v < kText && (!found || sample.chain[found - 1] != uint32_t(v))) sample.chain[found++] = uint32_t(v);
  for (int i = found; i < kChain; i++) sample.chain[i] = 0;
  sample.slot = uint32_t(t_slot);
  sample.at = at < kText ? uint32_t(at) : 0;
  sample.caller = at >= kText ? sample.chain[0] : 0;
  sample.cpu = cpu & 0xFFF;
  sample.outside = at < kText ? 0 : uint64_t(m.mc_rip);
}

void OnSignal(int, siginfo_t*, void* context) {
  const mcontext_t& m = static_cast<ucontext_t*>(context)->uc_mcontext;
  unsigned cpu = 0;
  const uint64_t cycles = __rdtscp(&cpu);  // The system keeps the processor's number there
  if (Stamp* const stamps = g_stamps.load(std::memory_order_acquire)) {
    const uint32_t n = g_stamp_count.fetch_add(1, std::memory_order_relaxed);
    if (n >= kStamps) return;
    stamps[n].cycles = cycles;
    Take(stamps[n], m, cpu);
    return;
  }
  if (!g_running) return;
  const uint32_t n = g_sample_count.fetch_add(1);
  if (n >= kSamples) return;
  Take(g_samples[n], m, cpu);
}

}  // namespace

namespace {
void Register() {
  static pthread_key_t key;
  static const bool made = pthread_key_create(&key, Leave) == 0;
  for (int i = 0; made && t_slot < 0 && i < kThreads; i++) {
    int free = 0;
    if (!g_slots[i].state.compare_exchange_strong(free, 1)) continue;
    t_slot = i;
    g_slots[i].thread = pthread_self();
    // The thread registers as it starts, so what it calls later lies below this frame. No system call is made for it.
    g_slots[i].stack_top = reinterpret_cast<uint64_t>(__builtin_frame_address(0));
    g_slots[i].state = 2;
    pthread_setspecific(key, &g_slots[i]);
  }
}
}  // namespace

// The layer calls the first on every thread it starts, and the second on the graphics threads that it starts by itself.
extern "C" void __real__ZN3rex8platform6detail21RegisterCurrentThreadEv();
extern "C" __attribute__((visibility("hidden"))) void __wrap__ZN3rex8platform6detail21RegisterCurrentThreadEv() { __real__ZN3rex8platform6detail21RegisterCurrentThreadEv(); Register(); }
extern "C" void __real__ZN3rex8platform20SetCurrentThreadNameENSt3__117basic_string_viewIcNS1_11char_traitsIcEEEE(std::string_view name);
extern "C" __attribute__((visibility("hidden"))) void __wrap__ZN3rex8platform20SetCurrentThreadNameENSt3__117basic_string_viewIcNS1_11char_traitsIcEEEE(std::string_view name) { __real__ZN3rex8platform20SetCurrentThreadNameENSt3__117basic_string_viewIcNS1_11char_traitsIcEEEE(name); Register(); }

/** Called by a thread of the game on itself: 0 main, 1 render, 2 the graphics side's swap callback, 3 a job thread, 4 the file poller. */
void p8_sample_role(int role) {
  if (t_slot >= 0) g_slot_role[t_slot].store(uint8_t(role + 1), std::memory_order_relaxed);
}

extern "C" int scePthreadSetaffinity(pthread_t thread, uint64_t mask);
/** For tests: keeps every thread whose name contains the text on the processors of the mask. Returns how many it set. */
int p8_pin(const char* text, uint64_t mask) {
  int set = 0;
  for (Slot& t : g_slots) {
    char name[64] = "";
    if (t.state != 2) continue;
    pthread_getname_np(t.thread, name, sizeof name);
    if (strstr(name, text) && scePthreadSetaffinity(t.thread, mask) == 0) set++;
  }
  return set;
}

// System functions a waiting or working thread may be found in; only their addresses are used.
extern "C" char p8_at_mprotect[] __asm__("mprotect");
extern "C" char p8_at_mmap[] __asm__("mmap");
extern "C" char p8_at_munmap[] __asm__("munmap");
extern "C" char p8_at_madvise[] __asm__("madvise");
extern "C" char p8_at_ioctl[] __asm__("ioctl");
extern "C" char p8_at_nanosleep[] __asm__("nanosleep");
extern "C" char p8_at_usleep[] __asm__("usleep");
extern "C" char p8_at_sched_yield[] __asm__("sched_yield");
extern "C" char p8_at_read[] __asm__("read");
extern "C" char p8_at_write[] __asm__("write");
extern "C" char p8_at_pread[] __asm__("pread");
extern "C" char p8_at_pwrite[] __asm__("pwrite");
extern "C" char p8_at_select[] __asm__("select");
extern "C" char p8_at_poll[] __asm__("poll");
extern "C" char p8_at_kevent[] __asm__("kevent");
extern "C" char p8_at_sigprocmask[] __asm__("sigprocmask");
extern "C" char p8_at_pthread_cond_wait[] __asm__("pthread_cond_wait");
extern "C" char p8_at_pthread_cond_timedwait[] __asm__("pthread_cond_timedwait");
extern "C" char p8_at_pthread_cond_signal[] __asm__("pthread_cond_signal");
extern "C" char p8_at_pthread_cond_broadcast[] __asm__("pthread_cond_broadcast");
extern "C" char p8_at_pthread_mutex_lock[] __asm__("pthread_mutex_lock");
extern "C" char p8_at_pthread_mutex_unlock[] __asm__("pthread_mutex_unlock");
extern "C" char p8_at_pthread_mutex_trylock[] __asm__("pthread_mutex_trylock");
extern "C" char p8_at_pthread_kill[] __asm__("pthread_kill");
extern "C" char p8_at_pthread_yield[] __asm__("pthread_yield");
extern "C" char p8_at_sceKernelUsleep[] __asm__("sceKernelUsleep");
extern "C" char p8_at_sceKernelMprotect[] __asm__("sceKernelMprotect");
extern "C" char p8_at_sceKernelMtypeprotect[] __asm__("sceKernelMtypeprotect");
extern "C" char p8_at_sceKernelWaitEqueue[] __asm__("sceKernelWaitEqueue");
extern "C" char p8_at_sceKernelClockGettime[] __asm__("sceKernelClockGettime");
extern "C" char p8_at_gettimeofday[] __asm__("gettimeofday");
extern "C" char p8_at_umtx_op[] __asm__("_umtx_op");
extern "C" char p8_at_sceKernelNanosleep[] __asm__("sceKernelNanosleep");
extern "C" char p8_at_sceKernelSleep[] __asm__("sceKernelSleep");
extern "C" char p8_at_scePthreadCondWait[] __asm__("scePthreadCondWait");
extern "C" char p8_at_scePthreadCondTimedwait[] __asm__("scePthreadCondTimedwait");
extern "C" char p8_at_scePthreadMutexLock[] __asm__("scePthreadMutexLock");
extern "C" char p8_at_scePthreadMutexUnlock[] __asm__("scePthreadMutexUnlock");
extern "C" char p8_at_scePthreadCondSignal[] __asm__("scePthreadCondSignal");
extern "C" char p8_at_scePthreadCondBroadcast[] __asm__("scePthreadCondBroadcast");
extern "C" char p8_at_scePthreadYield[] __asm__("scePthreadYield");
extern "C" char p8_at_sceKernelBatchMap[] __asm__("sceKernelBatchMap");
extern "C" char p8_at_sceKernelMapDirectMemory[] __asm__("sceKernelMapDirectMemory");
extern "C" char p8_at_sceKernelVirtualQuery[] __asm__("sceKernelVirtualQuery");
extern "C" char p8_at_sysctl[] __asm__("sysctl");
extern "C" char p8_at_sem_wait[] __asm__("sem_wait");
extern "C" char p8_at_sem_post[] __asm__("sem_post");
extern "C" char p8_at_sem_timedwait[] __asm__("sem_timedwait");
extern "C" char p8_at_sceKernelWaitSema[] __asm__("sceKernelWaitSema");
extern "C" char p8_at_sceKernelSignalSema[] __asm__("sceKernelSignalSema");
extern "C" char p8_at_sceKernelSetEventFlag[] __asm__("sceKernelSetEventFlag");
extern "C" char p8_at_sceKernelWaitEventFlag[] __asm__("sceKernelWaitEventFlag");
extern "C" char p8_at_sceKernelGetProcessTime[] __asm__("sceKernelGetProcessTime");
extern "C" char p8_at_sceKernelReadTsc[] __asm__("sceKernelReadTsc");
extern "C" char p8_at_sceKernelGetCurrentCpu[] __asm__("sceKernelGetCurrentCpu");
extern "C" char p8_at_msync[] __asm__("msync");
extern "C" char p8_at_mlock[] __asm__("mlock");
extern "C" char p8_at_fsync[] __asm__("fsync");
extern "C" char p8_at_recvfrom[] __asm__("recvfrom");
extern "C" char p8_at_sendto[] __asm__("sendto");
extern "C" char p8_at_real_clock_gettime[] __asm__("__real_clock_gettime");
extern "C" char p8_at_sceVideoOutWaitVblank[] __asm__("sceVideoOutWaitVblank");
extern "C" char p8_at_sceVideoOutGetFlipStatus[] __asm__("sceVideoOutGetFlipStatus");
extern "C" char p8_at_sceVideoOutSubmitFlip[] __asm__("sceVideoOutSubmitFlip");
namespace {
const struct { const char* name; const char* at; } kSystem[] = {{"mprotect", p8_at_mprotect}, {"mmap", p8_at_mmap}, {"munmap", p8_at_munmap}, {"madvise", p8_at_madvise}, {"ioctl", p8_at_ioctl}, {"nanosleep", p8_at_nanosleep}, {"usleep", p8_at_usleep}, {"sched_yield", p8_at_sched_yield}, {"read", p8_at_read}, {"write", p8_at_write}, {"pread", p8_at_pread}, {"pwrite", p8_at_pwrite}, {"select", p8_at_select}, {"poll", p8_at_poll}, {"kevent", p8_at_kevent}, {"sigprocmask", p8_at_sigprocmask}, {"pthread_cond_wait", p8_at_pthread_cond_wait}, {"pthread_cond_timedwait", p8_at_pthread_cond_timedwait}, {"pthread_cond_signal", p8_at_pthread_cond_signal}, {"pthread_cond_broadcast", p8_at_pthread_cond_broadcast}, {"pthread_mutex_lock", p8_at_pthread_mutex_lock}, {"pthread_mutex_unlock", p8_at_pthread_mutex_unlock}, {"pthread_mutex_trylock", p8_at_pthread_mutex_trylock}, {"pthread_kill", p8_at_pthread_kill}, {"pthread_yield", p8_at_pthread_yield}, {"sceKernelUsleep", p8_at_sceKernelUsleep}, {"sceKernelMprotect", p8_at_sceKernelMprotect}, {"sceKernelMtypeprotect", p8_at_sceKernelMtypeprotect}, {"sceKernelWaitEqueue", p8_at_sceKernelWaitEqueue}, {"sceKernelClockGettime", p8_at_sceKernelClockGettime}, {"gettimeofday", p8_at_gettimeofday}, {"_umtx_op", p8_at_umtx_op}, {"sceKernelNanosleep", p8_at_sceKernelNanosleep}, {"sceKernelSleep", p8_at_sceKernelSleep}, {"scePthreadCondWait", p8_at_scePthreadCondWait}, {"scePthreadCondTimedwait", p8_at_scePthreadCondTimedwait}, {"scePthreadMutexLock", p8_at_scePthreadMutexLock}, {"scePthreadMutexUnlock", p8_at_scePthreadMutexUnlock}, {"scePthreadCondSignal", p8_at_scePthreadCondSignal}, {"scePthreadCondBroadcast", p8_at_scePthreadCondBroadcast}, {"scePthreadYield", p8_at_scePthreadYield}, {"sceKernelBatchMap", p8_at_sceKernelBatchMap}, {"sceKernelMapDirectMemory", p8_at_sceKernelMapDirectMemory}, {"sceKernelVirtualQuery", p8_at_sceKernelVirtualQuery}, {"sysctl", p8_at_sysctl}, {"sem_wait", p8_at_sem_wait}, {"sem_post", p8_at_sem_post}, {"sem_timedwait", p8_at_sem_timedwait}, {"sceKernelWaitSema", p8_at_sceKernelWaitSema}, {"sceKernelSignalSema", p8_at_sceKernelSignalSema}, {"sceKernelSetEventFlag", p8_at_sceKernelSetEventFlag}, {"sceKernelWaitEventFlag", p8_at_sceKernelWaitEventFlag}, {"sceKernelGetProcessTime", p8_at_sceKernelGetProcessTime}, {"sceKernelReadTsc", p8_at_sceKernelReadTsc}, {"sceKernelGetCurrentCpu", p8_at_sceKernelGetCurrentCpu}, {"msync", p8_at_msync}, {"mlock", p8_at_mlock}, {"fsync", p8_at_fsync}, {"recvfrom", p8_at_recvfrom}, {"sendto", p8_at_sendto}, {"__real_clock_gettime", p8_at_real_clock_gettime}, {"sceVideoOutWaitVblank", p8_at_sceVideoOutWaitVblank}, {"sceVideoOutGetFlipStatus", p8_at_sceVideoOutGetFlipStatus}, {"sceVideoOutSubmitFlip", p8_at_sceVideoOutSubmitFlip}};
}  // namespace

/** Measures for the given time; blocks. */
void p8_profile(float seconds) {
  struct sigaction action = {}, old;
  action.sa_sigaction = OnSignal;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  if (sigaction(kSignal, &action, &old) != 0) return;
  g_sample_count = 0;
  g_running = true;
  int threads = 0;
  for (const Slot& t : g_slots) threads += t.state == 2;
  // Apps get no processor times per thread, so every thread is sampled alike: a waiting one is found in a system call.
  const int rounds = std::min(int(seconds * 60), kSamples / std::max(threads, 1));
  for (int round = 0; round < rounds; round++) {
    for (Slot& t : g_slots)
      if (t.state == 2) pthread_kill(t.thread, kSignal);
    usleep(1000000 / 60 + round * 977 % 3000);  // Not in step with the frames
  }
  g_running = false;
  usleep(20000);
  if (FILE* f = fopen("/app0/prof.txt", "w")) {
    for (int i = 0; i < kThreads; i++) {
      char name[64] = "?";
      if (g_slots[i].state != 2) continue;
      pthread_getname_np(g_slots[i].thread, name, sizeof name);
      fprintf(f, "thread %d %s\n", i, name);
    }
    const uint32_t n = std::min<uint32_t>(g_sample_count, kSamples);
    for (const auto& k : kSystem) fprintf(f, "sym %s %llx\n", k.name, (unsigned long long)reinterpret_cast<uint64_t>(k.at));
    for (uint32_t i = 0; i < n; i++) {
      const Sample& t = g_samples[i];
      fprintf(f, "%x %x %x %x %llx", t.slot, t.at, t.caller, t.cpu, (unsigned long long)t.outside);
      for (int k = 0; k < kChain && t.chain[k]; k++) fprintf(f, " %x", t.chain[k]);
      fputc('\n', f);
    }
    fprintf(f, "end\n");
    fclose(f);
  }
}

/** For tests: for the given time, a sample of each chosen thread about every `period_us`, each with the processor's cycle count on it.
 *  Chosen: the threads with a role (p8_sample_role) and those whose name holds one of the comma separated words. Writes /app0/samp.txt
 *  (the threads, the system functions, two readings of both clocks) and /app0/samp.bin (the samples); blocks. */
void p8_sample(float seconds, int period_us, std::string words) {
  static Stamp* const buffer = static_cast<Stamp*>(malloc(sizeof(Stamp) * kStamps));
  if (!buffer || g_running || g_stamps.load() || period_us < 200) return;
  struct sigaction action = {}, old;
  action.sa_sigaction = OnSignal;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  if (sigaction(kSignal, &action, &old) != 0) return;
  memset(buffer, 0, sizeof(Stamp) * kStamps);  // every page there before the first sample
  int chosen[kThreads], count = 0;
  for (int i = 0; i < kThreads; i++) {
    if (g_slots[i].state != 2) continue;
    char name[64] = "";
    pthread_getname_np(g_slots[i].thread, name, sizeof name);
    bool take = g_slot_role[i] != 0;
    for (size_t from = 0; !take && from < words.size();) {
      const size_t comma = words.find(',', from), to = comma == std::string::npos ? words.size() : comma;
      const std::string word = words.substr(from, to - from);
      take = !word.empty() && strstr(name, word.c_str()) != nullptr;
      from = to + 1;
    }
    if (take) chosen[count++] = i;
  }
  const auto ns = [] { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec; };
  unsigned cpu = 0;
  g_stamp_count = 0;
  const int64_t ns0 = ns();
  const uint64_t cycles0 = __rdtscp(&cpu);
  g_stamps.store(buffer, std::memory_order_release);
  const int64_t until = ns0 + int64_t(double(seconds) * 1e9);
  uint32_t rounds = 0;
  while (ns() < until && g_stamp_count.load(std::memory_order_relaxed) + uint32_t(count) < kStamps) {
    for (int k = 0; k < count; k++)
      if (g_slots[chosen[k]].state == 2) pthread_kill(g_slots[chosen[k]].thread, kSignal);
    usleep(useconds_t(period_us + rounds * 977 % (period_us / 2 + 1)));  // Not in step with the frames
    rounds++;
  }
  g_stamps.store(nullptr, std::memory_order_release);
  const int64_t ns1 = ns();
  const uint64_t cycles1 = __rdtscp(&cpu);
  usleep(20000);
  const uint32_t n = std::min<uint32_t>(g_stamp_count, kStamps);
  if (FILE* f = fopen("/app0/samp.bin", "w")) {
    fwrite(buffer, sizeof(Stamp), n, f);
    fclose(f);
  }
  if (FILE* f = fopen("/app0/samp.txt", "w")) {
    for (int i = 0; i < kThreads; i++) {
      char name[64] = "?";
      if (g_slots[i].state != 2) continue;
      pthread_getname_np(g_slots[i].thread, name, sizeof name);
      bool sampled = false;
      for (int k = 0; k < count; k++) sampled |= chosen[k] == i;
      fprintf(f, "thread %d %d %d %s\n", i, int(g_slot_role[i].load()), int(sampled), name);
    }
    for (const auto& k : kSystem) fprintf(f, "sym %s %llx\n", k.name, (unsigned long long)reinterpret_cast<uint64_t>(k.at));
    fprintf(f, "clock %llu %lld %llu %lld\n", (unsigned long long)cycles0, (long long)ns0, (unsigned long long)cycles1, (long long)ns1);
    fprintf(f, "samples %u rounds %u period %d threads %d\nend\n", n, rounds, period_us, count);
    fclose(f);
  }
}
