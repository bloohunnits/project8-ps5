# Install

[Back to the main page](../README.md)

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
3. Put `ps5-clang.zip` in the `clang` folder. This is the compiler your PS5 will use. [clang/README.txt](../clang/README.txt) says where to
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

Something went wrong? See [Problems](guide.md#problems).
