# How it works

[Back to the main page](../README.md)

- `eboot.bin` is the Xbox 360 layer: graphics, sound, controller, files and memory for the PS5. It holds none of the game's code.
- The game reads its files straight from your `.iso`. (Unpacking its 5,100 files took over 20 minutes on the PS5, so the app doesn't.)
- `setup.bin` holds the converter and a full C++ compiler (LLVM 18). On the first start it checks your disc, puts the PS5 buttons into copies of 15 picture files, adds the HD Settings page to a copy of the game's menus, turns the game's
  program into 117 pieces of C++, compiles them on 12 threads, and joins them into `game_code.so`.
- Later starts load `game_code.so` and play. If it is missing or from another version, `eboot.bin` starts the setup.
- Graphics go through Vulkan on the PS5's own graphics chip, with the open source Mesa driver.

| Folder | What is in it |
|---|---|
| `src` | The PS5 side of the port: start-up, speed display, timing, faster loading |
| `src/split` | Loads `game_code.so` and connects it to the app |
| `src/setup` | The setup program: disc finder, loading screen, converter, compiler |
| `patches` | Changes to Project8Native and to the Xbox 360 layer |
| `mods/ps5_buttons` | Draws the PS5 button pictures |
| `mods/hd_menu` | What is new in the menus. It says which parts of your disc's own menu file to copy and what goes between them |
| `tools` | The build steps. `tools/versions.sh` fixes the version of every outside source |
