#!/bin/sh
# Skyloom 7 release installers, built on Linux
# Copyright (C) 2026 chmaha, GPL-3.0-or-later
#
# Expects these build folders (see NOTES.md, Installers):
#   build             native build with Skyloom7_IRPack (the pack)
#   build/linux       native release build, -DSKYLOOM7_DEV_IR=OFF
#   build/win64       clang-cl + xwin cross build
#   build/mac-arm64   osxcross arm64 build
#   build/mac-x86_64  osxcross x86_64 build
# Writes build/installer/Skyloom7-<version>-{linux-x86_64.sh,windows-x64.exe,macos.zip}

set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
version=${VERSION:-$(sed -n 's/^project(SKYLOOM7 VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")}
out="$root/build/installer"
rel=Skyloom7_artefacts/Release
pack="$root/build/Skyloom7.irpack"
manual="$root/docs/Skyloom7-Manual.pdf"
lipo=${LIPO:-$HOME/osxcross/target/bin/aarch64-apple-darwin23.5-lipo}
rcodesign=${RCODESIGN:-$HOME/.local/bin/rcodesign}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for b in build/linux build/win64 build/mac-arm64 build/mac-x86_64; do
    if [ -f "$root/$b/CMakeCache.txt" ] && grep -q "^SKYLOOM7_PRIVATE_SKIN:BOOL=ON" "$root/$b/CMakeCache.txt"; then
        echo "refusing to package: $b is a private build" >&2
        exit 1
    fi
done
[ -f "$pack" ] || { echo "missing $pack: cmake --build build --target Skyloom7_IRPack" >&2; exit 1; }
mkdir -p "$out"

common()
{
    cp "$pack" "$1/"
    cp "$root/LICENSE" "$1/LICENSE.txt"
    cp "$root/THIRD_PARTY_NOTICES.md" "$1/"
    cp "$root/resources/ir/README" "$1/Samplicity README.txt"
    if [ -f "$manual" ]; then cp "$manual" "$1/Skyloom 7 Manual.pdf"; fi
    mkdir -p "$1/licenses/fonts" "$1/licenses/JUCE" "$1/licenses/clap-juce-extensions" "$1/licenses/clap"
    for f in doto fira leaguespartan; do cp "$root/resources/fonts/$f/OFL.txt" "$1/licenses/fonts/$f-OFL.txt"; done
    cp "$root/resources/fonts/liberation/LICENSE" "$1/licenses/fonts/liberation-LICENSE.txt"
    cp "$root/libs/JUCE/LICENSE.md" "$1/licenses/JUCE/"
    cp "$root/libs/clap-juce-extensions/LICENSE.md" "$1/licenses/clap-juce-extensions/"
    cp "$root/libs/clap-juce-extensions/clap-libs/clap/LICENSE" "$1/licenses/clap/LICENSE.txt"
}

# Linux
if [ -d "$root/build/linux/$rel" ]; then
    s="$work/linux"
    mkdir -p "$s"
    cp -R "$root/build/linux/$rel/VST3/Skyloom 7.vst3" "$s/"
    cp "$root/build/linux/$rel/CLAP/Skyloom 7.clap" "$s/"
    strip --strip-unneeded "$s/Skyloom 7.clap" "$s/Skyloom 7.vst3/Contents/x86_64-linux/Skyloom 7.so"
    common "$s"
    t="$out/Skyloom7-$version-linux-x86_64.sh"
    sed "s/@VERSION@/$version/" "$root/installer/linux/install.sh" > "$t"
    (cd "$s" && tar -c -f - .) >> "$t"
    chmod +x "$t"
    echo "$t"
fi

# Windows
if [ -d "$root/build/win64/$rel" ]; then
    s="$work/windows"
    mkdir -p "$s"
    cp -R "$root/build/win64/$rel/VST3/Skyloom 7.vst3" "$s/"
    cp "$root/build/win64/$rel/CLAP/Skyloom 7.clap" "$s/"
    common "$s"
    t="$out/Skyloom7-$version-windows-x64.exe"
    makensis -V2 -DVERSION="$version" -DSTAGE="$s" -DOUTFILE="$t" "$root/installer/windows/Skyloom7.nsi"
    echo "$t"
fi

# macOS
if [ -d "$root/build/mac-arm64/$rel" ] && [ -d "$root/build/mac-x86_64/$rel" ]; then
    s="$work/macos/Skyloom 7 $version"
    mkdir -p "$s"
    for b in "VST3/Skyloom 7.vst3" "AU/Skyloom 7.component" "CLAP/Skyloom 7.clap"; do
        name=$(basename "$b")
        cp -R "$root/build/mac-arm64/$rel/$b" "$s/$name"
        rm -rf "$s/$name/Contents/_CodeSignature"
        "$lipo" -create "$root/build/mac-arm64/$rel/$b/Contents/MacOS/Skyloom 7" "$root/build/mac-x86_64/$rel/$b/Contents/MacOS/Skyloom 7" \
            -output "$s/$name/Contents/MacOS/Skyloom 7"
        "$rcodesign" sign "$s/$name" >/dev/null
    done
    common "$s"
    sed "s/@VERSION@/$version/" "$root/installer/macos/Install Skyloom 7.command" > "$s/Install Skyloom 7.command"
    chmod +x "$s/Install Skyloom 7.command"
    t="$out/Skyloom7-$version-macos.zip"
    rm -f "$t"
    (cd "$work/macos" && zip -q -r -y "$t" "Skyloom 7 $version")
    echo "$t"
fi
