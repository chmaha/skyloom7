#!/bin/sh
# Skyloom 7 macOS installer builder
# Copyright (C) 2026 chmaha, GPL-3.0-or-later

set -e

src="$1"
build="$2"
version="$3"
out="$4"
manual="$5"
sign="${SKYLOOM7_INSTALLER_IDENTITY:-}"
art="$build/Skyloom7_artefacts/Release"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

component()
{
    id="$1"; payload="$2"; location="$3"
    mkdir -p "$work/root-$id"
    cp -R "$payload" "$work/root-$id/"
    pkgbuild --root "$work/root-$id" --identifier "com.github.chmaha.skyloom7.$id" --version "$version" \
             --install-location "$location" "$work/$id.pkg"
}

component vst3 "$art/VST3/Skyloom 7.vst3" "/Library/Audio/Plug-Ins/VST3"
component clap "$art/CLAP/Skyloom 7.clap" "/Library/Audio/Plug-Ins/CLAP"
component au "$art/AU/Skyloom 7.component" "/Library/Audio/Plug-Ins/Components"
mkdir -p "$work/data"
cp "$build/Skyloom7.irpack" "$work/data/"
cp "$src/LICENSE" "$work/data/LICENSE.txt"
cp "$src/THIRD_PARTY_NOTICES.md" "$work/data/"
cp "$src/resources/ir/README" "$work/data/Samplicity README.txt"
if [ -n "$manual" ] && [ -f "$manual" ]; then cp "$manual" "$work/data/Skyloom 7 Manual.pdf"; fi
pkgbuild --root "$work/data" --identifier com.github.chmaha.skyloom7.data --version "$version" \
         --install-location "/Library/Application Support/Skyloom 7" "$work/data.pkg"

sed "s/@VERSION@/$version/g" "$src/installer/macos/distribution.xml" > "$work/distribution.xml"
mkdir -p "$out"
target="$out/Skyloom7-$version-macos.pkg"
if [ -n "$sign" ]; then
    productbuild --distribution "$work/distribution.xml" --package-path "$work" --sign "$sign" "$target"
else
    productbuild --distribution "$work/distribution.xml" --package-path "$work" "$target"
fi
echo "$target"
