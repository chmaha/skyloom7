#!/bin/sh
# Skyloom 7 installer for Linux
# Copyright (C) 2026 chmaha, GPL-3.0-or-later

set -e

version="@VERSION@"
mode=user
action=install

usage()
{
    cat <<EOF
Skyloom 7 $version installer

Run it from the unpacked folder.

  sh $0              install for this user (~/.vst3, ~/.clap, ~/.local/share/Skyloom 7)
  sh $0 --system     install for all users (/usr/lib/vst3, /usr/lib/clap, /usr/share/Skyloom 7), run with sudo
  sh $0 --uninstall  remove a user install (add --system to remove a system install)
  sh $0 --help       show this text
EOF
}

for arg in "$@"; do
    case "$arg" in
        --system) mode=system ;;
        --user) mode=user ;;
        --uninstall) action=uninstall ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $arg"; usage; exit 1 ;;
    esac
done

if [ "$mode" = system ]; then
    vst3_dir=/usr/lib/vst3
    clap_dir=/usr/lib/clap
    data_dir="/usr/share/Skyloom 7"
    if [ "$(id -u)" -ne 0 ]; then
        echo "A system install needs root: sudo sh $0 $*"
        exit 1
    fi
else
    vst3_dir="$HOME/.vst3"
    clap_dir="$HOME/.clap"
    data_dir="${XDG_DATA_HOME:-$HOME/.local/share}/Skyloom 7"
fi

if [ "$action" = uninstall ]; then
    rm -rf "$vst3_dir/Skyloom 7.vst3" "$clap_dir/Skyloom 7.clap" "$data_dir/Skyloom7.irpack" \
           "$data_dir/LICENSE.txt" "$data_dir/THIRD_PARTY_NOTICES.md" "$data_dir/Samplicity README.txt" \
           "$data_dir/Skyloom 7 Manual.pdf"
    rmdir "$data_dir" 2>/dev/null || true
    echo "Skyloom 7 removed from $vst3_dir, $clap_dir and $data_dir"
    exit 0
fi

here=$(cd "$(dirname "$0")" && pwd)
if [ ! -f "$here/Skyloom7.irpack" ]; then
    echo "Run install.sh from the unpacked Skyloom 7 folder"
    exit 1
fi

mkdir -p "$vst3_dir" "$clap_dir" "$data_dir"
rm -rf "$vst3_dir/Skyloom 7.vst3"
cp -R "$here/Skyloom 7.vst3" "$vst3_dir/"
cp "$here/Skyloom 7.clap" "$clap_dir/"
cp "$here/Skyloom7.irpack" "$data_dir/Skyloom7.irpack.new"
mv -f "$data_dir/Skyloom7.irpack.new" "$data_dir/Skyloom7.irpack"
for f in LICENSE.txt THIRD_PARTY_NOTICES.md "Samplicity README.txt" "Skyloom 7 Manual.pdf"; do
    if [ -f "$here/$f" ]; then cp "$here/$f" "$data_dir/"; fi
done

echo "Skyloom 7 $version installed:"
echo "  VST3       $vst3_dir/Skyloom 7.vst3"
echo "  CLAP       $clap_dir/Skyloom 7.clap"
echo "  responses  $data_dir/Skyloom7.irpack"
