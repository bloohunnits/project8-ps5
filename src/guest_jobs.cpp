// The game's job system on this layer, handled as the public Project 8 port handles it (Project8Native, BSD-3:
// src/build/src/title_replacement_hooks.cpp there, guest_job_wake_one, guest_job_wait_block and guest_async_poll_block_ms).
//
// The main thread hands work to four job threads many times a frame and waits for it. Each hand-over pulses the job threads' event with the
// queue's lock held, and this layer's pulse is: signal, yield, sleep 10 microseconds, reset. On the PS5 that sleep is far longer than 10
// microseconds, so the main thread slept through about 3 ms of every frame it built, holding the lock the woken job threads needed. At the
// city center that made the main thread's frame a little longer than one refresh of the TV, and the render thread, finding no new frame,
// showed the old picture again: about 36 new pictures a second under a counter that said 60.
//
// Switched by bits of p8_timing (guest_timing.cpp), so each can be compared in one run of the game.
#include "thps_p8_pch.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

extern std::atomic<uint32_t> p8_timing;
void ThpsP8JobDrainTerminationSafePoint();
void p8_sample_role(int role);
// The game's own: poll the file requests, wait on a handle (milliseconds), end the thread.
extern "C" REX_FUNC(sub_823A3228);
extern "C" REX_FUNC(sub_823A9DE8);
extern "C" REX_FUNC(sub_823AA258);

namespace {
constexpr uint32_t kWakeOne = 256;    // a hand-over wakes one job thread through a count, with no sleep
constexpr uint32_t kWaitBlock = 512;  // a wait for a job spins briefly, then sleeps until a job thread has finished something
constexpr uint32_t kPollBlock = 1024; // the file poller waits 2 ms when it has nothing to do instead of spinning
constexpr uint32_t kPool = 0x82731F38u, kStop = 0x8273203Cu, kJobEvent = 0x82732038u;

/** Inside a wait: leaves the thread when the layer wants it to stop, as the layer's own calls do. */
void SafePoint(PPCContext& ctx) {
  if (ctx.stop_requested && ctx.stop_requested->load(std::memory_order_acquire)) throw rex::ThreadStop{};
  ThpsP8JobDrainTerminationSafePoint();
}

bool On(uint32_t bit) { return p8_timing.load(std::memory_order_relaxed) & bit; }

// Hand-overs not yet taken by a job thread, at most as many as there are job threads.
class JobWake {
 public:
  void Post() {
    {
      std::lock_guard lock(mutex_);
      if (count_ >= 4) return;
      ++count_;
    }
    ready_.notify_one();
  }
  /** False when the time ran out. */
  bool Wait(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    if (!ready_.wait_for(lock, timeout, [&] { return count_ != 0; })) return false;
    --count_;
    return true;
  }

 private:
  std::mutex mutex_;
  std::condition_variable ready_;
  uint32_t count_ = 0;
};

// Threads asleep in a wait for a job. A job thread lowers a job's busy count with the queue's lock held and then leaves the lock, so
// that leave is the moment a waited job can be done. No lost wake: the waiter is counted before its last test, the job thread reads
// the count after its change (one of the two sees the other), and a waiter between its test and its sleep holds the mutex the waker takes.
class JobDone {
 public:
  void Notify() {
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (waiters_.load(std::memory_order_relaxed) == 0) return;
    { std::lock_guard lock(mutex_); }
    wake_.notify_all();
  }
  /** One sleep, unless `done` already holds once the waiter is counted. False when the time ran out. */
  template <typename Done>
  bool Wait(const Done& done, std::chrono::microseconds timeout) {
    std::unique_lock lock(mutex_);
    waiters_.fetch_add(1, std::memory_order_seq_cst);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    bool woken = true;
    if (!done()) woken = wake_.wait_for(lock, timeout) == std::cv_status::no_timeout;
    waiters_.fetch_sub(1, std::memory_order_relaxed);
    return woken;
  }

 private:
  std::mutex mutex_;
  std::condition_variable wake_;
  std::atomic<uint32_t> waiters_{0};
};

JobWake& Wake() { static auto* const wake = new JobWake(); return *wake; }
JobDone& Done() { static auto* const done = new JobDone(); return *done; }

// For tests: hand-overs; job threads' waits and those that ran out of time; waits for a job that slept, their sleeps, and those that ran out.
std::atomic<uint64_t> g_counts[6];
thread_local bool t_render_thread = false;
}  // namespace

uint64_t p8_job_count(int which) { return g_counts[which].exchange(0, std::memory_order_relaxed); }
/** Called on the game's render thread: its waits for jobs keep the game's own spin, as in the public port. */
void p8_mark_render_thread() { t_render_thread = true; }

// A hand-over (the game's: a pulse of the job threads' event, with the queue's lock held).
extern "C" REX_FUNC(__imp__sub_821E6590);
extern "C" REX_FUNC(sub_821E6590) {
  if (!On(kWakeOne)) return __imp__sub_821E6590(ctx, base);
  g_counts[0].fetch_add(1, std::memory_order_relaxed);
  Wake().Post();
  ctx.r3.u64 = 1;  // what the game's pulse answers when it worked
}

