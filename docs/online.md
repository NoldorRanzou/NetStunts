# Online mode

The online mode is under construction. In this version, up to 8 copies of the
game on Windows, Linux or macOS share a room, vote for a track and drive it at
the same time. Players do not see each other's cars yet.

## Options

| Option | Meaning |
| --- | --- |
| `-host PORT` | Create a room on this UDP port, for example `-host 27001`. |
| `-connect ADDRESS:PORT` | Enter a room, for example `-connect 192.168.1.10:27001`. |
| `-name NAME` | Your name in the room, up to 24 characters. |
| `-room NAME` | Name of the room you create. Needs `-host`. |

`--data-dir DIR` must still come first. Names keep plain ASCII characters; other
letters become `?`. The window title shows the state of the room, and the
console prints what happens in it.

A client keeps trying while the room does not answer. It stops only when the
room is full or uses another version of the game.

To play from another network, the host must forward the UDP port in the router.

## The room

| Phase | What happens | Time |
| --- | --- | --- |
| Waiting | The room needs two players. | |
| Vote | Choose a car and one of three tracks, or Random. | 30 s, or 3 s after the last vote |
| Draw | One vote is drawn, so more votes mean more chances. | 6 s |
| Loading | Missing files arrive. Who is not ready stays out of this race. | up to 60 s |
| Race | Everybody drives. Escape gives up. | 60 s after the first finisher, 9 min in all |
| Results | 10, 8, 6, 5, 4, 3, 2 and 1 points for those who finished. | 15 s |

Then the room votes again. Keys 1 to 4 vote and C opens the car menu. Somebody
who enters during a race waits for the next one. Races of a room have no
replay controls, rewind or ghost, and use the driving rules and frame rate of the
host. The host proposes its own tracks, except those that cannot be driven and
`DEFAULT.TRK`, and avoids the last three.

## Files

A player who lacks the track, or an added car of another player, receives it
from the host during the loading. Files go to `online/` inside the game data,
in a directory named after their contents. They never replace files of the
player, and are not sent again. Size and CRC-32 must match.

Only `.TRK` and `.CSTRK` tracks and car files (`CAR????`, `ST????`, `STDA????`,
`STDB????` and `????.ZIP`) of up to 4 MB can travel. Paths, programs, and the
original tracks and cars of Stunts are always refused.

## Code

| File in `src/net/` | Contents |
| --- | --- |
| `NetStunts.h`, `NetStunts.cpp` | C interface used by the game |
| `net_options.*` | Command line options |
| `net_protocol.*` | Messages as bytes, with a version number |
| `net_room.*` | Rules of the room: votes, draw, race and points. Host only |
| `net_files.*` | Which files may travel, and where they are kept |
| `net_transfer.*` | Files in blocks between two computers |
| `net_session.*` | Connections of host and clients, over ENet |
| `net_lobby.*` | Screen of the room, with Dear ImGui |
| `tests/test-net.cpp` | Test with real local connections and a full race |

`src/restunts/platform/sdl3/online.c` connects all this to the game, and
`src/restunts/c/online_state.h` tells the race that it belongs to a room.

ENet channel 0 is reserved for car positions and channel 1 carries the lobby
and the files. `sdl3_platform_pump` calls the module, so messages also arrive
inside menus and races.

```sh
cmake --build out/windows --target restunts test-net
ctest --test-dir out/windows -R "^net$" --output-on-failure
```
