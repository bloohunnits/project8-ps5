#pragma once
#include <cstdint>
#include <string>
namespace rex::ui { class IUISystem; }
namespace hud {
/** Adds the display. scale: how many times the 360's resolution the game is drawn at. */
void Add(rex::ui::IUISystem& ui, int scale);
/** Once a swap. `repeat`: the swap shows the last picture again, so it is no new frame. */
void OnFrame(unsigned width, unsigned height, bool repeat);
/** The numbers on the display, as text. Any thread. */
std::string Line();
/** Takes the 360 pad's buttons at each read. */
void OnButtons(unsigned buttons);
/** The drawing size to start with: 2 is Normal, 1 is Low. Touchpad + D-pad down switches the saved choice. */
int SavedScale();
/** The choices of the game's HD SETTINGS page. */
int SavedFilter();
bool SavedMenus();
bool SavedContact();
bool SavedSoftShadows();
/** Ray-traced bounced light, Suburbia only. Needs the map's file for the rays. */
bool SavedRays();
/** The same, as it was when the app started. */
bool SavedRaysAtStart();
/** Low input delay (delay.h). */
bool SavedDelay();
/** The HD BOARD row: 0 off, 1 new .. 4 thrashed, 5 builds up as you skate. */
int SavedBoard();
void ApplyBoard(int choice);
/** Finer pictures for the skater. Off unless chosen. */
bool SavedSkater();
extern const char* const kRaysLevel;
void OnMenu(uint8_t* base);
}  // namespace hud
