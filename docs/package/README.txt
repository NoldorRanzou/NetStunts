NetStunts @VERSION@ - Stunts with online races for up to 8 players
By Noldor Ranzou, based on Chocolate Stunts (restunts-bb11). For 64-bit Windows 10 and 11.

Everybody in a room needs the same version.


START
-----
1. Extract the whole zip into a folder of your own, for example C:\Games\NetStunts.
   Do not run the game from inside the zip, and do not use "Program Files".
2. Copy all the files of your original Stunts, version 1.1, to the folder "stunts".
   They are not included. The file MISC.PRE must be directly inside "stunts".
3. Open NetStunts.exe.
   If Windows shows "Windows protected your PC", it is because the program is not
   signed. Only go on if you trust whoever gave it to you: More info > Run anyway.
4. If Windows asks whether NetStunts can use the network, allow it.
5. In the main menu, choose the sign "Online".

A second window with text opens together with the game. Leave it open: it shows what
happens in the room.


PLAY ONLINE
-----------
Rooms            The public rooms. Choose one and press "Join that room".
Create a room    Choose the game, the bots and the maximum of players, and
                 wait for the others.
Join by address  Write the address that a friend gave you, for example
                 203.0.113.9:27001
Races            Your last races. Each one is a file in stunts\races.
Options          Names, map, recording, updates, and the port of the router.

In the room: R when you are ready, C to change the car, Y to write.
In the race: Y writes, R returns to the track in Laps and Cup, T changes the car
that you watch, N hides the names and G the map. Hold Tab to see the table of players;
the options change that key. Controllers work everywhere.

To play alone, choose the sign "Opponent" and then the bots. They are easy, medium
or hard: in the room, choose a bot to change it, or a player to kick or ban them.

The host sends the added tracks and cars that somebody lacks. It never sends
files of the original Stunts.


CREATE A ROOM FOR OTHER HOMES
-----------------------------
The game asks your router to open the UDP port of the room (27001 if you do not
change it), and says in the room whether it worked and which address others can use.
If it did not:

- Turn on UPnP in the settings of your router, or
- forward that UDP port to your PC there ("port forwarding").

With some internet providers nobody can enter from outside, because several homes
share one address. Then somebody else must create the room.

A public room appears in a list on the internet with the address of your connection.
To avoid it, clear "Show it in the public list of rooms" when you create it.


DEDICATED SERVER
----------------
NetStunts-Server.exe opens a room where nobody plays, for example:

    NetStunts-Server.exe -dedicated 27001 -room "My server"

Add -video 1 -audio 1 to show and hear the races, to stream them. Write HELP in its
window to see the commands. Its options are in stunts\server.cfg.


NUKEMNET
--------
Copy nukemnet\netstunts.js to the folder user\gamedefs of NukemNet and restart it.


LICENSES
--------
See THIRD-PARTY-NOTICES.txt and the folder "share".
