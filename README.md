# Tony Hawk's Project 8 for PS5

Play the Xbox 360 version of Project 8 on a jailbroken PS5, at 60 FPS. You bring your own disc.

![Skating](docs/skating.jpg)

| | |
|---|---|
| ![The fun park](docs/fun-park.jpg) | ![The city center](docs/city-center.jpg) |
| ![PS5 buttons in the menus](docs/ps5-buttons.jpg) | ![The one-time setup](docs/setup.jpg) |

## What it is

- **A native PS5 version.** The game is converted to PS5 code, with PS5 buttons and mod support.
- **Easy after the first start.** Your PS5 builds the game from your disc once, in about 4 minutes. After that it just opens.

## What it is not

- **Not a download of the game.** There are no game files here. You need your own copy.
- **Not an emulator.** It runs Project 8 and nothing else.
- **Not for a normal PS5.** It has to be jailbroken.

## How to get it

A ready-made app on the RecompStore is the plan. For now, you make the app once on a computer:

1. Download this project. Put your `.iso` in the `disc` folder and the [PS5 compiler](clang/README.txt) in the `clang` folder.
2. Run `./build.sh` (needs [Docker](https://docs.docker.com/get-docker/)).
3. Copy `out/PPSA99808` to `/data/homebrew/` on your PS5, and your `.iso` to `/data/project8/`.
4. Open the game. Leave the `.iso` where it is.

**[Full install steps](docs/install.md)**

Tested on one base PS5 with firmware 14.42, using the 2006 USA and Europe disc.

## More

- [Controls, mods, saves and problems](docs/guide.md)
- [What was tested](docs/testing.md)
- [How it works](docs/how-it-works.md)
- [Credits and licenses](NOTICE.md)

Built on [Project8Native](https://github.com/theokyr/Project8Native) and [ReXGlue](https://github.com/theokyr/rexglue-thp8) by theokyr.
Code under the [GPL, version 3 or later](LICENSE). Not affiliated with Activision, Sony or Microsoft.
