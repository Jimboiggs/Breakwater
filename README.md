# Breakwater

A first person shooter against bots, for Unreal Engine 5.9. Everyone comes back about three seconds after dying.

**Modes**, picked in the main menu:
- **Free for all.** You against 7 bots, first to 30 kills, or the most kills after ten minutes.
- **Team deathmatch.** Four against four, first team to 50. You are with the Wardens in olive, the Raiders wear black. Team mates cannot hurt each other.

**Maps**, picked in the main menu:
- **Terminal 4.** A container yard. Close, lots of corners.
- **Saltwell.** A small desert town with houses you can walk through, and seven quad bikes to ride. Bigger, with longer views.

## Already set up? Getting an update

Run `git pull` in the Breakwater folder, then `1_BuildGame.bat`, `2_BuildContent.bat` and `3_Play.bat` again, in that order.

## Setting it up

You only do this once. Most of it is waiting for downloads.

**1. Unreal Engine 5.9**
- Install the Epic Games Launcher from <https://www.unrealengine.com/download>. If you already have it, let it update first: versions before 0.132.0 install 5.9 incompletely.
- In the launcher: Unreal Engine > Library > + > 5.9 > Install. Under Options, untick everything except Core Components to save space.

**2. Visual Studio (free Community edition)**
- Install it from <https://visualstudio.microsoft.com/downloads/>.
- Open the Visual Studio Installer, choose More > Import configuration, and pick `Tools\VisualStudio2026.vsconfig` (or `VisualStudio2022.vsconfig` if you have 2022). This selects the exact compiler Unreal 5.9 wants.

**3. Graphics driver**
- Update your NVIDIA driver. Ray tracing in this version of Unreal is fussy about old ones.

**4. The game**
- Unzip to a short path such as `C:\Games\Breakwater`. Avoid OneDrive folders: long paths and syncing both cause build errors.
- Optional: run `Optional_GetScans.bat` for photo-scanned concrete and rust from Poly Haven.
- Run `1_BuildGame.bat` (compiles the code).
- Run `2_BuildContent.bat` (imports the art and builds both maps). It ends with a list of PASS and FAIL lines, saved as `SetupReport.txt`.
- Run `3_Play.bat`. The first start is slow because Unreal compiles shaders. Later starts are quick.

If anything stops or shows FAIL, send the file it names back in the chat.

## Controls

| | Keyboard and mouse | Controller |
|---|---|---|
| Move / look | W A S D / mouse | Left stick / right stick |
| Fire / aim | Left / right mouse | RT / LT |
| Reload | R | X |
| Swap weapon | Q, wheel, 1 2 3 | Y |
| Sprint | Left Shift (hold) | Click left stick |
| Crouch, or slide from a sprint | C or Left Ctrl | B |
| Jump | Space | A |
| Get on or off a quad bike | F | D-pad up |
| Scoreboard | Tab (hold) | View (hold) |
| Pause | Esc or P | Menu |

On a quad bike:

| | Keyboard and mouse | Controller |
|---|---|---|
| Accelerate / brake and reverse | W / S | RT / LT |
| Steer | A D | Left stick |
| Handbrake, for sliding round corners | Space | A |
| Look around | Mouse | Right stick |
| Get off | F or C | D-pad up or B |

You can switch between the two at any moment. Any controller Windows sees as an Xbox pad works. PlayStation pads work through Steam or DS4Windows.

## Quad bikes

They wait around Saltwell. Walk up to one and press F. You cannot shoot while riding, but anyone you hit at speed dies and it counts as your kill. Slow bumps only push people. You are easy to hit on one, and hitting a wall costs you most of your speed. A bike left alone for a while goes back to where it started.

Bots do not ride them. They run clear when one comes at them, and they shoot the rider.

## If it runs slowly

Plug the laptop in and set Windows to its best performance mode first. Then in Settings, in this order:

1. Render resolution: 58% down to 50%.
2. Opponents (main menu): fewer bots.
3. Ray tracing: Off. Shadows, bounce light and reflections get simpler.

Turn on "Show frame rate" to see the effect of each.

## Changing things

- **Map, mode, bots, team size, score limit, difficulty, weapon:** main menu.
- **Weapon damage, recoil, fire rate, bot skill, respawn time:** `Source\Breakwater\BWTypes.cpp` and `BWTypes.h`. Run `1_BuildGame.bat` afterwards.
- **Quad bike speed and grip:** `Source\Breakwater\BWQuadMotion.h`. Run `1_BuildGame.bat` afterwards.
- **The maps:** double-click `Breakwater.uproject`, open one from `Content\Maps` and move things around. Bots work out new routes by themselves at the start of each match. Running `2_BuildContent.bat` again puts the original maps back, so copy yours first.
- **A standalone .exe:** `Optional_MakeExe.bat`.

## What has been tested

All the C++ compiles against the Unreal 5.9 source code, the material code compiles, and the models were checked against what Unreal's importer reads. The desert town was checked with the same walking rules the bots use: every spawn point, building and quad bike can be reached. The bike's handling was tested on its own, outside the engine. The map pictures in the menu are renders of the models, not screenshots of the game. None of it has been run inside Unreal yet, and frame rate on an RTX 3050 laptop has not been measured. Expect the first run to turn up something to fix.
