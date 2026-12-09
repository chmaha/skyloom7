#!/bin/sh
# Skyloom 7 installer for macOS
# Copyright (C) 2026 chmaha, GPL-3.0-or-later

here=$(cd "$(dirname "$0")" && pwd)
plugins="$HOME/Library/Audio/Plug-Ins"
data="$HOME/Library/Application Support/Skyloom 7"

echo "Skyloom 7 @VERSION@"
echo "Installing VST3, CLAP and Audio Unit into $plugins"
echo "and the impulse responses into $data"
echo

set -e
mkdir -p "$plugins/VST3" "$plugins/CLAP" "$plugins/Components" "$data"
for p in "VST3/Skyloom 7.vst3" "CLAP/Skyloom 7.clap" "Components/Skyloom 7.component"; do
    rm -rf "$plugins/$p"
    cp -R "$here/$(basename "$p")" "$plugins/$p"
    xattr -dr com.apple.quarantine "$plugins/$p" 2>/dev/null || true
done
cp "$here/Skyloom7.irpack" "$data/Skyloom7.irpack.new"
mv -f "$data/Skyloom7.irpack.new" "$data/Skyloom7.irpack"
for f in LICENSE.txt THIRD_PARTY_NOTICES.md "Samplicity README.txt" "Skyloom 7 Manual.pdf"; do
    if [ -f "$here/$f" ]; then cp "$here/$f" "$data/"; fi
done
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "Done. Rescan plug-ins in your host."
echo "To remove Skyloom 7, delete the three Skyloom 7 plug-ins above and the folder $data"
