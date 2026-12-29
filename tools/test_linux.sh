#!/bin/bash
# Check the packages of tools/make_release_linux.sh on a computer without a
# screen (it needs xvfb and imagemagick). There are no files of the original
# Stunts here, so nobody can drive: only what comes before that.
# Usage: tools/test_linux.sh <directory with the packages> <results>
packages=$(realpath "$1")
mkdir -p "$2"
results=$(realpath "$2")
work=$(mktemp -d)
failed=0
check() {
	if eval "$2"; then echo "ok      $1"; else echo "FAILED  $1"; failed=1; fi
}
export DISPLAY=:77 SDL_AUDIODRIVER=dummy
Xvfb :77 -screen 0 1400x900x24 >/dev/null 2>&1 &
xvfb=$!
sleep 2
mkdir "$work/game" "$work/server"
tar -C "$work/game" -xzf "$packages"/NetStunts-[0-9]*.tar.gz
tar -C "$work/server" -xzf "$packages"/NetStunts-Server-*.tar.gz
game=$(echo "$work"/game/*)
server=$(echo "$work"/server/*)

check "the packages have the programs" '[ -x "$game/NetStunts" ] &&
	[ -x "$server/NetStunts-Server" ] && [ -x "$server/NetStunts-Master" ] &&
	[ ! -e "$server/NetStunts" ]'
check "the picture of the window" '[ -s "$game/icon/netstunts.png" ]'
check "no library is missing" '! ldd "$game"/NetStunts* "$server"/NetStunts* | grep "not found"'
check "no files of the original Stunts" \
	'[ -z "$(find "$work" -iname "*.trk" -o -iname "*.pre" -o -iname "*.p3s")" ]'
check "the version" '"$game/NetStunts" --version > "$results/version.txt" 2>&1'

# From another directory: the game looks for its files next to the program.
(cd / && exec "$game/NetStunts" >"$results/game.txt" 2>&1) &
running=$!
sleep 6
import -window root "$results/game.png"
check "the game asks for the files of Stunts" 'grep -q "$game/stunts" "$results/game.txt"'
kill $running 2>/dev/null
(cd / && timeout 20 "$server/NetStunts-Server" -dedicated 27001 >"$results/server.txt" 2>&1)
check "so does the server, and it ends" \
	'[ $? != 124 ] && grep -q "$server/stunts" "$results/server.txt"'

"$server/NetStunts-Master" -port 27990 >"$results/master.txt" 2>&1 &
master=$!
sleep 3
check "the list of rooms runs" 'kill -0 $master'
kill $master
kill $xvfb
exit $failed
