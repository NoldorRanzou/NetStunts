# Online mode

Up to 8 copies of the
game on Windows, Linux or macOS share a room, vote for a track and race on it.
Everybody sees the cars of the others move, with their own model, color and
name. Bots can fill the free places. A dedicated server can keep a room open,
and a public list shows the rooms.

## The online screen

The **Online** sign of the main menu opens a screen with the list of rooms, and
others to create a room, to join one with its address and port, and to change the
options. It works with the mouse, with the arrows, Space and Enter, or with a
controller. The name and the other fields are kept in `online.cfg`, inside the
game data. Leaving a room returns to this screen, and from there to the menu.

The host decides who chooses the tracks: the players, with a vote, or the host,
from the list of the room. A room can have a password, and a maximum of 2 to 8
players. The bots count, but they leave their place to who enters. Others can still
watch.

**Y** writes to the room, there and during a race. Everybody reads it, and the
console of the server too.

## Controllers

The game already works with Xbox controllers (XInput), PlayStation ones and
others, see [the SDL3 port](sdl3.md). The online screens add these buttons:

| Button | Action |
| --- | --- |
| D-pad or left stick | Move |
| A | Choose. In a text, opens a keyboard on the screen |
| B | Back |
| LB, RB | Change the tab. While watching a race, change the car |
| Y | In a room, change the car to drive |
| Start | In a room, ready. In the keyboard, done |
| X | In the keyboard, erase |

**Play alone against bots** opens a room with 7 bots. The **Opponent** sign of the
main menu goes there too, after asking whether to race against one opponent, as in
the original game, or against bots. In any room, the host chooses the game and how
many bots there are.

## The host and the players

- Two players cannot have the same name: the second one is `PLAYER2`, and so on.
- The host chooses a player of the list to kick them for 5 minutes or to ban their
  address, and a bot to change its level. Nobody can kick or ban the host.
- The list shows the color of each car, and the ping of each player.
- The host can limit the cars: only race cars, sports cars, rally cars, or the same
  one for everybody.
- The players can also vote for the mode of the next race, if the host allows it.
- After a race, **R** asks for a rematch. If more than half of the people want it,
  the same track starts again without a vote.

## Bots

| Level | How it drives |
| --- | --- |
| Easy | Slow, brakes too much and makes mistakes in the corners |
| Medium | Moderate speed, avoids the others and takes most corners well |
| Hard | Fast and precise, and always tries to pass |

## On the screen

The names over the other cars go away with **N**, and the map of the corner with
**G**. The list of the race shows how many seconds separate the cars. The same
options are in the online screen, for all the races.

Holding **Tab**, or the left of the directions of a controller, opens a table with the
track and everybody in the room: place, car, lap, time or distance to the leader,
ping, and points of the cup. Below are those who drive in the next race and the
spectators. The options of the online screen change the key and the button, which
`online.cfg` keeps as `tablekey` and `tablebutton`.

## Watching a race again

The game keeps each race of a room in a file of the directory `races`, inside the
game data. The tab **Races** of the online screen lists them, to watch or delete
them. A file has the track and the added cars that it needs, so it also works in
the computer of somebody else, in the same version of the online mode. **Keep my
races** in the options turns this off. A dedicated server keeps none.

| Key | Controller | Action |
| --- | --- | --- |
| Space | A | Pause |
| Up, Down | D-pad | 10 seconds forward or back |
| Home | | To the beginning |
| F, S | | Faster or slower, from 1/4 to 8 times |
| Left, Right | LB, RB | Another car |
| V | | Automatic camera |
| Escape | | Leave |

## Games

| Game | Who wins | Collisions | After a crash |
| --- | --- | --- | --- |
| Classic race | The first 3 to finish | Optional | Out of the race |
| Time trial | The best time when the period ends, 1 to 9 minutes | Never | Back to the start |
| Laps | The first 3 to complete 1 to 9 laps | Optional | Back on the track |
| Cup | The most points after 4 races, with a podium | Optional | Back on the track |

Everybody starts together, after a countdown. The cars do not collide during the
first 5 seconds. A collision only slows and deflects the car that hits the other
one. After pushing a car for 3 seconds, it goes through, because there is no
reverse gear. A car that returns to the track appears stopped in a place where
it was driving well, and cannot be hit for 3 seconds. **R** does the same for a
car that is stuck, in Laps and Cup.

Who finishes, is out or enters during a race watches the others. **T** and
**Shift+T** choose the car, and the camera keys of the game work as usual. **V**
turns on a camera that looks for the best action on its own, and turns it off.

Bots use the opponents and the cars of the original game, and the computer of
the host drives them. A bot leaves when a player needs its place and returns
when a player leaves. Bots can crash too, and they vote at random.

## Options

These options open a room without going through the menu.

