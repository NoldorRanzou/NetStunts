#!/bin/bash
# Make the packages for Windows, for those who play and for a dedicated server:
#   out/release/NetStunts-<version>-win64.zip
#   out/release/NetStunts-Server-<version>-win64.zip
# Run it from the MSYS2 UCRT64 terminal, without uncommitted changes:
#   bash tools/make_release.sh [owner/repository]
# The version is NETSTUNTS_VERSION, in cmake/net.cmake. The repository is where the
# programs look for updates. Without it, they never do. To publish an update, add both
# files to a release of that repository with the tag v<version>.
set -e
cd "$(dirname "$0")/.."
repository=$1
version=$(sed -n 's/^set(NETSTUNTS_VERSION \([0-9.]*\)).*/\1/p' cmake/net.cmake)
[ -n "$version" ] || { echo "NETSTUNTS_VERSION is not in cmake/net.cmake" >&2; exit 1; }
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "There are changes without a commit: commit them first." >&2
	exit 1
fi

build=out/release-build
release=out/release
game=NetStunts-$version-win64
server=NetStunts-Server-$version-win64

# Use the sources that another build already downloaded.
sources=()
for directory in out/deps/*-src; do
	[ -d "$directory" ] || continue
	name=$(basename "$directory" -src)
	sources+=("-DFETCHCONTENT_SOURCE_DIR_${name^^}=$PWD/$directory")
done
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRESTUNTS_BUILD_TESTS=OFF \
	-DRESTUNTS_BUILD_NET_TESTS=OFF -DRESTUNTS_BUILD_LAUNCHER=OFF \
	"-DNETSTUNTS_REPOSITORY=$repository" -DNETSTUNTS_UPDATE_TEST= "${sources[@]}" >/dev/null
cmake --build "$build"

rm -rf "${release:?}"
mkdir -p "$release"
cmake --install "$build" --prefix "$release/all" --component Runtime --strip >/dev/null

# The programs go in the first directory, where a player looks for them.
mkdir "$release/$game"
mv "$release/all/bin"/* "$release/$game/"
mv "$release/all/THIRD-PARTY-NOTICES.txt" "$release/all/share" "$release/$game/"
rm -rf "$release/all"
(cd "$release/$game" && rm -f repldump.exe pixldump.exe genghost.exe)
mkdir "$release/$game/stunts"

# Every library that the programs need must be there or belong to Windows.
for file in "$release/$game"/*.exe "$release/$game"/*.dll; do
	for library in $(objdump -p "$file" | sed -n 's/^\s*DLL Name: //p'); do
		if [ ! -f "$release/$game/$library" ] && [ -f "$MINGW_PREFIX/bin/$library" ]; then
			echo "$(basename "$file") needs $library, which is not in the package" >&2
			exit 1
		fi
	done
done

write_text() {
	sed "s/@VERSION@/$version ($(git rev-parse --short HEAD))/; s/\r\$//; s/\$/\r/" \
		"docs/package/$1" > "$2"
}
write_text COPY-STUNTS-HERE.txt "$release/$game/stunts/COPY-STUNTS-HERE.txt"

# The server is the same without the game. The updates know it by that.
cp -r "$release/$game" "$release/$server"
rm "$release/$server/NetStunts.exe"
write_text README-SERVER.txt "$release/$server/README.txt"
write_text README.txt "$release/$game/README.txt"
mkdir "$release/$game/nukemnet"
cp nukemnet/netstunts.js "$release/$game/nukemnet/"

for package in "$game" "$server"; do
	(cd "$release" && /c/Windows/System32/tar.exe -a -cf "$package.zip" "$package") &
done
wait
for package in "$game" "$server"; do
	[ -s "$release/$package.zip" ] || { echo "Could not make $package.zip" >&2; exit 1; }
	(cd "$release" && sha256sum "$package.zip")
done
