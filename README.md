<p align="center">
<img src="Docs/Images/banner.jpg" alt="Breakwater. Two soldiers run into a container yard at sunrise.">
</p>

<p align="center">
<img src="Docs/Images/badges.svg" alt="Unreal Engine 5.9, C++20, Windows with DirectX 12">
</p>

A first person shooter for Windows, against bots or with friends, with fifteen maps, seven versus modes, survival, an eight-mission story and ray-traced lighting. It plays with a mouse and keyboard or a controller.

**[Playing](Docs/PLAYING.md)** &nbsp;·&nbsp; **[Building it](Docs/BUILDING.md)** &nbsp;·&nbsp; **[How it was made](Docs/HOW_IT_WAS_MADE.md)** &nbsp;·&nbsp; **[Credits](CREDITS.md)**

> [!IMPORTANT]
> **This game was made with AI.** I have developed this game as a side-project to learn how to utilise Claude for development. I have not written the actual code myself. It has also given me valuable experience in GitHub such as using multiple branches, making releases and integrating Claude.

## What it looks like

These are renders of the game's own maps and models, posed in Blender. **They aren't screenshots**, and the game's lighting and performance will differ.

<table>
<tr>
<td width="50%"><img src="Docs/Images/privolye1.jpg" alt="Render: Privolye, with a Raider coming down the avenue"><br>Privolye, with a Raider coming down the avenue</td>
<td width="50%"><img src="Docs/Images/ashgrove1.jpg" alt="Render: The assembly line at Ashgrove Works"><br>The assembly line at Ashgrove Works</td>
</tr>
<tr>
<td width="50%"><img src="Docs/Images/sable1.jpg" alt="Render: The pool terrace at Sable Point"><br>The pool terrace at Sable Point</td>
<td width="50%"><img src="Docs/Images/vanterre1.jpg" alt="Render: The Showroom after hours"><br>The Showroom after hours</td>
</tr>
<tr>
<td width="50%"><img src="Docs/Images/skerry1.jpg" alt="Render: On deck at Skerry Dockyard"><br>On deck at Skerry Dockyard</td>
<td width="50%"><img src="Docs/Images/drive.jpg" alt="Render: Driving a 4x4 through Privolye"><br>Driving a 4x4 through Privolye</td>
</tr>
</table>

<!-- Real screenshots go here, in a section of their own called "In the game". -->

## What's in it

- **Modes:** free for all, team deathmatch, domination, hardpoint, search and destroy, infected and gun game, plus survival against waves of bots and a firing range.
- **With friends:** one of you hosts and up to seven others join, for everything but the story. Bots fill the rest. Most of this is new and hasn't had much play yet. [How to set it up](Docs/PLAYING.md#playing-with-friends).
- **Story:** *Lantern*, eight missions about a crate that somebody closed a harbour to find.
- **Guns:** ten, from a revolver to a rocket launcher. You carry two.
- **Equipment:** frag, Semtex, Molotov, mine and throwing knife, then flash, stun, smoke and stim.
- **Killstreaks:** a UAV, an airstrike and hunter drones. The bots earn them too.
- **Getting about:** sprint, slide, and climb walls and through windows, or take a quad bike, baggage tug, 4x4 or truck, with room for passengers who can shoot.
- **Night and rain** on any map.
- **Things that explode:** anything with fuel in it, including every parked car.
- **Bots** that hear you, lose sight of you in smoke, use stairs and windows, throw grenades and drive.
- **After you die:** a kill cam, then a team mate's shoulder to watch over.
- **Settings** for everything from older cards with no ray tracing up to ray tracing on a 12 GB one, and for screens from 5:4 to 32:9. Team colours for colour blindness, and a built-in frame rate test.

## Maps

<table>
<tr>
<td width="33%" valign="top"><img src="Content/UI/Map_Breakwater.jpg" alt="Terminal 4"><br><b>Terminal 4</b><br>A container yard. Close, with a lot of corners.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Saltwell.jpg" alt="Saltwell"><br><b>Saltwell</b><br>A small desert town with quad bikes.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Fennick.jpg" alt="Upper Fennick"><br><b>Upper Fennick</b><br>A Cotswold village with a pub, a church and a stream.</td>
</tr>
<tr>
<td width="33%" valign="top"><img src="Content/UI/Map_Airfield.jpg" alt="Halden Field"><br><b>Halden Field</b><br>A regional airport, airliners and all.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Callow.jpg" alt="Callow Street"><br><b>Callow Street</b><br>Two London townhouses at night, three floors each.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Hazel.jpg" alt="Hazel Avenue"><br><b>Hazel Avenue</b><br>A suburb on moving day.</td>
</tr>
<tr>
<td width="33%" valign="top"><img src="Content/UI/Map_Aldermoor.jpg" alt="Aldermoor Stadium"><br><b>Aldermoor Stadium</b><br>A football ground being set up for a concert.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Corvane.jpg" alt="The Corvane"><br><b>The Corvane</b><br>A motor yacht at sunset, four decks of it.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Skerry.jpg" alt="Skerry Dockyard"><br><b>Skerry Dockyard</b><br>A drained dry dock with a ship in it.</td>
</tr>
<tr>
<td width="33%" valign="top"><img src="Content/UI/Map_Longacre.jpg" alt="Longacre Depot"><br><b>Longacre Depot</b><br>A warehouse that is still running.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Sable.jpg" alt="Sable Point"><br><b>Sable Point</b><br>A penthouse on top of a tower at dusk.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Meridian.jpg" alt="The Meridian"><br><b>The Meridian</b><br>A double-deck train, inside and on the roof.</td>
</tr>
<tr>
<td width="33%" valign="top"><img src="Content/UI/Map_Privolye.jpg" alt="Privolye"><br><b>Privolye</b><br>An abandoned city. The biggest map, with room for 18.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Vanterre.jpg" alt="The Showroom"><br><b>The Showroom</b><br>A glass car dealership at dusk.</td>
<td width="33%" valign="top"><img src="Content/UI/Map_Ashgrove.jpg" alt="Ashgrove Works"><br><b>Ashgrove Works</b><br>The factory where those cars are built.</td>
</tr>
</table>