// A job thread with nothing to do (the game's: while the queue is empty and the stop byte is clear, wait 5 ms on the event). The 5 ms
// loop, the queue test and the stop byte are the game's.
// Our loop runs with the bit off too, waiting on the event as the game does, so a switch during a test reaches threads already in it.
extern "C" REX_FUNC(sub_821E63F0) {
  using namespace std::chrono_literals;
  p8_sample_role(3);
  while (REX_LOAD_U32(kPool + 24) == REX_LOAD_U32(kPool + 4)) {
    if (REX_LOAD_U8(kStop) != 0) break;
    if (On(kWakeOne)) {
      g_counts[1].fetch_add(1, std::memory_order_relaxed);
      if (!Wake().Wait(5ms)) g_counts[2].fetch_add(1, std::memory_order_relaxed);
    } else {
      ctx.r3.u64 = REX_LOAD_U32(kJobEvent);
      ctx.r4.u64 = 5;
      sub_823A9DE8(ctx, base);
    }
    SafePoint(ctx);
  }
  std::atomic_thread_fence(std::memory_order_seq_cst);
  ctx.r3.u64 = REX_LOAD_U8(kStop) == 0 ? 1 : 0;
}

// Setting the job threads' event (the game does it to end them) wakes those that wait on the count.
extern "C" REX_FUNC(__imp__sub_823A9E28);
extern "C" REX_FUNC(sub_823A9E28) {
  const uint32_t event = ctx.r3.u32;
  __imp__sub_823A9E28(ctx, base);
  if (event != 0 && event == REX_LOAD_U32(kJobEvent) && On(kWakeOne))
    for (int i = 0; i < 4; ++i) Wake().Post();
}

// The render thread's frame end: marks the thread, as the public port does.
extern "C" REX_FUNC(__imp__sub_8234E200);
extern "C" REX_FUNC(sub_8234E200) {
  t_render_thread = true;
  __imp__sub_8234E200(ctx, base);
}

// A wait for one job (the game's: spin until the job's busy count is 0). The same test, spun for 20 microseconds, then one sleep a pass
// until a job thread leaves the queue's lock or 1 ms passes. The wait for all jobs (-1) and the render thread keep the game's spin.
extern "C" REX_FUNC(__imp__sub_821E6928);
extern "C" REX_FUNC(sub_821E6928) {
  if (!On(kWaitBlock) || ctx.r3.s32 == -1 || t_render_thread) return __imp__sub_821E6928(ctx, base);
  ctx.r10.u64 = REX_LOAD_U32(kPool + 24);
  ctx.r9.u64 = REX_LOAD_U32(kPool + 8);
  ctx.r8.u64 = REX_LOAD_U32(kPool + 4);
  const uint32_t busy = ctx.r9.u32 + (ctx.r3.u32 << 5);
  const auto done = [&] { return REX_LOAD_U32(busy) == 0; };
  const auto spin_end = std::chrono::steady_clock::now() + std::chrono::microseconds(20);
  bool finished = false;
  for (uint32_t pass = 0; !finished; ++pass) {
    finished = done();
    SafePoint(ctx);
    if (!finished && (pass & 63) == 63 && std::chrono::steady_clock::now() >= spin_end) break;
  }
  if (!finished) {
    g_counts[3].fetch_add(1, std::memory_order_relaxed);
    while (!finished) {
      g_counts[4].fetch_add(1, std::memory_order_relaxed);
      if (!Done().Wait(done, std::chrono::microseconds(1000))) g_counts[5].fetch_add(1, std::memory_order_relaxed);
      finished = done();
      SafePoint(ctx);
    }
  }
  std::atomic_thread_fence(std::memory_order_acquire);  // the job's results, after its busy count reads 0
  // The registers as the game's loop leaves them.
  ctx.r11.u64 = 1;
  ctx.cr6.Compare<u32>(1u, 0u, ctx.xer);
}

// A job thread leaves the queue's lock: after it took jobs, and after it finished them.
extern "C" REX_FUNC(__imp__sub_821E5880);
extern "C" REX_FUNC(sub_821E5880) {
  __imp__sub_821E5880(ctx, base);
  if (On(kWaitBlock)) Done().Notify();
}

// The file poller's thread (the game's: poll the request queue, test the stop event with no wait, for ever: a processor kept busy).
// After a poll that found the queue empty the stop event is waited on for 2 ms. A request made meanwhile is seen that much later.
extern "C" REX_FUNC(__imp__sub_823A4700);
extern "C" REX_FUNC(sub_823A4700) {
  p8_sample_role(4);
  for (;;) {
    const uint32_t manager = REX_LOAD_U32(0x82974C54u);
    ctx.r3.u64 = manager;
    sub_823A3228(ctx, base);
    bool empty = false;
    if (On(kPollBlock) && manager != 0) {
      const uint32_t queue = REX_LOAD_U32(manager + 560);
      empty = queue != 0 && REX_LOAD_U32(queue + 12) == 0;
    }
    ctx.r3.u64 = REX_LOAD_U32(0x826E6CFCu);
    ctx.r4.u64 = empty ? 2 : 0;
    sub_823A9DE8(ctx, base);
    if (ctx.r3.u32 == 0) break;  // the stop event is set
  }
  sub_823AA258(ctx, base);  // the thread's end
}
