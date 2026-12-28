# Install

[Back to the main page](../README.md)

## What you need

- **A jailbroken PS5** that runs homebrew app folders from `/data/homebrew` (for example with ShadowMount+).
- **Your own disc as an `.iso`.** The 2006 Xbox 360 release for USA and Europe. The Japanese, Korean and demo versions do not work,
  and the app tells you if yours is a different one.
- **About 9 GB free on the PS5**: 7.8 GB for the `.iso`, which stays there, and about 1 GB for the app and its build.

## Install it

1. Download the newest `Project8-PS5-….zip` from [Releases](https://github.com/bloohunnits/project8-ps5/releases) and unzip it.
2. Copy the folder `PPSA99808` to `/data/homebrew/` on the PS5, by FTP or with [PS5Upload](https://github.com/phantomptr/ps5upload).
3. Copy your `.iso` to `/data/project8/` on the PS5. The game plays straight from it, so **leave it there**. (An `.iso` in the
   main folder of a USB drive is found too, but the drive has to stay plugged in, and that has not been tested.)
4. Start **Tony Hawk's Project 8** from the home screen or your homebrew launcher.

## First start

The setup runs once and shows how far it is:

| Step | Time on a base PS5 |
|---|---|
| Finding your disc | A few seconds. Nothing is unpacked |
| Drawing the PS5 buttons into your game's pictures | A few seconds (not timed on a PS5 yet) |
| Converting the game's program | About 1 minute 15 seconds |
| Building it for the PS5 | About 2 minutes 40 seconds |

Then the game opens by itself.

If you close the app or the power goes out, open it again: it goes on from where it was. If it says **Your disc is needed**, it is
still looking. Plug in the drive or finish the copy, and it carries on without a restart.

Something went wrong? See [Problems](guide.md#problems).
