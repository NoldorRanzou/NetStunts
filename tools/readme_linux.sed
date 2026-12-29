# Turn the texts of docs/package into those of the packages for Linux.
s/For 64-bit Windows 10 and 11\./For 64-bit Linux (x86_64)./
s/^1\. Extract the whole zip into a folder of your own, for example .*/1. Extract the package into a folder of your own, where you can write:/
s/^   Do not run the game from inside the zip.*/       tar xzf NetStunts-*-linux-x86_64.tar.gz/
s/^1\. Extract the whole zip into a folder of your own\./1. Extract the package into a folder of your own:  tar xzf NetStunts-Server-*.tar.gz/
s/^3\. Open NetStunts\.exe\./3. Open the program NetStunts, or write .\/NetStunts in a terminal of that folder./
/^   If Windows shows/d
/^   signed\. Only go on/d
s/^4\. If Windows asks whether.*/4. If your system has a firewall, it must allow UDP. Rooms use the port 27001./
/^A second window with text opens/,/^happens in the room\./c\
A terminal shows what happens in the room, if you open the game from one.
s/recording, updates, and the port/recording, and the port/
/^NUKEMNET$/,/^Copy nukemnet/d
s/stunts\\/stunts\//g
s/NetStunts-Server\.exe/.\/NetStunts-Server/g
s/NetStunts-Master\.exe/.\/NetStunts-Master/g
s/NetStunts\.exe/.\/NetStunts/g
