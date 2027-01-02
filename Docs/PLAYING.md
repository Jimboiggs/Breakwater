# Playing Breakwater

[Back to the front page](../README.md)

- [Controls](#controls)
- [Playing with friends](#playing-with-friends)
- [Modes](#modes)
- [Battle royale](#battle-royale)
- [Maps](#maps)
- [Night and rain](#night-and-rain)
- [Guns and equipment](#guns-and-equipment)
- [Kill cam and watching](#kill-cam-and-watching)
- [Killstreak rewards](#killstreak-rewards)
- [Climbing](#climbing)
- [Vehicles](#vehicles)
- [The story](#the-story)
- [The firing range](#the-firing-range)
- [Career](#career)
- [Your screen and mouse](#your-screen-and-mouse)
- [Will it run on my PC?](#will-it-run-on-my-pc)
- [If it runs slowly](#if-it-runs-slowly)
- [Where it saves things](#where-it-saves-things)

## Controls

| | Keyboard and mouse | Controller |
|---|---|---|
| Move / look | W A S D / mouse | Left stick / right stick |
| Fire / aim | Left / right mouse | RT / LT |
| Reload | R | X |
| Swap between your two guns | Q or wheel | Y |
| Pick any gun | 1 to 9, and 0 | Pause menu |
| Lethal equipment: hold a frag to cook it | G | RB |
| Tactical equipment | E | LB |
| Sprint | Left Shift (hold) | Click left stick |
| Crouch, or slide from a sprint | C or Left Ctrl | B |
| Jump, or climb what is in front of you | Space | A |
| Melee | Click the mouse wheel | Click right stick |
| UAV / airstrike / hunter drones | Z / X / V | D-pad right / left / down |
| Point something out to your team | T | D-pad up |
| Pick up a team mate, plant or defuse | F (hold) | D-pad up (hold) |
| Battle royale: jump, then open the parachute | Space | A |
| Battle royale: take a gun off the ground | F | D-pad up |
| Get on or off a vehicle | F | D-pad up |
| Skip the kill cam | Space | A |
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

As a passenger you aim and shoot as usual. **C** (B on a controller) moves you to the wheel if nobody is driving, and **F** gets you off.

You can switch between the two at any moment. Any controller Windows sees as an Xbox pad works. PlayStation pads work through Steam or DS4Windows.

New to this? Options > How to play has the basics on one page, and it comes up by itself the first time.

The match carries on while the map is open, and you can still move. Firing or aiming puts it away.

## Playing with friends

One of you hosts on their own PC and the others join it, up to eight people altogether. There are no servers and nothing to sign up for. **Play with friends** in the main menu has both.

**Hosting:** type your name, pick the mode, map and size, then **HOST**. The match starts straight away with bots, and each friend who joins takes a bot's place. The page shows this PC's addresses, and so does the pause menu. The first time, Windows asks about the firewall: tick both boxes and allow it.

**Joining:** type the host's address and press **JOIN**. You can join at any point in a match.

- **In the same house:** use the address marked "same network".
- **Anywhere else:** everybody installs [Tailscale](https://tailscale.com), which is free for this, and the host shares their PC with the others in it. Then use the address marked Tailscale. (Forwarding UDP port 7777 on the host's router works too, but that opens it to everyone.)
- **Everybody needs the same version of the game.** The easy way is for everybody to use the same download from [Releases](../../../releases). If one of you built it instead, they can send round the zip that `Optional_MakeExe.bat` makes. The others don't need Unreal.
- **To try it alone,** run `3_Play.bat` twice. Host in one, and in the other join `127.0.0.1`.

Everything works with friends except the story, with all the equipment, killstreaks and vehicles. In the modes with two sides, **Friends** puts you all on one side or shares you out. In survival you are always together. On the range you can't hurt each other. When a match ends the host picks what is next and everybody goes along. If the host leaves, the match ends for everyone.

Your own PC decides what your shots and your vehicle hit, so they land where you saw them land. The host decides what grenades, bombs, drones and fire do.

## Modes

Picked in the main menu. Everyone comes back about three seconds after dying, except where it says otherwise.

- **Free for all.** You against 7 bots (17 on Privolye), first to 30 kills, or the most kills after ten minutes.
- **Team deathmatch.** Four against four (nine against nine on Privolye), first team to 50. You are with the Wardens in olive, the Raiders wear black. Team mates cannot hurt each other.
- **Domination.** Two teams and three places, A, B and C, on every map. Stand at one to take it. Each place you hold earns a point every four seconds, first team to 150. Several of you take it faster, and nobody takes it while both sides are there.
- **Hardpoint.** Two teams and one zone, which moves every minute. Your side earns a point a second for having it to itself, and nobody does while both are in it. First to 150.
- **Search and destroy.** One life a round. One side carries a bomb to plant at A or B, and the other has to stop it. Planting takes four seconds, then it goes off after 40, and defusing takes six. Wipe out the other side and you win the round too, unless there is a bomb to deal with first. The sides swap every two rounds, and the first to four wins. Dying means watching a team mate until the next round.
- **Infected.** One of you turns after a few seconds, and everybody they kill joins them. They have a knife in the hand, one to throw, and quick feet. The rest have guns. If anybody is left after three and a half minutes, the survivors win.
- **Survival.** You and up to five others, friends or bots, against waves that get bigger and better. Machine gunners join in from the fourth, and every fifth is all knives. Anyone who goes down has 35 seconds to be picked up: hold **F** beside them. There is a break between waves, when everybody comes back and ammunition is refilled. It ends when nobody is standing, and Career remembers your furthest wave.
- **Battle royale.** Thirty of you, one life each, and maps of its own. [More below](#battle-royale).
- **Gun game.** Everyone for themselves, with a new gun after every elimination. Get through all nine, then finish it with an empty gun, up close. A melee kill also sets the other person back one gun.
- **Firing range.** Nobody shooting back. [More below](#the-firing-range).
- **Story.** Eight missions, each on a different map, called *Lantern*. [More below](#the-story).

## Battle royale

Everybody for themselves, 30 to begin with, on a map made for it. There are two, **Glevum** and **Mont Tombe**. The menu only offers those two with this mode, and never offers them with any other. You choose how many opponents there are, from 9 to 39.

1. **The way in.** You start in a plane that crosses the map in a straight line. **Space** jumps, and **Space** again opens the parachute, which opens by itself at 90 metres if you leave it. Steer with the movement keys. Look down to fall faster, and level out to go further. If you never jump, you are pushed out at the far side.
2. **What you have.** A pistol and nothing else. Guns, ammunition, armour plates and equipment lie about in rooms, yards and streets, with a white, blue or orange ring round them. Walk over anything but a gun to pick it up. For a gun, press **F**. You can carry two and the pistol, and a third goes in place of the one in your hands. **1**, **2** and **3** pick between them.
3. **Armour.** Each plate stops 50 damage and you can wear three. They don't grow back. Your health does.
4. **The ring.** It closes in six steps, smaller and faster each time, and it hurts more each time to be outside it. The orange circle on the map is where it is now and the white one is where it will stop. The bottom left of the screen counts down to the next move.
5. **Going out.** You drop what you had for whoever wants it. After the kill cam you watch over somebody's shoulder, and it is called once nobody who is playing is left in it. Last one left wins.

Landing in the docks doesn't kill you. You are put on the nearest quay, wet and the worse for it. Round Mont Tombe the water is only ankle deep, so you can wade. There are no killstreaks, and the bots don't take vehicles, though you can.

With friends, everybody is against everybody. Anybody who joins after the plane has gone is in the next one.

## Maps

Picked in the main menu.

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
- **The Showroom.** Vanterre, an invented car maker's dealership at dusk: a double-height glass hall with cars on turntables, a gallery and offices above, a workshop with cars up on lifts, a forecourt of used cars and the street. Cars in the hall blow up like any other. You can shoot through the big windows but not walk through them. Three quad bikes, two 4x4s and a truck.
- **Ashgrove Works.** The factory where those cars are built: a press shop, robots welding bodies, a paint booth you can walk through, an assembly line with bodies carried overhead, a control room, a T-shaped catwalk over the middle, and a yard full of new cars. Two quad bikes, three tugs, two 4x4s and a truck.
- **Glevum.** A version of Gloucester on its real street plan, in four maps for the ordinary modes and in one piece for battle royale. The streets, the building outlines and the cathedral are real. More than a hundred fronts were matched by eye to photographs, the rest are a best guess, and every business in them is made up. Each of the four starts with 17 bots, like Privolye, and they all have vehicles to drive.
  - **Glevum Cross.** The four gate streets meet at the Cross under St Michael's Tower, with a three-gabled timber house, a carved oak front and a clock with bell ringers down Southgate Street, lanes and yards behind, shops you can walk into, a shopping arcade from Eastgate Street round to Southgate Street, and an old coaching inn with a galleried yard.
  - **Glevum Cathedral.** The cathedral from the outside, with College Green, the gates on College Street, the ruined arches of the monks' infirmary, and the lanes up from Westgate Street. Mostly open ground, with trees, graves and market stalls for cover.
  - **Glevum Docks.** Two dock basins and the Victorian warehouses round them, with their hoists and painted names, seven of them open on the ground floor. Four bridges cross the water, and an unseen edge keeps you out of it.
  - **Glevum Quays.** The shopping centre on its real arcades, with four ways in and shops to fight through, the street outside it, a pub with a clock turret, the canal side and a malthouse that has stood empty for years.
  - **Glevum, the whole city.** All four of those and the streets between them, 1,200 by 580 metres, with every shop and warehouse that opens in the parts open here too. Battle royale only.
- **Mont Tombe.** A walled village on a rock in the sands, with an abbey on top: Mont-Saint-Michel, drawn from a laser survey and its street map, with made-up names over the shops. One steep street winds up from the gates, past shops you can walk into, and the ramparts run round the village. Inside the abbey there are the guard room, the long stair, the refectory, the cloister and the west terrace, but not the church yet. Builders' stairs climb the west side as another way up. Out on the sands are a creek you can wade, boats, old wrecks and fish traps to hide behind, and bikes to cross it on. 510 by 470 metres, and nearly 80 from the sand to the terrace. Battle royale only.

## Night and rain

**Conditions** in the main menu plays any map as it was made, at night, in the rain, or both, in every mode but the story and the range. At night the lamps matter, floodlights stand at the places worth fighting over and vehicles use their headlights. In the rain the ground gets wet, it stops at the edge of a roof, and it sounds different once you are under one. Bots see less far in both. Rain is more work for the graphics card.

Callow Street, Sable Point and the Showroom are dark to begin with, so night changes nothing there.

## Guns and equipment

**Guns.** BR-4 carbine, KR-76 rifle, VK-9 submachine gun, M-20 marksman rifle, HX-60 machine gun, SG-12 pump shotgun, LR-338 bolt-action sniper, P-17 pistol, R-44 Bittern revolver and TL-7 Heron rocket launcher. The launcher holds one rocket, with three more in the bag, and one is enough for most vehicles. You carry two, picked in the main menu. All the names are made up.

**Lethal equipment** (G), one kind at a time, picked in the menu:
- **Frag grenade.** Hold to cook it, let go to throw.
- **Semtex.** Sticks to walls, vehicles and people, then goes off.
- **Molotov.** Breaks on impact and burns for seven seconds.
- **Throwing knife.** Silent, and one is enough. Pick it up again from where it landed.
- **Proximity mine.** Drop it and it waits. Two out at once. Creep past an enemy one and it stays asleep, or shoot it.

**Tactical equipment** (E), picked separately:
- **Flash grenade.** Blinds anyone looking towards it, you included.
- **Stun grenade.** Slows people down, feet and hands both.
- **Stim.** Heals you at once and quickens your step for five seconds.
- **Smoke grenade.** Fifteen seconds of thick smoke. Bots can't see through it either, and nor can aim assist.

**Melee** (click the mouse wheel, or the right stick). A blow with the butt of the gun, with a short lunge if somebody is just out of reach.

## Kill cam and watching

When somebody gets you, the last few seconds play back from their side. Jump skips it, and Options > Gameplay turns it off. After that, in any team mode where you are out for a while, you watch over a team mate's shoulder. Fire and aim change who.

## Killstreak rewards

They work in free for all, team deathmatch, domination, hardpoint and survival, where they cost three times as many. Earn one by getting kills without dying, and keep it until you use it. Kills made by a reward don't count towards the next. Bots earn them too, and Killstreaks in the main menu turns them off for everyone.

| Kills in a row | Reward | What it does |
|---|---|---|
| 3 | UAV | Shows every enemy on your radar and map for 25 seconds |
| 5 | Airstrike | Six bombs in a line. The map comes up: point, then fire. Roofs stop them |
| 7 | Hunter drones | Three drones that find people by themselves. They can be shot down |

Longacre Depot, Ashgrove Works and The Meridian have no airstrike, because of the roofs and because the train won't hold still. Drones cost 5 there instead.

## Climbing

Face a wall and press jump. You go over anything up to about two metres, on to crates and cars, and through open windows. Windows with glass or boards in them stay shut. On Privolye the lower windows of the flats, the hotel and the school have been smashed out so that you can get in and out through them. Bots use the same ways over and through when it saves them a walk.

## Vehicles

Quad bikes wait on Saltwell, Upper Fennick, Halden Field, Hazel Avenue, Aldermoor, Skerry, Longacre, Privolye, the Showroom, Ashgrove, all of Glevum and Mont Tombe. Baggage tugs are at Halden Field, Aldermoor, Skerry, Longacre and Ashgrove. Privolye, the Showroom, Ashgrove, Glevum and Mont Tombe also have 4x4s, which are the fastest thing here, and trucks, which are slow to get going and hardly notice what they hit. Walk up to one and press F. The driver cannot shoot, but anyone you hit at speed dies and it counts as your kill. Slow bumps only push people. You are easy to hit on one, and hitting a wall costs you most of your speed. A bike left alone for a while goes back to where it started.

**Passengers** can shoot. A quad bike or a tug takes one behind the driver, a 4x4 two on its running boards, and a truck four in the back. Press F at something your side is driving to get on. Bots get on with you, and stop for you to get on with them.

Bots drive too. A few at a time will walk to a free vehicle, drive about in it and try to run people over, then get out if they are hurt, stuck or have had enough. On foot, they run clear when a vehicle comes at them, and they shoot the driver.

Anything with fuel in it can be destroyed, including the parked cars, trucks and tankers. Shoot it, throw a grenade or fire a rocket. It smokes, catches fire and then explodes, killing people close by and setting off other vehicles. The fuel tankers at Halden Field make the biggest blast. Bikes and tugs come back after a while.

## The story

Pick **Story** under Mode in the main menu. Finishing a mission opens the next one.

You are Tern, one of the Wardens, a small crew who recover things for ports and insurers. Somebody has closed a harbour to look for a single crate, and it isn't guns inside. The missions run through eight of the maps, from the container yard at dawn to a yacht at sunset.

- The orange diamond marks where to go. Hold **F** (D-pad up) for anything you have to do by hand.
- Dying puts you back at the last checkpoint. "Last checkpoint" in the pause menu does the same.
- You keep the guns and equipment picked in the menu, and Bot skill sets how hard it is.
- What people say appears as subtitles. There are no voices.

All of it lives in `Content\UI\Story.json`: lines, objectives, places, and how many Raiders turn up. Change it in Notepad and start the game again, no building needed. [STORY.md](../STORY.md) has the plot in full, so leave it until you have played.

## The firing range

Pick **Firing range** under Mode. Targets stand at 10, 25, 50, 75 and 100 metres, some of them moving, and each hit shows its damage and distance. Keys 1 to 9 and 0, or the wheel, pick up any gun, and ammunition and grenades never run out. Behind the line are a plywood house to clear, walls to climb at five heights, a pit for throwing things into, and a quad bike and a 4x4.

Change your sensitivity while you shoot: **[** and **]** for the mouse, **-** and **=** for aiming. On a controller, D-pad left and right change it and D-pad down switches between the two. It is saved as you go.

## Career

**Career** in the main menu keeps count of your eliminations in total, on each map and with each gun, along with deaths, headshots, wins and your best streak. The firing range doesn't count. It is saved in `SaveGames\Career.sav`, in the folder described under [Where it saves things](#where-it-saves-things).

## Your screen and mouse

Options has five sections: **Gameplay**, **Controls**, **Graphics**, **Display** and **Audio**. The pause menu has the same ones.

- **Mouse sensitivity** is under Options > Controls and goes from 0.1 to 20. Drag the bar, or use the arrow keys for small steps.
- **Window mode and resolution** are under Options > Display. Pick what you want and press Apply. If you don't confirm within 15 seconds, it goes back to how it was.
  - Borderless always uses the monitor's own size. Full screen offers every resolution the monitor reports. A window can be any common shape from 5:4 to 32:9.
  - Move to a monitor of a different size and the game switches to that monitor's own resolution the next time a map loads.
- **Ultrawide:** you see more at the sides, and nothing is cut off at the top and bottom. HUD width, under Options > Gameplay, keeps the radar and ammo closer to the middle.
- **Refresh rate** follows Windows, so set the monitor to its full rate in Windows' advanced display settings first. "Match screen" under Frame rate cap then holds the game to that number.

- **Team colours** under Options > Gameplay has four pairs: blue and red, blue and orange for red-green colour blindness, teal and pink for blue-yellow, and white and yellow. Enemies are also diamonds on the radar and map, whatever the colour.

## Will it run on my PC?

You need Windows and a graphics card that supports DirectX 12 with **Shader Model 6.6**, including the part of it called 64-bit atomics. Ray tracing is optional. If the card can't do it, Unreal says so in a message and the game doesn't start. Update the graphics driver before giving up, because old ones leave this out.

Only an RTX 3050 laptop has been tried. The rest is what should happen, going by what Unreal asks for.

| Graphics | Should it start? | Ray tracing |
|---|---|---|
| NVIDIA RTX, any of them | Yes | Yes |
| AMD RX 6000 and newer | Yes | Yes |
| Intel Arc | Yes | Yes |
| NVIDIA GTX 10 and 16 series | Yes | No |
| AMD RX 5000 series | Yes | No |
| NVIDIA GTX 900 series | Probably, on Low | No |
| AMD RX 400, RX 500 and Vega | Not sure | No |
| Intel graphics built into the processor | Probably not. People have had this message from Unreal on UHD and Iris Xe | No |

If you try it on something else, please say how it went.

## If it runs slowly

Plug the laptop in and set Windows to its best performance mode first. Then open Options > Graphics.

- **Quality** sets most of the page in one go. The game picks a level the first time it starts, and "Pick for me" runs that test again.

| | Meant for | Lighting | Render resolution |
|---|---|---|---|
| Low | Older cards | No ray tracing | 50% |
| Medium | 4 GB laptop RTX cards | Ray traced, balanced | 58% |
| High | 8 GB RTX cards, or a 4 GB one at 1920 x 1080 | Ray traced, high | 67% |
| Ultra | 12 GB cards and up | Ray traced, ultra | 85% |

- Cards that cannot trace rays use software lighting on High and Ultra, and simpler lighting below that.
- For comparison, an RTX 3050 laptop with 4 GB averages 83 to 94 frames a second on High, 114 to 127 on Medium and 241 to 280 on Low. That is at 1920 x 1080 with nine bots, on Terminal 4 and Sable Point. Rain takes 2 to 5% off. Privolye is heavier, at 77 on High, 98 on Medium and 177 on Low. A bigger screen is slower: 3440 x 1440 has 2.4 times as much to draw.
- If it is still slow, lower these in order: Render resolution, Lighting, Shadows, Grass. Fewer bots (main menu) helps the processor, most of all on Privolye.
- **Dynamic resolution** lowers the resolution by itself in busy moments to hold the frame rate you pick.

Turn on "Show frame rate" under Options > Gameplay to see the effect of each.

**Frame rate test** under Options > Graphics in the main menu does it properly. Bots fight on the map you have picked while the camera looks round the same four places at each quality level, which takes about two minutes. It shows the average, the slowest moments, and whether the graphics card or the processor is holding things back. The numbers are copied so you can paste them somewhere, and kept in `FrameRates.txt`, in the folder below. Esc stops it. The first run takes longer, while shaders are prepared. **Detailed test** carries on after that, leaving out one thing at a time, such as reflections or trees, to find what a map is spending its time on. It takes about six minutes, and those results are only in the text.

## Where it saves things

The finished game keeps your settings, career and frame rates in a folder that Windows hides. Press the Windows key and R together, paste `%LOCALAPPDATA%\Breakwater\Saved` and press Enter. When it is started with `3_Play.bat`, they are in the `Saved` folder inside the project instead. The two don't share settings or careers.