These are renders too. Every place, company and car here is invented. [What is on each map](Docs/PLAYING.md#maps).

## Coming soon

**Battle royale.** Thirty of you jump from a plane with one life each, find guns and armour where you land, and stay inside a ring that keeps closing. The last one left wins.

**Glevum**, the first map for it. This is Gloucester on its real street plan, with the four gate streets, the cathedral, the docks and the Quays, about 1.2 kilometres from end to end. Four parts of it will be maps for the other modes as well. Every business in it is made up.

<table>
<tr>
<td width="50%"><img src="Docs/Images/glevum_air.jpg" alt="Render: The docks from the air, with the cathedral beyond"><br>The docks from the air, with the cathedral beyond</td>
<td width="50%"><img src="Docs/Images/glevum_cathedral.jpg" alt="Render: The cathedral, from College Green"><br>The cathedral, from College Green</td>
</tr>
<tr>
<td width="50%"><img src="Docs/Images/glevum_gate.jpg" alt="Render: Westgate Street, with made-up shops"><br>Westgate Street, with made-up shops</td>
<td width="50%"><img src="Docs/Images/glevum_docks.jpg" alt="Render: Warehouses round the main basin"><br>Warehouses round the main basin</td>
</tr>
<tr>
<td width="50%"><img src="Docs/Images/glevum_quays.jpg" alt="Render: The Quays, and a pub with a clock turret"><br>The Quays, and a pub with a clock turret</td>
<td width="50%"><img src="Docs/Images/glevum_roofs.jpg" alt="Render: The cathedral over the rooftops"><br>The cathedral over the rooftops</td>
</tr>
</table>

These are renders of the map as it stands, so it may change, and none of it is in the download yet. The streets and buildings are drawn from map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

A second battle royale map, based on Mont-Saint-Michel, is being built too.

## Getting it

**[Download it from Releases](../../releases).** Get the zip named Breakwater, about 850 MB, rather than the source code. Extract it and run `Breakwater.exe`. It's an early version, and by playing you agree to the short [terms for players](Docs/TERMS.txt).

You can also [build it yourself](Docs/BUILDING.md): install Unreal Engine 5.9 and Visual Studio, both free, then run three scripts.

You need Windows and a graphics card that supports DirectX 12 with Shader Model 6.6. It doesn't have to be an RTX card, because ray tracing is optional. NVIDIA GTX 10 series, AMD RX 5000 series and Intel Arc, or anything newer, should work, though only an RTX 3050 has been tried. [More about which cards](Docs/PLAYING.md#will-it-run-on-my-pc).

## Controls

| | Keyboard and mouse | Controller |
|---|---|---|
| Move, look | W A S D, mouse | Left stick, right stick |
| Fire, aim | Left, right mouse | RT, LT |
| Reload, swap guns | R, Q | X, Y |
| Lethal, tactical | G, E | RB, LB |
| Sprint, crouch or slide | Left Shift, C | Click left stick, B |
| Jump or climb | Space | A |
| Melee | Click the wheel | Click right stick |
| Point something out | T | D-pad up |
| Get on a vehicle | F | D-pad up |
| Pick up a team mate, plant, defuse | F (hold) | D-pad up (hold) |

[All of them](Docs/PLAYING.md#controls)

## What state it's in

It has been built and played on one PC, a laptop with an RTX 3050. It is unfinished, and most of it has had more automated checking than play.

On that laptop, at 1920 x 1080 with nine bots, or 17 on Privolye, it averages this many frames a second. The number in brackets is the average for the slowest 1% of frames.

| Quality | Terminal 4 | Terminal 4 in the rain | Sable Point | Privolye |
|---|---|---|---|---|
| Low, no ray tracing | 280 (198) | 274 (198) | 241 (162) | 177 (37) |
| Medium, ray traced | 127 (100) | 122 (92) | 114 (86) | 98 (25) |
| High, ray traced | 94 (76) | 89 (63) | 83 (61) | 77 (47) |

Those are with the finished game, not from inside Unreal. Privolye is the biggest map. It still has short pauses of about 0.04 seconds, which is why its number in brackets is low. The other maps haven't been measured.

## Credits and licences

The soldiers are edited from Microsoft's [Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox) library (MIT). Photo-scanned surfaces and some skies are from [Poly Haven](https://polyhaven.com), and the sound recordings from [Kenney](https://kenney.nl) and [OpenGameArt](https://opengameart.org) (all CC0). [CREDITS.md](CREDITS.md) lists everything.

Breakwater uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Neither Epic Games nor Anthropic has endorsed this project.
