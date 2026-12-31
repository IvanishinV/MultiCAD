![MultiCAD: any Sudden Strike, any resolution](.github/readme-banner.jpg)

# MultiCAD

By [Vladislav Ivanishin](https://github.com/IvanishinV) and [contributors](CONTACT.md) ·
[Telegram](https://t.me/ss_hd_mod)

A replacement graphics DLL for **Sudden Strike**, **Sudden Strike 2**, their add-ons and
[mods](#supported-games). It runs the game at any resolution from 640x480 to 3840x2160 and
fixes bugs of the original games.

- Fullscreen without changing the display mode, or in a window
- Restores full game volume if it was set to zero in the Windows audio mixer
- Multiplayer autosave every 5 minutes and when a player loses connection
- Shorter waits when starting a mission, and when opening, joining and leaving a multiplayer game
- Mouse wheel zooms the map in and out
- Alt + Y hides the in-game UI
- Saves a report when the game crashes, to attach to an issue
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

All are optional. Add them to the `[Game]` section of the same ini.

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
| `ZoomSteps`       | Wheel notches to double the zoom, from `1` to `8`                    | `4`                |
| `ZoomFilter`      | How the zoomed-in map is scaled: `sharp`, `smooth`                   | `sharp`            |
| `AutoSaveMinutes` | Multiplayer autosave interval; `0` also turns off drop saves         | `5`                |
| `StatsUrl`        | Server that receives match results                                   | none               |
| `LobbyUrl`        | Server that receives the games you host                              | none               |
| `Log`             | `1` writes what MultiCAD does to `multicad.log`                      | `0`                |

### Display

Heights are rounded down to a multiple of 8, and in a window widths to a multiple of 16.

A smaller picture, such as the 800x600 menu, is scaled to fit the screen. `smooth` looks like the
old fullscreen mode, `sharp` keeps every game pixel the same size, and `stretch` makes some pixels
wider than others.

### Scroll speed

The game scrolls about 3× as fast at 180 Hz as at 60 Hz. `ScrollPacing=1` scrolls at the 60 Hz
speed everywhere.

### Zoom

The map zooms around the cursor. Zooming out stops at 3840x2160 or the map's size. Zoomed in,
`sharp` keeps every map pixel the same size and `smooth` blends them.

### Multiplayer autosave

The first player in the list saves the match for everyone, so that player needs MultiCAD. The 3
newest autosaves are kept.

When a player loses connection, everyone left who has MultiCAD gets their own `dropped <player> ...`
save. To continue, one of them sends a copy to the dropped player.

### Match statistics and lobby notices

`StatsUrl` receives the players, scores and winner of each multiplayer match when you close the
results screen. `LobbyUrl` receives the map, players and settings of a game you host, until the
match starts or you leave. Formats: [report-format.md](doc/report-format.md),
[lobby-format.md](doc/lobby-format.md).

### Log and crash reports

To [report a problem](../../issues), set `Log=1`, repeat it and attach `multicad.log`. After a
crash, attach both files from the `multicad_crashes` folder. Both are next to the ini, and can
contain your game folder's path, server addresses, player names and chat messages.

### For mod authors

Name your mod in the ini so the splash and match reports show its version:
```ini
[Launcher]
ModName=FMRM
ModVer=2.1.5.4
```

## Supported games

The fixed bugs are listed in [bug-fixes.md](doc/bug-fixes.md).

| Game                        | Versions / languages | Bugs fixed       |
|-----------------------------|----------------------|------------------|
| Sudden Strike               | 1.0: de, ru; 1.2: en | 1.0: 11; 1.2: 12 |
| Sudden Strike Forever       | en, de, fr, ru, ch   | 16               |
| Sudden Strike Gold          | en, de, fr, ru       | 16               |
| Sudden Strike 2             | 2.2                  | 15               |
| Sudden Strike: Resource War | 2.3, 2.4             | 15               |

<details>
<summary><b>Red Ice Team games and mods</b> (30)</summary>

| Red Ice Team game  | Bugs fixed |
|--------------------|------------|
| Black Gold         | 15         |
| Black Sea          | 15         |
| Cold War Conflicts | 15         |
| Europe 2015        | 15         |
| Gulf War           | 15         |

| Mod                          | Versions / languages | Bugs fixed |
|------------------------------|----------------------|------------|
| Sudden Strike HD v1.1        | en, ru               | 10         |
| Sudden Strike Gold HD v1.2   | en, de, fr, ru       | 15         |
| APRM                         | 3.0, 3.1, 4.0        | 16         |
| AXPRM                        | 2.0                  | 15         |
| TWO                          | en                   | 16         |
| Eastern Front Mod            |                      | 15         |
| FMRM                         | 2.1.5.3              | 15         |
| Hidden Stroke 2 APRM         |                      | 15         |
| Hidden Stroke 2 Fusion       |                      | 15         |
| Hidden Stroke 2 Resource War |                      | 15         |
| Hidden Stroke 3              |                      | 15         |
| Hidden Stroke 4              |                      | 15         |
| Liberation Mod               | 2.75, 5.1, 5.3       | 15         |
| LRM                          | 5.1                  | 15         |
| MWM 3                        |                      | 15         |
| Neddus Stroke                |                      | 15         |
| PWM                          | 2.0, 3.0             | 15         |
| RCM                          | 2.7                  | 15         |
| RWM 6.x                      | 6.5, 6.6, 6.71, 6.8  | 15         |
| RWM 8.x                      | 8.0, 8.5             | 15         |
| RWG                          | 1.0-3.6              | 15         |
| RWG Truth of War             | en, de, fr, ru       | 15         |
| Vietnam Project              | 1.0, 1.1, 1.2        | 15         |
| Warzone 2                    |                      | 15         |
| World at War                 | 0.5                  | 15         |

</details>

## Building

On Windows 10 or 11, open `MultiCAD.sln` in Visual Studio 2022 or later with the C++ build
tools, and build `Release`, `Release_MT` (the DLL that needs no runtime) or `Debug`.

## License

MIT, see [LICENSE](LICENSE).
