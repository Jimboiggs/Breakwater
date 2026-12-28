# Breakwater

A first person shooter against bots, for Unreal Engine 5.9. Everyone comes back about three seconds after dying.

**Modes**, picked in the main menu:
- **Free for all.** You against 7 bots (17 on Privolye), first to 30 kills, or the most kills after ten minutes.
- **Team deathmatch.** Four against four (nine against nine on Privolye), first team to 50. You are with the Wardens in olive, the Raiders wear black. Team mates cannot hurt each other.
- **Story.** Eight missions, each on a different map, called *Lantern*. See below.

**Maps**, picked in the main menu:
- **Terminal 4.** A container yard. Close, lots of corners.
- **Saltwell.** A small desert town with houses you can walk through, and seven quad bikes to ride. Bigger, with longer views.
- **Upper Fennick.** A Cotswold village: honey-coloured cottages, a pub, a church, a farmyard and a stream with a humped bridge. Seven quad bikes.
- **Halden Field.** A regional airport: a terminal, two airliners on stand, hangar, runway and working vehicles. Six baggage tugs and three quad bikes to drive.
- **Callow Street.** Two knocked-through London townhouses at night, three floors each, with the street, back gardens and an alley round them. The smallest map, and the only one fought mostly indoors.
- **Hazel Avenue.** A suburb on moving day: six homes you can go through, back gardens, cars, pickups and removal trucks. Four quad bikes.
- **Aldermoor Stadium.** A football ground being set up for a concert: three stands you can climb, tunnels and changing rooms underneath, a stage at one end and kit all over the pitch. Three quad bikes and two tugs.
- **The Corvane.** A motor yacht at sunset with four decks: garage and engine room, salon, bridge, and a sun deck on top. Rails keep you aboard, though a blast can still put you in the sea.
- **Skerry Dockyard.** A drained dry dock with a ship in it: fight on the quays, on the dock floor under the hull, through the hold and up to the bridge. Railings and an unseen edge keep you out of the harbour. Three quad bikes and two tugs.
- **Longacre Depot.** A warehouse that is still running: aisles of racking you can cut through in places, sorting belts, offices on a mezzanine, and trailers you can walk into. Two quad bikes and three tugs.
- **Sable Point.** A penthouse on top of a tower at dusk, with a skyline modelled on the feel of Canary Wharf but made up. Two floors indoors, a pool terrace, a roof terrace and a helipad joined by a bridge. You can shoot through the glass but not walk through it.
- **The Meridian.** On board a modern double-deck train, eight coaches and a little over 200 metres long, with the country going past outside. Fight along both decks, through the bar and the bike store, or go up the open terraces onto the roof. Coming off the train is fatal.
- **Privolye.** A city that was abandoned in a hurry forty years ago, inspired by Pripyat but with its own streets and an invented name. By far the biggest map, 280 by 220 metres, and it starts with 17 bots, or nine against nine. Flats, a hotel, a school, a supermarket, a theatre and a fairground with a big wheel, most of them open inside. Ten quad bikes, eight 4x4s and seven trucks to drive.

**Guns.** BR-4 carbine, KR-76 rifle, VK-9 submachine gun, M-20 marksman rifle, HX-60 machine gun, SG-12 pump shotgun, LR-338 bolt-action sniper and P-17 pistol. You carry two, picked in the main menu. All the names are made up.

**Lethal equipment** (G), one kind at a time, picked in the menu:
- **Frag grenade.** Hold to cook it, let go to throw.
- **Semtex.** Sticks to walls, vehicles and people, then goes off.
- **Molotov.** Breaks on impact and burns for seven seconds.
- **Proximity mine.** Drop it and it waits. Two out at once. Creep past an enemy one and it stays asleep, or shoot it.

**Tactical equipment** (E), picked separately:
- **Flash grenade.** Blinds anyone looking towards it, you included.
- **Stun grenade.** Slows people down, feet and hands both.
- **Stim.** Heals you at once and quickens your step for five seconds.

## The story

Pick **Story** under Mode in the main menu. Finishing a mission opens the next one.

You are Tern, one of the Wardens, a small crew who recover things for ports and insurers. Somebody has closed a harbour to look for a single crate, and it isn't guns inside. The missions run through eight of the maps, from the container yard at dawn to a yacht at sunset.

- The orange diamond marks where to go. Hold **F** (D-pad up) for anything you have to do by hand.
- Dying puts you back at the last checkpoint. "Last checkpoint" in the pause menu does the same.
- You keep the guns and equipment picked in the menu, and Bot skill sets how hard it is.
- What people say appears as subtitles. There are no voices.

All of it lives in `Content\UI\Story.json`: lines, objectives, places, and how many Raiders turn up. Change it in Notepad and start the game again, no building needed. `STORY.md` has the plot in full, so leave it until you have played.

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
- Run `1_BuildGame.bat` (compiles the code).
- Run `2_BuildContent.bat` (downloads six photo-scanned surfaces from Poly Haven, imports the art and builds the thirteen maps). It ends with a list of PASS and FAIL lines, saved as `SetupReport.txt`.
- Run `3_Play.bat`. The first start is slow because Unreal compiles shaders. Later starts are quick.

If anything stops or shows FAIL, send the file it names back in the chat.

## Controls