| Option | Meaning |
| --- | --- |
| `-host PORT` | Create a room on this UDP port, for example `-host 27001`. |
| `-connect ADDRESS:PORT` | Enter a room, for example `-connect 192.168.1.10:27001`. |
| `-name NAME` | Your name in the room, up to 24 characters. |
| `-room NAME` | Name of the room you create. Needs `-host`. |
| `-password TEXT` | Password of the room you create or enter. |
| `-track NAME` | Track of the first race. Needs `-host`. |
| `-command TEXT` | Run a command of the server when the room opens. It can appear several times. Needs `-host`. |
| `-spectate` | Enter a room only to watch. |
| `-dedicated PORT` | Create a room without a player, see below. |
| `-video 1`, `-audio 1` | A dedicated server with a window, and with sound. |
| `-nukemnet` | The room comes from NukemNet. |

`--data-dir DIR` must still come first. Names keep plain ASCII characters; other
letters become `?`. The window title shows the state of the room, and the
console prints what happens in it.

A client keeps trying while the room does not answer. It stops only when the
room is full or uses another version of the game.

To play from another network, the router of the host must let the UDP port of the
room in. The host asks for it with UPnP, and the room says whether it worked and
which address the others can use. The port closes with the room. Routers without
UPnP need the port forwarded by hand. **Open the port of my rooms in the router**
in the options, or `UPNP OFF` in a server, turns this off.

## Dedicated server

`NetStunts-Server.exe` opens a room where nobody plays, and stays open. It needs
the same game data as the game: run it in that directory, or use `--data-dir`.

```sh
NetStunts-Server.exe -dedicated 27001 -room "My server"
NetStunts-Server.exe -dedicated 27001 -room "My server" -video 1 -audio 1
```

The first one has no window or sound. The second one shows the races with an
automatic camera and the positions of all the cars, for example to stream them.

The console shows the chat and what happens: who enters or leaves, votes, tracks,
leaders, crashes and results. It also reads commands. `HELP` explains them all.

| Commands | Use |
| --- | --- |
| `STATUS`, `PLAYERS`, `TRACKS` | What there is |
| `SAY` | Write to everybody |
| `KICK`, `BAN`, `UNBAN`, `BANLIST` | Take people out, or let them return |
| `MODE`, `LAPS`, `TIMELIMIT`, `COLLISIONS`, `BOTS`, `BOTLEVEL`, `CARS`, `MODEVOTE` | The game |
| `TRACK`, `TRACKVOTE`, `START`, `ENDRACE` | The next race and the current one |
| `VOTES` | The players can vote for some of these, with `!help` in the chat |
| `MAXPLAYERS`, `MAXPING`, `MAXSPEC`, `PASSWORD`, `ROOM`, `LIST`, `UPNP` | The room |
| `SHOW`, `HIDE`, `SOUND`, `CAMERA` | The window, if it has one |
| `UPDATES`, `CONFIG RELOAD`, `QUIT` | The program |

The same commands, one in each line, can be in `server.cfg`, which the server
creates in the game data. They run when it opens. `server.log` keeps the console,
and `bans.txt` the addresses that cannot enter.

## List of rooms

`NetStunts-Master.exe` keeps the list, on UDP port 27200 or the one of `-port`.
Each public room writes to it every 10 seconds, and disappears when it stops. The
games ask it for the list, and measure the ping of each room themselves. It needs
no game data, and `master.log` keeps what happens.

The address is `master` in `online.cfg`. Without that line it is
`bdbros.ddns.net`. A room that is not reachable from outside, because its port is
not forwarded, can appear in the list but nobody can enter.

## Updates

On Windows, the game and the server look for a newer version when they start, and
the server also every 6 hours. The game installs it in the menus, never inside a
room, and opens again. The server waits until it has been empty for 30 seconds.
**Install new versions automatically** in the options, or `UPDATES OFF` in the
server, turns this off.

The packages come from the releases of a GitHub repository, which must be public.
A build only looks for them if it has `-DNETSTUNTS_REPOSITORY=owner/name`. The tag
is `v` and the version in `cmake/net.cmake`, and the packages are
`NetStunts-VERSION-win64.zip` and `NetStunts-Server-VERSION-win64.zip`. Each one
has a single directory with the name of the file, and the programs inside. The
second one is for directories without `NetStunts.exe`. The SHA-256 that GitHub
publishes must match. If anything fails, the previous files return.

## Packages

`bash tools/make_release.sh [owner/repository]`, in the MSYS2 UCRT64 terminal, makes
both packages in `out/release/`. They have everything except the files of the
original Stunts, which each player copies to the directory `stunts` of the package.
The programs look there if the current directory does not have them, and explain it
if they are missing.

`.github/workflows/linux.yml` makes the packages for Linux, `NetStunts-VERSION-linux-x86_64.tar.gz`
and `NetStunts-Server-VERSION-linux-x86_64.tar.gz`, with `tools/make_release_linux.sh`, and checks
them with `tools/test_linux.sh`. It runs with each tag that starts with `v`, or from the
**Actions** page of the repository. They need glibc 2.31 or later. There are no automatic
updates in Linux.

## NukemNet

Copy `nukemnet/netstunts.js` to the `user/gamedefs` directory of NukemNet, and
choose the directory with `NetStunts.exe` there. It offers the four games, with
the same options of the host as the game, and a dedicated server.

## The room

