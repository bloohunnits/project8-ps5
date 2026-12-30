// From the controller to the TV: how long it takes, and ways to make it shorter. See delay.cpp.
#pragma once
#include <cstdint>
#include <string>

namespace delay {
/** Ways, added up. 0: everything as without this file. */
enum : unsigned {
  kAim = 1,    // The game's clock ticks just early enough for a frame to be finished at the TV refresh it is meant for
  kPieces = 2, // The frame goes to the graphics chip in pieces while the rest is still being prepared (a layer setting)
  kLate = 4,   // The game reads the controller as late as its own work allows
  kFresh = 8,  // The controller is asked at that moment, not up to a frame before
  kAll = 15,
};
void SetMode(unsigned mode);
unsigned Mode();
/** The view is too heavy for the short way: the normal way for a while. */
bool Eased();
/** Measure also while the mode is 0. */
void Measure(bool on);
inline constexpr int64_t kNever = INT64_MAX;

// The game's main thread: controller read, frame handed over, let go by the render thread (gives the time to sleep until, or 0).
void OnPad(int64_t now);
void OnHandOver(int64_t now);
int64_t OnLetGo(int64_t now);
// The render thread: a frame begins (after the frame lock), it asked for the main thread's frame, it asks for the swap.
void OnFrameStart(int64_t now);
void OnTake(bool fresh);
void OnSwapCall(int64_t now);
// The graphics thread carries out the swap; its picture is ready to be put on the TV; that was done.
void OnSwap();
void OnReady();
void OnPresent(int64_t now);
// The driver sends the picture to the TV; the TV refreshed and shows this one (the driver's number for it).
void OnFlip(int64_t now, int64_t picture);
void OnRefresh(int64_t now, int64_t shown);

/** When the game's next clock tick is due, 0 when it is not this file's to say (mode without kAim, no TV, not enough seen yet). */
int64_t NextTick(int64_t now);
/** The tick that NextTick gave has been handed to the game. */
void Ticked(int64_t now);
/** The game's clock ticked, whoever paced it. */
void OnBlank(int64_t now);

/** What was measured since the last call, one line; empty when nothing was. */
std::string Report();
}  // namespace delay
