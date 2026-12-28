# Credits and licenses

The build downloads each project below from its own page, at the version in `tools/versions.sh`. They keep their own licenses.

| Project | Part | License |
|---|---|---|
| [theokyr/Project8Native](https://github.com/theokyr/Project8Native) | The Project 8 port this is built from. `patches/project8native.patch` | BSD 3-Clause |
| [theokyr/rexglue-thp8](https://github.com/theokyr/rexglue-thp8) | The Xbox 360 layer, from ReXGlue (Tom Clay) and Xenia (Ben Vanik and contributors). `patches/rexglue-thp8.patch` | BSD 3-Clause. Its third-party parts differ, see `licenses/rexglue-thp8-NOTICE.txt` |
| [mihawk-99/PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) | Vulkan on PS5, the link recipe and the packaging tool. `src/app_crt_trace.cpp` and `tools/link.sh` are based on it (copyright BlackBearReloaded and Mihawk-99) | GPL-3.0-or-later |
| [mihawk-99/PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa) | The graphics driver (Mesa RADV) | Mostly MIT, see its `licenses` folder |
| [mihawk-99/PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK), from [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) | PS5 SDK for homebrew. No Sony SDK file is used | GPL-3.0-or-later |
| [griches/PS5_SwitchWaker](https://github.com/griches/PS5_SwitchWaker) | SDL 3 sound, controller and video for PS5, inside `patches/rexglue-thp8.patch` | Drivers Zlib, `platform.c/.h` MIT, `sdl.patch` GPL-3.0 |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers), [VulkanMemoryAllocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | Headers | Apache-2.0 or MIT, MIT |
| [LLVM](https://github.com/llvm/llvm-project) libc++, [libiconv](https://www.gnu.org/software/libiconv/), [zlib](https://github.com/madler/zlib) | Runtime libraries | Apache-2.0 with LLVM exception, LGPL-2.1, Zlib |
| [TheAnastasis/AnaMod](https://github.com/TheAnastasis/AnaMod) | Not included. `tools/make_anamod.py` follows the steps of its patcher | MIT |

Ideas, with no code copied, came from the PS5 ports of
[Midnight Club: Los Angeles](https://github.com/holdmysocks/mcla-recomp),
[GoldenEye 007](https://github.com/hoaxxn/GoldenEye-007-PS5), whose build-from-your-own-copy setup this follows, and
[GTA IV](https://github.com/elripalda/gta4-ps5).

The PS5 changes were written with the help of an AI assistant (Claude).

Parts of these are in this project's own files:

- [MochiBuilder](https://github.com/MochiKernel/MochiBuilder), GPL-3.0, changed for this game: `src/split/game_loader*`, `src/split/game.ld`, and in `src/setup` the compiler and linker calls, `fast_heap`, `missing`, `screen` and the text part of `loading`.
- [Montserrat](https://github.com/JulietaUla/Montserrat), SIL Open Font License 1.1: `src/setup/montserrat.raw` holds its letters as pictures. See `licenses/Montserrat-OFL.txt`.

Added by whoever builds, and carried inside the built app:

- [ps5-clang](https://github.com/MochiKernel/ps5-clang), GPL-3.0, with LLVM, Clang and LLD 18 (Apache-2.0 with LLVM exception).
