#!/bin/bash
# Build the packages for Linux and put them in out/release: the game, and the
# dedicated server on its own. Usage: tools/make_release_linux.sh [owner/repository]
# .github/workflows/linux.yml runs it in Ubuntu 20.04, so that the programs work
# there and in anything newer. SDL goes inside the programs, and opens the
# libraries of the desktop and the sound by itself, if there are any.
set -e
cd "$(dirname "$0")/.."
repository=$1
version=$(sed -n 's/^set(NETSTUNTS_VERSION \([0-9.]*\)).*/\1/p' cmake/net.cmake)
[ -n "$version" ] || { echo "NETSTUNTS_VERSION is not in cmake/net.cmake" >&2; exit 1; }
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "There are changes without a commit: commit them first." >&2
	exit 1
fi

build=out/linux-release-build
release=out/release
game=NetStunts-$version-linux-x86_64
server=NetStunts-Server-$version-linux-x86_64

cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRESTUNTS_BUILD_TESTS=OFF \
	-DRESTUNTS_BUILD_LAUNCHER=OFF "-DNETSTUNTS_REPOSITORY=$repository"
cmake --build "$build" -- -k 0

rm -rf "${release:?}/all" "${release:?}/$game" "${release:?}/$server"
mkdir -p "$release/$game"
cmake --install "$build" --prefix "$release/all" --component Runtime --strip >/dev/null
mv "$release/all/bin"/* "$release/all/lib" "$release/all/THIRD-PARTY-NOTICES.txt" \
	"$release/all/share" "$release/$game/"
rm -rf "$release/all"
# Tools for the development of the game.
(cd "$release/$game" && rm -f repldump pixldump genghost)
for program in NetStunts NetStunts-Server NetStunts-Master; do
	patchelf --set-rpath '$ORIGIN/lib' "$release/$game/$program"
done
mkdir "$release/$game/stunts"

write_text() {
	sed "s/\r\$//; s/@VERSION@/$version ($(git rev-parse --short HEAD))/" "docs/package/$1" |
		sed -f tools/readme_linux.sed > "$2"
	if grep -n 'Windows\|\.exe\|\\' "$2"; then
		echo "$2 still talks about Windows: change tools/readme_linux.sed" >&2
		exit 1
	fi
}
write_text COPY-STUNTS-HERE.txt "$release/$game/stunts/COPY-STUNTS-HERE.txt"
cp -r "$release/$game" "$release/$server"
rm "$release/$server/NetStunts"
write_text README-SERVER.txt "$release/$server/README.txt"
write_text README.txt "$release/$game/README.txt"

for package in "$game" "$server"; do
	chmod -R u=rwX,go=rX "$release/$package"
	tar -C "$release" --owner=0 --group=0 --numeric-owner -c "$package" |
		gzip -9 > "$release/$package.tar.gz"
	(cd "$release" && sha256sum "$package.tar.gz")
done
