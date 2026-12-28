# Online mode

The online mode is under construction. In this version, copies of the game on
Windows, Linux or macOS can open a room, enter it and see who is inside. Races
are still played alone.

## Options

| Option | Meaning |
| --- | --- |
| `-host PORT` | Create a room on this UDP port, for example `-host 27001`. |
| `-connect ADDRESS:PORT` | Enter a room, for example `-connect 192.168.1.10:27001`. |
| `-name NAME` | Your name in the room, up to 24 characters. |
| `-room NAME` | Name of the room you create. Needs `-host`. |

`--data-dir DIR` must still come first. Names keep plain ASCII characters; other
letters become `?`. The window title shows the state of the room, and the
console prints who enters and leaves.

A client keeps trying while the room does not answer. It stops only when the
room is full (8 players) or uses another version of the game.

To play from another network, the host must forward the UDP port in the router.

## Code

| File in `src/net/` | Contents |
| --- | --- |
| `NetStunts.h`, `NetStunts.cpp` | C interface used by the game |
| `net_options.*` | Command line options |
| `net_protocol.*` | Messages as bytes, with a version number |
| `net_session.*` | Room state for host and clients, over ENet |
| `tests/test-net.cpp` | Test with nine real local connections |

ENet channel 0 is reserved for car positions and channel 1 carries the lobby.
`sdl3_platform_pump` calls the module, so messages also arrive inside menus.

```sh
cmake --build out/windows --target restunts test-net
./out/windows/test-net.exe
```
