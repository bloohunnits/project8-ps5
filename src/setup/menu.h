#pragma once
#include <string>
// Makes the HD SETTINGS menu from the player's own disc: kit/menu.patch says which parts of the disc's script files to copy and what is new. GPL-3.0-or-later.
namespace menu {
/** "" when it is there, else why not. Leaves other mods that change the same files alone. */
std::string Make(const std::string& disc, const std::string& patch, const std::string& mods);
}  // namespace menu
