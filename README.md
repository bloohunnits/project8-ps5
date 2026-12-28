# Tony Hawk's Project 8 for PS5

A PS5 homebrew port of the Xbox 360 version of Tony Hawk's Project 8. It is a recompilation, not an emulator: the game's own
program is converted to PS5 code and runs natively at 60 FPS, drawn at 2080x1168 and scaled to 4K.

You bring your own disc. The first time you open the app, **your PS5 converts and builds the game by itself in about 4 minutes**.
After that it goes straight to the game.

> **You need a jailbroken PS5 and your own copy of the game. No game files are included, and none may be asked for or shared here.**

![The one-time setup on the PS5](docs/setup.jpg)

| | |
|---|---|
| ![Skating](docs/skating.jpg) | ![The fun park](docs/fun-park.jpg) |
| ![The city center](docs/city-center.jpg) | ![PS5 buttons in the menus](docs/ps5-buttons.jpg) |

**Contents:** [Tested on](#tested-on) · [What you need](#what-you-need) · [Make the app](#1-make-the-app) ·
[Install it](#2-install-it-on-the-ps5) · [First start](#3-first-start) · [Controls](#controls) · [Mods](#mods) ·
[Updating and saves](#updating-and-saves) · [Problems](#problems) · [How it works](#how-it-works) · [Legal](#legal)

## Tested on

| | |
|---|---|
| Console | **Base PS5** (not a PS5 Pro), one console |
| Firmware | **14.42** |
| Game | Xbox 360, 2006, USA and Europe release (title `415607DD`, media `2CB96AE4`) |
| Date | December 2026 |
| Speed | 60 FPS in a 44-second skate through Suburbia, slowest frame 17.9 ms |
| Built on | A Mac with Apple Silicon |

Played or stood in: career start, free skate, menus, saving and loading at the start of a career, Suburbia, the city center, the
school, the fun park and the slums.

**Playing from the `.iso`, tested 2026-12-28:** from a PS5 with only the `.iso` to the game took under 4 minutes. A new career and two 44-second
skates held 60 FPS, apart from short dips while the game made new shaders for the first time. After moving the `.iso`, the app found it
again in about a second without building anything.

**Not tested:** PS5 Pro, other firmware versions, a whole career, long sessions, online play, and making the app on Windows, Linux or
an Intel Mac. If you try one of these, please say how it went.

## What you need

- **A jailbroken PS5** that runs homebrew app folders from `/data/homebrew` (for example with ShadowMount+).
- **Your own disc as an `.iso`.** The 2006 Xbox 360 release for USA and Europe. The Japanese, Korean and demo versions do not work,
  and the app tells you if yours is a different one.
- **About 9 GB free on the PS5**: 7.8 GB for the `.iso`, which stays there, and about 1 GB for the app and its build.
- **A computer with [Docker](https://docs.docker.com/get-docker/)**, at least 8 GB of memory for Docker, and about 25 GB free. On
  Windows, run the commands inside WSL.

## 1. Make the app

There is no ready-made download yet, so for now you make the app once on a computer.

1. Download this project (green **Code** button, then **Download ZIP**, or `git clone`).
2. Put your `.iso` in the `disc` folder.
3. Put `ps5-clang.zip` in the `clang` folder. This is the compiler your PS5 will use. [clang/README.txt](clang/README.txt) says where to
   get it.
4. Run:

```bash
./build.sh
```

The first run downloads the public sources and compiles everything, which takes a while. If it stops, run it again: finished steps
are kept, and later builds take a minute or so.

The result is `out/PPSA99808`, about 170 MB. It has no game program in it, but the PS5 button pictures are redrawn from your
disc's files, so keep the folder to yourself.

**Your own look (optional).** Put these in `sce_sys` before building: `icon.png` (square, the home screen icon) and
`background.png` (1920x1080, the picture behind the setup).

## 2. Install it on the PS5

1. Copy the folder `PPSA99808` to `/data/homebrew/` on the PS5, by FTP or with [PS5Upload](https://github.com/phantomptr/ps5upload).
2. Copy your `.iso` to `/data/project8/` on the PS5. The game plays straight from it, so **leave it there**. (An `.iso` in the
   main folder of a USB drive is found too, but the drive has to stay plugged in, and that has not been tested.)
3. Start **Tony Hawk's Project 8** from the home screen or your homebrew launcher.

## 3. First start

The setup runs once and shows how far it is:

| Step | Time on a base PS5 |
|---|---|
| Finding your disc | A few seconds. Nothing is unpacked |
| Converting the game's program | About 1 minute 15 seconds |
| Building it for the PS5 | About 2 minutes 40 seconds |

Then the game opens by itself.

If you close the app or the power goes out, open it again: it goes on from where it was. If it says **Your disc is needed**, it is
still looking. Plug in the drive or finish the copy, and it carries on without a restart.

## Controls

The game shows PS5 buttons. Two things are different from the Xbox 360:

| Press | What it does |
|---|---|
| Click the **left** half of the touchpad | The Xbox 360's Back button |
| Click the **right** half of the touchpad | Shows or hides the speed display. It remembers your choice |

Holding the touchpad's left half and pressing D-pad up also switches the speed display.

Save with **Pause > Save Game**, and wait for "Save successful" before closing the app.

## Mods

Each folder in `/data/homebrew/PPSA99808/mods/` replaces or adds game files (`mods/<name>/DATA/...`). They load in name order and
the last one wins. Put `off_` in front of a name to switch it off. Mods never need the setup to run again.

**[AnaMod](https://github.com/TheAnastasis/AnaMod)** adds skippable cutscenes, time of day, a speedrun mode and more. Download
`anamod-data.zip` from its releases page (v1.2.1 is the one tested), then build with:

```bash
./build.sh --anamod /path/to/anamod-data.zip
```

## Updating and saves

Close the game, then copy the new `PPSA99808` folder over the old one. **Do not delete the old folder first.** These stay on the PS5
and are yours:

| Folder in `/data/homebrew/PPSA99808` | What it is |
|---|---|
| `user` | **Your saves.** Copy it somewhere safe now and then |
| `disc` | The game's program, and a list of where each file is in your `.iso` |
| `game_code.so` | The game's program, built by your PS5 |
| `radv-shader-cache`, `cache` | Saved graphics work, so effects appear without a hitch |

If an update changes how the game's program is built, the setup runs once more by itself.

## Problems

| What you see | What to do |
|---|---|
| "That is not the version of Project 8 this app needs" | Your disc is another release. Only the 2006 USA and Europe one works |
| "Your disc is needed" does not go away | Check that the file ends in `.iso`, is fully copied, and is in `/data/project8/` or the main folder of the USB drive |
| "There may be too little free space" | Free about 1 GB, then open the app again |
| It asks for your disc again | The `.iso` was moved or deleted. Put it back in `/data/project8/`. The game is not built again |
| The setup stops with another message | Open it again. If it stops at the same place, send `setup.txt` (see below) |
| Short dips | Expected in the heaviest views, and the first time an effect appears |
| The app does not open at all after rest mode | Sign in to a profile on the PS5 first |

Online play is not supported.

**Reporting a problem:** say which PS5 (base, Slim or Pro), your firmware, where you were in the game, and what happened. Logs are in
`/data/homebrew/PPSA99808`: `setup.txt`, `log.txt`, `errors.txt`, `output.txt` and the `logs` folder. **Never attach game files,
`game_code.so`, or anything else made from your disc.**

## How it works

- `eboot.bin` is the Xbox 360 layer: graphics, sound, controller, files and memory for the PS5. It holds none of the game's code.
- The game reads its files straight from your `.iso`. (Unpacking its 5,100 files took over 20 minutes on the PS5, so the app doesn't.)
- `setup.bin` holds the converter and a full C++ compiler (LLVM 18). On the first start it checks your disc, turns the game's
  program into 117 pieces of C++, compiles them on 12 threads, and joins them into `game_code.so`.
- Later starts load `game_code.so` and play. If it is missing or from another version, `eboot.bin` starts the setup.
- Graphics go through Vulkan on the PS5's own graphics chip, with the open source Mesa driver.

| Folder | What is in it |
|---|---|
| `src` | The PS5 side of the port: start-up, speed display, timing, faster loading |
| `src/split` | Loads `game_code.so` and connects it to the app |
| `src/setup` | The setup program: disc finder, loading screen, converter, compiler |
| `patches` | Changes to Project8Native and to the Xbox 360 layer |
| `mods/ps5_buttons` | Redraws the button pictures from your disc's files |
| `tools` | The build steps. `tools/versions.sh` fixes the version of every outside source |

## Credits

This stands on [Project8Native](https://github.com/theokyr/Project8Native) by theokyr (use that one for PC, Mac or Steam Deck),
[ReXGlue](https://github.com/theokyr/rexglue-thp8) and Xenia, [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) and its Mesa
driver, the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk), and [MochiBuilder](https://github.com/MochiKernel/MochiBuilder)
and [ps5-clang](https://github.com/MochiKernel/ps5-clang), which showed that a PS5 can compile a game by itself. The full list, with
licenses, is in [NOTICE.md](NOTICE.md).

## Legal

This project has no game files and no code made from the game. Your computer and your PS5 make those from your disc, only for you.
Do not share `out/`, `game_code.so`, or anything else made from your disc.

The code here is under the [GPL, version 3 or later](LICENSE), because the PS5 graphics driver project, the SDK and the compiler
parts it uses are. The patches to BSD-licensed projects stay available under those projects' own licenses.

Tony Hawk's Project 8 is a trademark of Activision. PlayStation is a trademark of Sony. Xbox is a trademark of Microsoft. The
pictures above show the game running and belong to its owners. This project is not affiliated with or endorsed by any of them.