| | Keyboard and mouse | Controller |
|---|---|---|
| Move / look | W A S D / mouse | Left stick / right stick |
| Fire / aim | Left / right mouse | RT / LT |
| Reload | R | X |
| Swap between your two guns | Q or wheel | Y |
| Pick any gun | 1 to 8 | Pause menu |
| Lethal equipment: hold a frag to cook it | G | RB |
| Tactical equipment | E | LB |
| Sprint | Left Shift (hold) | Click left stick |
| Crouch, or slide from a sprint | C or Left Ctrl | B |
| Jump | Space | A |
| Get on or off a vehicle | F | D-pad up |
| Full-screen map | M | View (tap) |
| Zoom the map while it is open | Wheel or Q | Y |
| Scoreboard | Tab (hold) | View (hold) |
| Pause | Esc or P | Menu |

At the wheel or the handlebars:

| | Keyboard and mouse | Controller |
|---|---|---|
| Accelerate / brake and reverse | W / S | RT / LT |
| Steer | A D | Left stick |
| Handbrake, for sliding round corners | Space | A |
| Look around | Mouse | Right stick |
| Get off | F or C | D-pad up or B |

You can switch between the two at any moment. Any controller Windows sees as an Xbox pad works. PlayStation pads work through Steam or DS4Windows.

The match carries on while the map is open, and you can still move. Firing or aiming puts it away.

## Your screen and mouse

- **Mouse sensitivity** is under Settings and goes from 0.1 to 20. Drag the bar, or use the arrow keys for small steps.
- **Window mode and resolution** are under Display. Pick what you want and press Apply. If you don't confirm within 15 seconds, it goes back to how it was.
  - Borderless always uses the monitor's own size. Full screen offers every resolution the monitor reports. A window can be any common shape from 5:4 to 32:9.
  - Move to a monitor of a different size and the game switches to that monitor's own resolution the next time a map loads.
- **Ultrawide:** you see more at the sides, and nothing is cut off at the top and bottom. HUD width keeps the radar and ammo closer to the middle.
- **Refresh rate** follows Windows, so set the monitor to its full rate in Windows' advanced display settings first. "Match screen" under Frame rate cap then holds the game to that number.

## Vehicles

Quad bikes wait on Saltwell, Upper Fennick, Halden Field, Hazel Avenue, Aldermoor, Skerry, Longacre and Privolye. Baggage tugs are at Halden Field, Aldermoor, Skerry and Longacre. Privolye also has 4x4s, which are the fastest thing here, and trucks, which are slow to get going and hardly notice what they hit. Walk up to one and press F. You cannot shoot while riding, but anyone you hit at speed dies and it counts as your kill. Slow bumps only push people. You are easy to hit on one, and hitting a wall costs you most of your speed. A bike left alone for a while goes back to where it started.

Bots do not drive. They run clear when a vehicle comes at them, and they shoot the driver.

Anything with fuel in it can be destroyed, including the parked cars, trucks and tankers. Shoot it or throw a grenade. It smokes, catches fire and then explodes, killing people close by and setting off other vehicles. The fuel tankers at Halden Field make the biggest blast. Bikes and tugs come back after a while.

## If it runs slowly

Plug the laptop in and set Windows to its best performance mode first. Then open Graphics.

- **Quality** sets most of the page in one go. The game picks a level the first time it starts, and "Pick for me" runs that test again.

| | Meant for | Lighting | Render resolution |
|---|---|---|---|
| Low | Older or built-in graphics | No ray tracing | 50% |
| Medium | 4 GB laptop RTX cards | Ray traced, balanced | 58% |
| High | 8 GB RTX cards | Ray traced, high | 67% |
| Ultra | 12 GB cards and up | Ray traced, ultra | 85% |

- Cards that cannot trace rays use software lighting on High and Ultra, and simpler lighting below that. The card must support DirectX 12 with Shader Model 6.
- If it is still slow, lower these in order: Render resolution, Lighting, Shadows, Grass. Fewer bots (main menu) helps the processor, most of all on Privolye.
- **Dynamic resolution** lowers the resolution by itself in busy moments to hold the frame rate you pick.

Turn on "Show frame rate" under Display to see the effect of each.

## Changing things

- **Map, mode, bots, team size, score limit, difficulty, weapon:** main menu.
- **Weapon damage, recoil, fire rate, bot skill, respawn time:** `Source\Breakwater\BWTypes.cpp` and `BWTypes.h`. `Overall` in `BWPlayerCharacter.cpp` turns every gun's recoil up or down together. Run `1_BuildGame.bat` afterwards.
- **Vehicle speed, grip and weight:** the table at the top of `Source\Breakwater\BWQuad.cpp`. The quad bike's own numbers are in `BWQuadMotion.h`. Run `1_BuildGame.bat` afterwards.
- **The maps:** double-click `Breakwater.uproject`, open one from `Content\Maps` and move things around. Bots work out new routes by themselves at the start of each match. Running `2_BuildContent.bat` again puts the original maps back, so copy yours first.
- **A standalone .exe:** `Optional_MakeExe.bat`.

## What has been tested

- All the C++ compiles against the Unreal 5.9 source code, and so does the material code.
- The models were checked against what Unreal's importer reads.
- All the maps were checked with the same walking rules the bots use: every spawn point, every open building and every vehicle can be reached.
- The quad bike's handling was tested on its own, outside the engine.
- Every parked vehicle was checked for room around it and a way out.
- Every place in the story was checked the same way: you can get there, and there is room for everyone who turns up.
- The map pictures, in the menu and on the full-screen map, are renders of the models, not screenshots of the game.

It has been built and played on one PC, a laptop with an RTX 3050. I cannot run Unreal myself, so anything added since then has only been checked as above. Nobody has measured frame rates or the quality levels yet. Privolye will be the heaviest map.
