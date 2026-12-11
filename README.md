# Skyloom 7

**A free true stereo and surround convolution reverb with Weave**, VST3 and CLAP (plus AU on macOS), for Linux, macOS and Windows.

![Skyloom 7](docs/img/skyloom7.png)

**[Website](https://chmaha.github.io/skyloom7/)** · **[PDF manual](https://chmaha.github.io/skyloom7/Skyloom7-Manual.pdf)**

**Weave: convolution that is never the same twice.** Plain convolution freezes one moment of a reverb. A hardware reverb never plays a program exactly the same way twice: captured again, its early reflections come out slightly different (about 4–5 % of their power over the first 160 ms) while the tail stays the same. Weave gives every program eight versions that differ in just that way and crossfades to a random one each second. Held notes gain a faint shimmer; level and tone stay put. Always on; Low CPU turns it off.

Skyloom 7 plays 134 programs of real hardware-reverb captures (Samplicity's M7 impulse responses: halls, chambers, plates, rooms, spaces and ambiences, each with a true stereo and a mono-to-stereo capture) and lets you reshape them rather than only play them back:

- **Decay Time** rebuilds the captured response to any reverb time from 0.2 to 30 s, with low and high multipliers and five rebuild modes (Sabine is the most natural). Double-click the knob to return to the program's own decay, measured the ISO 3382 way (T mid).
- **Early / Late** balance, early-reflection **patterns** borrowed from other programs, separate roll-offs, pre-delay with tempo sync, and IR offset.
- **VLF**: a very-low-frequency reverb layer with its own decay time.
- **Echoes**, **tone** shelves, **Smooth** for evening out the grain of the tail.
- **Dynamics**: a gate and a ducker (Late or whole-reverb ducking, from the main input or the sidechain).
- **Space**: a hall model (volume, absorption) and source placement (distance, source size, mic spacing, direct-sound tone and air).
- **Master Equaliser**: lo cut, three shelf/bell bands and hi cut on the reverb.
- **Surround**: from quad and 5.1 up to 7.1.4 and 9.1.6. Every speaker pair gets its own decorrelated reverb, with propagation modes, crossfeed, and trim, delay and width for each speaker row. The levels panel turns into per-row input or output meters.
- **LiquidSonics captures (optional):** add the free LiquidSonics Fusion-IR sources for the Bricasti M7 ([direct download](https://www.liquidsonics.com/dl/serve.php?link=https://us-east-1.linodeobjects.com/liquidsonics/fusion-ir/sources/LiquidSonics_Bricasti_M7_Fusion-IR_Sources.7z), 7z, about 2.6 GB; if that link stops working, they are on the [LiquidSonics Knowledge Base](https://www.liquidsonics.com/knowledge-base/) under "Can I use the Bricasti M7 captures for free without purchasing a Fusion-IR compatible convolver?") for 221 more programs, including the M7's second banks and Nonlin. Click **+ LS CAPTURES** in the header: Skyloom 7 finds the archive in Downloads (or takes it dropped on the window) and unpacks it into its own folder. An already unpacked folder works too. Each program has eight captures, and Weave moves between the real captures, early reflections and tail together. Early reflections and tail are mixed at LiquidSonics' own level for each program (from their free Bricasti M7 pack for VerbSuite Classics), built in. The pill then switches between them and Samplicity. They are not included in the installers.
- Six colour themes plus Auto, which gives each category its own colour; tooltips on every control; Low CPU and Half Rate modes.

## Download and install

Get the installer for your system from the [Releases](https://github.com/chmaha/skyloom7/releases) page. Each one installs the plugins and one shared impulse-response pack (`Skyloom7.irpack`, about 120 MB) that every plugin format uses.

| System | Installer | Plugins go to | Impulse responses go to |
|---|---|---|---|
| Linux | `Skyloom7-<version>-linux-x86_64.tar.gz`: unpack it and run `./install.sh` in the folder (add `--system` with sudo for all users, `--uninstall` to remove) | `~/.vst3`, `~/.clap` | `~/.local/share/Skyloom7` |
| macOS | `Skyloom7-<version>-macos.pkg` (universal, Apple silicon and Intel) | `/Library/Audio/Plug-Ins/VST3`, `CLAP`, `Components` | `/Library/Application Support/Skyloom7` |
| Windows | `Skyloom7-<version>-windows-x64.exe` | `C:\Program Files\Common Files\VST3`, `CLAP` | `C:\ProgramData\Skyloom7` |

The macOS and Windows installers are not signed by Apple or Microsoft, so the system warns the first time:

- **macOS:** if the installer is blocked, open *System Settings → Privacy & Security* and click **Open Anyway** next to the message about Skyloom 7, or clear the download flag in Terminal first: `xattr -d com.apple.quarantine ~/Downloads/Skyloom7-*-macos.pkg`.
- **Windows:** "Windows protected your PC" → **More info** → **Run anyway**.

Changes are listed in [CHANGELOG.md](CHANGELOG.md).

## Building from source

    git clone --recursive https://github.com/chmaha/skyloom7
    cmake -S skyloom7 -B skyloom7/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build skyloom7/build --target Skyloom7_VST3 Skyloom7_CLAP Skyloom7_IRPack

The impulse responses are not in this repository. Put the FLAC edition of Samplicity's M7 library (as packaged by x42, `samplicity-m7-ir.lv2`) in `resources/ir` before building `Skyloom7_IRPack`, or point the `SKYLOOM7_IR` environment variable at a `Skyloom7.irpack` or a folder of those FLAC files. [NOTES.md](NOTES.md) covers the layout, the checks in `tools/DevMain.cpp` and the installer scripts.

## Credits and licence

Skyloom 7 is free software under the GNU General Public License, version 3 or later ([LICENSE](LICENSE)).

- Convolution, decay rebuilding and most of the advanced DSP come from [Concert7](https://github.com/pschopen/concert7) by Philip Schopen (GPL-3.0-or-later).
- The optional LiquidSonics Fusion-IR sources for the Bricasti M7 are not included: Skyloom 7 plays your own copy. The copyright in the captures rests with Bricasti; LiquidSonics makes them freely available, and any further distribution needs Bricasti's permission. The head and tail level of each program comes from LiquidSonics' free Bricasti M7 Fusion-IR pack for Slate Digital VerbSuite Classics.
- The impulse responses are Samplicity's M7 library. Samplicity's terms: the library is free, and the impulse responses may not be included in any commercial product. Skyloom 7 is free.
- FFTConvolver and AudioFFT (HiFi-LoFi, MIT), JUCE 8, clap-juce-extensions and the CLAP SDK, stb_truetype, and the Fira Sans, Doto, Liberation Sans and League Spartan fonts. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Claude generated some of this code.
