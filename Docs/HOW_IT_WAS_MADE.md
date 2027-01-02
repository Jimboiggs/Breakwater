# How it was made

[Back to the front page](../README.md)

## Who did what

**Claude**, an AI model by [Anthropic](https://www.anthropic.com), made nearly everything here, working from requests in a chat:

- all of the C++ and the scripts that build the game
- the maps, guns, vehicles, buildings and props, and most of the textures
- the sound mixing, the menus and the pictures in them
- the story, its dialogue, and these pages

**[@Jimboiggs](https://github.com/Jimboiggs)** had the idea, chose the maps, modes and features, answered the design questions, and does everything that needs a real PC: building it, playing it, and reporting what broke or felt wrong.

Don't assume a person has checked every line. Commits made by Claude are under its name in the history, which starts on 27 December 2026.

## What the AI did and didn't use

- **No image, 3D, music or voice generators.** The models, maps and most textures come from Python and Blender scripts that Claude wrote. There is no voice acting.
- **Some things were made by people**, and used under open licences: the soldiers and their movement, some skies, six photo-scanned surfaces, the sound recordings and the typeface. They are listed in [CREDITS.md](../CREDITS.md).
- **Glevum is a real city, redrawn.** Its streets and building outlines come from OpenStreetMap. The cathedral follows a measured plan from a book of 1899. Claude looked at openly licensed photographs to get more than a hundred buildings closer to the real ones, and guessed the rest. No picture, map tile or sign from Google or anyone else is in the game.
- **Mont Tombe is Mont-Saint-Michel, redrawn.** The rock, the steps and the height of every roof come from a laser survey by the French mapping agency, and the outlines from OpenStreetMap. Claude modelled the abbey part by part to fit them. The details are as close as Claude could get from what it knows of the place, and some are bound to be wrong.
- **Names are invented,** apart from street and church names in Glevum. Mont Tombe is an old name for the real rock. Any other match with a real company, place or product is accidental.
- **The bots aren't this kind of AI.** They are ordinary game code, with sight, hearing, reaction times and aim that settles.
- The game doesn't contact any AI service while you play.

## How it was checked

Claude can't run Unreal, so everything was checked outside it first, then built and played on one PC, a laptop with an RTX 3050.

- All the C++ is compiled against the Unreal 5.9 source code, and checked for things Microsoft's compiler is fussier about.
- The models are checked against what Unreal's importer reads.
- Every map is checked with the same walking rules the bots use: every spawn point, every open building and every vehicle can be reached.
- The vehicles' handling and the bots' driving were tested on their own. On the four maps tried, between three quarters and nearly all of the trips got where they were going. A bot that gets stuck gets out and walks.
- Climbing was tried at every wall of every map with the game's own code. Nowhere you can climb to leaves you stuck.
- Every parked vehicle was checked for room around it and a way out.
- Every place in the story was checked too: you can get there, and there is room for everyone who turns up.
- Playing between PCs: the code that smooths out other players' movement, and vehicles changing drivers, was tested on its own with made-up connections, from the same room to bad Wi-Fi. Basic matches with guns have been played that way. Everything added since has only been compiled: equipment, killstreaks, vehicles and the other modes between PCs.
- Night and rain, survival, hardpoint, search and destroy, infected, passengers, pings, the kill cam, the revolver, the rocket launcher and the throwing knife have not been played by anybody yet, alone or together.
- Building the content ends with about 600 checks inside Unreal, saved as `SetupReport.txt`.

Frame rates have been measured on one laptop with an RTX 3050, on Terminal 4 and Sable Point, using the test under Options > Graphics. The graphics card was what held it back every time. The numbers are on [the front page](../README.md#what-state-its-in). Privolye was then found to be far slower than the rest, with freezes. The detailed test showed why: bounced light was being worked out for over a thousand background trees, which took more than half of each frame. They are now left out of it, which took Medium from 42 frames a second to 98 and ended the freezes. The game itself also paused when bots looked for driving routes that didn't exist, and when it picked where to respawn somebody. Both are now much quicker, but pauses of about 0.04 seconds remain. Their cause isn't known yet. Run from `3_Play.bat`, the test now also saves `Saved\SlowFrames.csv`, which says what each frame was spent on. The other maps haven't been measured.

## The pictures

The pictures on the front page, in the menu and on the full-screen map are renders of the game's own models, made in Blender. They aren't screenshots.
