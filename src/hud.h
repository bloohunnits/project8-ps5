#pragma once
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
}  // namespace hud
