#pragma once
#include <cstdint>
#include <string>
// Finds the player's Project 8 disc. An .iso is an Xbox file system (XDVDFS), as in tools/unpack_disc.py. GPL-3.0-or-later.
namespace disc {
std::string Sha256(const std::string& path);                        // of a file, "" if it can't be read
enum class Found { kNothing, kWrongGame, kGood };
Found Look(const std::string& iso, const std::string& want);        // is this the disc whose default.xex has the hash want?
// Makes folder stand for the disc without unpacking it: image.txt lists where each file is in the .iso (the layer's host_provider.cpp reads it), and
// default.xex is copied out last, so a folder with it is complete. "" or what went wrong.
std::string Use(const std::string& iso, const std::string& folder);
}  // namespace disc
