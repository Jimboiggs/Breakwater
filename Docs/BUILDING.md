# Building Breakwater

[Back to the front page](../README.md)

You need Windows, tens of gigabytes free for Unreal and Visual Studio, and a graphics card that supports DirectX 12 with Shader Model 6.6 ([which ones](PLAYING.md#will-it-run-on-my-pc)). You only do this once, and most of it is waiting for downloads.

### 1. Unreal Engine 5.9
- Install the Epic Games Launcher from <https://www.unrealengine.com/download>. If you already have it, let it update first: versions before 0.132.0 install 5.9 incompletely.
- In the launcher: Unreal Engine > Library > + > 5.9 > Install. Under Options, untick everything except Core Components to save space.

### 2. Visual Studio (free Community edition)
- Install it from <https://visualstudio.microsoft.com/downloads/>.
- Open the Visual Studio Installer, choose More > Import configuration, and pick `Tools\VisualStudio2026.vsconfig` (or `VisualStudio2022.vsconfig` if you have 2022). This selects the exact compiler Unreal 5.9 wants.

### 3. Graphics driver
- Update your NVIDIA driver. Ray tracing in this version of Unreal is fussy about old ones.

### 4. The game
- Clone this repository, or download it as a ZIP, to a short path such as `C:\Games\Breakwater`. Avoid OneDrive folders: long paths and syncing both cause build errors.
- Run `1_BuildGame.bat` (compiles the code).
- Run `2_BuildContent.bat` (downloads six photo-scanned surfaces from Poly Haven, imports the art and builds the maps and the firing range). The first run takes a while, perhaps twenty minutes or more. Later runs leave any model that has not changed as it is. It ends with a list of PASS and FAIL lines, saved as `SetupReport.txt`.
- Run `3_Play.bat`. The first start is slow because Unreal compiles shaders. Later starts are quick.

If anything stops or shows FAIL, the reason is in the file it names.

## Getting an update

Run `git pull` in the Breakwater folder, then `1_BuildGame.bat`, `2_BuildContent.bat` and `3_Play.bat` again, in that order.

## Making a standalone .exe

Run `Optional_MakeExe.bat`. The finished game goes in `Packaged\Windows`, and whoever you give that folder to doesn't need Unreal. It also makes `Packaged\Breakwater-0.1.0.zip`, which has the game, the credits and the [terms for players](TERMS.txt) in it, ready to give to people.

The number comes from `ProjectVersion` in `Config\DefaultGame.ini`. Change it for each release. Everybody in an online match needs the same one. If it stops, the reason is in `PackageLog.txt`.

## Changing things

- **Map, mode, bots, team size, score limit, difficulty, weapon:** main menu.
- **Weapon damage, recoil, fire rate, bot skill, respawn time:** `Source\Breakwater\BWTypes.cpp` and `BWTypes.h`. `Overall` in `BWPlayerCharacter.cpp` turns every gun's recoil up or down together. Run `1_BuildGame.bat` afterwards.
- **Vehicle speed, grip and weight:** the table at the top of `Source\Breakwater\BWQuad.cpp`. The quad bike's own numbers are in `BWQuadMotion.h`. Run `1_BuildGame.bat` afterwards.
- **The maps:** double-click `Breakwater.uproject`, open one from `Content\Maps` and move things around. Bots work out new routes by themselves at the start of each match. Running `2_BuildContent.bat` again puts the original maps back, so copy yours first.
