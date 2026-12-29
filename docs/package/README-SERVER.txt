NetStunts @VERSION@ - dedicated server
By Noldor Ranzou, based on Chocolate Stunts (restunts-bb11). For 64-bit Windows 10 and 11.

1. Extract the whole zip into a folder of your own.
2. Copy all the files of your original Stunts, version 1.1, to the folder "stunts".
   They are not included. The file MISC.PRE must be directly inside "stunts".
3. Open a room:

       NetStunts-Server.exe -dedicated 27001 -room "My server"

   With a window and sound, to stream the races:

       NetStunts-Server.exe -dedicated 27001 -room "My server" -video 1 -audio 1

4. The players need the UDP port of the room. The server asks the router to open it.
   On a rented computer, open it in its firewall and in the panel of the provider.

Write HELP to see the commands. The same commands, one in each line, can be in
stunts\server.cfg, which the server creates the first time. stunts\server.log keeps
what happens, and stunts\bans.txt the addresses that cannot enter.

To add tracks, copy the .TRK files to "stunts" or "tracks". The players receive
them from the server.


LIST OF ROOMS
-------------
NetStunts-Master.exe keeps the public list of rooms, on UDP port 27000. Only the
owner of the list needs it. It does not use the files of Stunts.


LICENSES
--------
See THIRD-PARTY-NOTICES.txt and the folder "share".
