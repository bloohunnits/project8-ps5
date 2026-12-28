#pragma once
#include <string>
// Puts our PS5 button drawings (kit/buttons.raw, made by mods/ps5_buttons/draw.py) into copies of the player's own game files. GPL-3.0-or-later.
namespace buttons {
struct Result { int made = 0, all = 0; std::string left, bad; };   // left: files that stay as on the disc. bad: a file could not be written
Result Make(const std::string& disc, const std::string& drawings, const std::string& mod);
}  // namespace buttons
