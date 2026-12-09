#!/bin/sh
# Skyloom 7 Linux installer builder
# Copyright (C) 2026 chmaha, GPL-3.0-or-later

set -e

src="$1"
build="$2"
version="$3"
out="$4"
manual="$5"
arch=$(uname -m)
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

cp -R "$build/Skyloom7_artefacts/Release/VST3/Skyloom 7.vst3" "$stage/"
cp "$build/Skyloom7_artefacts/Release/CLAP/Skyloom 7.clap" "$stage/"
cp "$build/Skyloom7.irpack" "$stage/"
cp "$src/LICENSE" "$stage/LICENSE.txt"
cp "$src/THIRD_PARTY_NOTICES.md" "$stage/"
cp "$src/resources/ir/README" "$stage/Samplicity README.txt"
if [ -n "$manual" ] && [ -f "$manual" ]; then cp "$manual" "$stage/Skyloom 7 Manual.pdf"; fi
strip --strip-unneeded "$stage/Skyloom 7.clap" "$stage/Skyloom 7.vst3/Contents/$arch-linux/Skyloom 7.so" 2>/dev/null || true

mkdir -p "$out"
target="$out/Skyloom7-$version-linux-$arch.sh"
sed "s/@VERSION@/$version/" "$src/installer/linux/install.sh" > "$target"
(cd "$stage" && tar -c -f - .) >> "$target"
chmod +x "$target"
echo "$target"
