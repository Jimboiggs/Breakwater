# Breakwater

A free-for-all shooter in a container terminal, for Unreal Engine 5.9. You against 7 bots, first to 30 kills, or the most kills after ten minutes. Everyone comes back about three seconds after dying.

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
- Run `2_BuildContent.bat` (imports the art and builds the map). It ends with a list of PASS and FAIL lines, saved as `SetupReport.txt`.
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
| Scoreboard | Tab (hold) | View (hold) |
| Pause | Esc or P | Menu |

You can switch between the two at any moment. Any controller Windows sees as an Xbox pad works. PlayStation pads work through Steam or DS4Windows.

## If it runs slowly

Plug the laptop in and set Windows to its best performance mode first. Then in Settings, in this order:

1. Render resolution: 58% down to 50%.
2. Opponents (main menu): fewer bots.
3. Ray tracing: Off. Shadows, bounce light and reflections get simpler.

Turn on "Show frame rate" to see the effect of each.

## Changing things

- **Bots, score limit, difficulty, weapon:** main menu.
- **Weapon damage, recoil, fire rate, bot skill, respawn time:** `Source\Breakwater\BWTypes.cpp` and `BWTypes.h`. Run `1_BuildGame.bat` afterwards.
- **The map:** double-click `Breakwater.uproject` and move things around. Bots work out new routes by themselves at the start of each match. Running `2_BuildContent.bat` again puts the original map back, so copy yours first.
- **A standalone .exe:** `Optional_MakeExe.bat`.

## What has been tested

All the C++ compiles against the Unreal 5.9 source code, the material code compiles, and the models were checked against what Unreal's importer reads. None of it has been run inside Unreal yet, and frame rate on an RTX 3050 laptop has not been measured. Expect the first run to turn up something to fix.
