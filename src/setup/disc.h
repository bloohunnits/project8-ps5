#pragma once
#include <cstdint>
#include <string>
#include <vector>
// Finds the player's Project 8 disc. An .iso is an Xbox file system (XDVDFS), as in tools/unpack_disc.py. GPL-3.0-or-later.
namespace disc {
std::string Sha256(const std::string& path);                        // of a file, "" if it can't be read
enum class Found { kNothing, kWrongGame, kGood };
Found Look(const std::string& iso, const std::string& want);        // is this the disc whose default.xex has the hash want?
// Makes folder stand for the disc without unpacking it: image.txt lists where each file is in the .iso (the layer's host_provider.cpp reads it), and
// default.xex is copied out last, so a folder with it is complete. "" or what went wrong.
std::string Use(const std::string& iso, const std::string& folder);
// A file of the disc, from the folder itself or from the .iso its image.txt names. Upper or lower case does not matter in the .iso.
bool Read(const std::string& folder, const std::string& name, std::vector<uint8_t>& to);
}  // namespace disc
