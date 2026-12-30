// Tests only: loads any of the game's maps the way the Free Skate menu does. After cheat_zone in Project8Native (BSD-3, dev_cheats.h).
#include <cctype>
#include <cstdint>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>

#include <atomic>
#include <chrono>

#include <rex/logging/logger.h>

#include "thps_p8_pch.h"

extern "C" REX_FUNC(sub_82211B90);  // Parameter list: construct
extern "C" REX_FUNC(sub_82213B18);  // destroy
extern "C" REX_FUNC(sub_82214A50);  // add a name
extern "C" REX_FUNC(sub_82210860);  // Queue a script

namespace {
uint32_t Name(const std::string& text) {
  uint32_t crc = 0xFFFFFFFFu;
  for (char ch : text) {
    crc ^= uint8_t(std::tolower(uint8_t(ch)));
    for (int i = 0; i < 8; i++) crc = crc & 1 ? 0xEDB88320u ^ (crc >> 1) : crc >> 1;
  }
  return crc;
}
}  // namespace

/** On one of the game's own threads. Not for the map that is already loaded: that gets stuck behind the loading screen about every
 *  second time, with or without the fixes in guest_jobs.cpp; the game's menus always load another map in between. */
void p8_load_zone(const std::string& zone, PPCContext& caller, uint8_t* base) {
  auto context = std::make_unique<PPCContext>(caller);
  PPCContext& ctx = *context;
  ctx.r1.u32 -= 512;
  const uint32_t list = ctx.r1.u32 + 256;
  std::memset(base + list, 0, 16);
  const auto call = [&](PPCFunc* f, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    ctx.r3.u64 = a; ctx.r4.u64 = b; ctx.r5.u64 = c;
    ctx.r6.u64 = ctx.r7.u64 = ctx.r8.u64 = ctx.r9.u64 = ctx.r10.u64 = 0;
    std::memset(base + ctx.r1.u32 + 80, 0, 32);  // Arguments past the eighth
    f(ctx, base);
  };
  constexpr uint32_t kLevel = 0x651533EC, kNotFromMenu = 0x856E853E;
  call(sub_82211B90, list);
  call(sub_82214A50, list, kLevel, Name("load_z_" + zone));
  call(sub_82214A50, list, kNotFromMenu, kNotFromMenu);
  call(sub_82210860, Name("level_select_change_level"), list);
  call(sub_82213B18, list);
  call(sub_82210860, Name("ui_mainmenu_skip_movie"));
}

/** Tests only: runs one of the game's scripts by name. The words after it are pairs of a parameter's name and a name for its value. */
void p8_run_script(const std::string& words, PPCContext& caller, uint8_t* base) {
  auto context = std::make_unique<PPCContext>(caller);
  PPCContext& ctx = *context;
  ctx.r1.u32 -= 512;
  const uint32_t list = ctx.r1.u32 + 256;
  std::memset(base + list, 0, 16);
  const auto call = [&](PPCFunc* f, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    ctx.r3.u64 = a; ctx.r4.u64 = b; ctx.r5.u64 = c;
    ctx.r6.u64 = ctx.r7.u64 = ctx.r8.u64 = ctx.r9.u64 = ctx.r10.u64 = 0;
    std::memset(base + ctx.r1.u32 + 80, 0, 32);
    f(ctx, base);
  };
  std::istringstream in(words);
  std::string script, key, value;
  in >> script;
  call(sub_82211B90, list);
  while (in >> key >> value) call(sub_82214A50, list, key == "-" ? 0 : Name(key), Name(value));
  call(sub_82210860, Name(script), list);
  call(sub_82213B18, list);
}

// The loading screen's show and hide, noted in the log. Its byte at 0x82778F98 is 1 while it is up.
namespace {
std::atomic<uint32_t> g_steps{0}, g_gate{0};
std::atomic<int64_t> g_loading_since{0};  // steady clock, ms; 0 while it is hidden
int64_t Ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace
extern "C" REX_FUNC(__imp__sub_82304420);
extern "C" REX_FUNC(sub_82304420) {
  REXLOG_INFO("loading screen: show, from {:08X}", uint32_t(ctx.lr));
  __imp__sub_82304420(ctx, base);
  g_loading_since = Ms();
}
extern "C" REX_FUNC(__imp__sub_823044B8);
extern "C" REX_FUNC(sub_823044B8) {
  // The game's scripts also call this every frame with nothing up.
  g_steps.fetch_add(1, std::memory_order_relaxed);
  g_gate.store(REX_LOAD_U32(0x827F0000), std::memory_order_relaxed);
  if (const int64_t since = g_loading_since.exchange(0)) REXLOG_INFO("loading screen: hide after {} ms", Ms() - since);
  __imp__sub_823044B8(ctx, base);
}
/** The loading screen is up. */
bool p8_loading() { return g_loading_since.load(std::memory_order_relaxed) != 0; }
/** For the black box: how many steps the game's scripts have run, and the game's render gate (0x827F0000, 0 when it draws nothing). */
void p8_game_steps(uint32_t& steps, uint32_t& gate) { steps = g_steps.load(std::memory_order_relaxed); gate = g_gate.load(std::memory_order_relaxed); }
