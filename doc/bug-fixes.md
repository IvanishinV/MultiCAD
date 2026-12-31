# Fixed game bugs

Bugs of the original games that MultiCAD fixes, and the versions that have each one. The numbers in
the [README](../README.md#supported-games) come from the totals here.

| Bug                                                                                     | 1.0 | 1.2 | HD 1.1 | Gold | Gold HD | SS2 |
|-----------------------------------------------------------------------------------------|:---:|:---:|:------:|:----:|:-------:|:---:|
| The game set its own volume to 0 in the Windows mixer when it started                   |  x  |  x  |   x    |  x   |    x    |  x  |
| Interface brightness made some player colours look the same, such as yellow and orange  |  x  |  x  |   x    |  x   |    x    |  x  |
| The multiplayer lobby took 3 seconds longer to open than it should                      |  x  |  x  |   x    |  x   |    x    |  x  |
| A single player mission started 1 second later than it could after loading              |  x  |  x  |   x    |  x   |    x    |  x  |
| Crash after the cursor went below the bottom of the screen                              |  x  |  x  |   x    |  x   |    x    |  x  |
| The game ran too fast once Windows had been running for 24.9 days                       |  x  |  x  |   x    |  x   |    x    |  x  |
| Your supply trucks revealed enemies hiding inside buildings                             |  x  |  x  |        |  x   |         |  x  |
| Crash when the last object in an internal list was removed                              |     |  x  |        |  x   |    x    |     |
| Crash when a unit picked another one at random and it no longer existed                 |     |     |        |  x   |    x    |     |
| Crash when checking whether a vehicle can take a load                                   |     |     |        |  x   |    x    |     |
| Crash while drawing the in-game panel                                                   |     |     |        |  x   |    x    |     |
| Crash when a multiplayer game was saved right after an order was given                  |  x  |  x  |   x    |  x   |    x    |     |
| Crash when the game released memory it no longer owned                                  |     |     |        |  x   |    x    |     |
| Russian only: a multiplayer save was announced as the player finishing the game         |  x  |     |   x    |      |         |     |
| A save name Windows can't use, such as CON, stopped the multiplayer match on every PC   |  x  |  x  |   x    |  x   |    x    |  x  |
| A Russian save name stopped the match on PCs where Windows isn't Russian                |     |  x  |        |  x   |    x    |     |
| The results of a multiplayer match also listed players from an earlier game             |  x  |  x  |   x    |  x   |    x    |  x  |
| Crash when an ambient sound was missing, as in the first three American missions of SS2 |     |     |        |      |         |  x  |
| Crash during the final credits after the campaign                                       |     |     |        |      |         |  x  |
| Crash after pressing PrintScreen at resolutions wider than 1024                         |     |     |        |      |         |  x  |
| The white frame that marks your view on the strategic map was drawn wrongly             |     |     |        |      |         |  x  |
| Planes were drawn in the wrong place on the strategic map                               |     |     |        |      |         |  x  |
| Players' names on the loading screen could have the same colour, such as teal and azure |     |     |        |      |         |  x  |
| **Total**                                                                               | 11  | 12  |   10   |  16  |   15    | 15  |

Which column applies to a game:

- **1.0**, **1.2**: Sudden Strike of that version
- **HD 1.1**: Sudden Strike HD v1.1
- **Gold**: Sudden Strike Forever, Sudden Strike Gold, APRM, TWO
- **Gold HD**: Sudden Strike Gold HD v1.2
- **SS2**: Sudden Strike 2, Resource War, the Red Ice Team games and every other mod in the README

The HD mods already fix the supply truck bug themselves, so it isn't counted for them.

## Adding a fix

A bug counts if the original game has it. Problems that MultiCAD itself caused don't. In the commit
that fixes one, add a row, mark the versions, and update the totals here and in the README.
