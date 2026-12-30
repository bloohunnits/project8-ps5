# What was tested

[Back to the main page](../README.md)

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

**Version 0.9.1, tested 2026-12-28:** the PS5 made the button pictures itself, and they show correctly in the menus. Setup from the `.iso` took 3 minutes
53 seconds, and the game then opened by itself. A 44-second skate in Suburbia on a new career averaged 58.5 FPS, with the usual short dips on a first run. The
icon, background and home-screen song were replaced after this test.

**Version 0.9.2, tested 2026-12-30:** installed over 0.9.1 the way a player would. The new menu page was made in under 2 seconds and the game was not built again.
The same 14-second rides, second time round, everything on:

| Map | 0.9.1 | 0.9.2 |
|---|---|---|
| Suburbia | 59.8 FPS | 59.2 FPS |
| City center | 58.4 FPS | 59.7 FPS |
| Fun park | 60.0 FPS | 59.5 FPS |

The rides use the same button presses but do not follow exactly the same path. From controller to picture took about 41 ms in Suburbia and the fun park. It used to be about 70 ms.
In heavy places like the city center the game goes back to the slower way for a while, to stay smooth. The TV's own delay is not included.

**Not tested:** PS5 Pro, other firmware versions, a whole career, long sessions, online play, playing from a USB drive, and making the app on Windows, Linux or
an Intel Mac. If you try one of these, please say how it went.