| Phase | What happens | Time |
| --- | --- | --- |
| Waiting | The room needs two players, or bots. | |
| Vote | Choose a car and one of three tracks, or Random. If the host chooses the track, there is no vote. | 30 s, or 3 s after the last vote |
| Draw | One vote is drawn, so more votes mean more chances. | 6 s |
| Loading | Missing files arrive. Who is not ready stays out of this race. | up to 60 s |
| Race | Everybody drives. Escape gives up. | 60 s after the first finisher, 9 min in all. A time trial lasts what the host chose |
| Results | 10, 8, 6, 5, 4, 3, 2 and 1 points for those who finished. | 15 s |

The cars start in two columns and four rows behind the finish line, by order of
arrival in the room. There is no truck, and the track file does not change.

Then the room votes again. Keys 1 to 4 vote and C opens the car menu. Somebody
who enters during a race watches it and drives the next one. Races of a room have no
rewind or ghost, and use the driving rules and frame rate of the
host. The host proposes its own tracks, except those that cannot be driven, and
avoids the last three.

## Files

A player who lacks the track, or an added car of another player, receives it
from the host during the loading. Files go to `online/` inside the game data,
in a directory named after their contents. They never replace files of the
player, and are not sent again. Size and CRC-32 must match.

Only `.TRK` and `.CSTRK` tracks and car files (`CAR????`, `ST????`, `STDA????`,
`STDB????` and `????.ZIP`) of up to 4 MB can travel. Paths, programs, and the
original tracks and cars of Stunts are always refused.

Each added car is drawn with the files of its own driver, even if two players
have different cars with the same letters. A Countach replaces a car whose files
cannot be loaded.

## Code

| File in `src/net/` | Contents |
| --- | --- |
| `NetStunts.h`, `NetStunts.cpp` | C interface used by the game |
| `net_options.*` | Command line options |
| `net_protocol.*` | Messages as bytes, with a version number |
| `net_room.*` | Rules of the room: votes, draw, race and points. Host only |
| `net_game.h`, `net_pose.h` | Settings of a game, and what the others see of a car |
| `net_motion.*` | Smooth movement from positions that arrive irregularly |
| `net_files.*` | Which files may travel, and where they are kept |
| `net_transfer.*` | Files in blocks between two computers |
| `net_session.*` | Connections of host and clients, over ENet |
| `net_session_host.cpp` | What only the host does with them |
| `net_recording.*`, `net_session_replay.cpp` | Races in files, and showing them again |
| `net_cars.*` | Which cars a room allows |
| `net_events.*` | What happens in the room, as text |
| `net_commands.*`, `net_votes.*` | Commands of the host, and votes of the players |
| `net_console.*` | Console of the dedicated server, and its log |
| `net_bans.*` | Addresses that cannot enter |
| `net_rooms.*` | Messages of the list of rooms |
| `net_announcer.*`, `net_browser.*` | A room that appears in the list, and a game that asks for it |
| `net_master.*`, `src/master/main.cpp` | The program with the list |
| `net_upnp.*` | Opens the port of the room in the router |
| `net_release.*`, `net_update.*` | Which version is the latest, and its installation |
| `net_menu.cpp`, `net_lobby.*` | Online screen, and screen of the room, with Dear ImGui |
| `net_table.*` | Table over the race, and the choice of its key |
| `net_player_text.*` | What the room and the table say in the same way |
| `net_screen.*` | Style, keyboard and controller of all of them |
| `net_settings.*` | What the online screen remembers |
| `tests/` | Tests with real local connections, a full race and a list of rooms |

The race itself is in `src/restunts/platform/sdl3/`:

| File | Contents |
| --- | --- |
| `online_race.c` | Start, laps, return to the track and spectators |
| `online_rivals.c` | Cars of the others, and collisions with them |
| `online_bots.c` | Bots, which borrow the opponent of the original game |
| `online_route.c` | How far a car is, and safe places of the track |
| `online_chat.c` | Writing during a race |
| `online_director.c` | Automatic camera |
| `online_server.c` | Dedicated server |
| `online_data.c` | Where the files of the original game are |
| `online_hud.c` | Texts over the race, drawn by `frame/frame_online_status.c` |

The physics of the original game only moves the car of the player. The bots use
it too, one after another, between `extended_physics_capture` and
`extended_physics_restore`, which leave the player's car as it was.

`src/restunts/platform/sdl3/online.c` connects all this to the game, and
`src/restunts/c/online_state.h` tells the race that it belongs to a room.
`online_cars.h` lists the cars of the other players, which
`frame/frame_multi_replay.c` draws and `frame/frame_online_names.c` names.
`init_car_on_grid` in `gameinit.c` gives each car its place at the start, and
`menu/menu_online_sign.c` draws the sign of the main menu.

ENet channel 0 carries the car positions, 20 times per second, and channel 1 the
lobby and the files. `sdl3_platform_pump` calls the module, so messages also arrive
inside menus and races.

```sh
cmake --build out/windows --target restunts restunts_server restunts_master test-net
ctest --test-dir out/windows -R "^net$" --output-on-failure
```
