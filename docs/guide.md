# Playing: controls, mods, saves and problems

[Back to the main page](../README.md)

## Controls

The game shows PS5 buttons. One thing is different from the Xbox 360:

| Press | What it does |
|---|---|
| Click the **left** half of the touchpad | The Xbox 360's Back button |

## HD settings

**Pause > Options > HD Settings.** Everything here is on from the start, except the FPS display. The game remembers your choices.

| Setting | What it does |
|---|---|
| FPS Display | Shows the speed in a corner |
| Smooth Edges | Takes the stair-steps off slanted lines |
| Sharper Picture | Brings back fine detail after the picture is enlarged for the TV |
| High Resolution | Draws at 2080x1168 instead of the Xbox 360's 1040x584 |
| Low Input Delay | The game answers the controller sooner |
| More Graphics > Contact Shading | Soft dark where things meet: corners, under ledges, under the board |
| More Graphics > Soft Shadows | Shadow edges fade instead of ending in steps |

**If it feels slow** in a heavy place, switch off High Resolution first, then Contact Shading.

**Brightness** (Options > Display Options) now starts at 6 and is remembered.

Save with **Pause > Save Game**, and wait for "Save successful" before closing the app.

## Mods

Each folder in `/data/homebrew/PPSA90608/mods/` replaces or adds game files (`mods/<name>/DATA/...`). They load in name order and
the last one wins. Put `off_` in front of a name to switch it off. Mods never need the setup to run again.

A mod with its own menus, like AnaMod, replaces the HD Settings page. The settings themselves stay on. The FPS display then switches with a click on the
right half of the touchpad.

**[AnaMod](https://github.com/TheAnastasis/AnaMod)** adds skippable cutscenes, time of day, a speedrun mode and more. Download
`anamod-data.zip` from its releases page (v1.2.1 is the one tested), then [build the app yourself](build.md) with:

```bash
./build.sh --anamod /path/to/anamod-data.zip
```

## Updating and saves

**Coming from version 0.9.0?** The app moved from `PPSA99808` to `PPSA90608`, because PICO-8 for PS5 already uses the old one. Install the new folder,
then copy `user` (your saves) and any mods from the old folder to the new one before you delete the old folder.

Close the game, then copy the new `PPSA90608` folder over the old one. **Do not delete the old folder first.** These stay on the PS5
and are yours:

| Folder in `/data/homebrew/PPSA90608` | What it is |
|---|---|
| `user` | **Your saves.** Copy it somewhere safe now and then |
| `disc` | The game's program, and a list of where each file is in your `.iso` |
| `game_code.so` | The game's program, built by your PS5 |
| `radv-shader-cache`, `cache` | Saved graphics work, so effects appear without a hitch |

After an update the setup may run once more by itself. For version 0.9.2 that takes a moment, to put the HD Settings page into the menus.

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

Online and System Link play do not work yet.

**Reporting a problem:** say which PS5 (base, Slim or Pro), your firmware, where you were in the game, and what happened. Logs are in
`/data/homebrew/PPSA90608`: `setup.txt`, `log.txt`, `errors.txt`, `output.txt` and the `logs` folder. **Never attach game files,
`game_code.so`, or anything else made from your disc.**
