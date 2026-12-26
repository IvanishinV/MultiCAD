# MultiCAD

A replacement graphics DLL for **Sudden Strike**, **Sudden Strike 2**, their add-ons and
[mods](#supported-games). It runs the game at any resolution from 640x480 to 3840x2160 and
fixes bugs of the original games.

- Any resolution, fullscreen without changing the display mode, or in a window
- Bug fixes for every supported version
- Restores full game volume if it was set to zero in the Windows audio mixer
- Multiplayer autosave every 5 minutes and when a player loses connection
- Shorter waits when opening, joining and leaving a multiplayer game
- Alt + Y hides the in-game UI
- Optional match results and lobby notices sent to a server of your choice

## Installation

1. Download `cadMulti.dll` from [Releases](../../releases/latest).
2. Put it next to the game's `cad*.dll` files, usually in the game folder.
3. In the game's ini, set at least one `SSDraw` entry to it:
   ```ini
   [Game]
   SSDraw1=cad640.dll
   SSDraw2=cad1024.dll
   SSDraw3=cadMulti.dll
   ```
4. Launch the game.

Most games use `sudtest.ini`. The exceptions:

| Game                 | Ini file        | Entry    |
|----------------------|-----------------|----------|
| FMRM                 | `sudfmrm.ini`   | `SSDraw` |
| Hidden Stroke 2 APRM | `aprmnew.ini`   | `SSDraw` |
| Gulf War             | `gulfwar.ini`   | `GWDraw` |
| Black Gold           | `blackgold.ini` | `BGDraw` |
| Black Sea            | `blacksea.ini`  | `BSDraw` |
| Europe 2015          | `euro2015.ini`  | `EUDraw` |

**Game closes right away with no error?** The Visual C++ runtime is missing. Install
[vc_redist.x86.exe](https://aka.ms/vc14/vc_redist.x86.exe), or use `cadMulti_mt.dll` from the
same release, which needs no runtime.

## Settings

None are required. Add them to the `[Game]` section of the same ini and restart the game.

| Setting           | What it does                                                         | Default            |
|-------------------|----------------------------------------------------------------------|--------------------|
| `Resolution`      | Screen size, such as `1600x900`                                      | desktop resolution |
| `FullScreen`      | `0` runs the game in a window                                        | `1`                |
| `Borderless`      | `0` brings back the old exclusive 16-bit fullscreen                  | `1`                |
| `Scaling`         | How a smaller picture fills the screen: `smooth`, `sharp`, `stretch` | `smooth`           |
| `UIToggleKey`     | Letter or digit pressed with Alt to hide the in-game UI              | `Y`                |
| `ScrollPacing`    | `1` scrolls at the same speed on any display                         | `0`                |
| `ZoomIn`          | How far the wheel zooms the map in, up to `4`; `1` turns it off      | `2`                |
| `ZoomOut`         | How far the wheel zooms the map out, up to `4`; `1` turns it off     | `2`                |
| `ZoomSteps`       | Wheel notches to double the zoom                                     | `4`                |
| `ZoomFilter`      | How the zoomed-in map is scaled: `sharp`, `smooth`                   | `sharp`            |
| `AutoSaveMinutes` | Multiplayer autosave interval; `0` also turns off drop saves         | `5`                |
| `StatsUrl`        | Server that receives match results                                   | none               |
| `LobbyUrl`        | Server that receives the games you host                              | none               |

### Display

`Resolution` takes 640x480 to 3840x2160; a value outside that range is ignored with a message.
Heights are rounded down to a multiple of 8, and in a window widths to a multiple of 16.
Very high resolutions may be a bit laggy.

Fullscreen is borderless: the game covers the screen without changing the display mode, and a
smaller picture, such as the 800x600 menu, is scaled to fit. `smooth` scales as the display did
in the old fullscreen mode, using Direct3D 11 when available; `sharp` keeps every game pixel the
same size; `stretch` repeats whole pixels, so some come out wider than others.

### Scroll speed

The game moves the view a fixed distance every frame, so it scrolls about 3× as fast at 180 Hz
as at 60 Hz, and slows down where many units are on screen. `ScrollPacing=1` scrolls at the
60 Hz speed everywhere; you may want to raise the scroll speed slider afterwards. SS:RW 2.4
based games only, such as RWG.

### Zoom

The mouse wheel zooms the map in and out around the cursor; the interface keeps its size. Each
notch zooms by the same ratio, `ZoomSteps` of them to double it, up to `ZoomIn` and `ZoomOut`.
Zooming out stops before the view passes 3840x2160 or the map's size. Zoomed in, `sharp` keeps
every map pixel the same size and `smooth` blends them; zoomed out, each screen pixel averages
the map pixels it covers.

### Multiplayer autosave

A match cut short by a crash or a dropped player can be loaded like any other saved game. Saves
are named after the date and time, the map and the number of players, such as
`autosave 2026-12-22 14-35 (RWG3_45) Katon 2x2 1_0 4p`. Cyrillic letters in the name are written
in Latin ones.

Every player gets the same save, with MultiCAD or not, but only the first player in the list
sends it, or the next one if they leave, so their `AutoSaveMinutes` is the one that counts.
MultiCAD keeps the 3 newest autosaves of the match being played and never deletes those of
earlier matches.

When the others vote out a player who lost connection, everyone left who has MultiCAD also gets a
save made just before that player's units are given away, such as
`dropped Ivan 2026-12-22 14-35 (RWG3_45) Katon 2x2 1_0 4p`. MultiCAD never deletes these. A player
who quits the match doesn't cause one, and neither does one who is already defeated.
`AutoSaveMinutes=0` turns them off too.

To go on with everyone, host the save and have the others join. Each player needs a copy of it in
their saves folder; a copy of anyone's will do. If the host has MultiCAD, each player gets back the
seat saved under their name, otherwise the seat in their own save or another free one. The others
don't need MultiCAD for that.

### Match statistics and lobby notices

`StatsUrl` receives the players, teams, nations, scores, units destroyed and lost, and the
winner of each multiplayer match when you close the results screen. `LobbyUrl` receives the
map, seats, players and settings of a game you host, from when the lobby opens until the match
starts or you leave. See [report-format.md](doc/report-format.md) and
[lobby-format.md](doc/lobby-format.md).

### For mod authors

Name your mod in `[Launcher]` so the splash and match reports show its version. Both keys are
needed, otherwise `[StartUp] ProcessName` is used.
```ini
[Launcher]
ModName=FMRM
ModVer=2.1.5.4
```

## Supported games

The last column counts bugs of the original game that MultiCAD fixes; see [the list](doc/bug-fixes.md).

| Game                        | Versions / languages | Bugs fixed     |
|-----------------------------|----------------------|----------------|
| Sudden Strike               | 1.0: de, ru; 1.2: en | 1.0: 7; 1.2: 8 |
| Sudden Strike Forever       | en, de, fr, ru, ch   | 12             |
| Sudden Strike Gold          | en, de, fr, ru       | 12             |
| Sudden Strike 2             | 2.2                  | 11             |
| Sudden Strike: Resource War | 2.3, 2.4             | 11             |

<details>
<summary><b>Red Ice Team games and mods</b> (30)</summary>

| Red Ice Team game  | Bugs fixed |
|--------------------|------------|
| Black Gold         | 11         |
| Black Sea          | 11         |
| Cold War Conflicts | 11         |
| Europe 2015        | 11         |
| Gulf War           | 11         |

| Mod                          | Versions / languages | Bugs fixed |
|------------------------------|----------------------|------------|
| Sudden Strike HD v1.1        | en, ru               | 6          |
| Sudden Strike Gold HD v1.2   | en, de, fr, ru       | 11         |
| APRM                         | 3.0, 3.1, 4.0        | 12         |
| AXPRM                        | 2.0                  | 11         |
| TWO                          | en                   | 12         |
| Eastern Front Mod            |                      | 11         |
| FMRM                         | 2.1.5.3              | 11         |
| Hidden Stroke 2 APRM         |                      | 11         |
| Hidden Stroke 2 Fusion       |                      | 11         |
| Hidden Stroke 2 Resource War |                      | 11         |
| Hidden Stroke 3              |                      | 11         |
| Hidden Stroke 4              |                      | 11         |
| Liberation Mod               | 2.75, 5.1, 5.3       | 11         |
| LRM                          | 5.1                  | 11         |
| MWM 3                        |                      | 11         |
| Neddus Stroke                |                      | 11         |
| PWM                          | 2.0, 3.0             | 11         |
| RCM                          | 2.7                  | 11         |
| RWM 6.x                      | 6.5, 6.6, 6.71, 6.8  | 11         |
| RWM 8.x                      | 8.0, 8.5             | 11         |
| RWG                          | 1.0-3.6              | 11         |
| RWG Truth of War             | en, de, fr, ru       | 11         |
| Vietnam Project              | 1.0, 1.1, 1.2        | 11         |
| Warzone 2                    |                      | 11         |
| World at War                 | 0.5                  | 11         |

</details>

## Building

On Windows 10 or 11, open `MultiCAD.sln` in Visual Studio 2022 or later with the C++ build
tools, and build `Release`, `Release_MT` (the DLL that needs no runtime) or `Debug`.

## License

MIT, see [LICENSE](LICENSE).

## Contact

For the author and ways to get in touch, see [CONTACT.md](CONTACT.md).
