#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
arch=${1:-x86_64}
. "${AIROS_SDK:-/data1/airos/sdk}/$arch/env.sh"
deps=${AIROS_DEPS:-/data1/airos/deps}/$arch/boot/system
out=$PWD/build/$arch
stage=$out/stage
mkdir -p "$out/include"
ln -sfn "$deps/develop/headers/curl" "$out/include/curl"
headers=$SYSROOT/boot/system/develop/headers
python3 tools/catalog.py check
"${CROSS}g++" --sysroot="$SYSROOT" -specs="$UNWIND_SPECS" -std=c++17 -O2 \
	-Wall -Wextra -Wno-multichar -Wno-unused-parameter \
	-I"$headers/private" -I"$headers/private/shared" -I"$out/include" \
	src/*.cpp -o "$out/airStore" -lbe -ltranslation -lpackage -lshared -llocalestub \
	-lcrypto "$deps/lib/libcurl.so.4" -Wl,-rpath-link,"$deps/lib"
(cd assets && "$TOOLS/rc/rc" -o "$out/airStore.rsrc" app.rdef airStore.rdef
 "$TOOLS/rc/rc" -o "$out/app.rsrc" app.rdef)
"${CROSS}strip" "$out/airStore"
"$TOOLS/xres" -o "$out/airStore" "$out/airStore.rsrc"
if [[ -d $stage ]]; then "$TOOLS/rm_attrs" -rf "$stage"; fi
touch "$out/staging-start"
sleep 0.05
mkdir -p "$stage/apps" "$stage/data/deskbar/menu/Applications" "$stage/documentation/packages/airstore"
cp "$out/airStore" "$stage/apps/"
cp assets/weather-LICENSE assets/sente-LICENSE "$stage/documentation/packages/airstore/"
ln -s ../../../../apps/airStore "$stage/data/deskbar/menu/Applications/airStore"
"$TOOLS/resattr/resattr" -O -o "$stage/apps/airStore" "$out/app.rsrc"
(cd "$stage" && "$TOOLS/mimeset" --all -f --mimedb data/mime_db --mimedb "$MIMEDB" apps/airStore)
mkdir -p "$stage/data/licenses"
echo "Copyright 2026 air/OS contributors. All rights reserved." > "$stage/data/licenses/airStore"
cat > "$stage/.PackageInfo" <<INFO
name airstore
version 0.1.0-5
architecture $arch
summary "Install and update air/OS applications"
description "Browse the reviewed air/OS catalog and manage native packages."
vendor "air/OS"
packager "air/OS contributors"
copyrights { "2026 air/OS contributors" }
licenses { "airStore" }
provides {
	airstore = 0.1.0
	app:airstore = 0.1.0
}
requires {
	haiku >= r1~beta6
	lib:libcurl >= 4
	lib:libcrypto >= 3
}
INFO
# The cross SDK emulates file attributes by inode. Discard entries from
# earlier owners of a reused inode before packing the new files.
while IFS= read -r -d '' entry; do
	dir=$ATTRS/$(stat -c %i "$entry")
	if [[ -L $entry ]]; then dir=$ATTRS/symlink-$(stat -c %i "$entry"); fi
	if [[ -d $dir ]]; then
		find "$dir" -mindepth 1 ! -newer "$out/staging-start" -delete
	fi
done < <(find "$stage" -print0)
"$TOOLS/package/package" create -q -C "$stage" "$out/airstore-0.1.0-5-$arch.hpkg"
