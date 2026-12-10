# Skyloom 7 notes

Free, GPL-3.0-or-later true stereo convolution reverb: Concert7's DSP, the Skyloom 7 post-chain and GUI (from ../hexaverb), Samplicity's Bricasti M7 impulse responses.

## Layout

- `src/concert7/` Concert7 0.3.1-beta (github.com/pschopen/concert7, commit 6054f9f), `Parameters.*` and most of `dsp/` unchanged. Local changes, keep them small: `PostProcessing.*` Ducker split into `gains()` + `process()` (for Duck Mode Late); `IRDesigner.*` `makeVariant` takes seed and STFT size, plus `decorrelateIR` / `monoIR` for surround planes, and `nativeRT` is the arithmetic mean of the 400-1250 Hz third-octave bands (= the 500 Hz and 1 kHz octaves, ISO 3382-1 T mid) instead of the geometric mean of 500 Hz-2 kHz. Other changes go in `src/skyloom` or `src/plugin`.
- `libs/FFTConvolver` from Concert7; `libs/JUCE` 8.0.15 (the commit Concert7 pins); `libs/clap-juce-extensions` at hexaverb's commit, with `patches/clap-juce-extensions-surround.patch` (CLAP surround ports, from hexaverb) applied by CMake at configure time. Changed here from hexaverb's copy so it works with Skyloom's sidechain bus: port configs only need one output bus, bus 0 is the main input, requests for other input ports are ignored, configs report every input port. Edit the patched file in libs/clap-juce-extensions and regenerate with `git -C libs/clap-juce-extensions diff > patches/clap-juce-extensions-surround.patch`.
- `src/skyloom/Library.*` reads the x42 FLAC names ("Halls - Large Hall.flac", "... ms.flac"); ms files become mono to stereo (both inputs to both outputs).
- `src/skyloom/Surround.*` speaker layouts, planes (speaker pair or single speaker), rows, crossfeed edges per Propagation mode (from hexaverb core4/surround).
- `src/skyloom/Post.*` Skyloom 7 post-chain from hexaverb core4/reverb4.cpp: VLF reverb (own Time), tone shelves, width, Master EQ (ramped stages), gate, mix laws.
- `src/plugin/` processor (adapted from Concert7's), parameters, IR folder lookup, `Editor.*` (JUCE glue for the GUI).
- `src/gui/` the Skyloom 7 GUI from ../hexaverb/gui (software renderer `Gfx`, `AmbienceGui` base trimmed to what `HexGui` uses, `HexGui` face). It keeps hexaverb's control numbers where the meaning is the same (0 Mix, 1 Level, 2 Decay, 9 Width, 10 Pre-delay, 11-14 shelves, 17-19 gate, 37 Early/Late, 42-43 VLF, 44-46 duck, 47-65 Master EQ); Concert7 controls use 20-41 and 69-81 (38 Input, 81 Duck Mode; 68 and 78 are unused); surround 7 Propagation, 8 Crossfeed, 15 Crossfeed Delay, 16 Feed Centre, 30 Mono To Centre, 66 Flip, 82-87 / 88-93 / 94-99 wet trim / delay / width per row (front, centre, wide, side, rear, height); keep GUI numbers below 100 (100+k is the slider hit id). Meters 150-153 in, out, reverb, VLF; 154-159 output rows, 160-165 input rows, 166 row mask, 167 output channels. `Editor.cpp idOf()` is the map to parameter IDs.
- Early / Late slider (37) is not a parameter: it writes Concert7's Early and Late (left of centre cuts Late, right cuts Early, -24 dB = off; centre = both 0 dB, as recorded).
- Lock = keep the Output group (Mix, Level, Width, Output) on program change; Keep On Preset (Options tab / gear menu) sets every group. Kept groups are global (Shared settings); Output is kept by default.
- `tools/title.py` draws the title outlines into `src/gui/title.inc` ("Skyloom 7" / "Convolution Reverb", League Spartan Bold; needs fonttools + uharfbuzz).
- SKYLOOM7_PRIVATE_SKIN=ON: personal builds with a second skin kept outside the repository (git-ignored src/gui/private), under the name "Skyloom 7 Private", Sk7P, com.github.chmaha.skyloom7.private. Use build-private/.
- `resources/ir/` the 268 FLAC files + README from /media/SECONDARY/IR/x42 sets/samplicity-m7-ir.lv2. Untracked (git-ignored) for now.

## Impulse responses: pack and lookup

The 268 FLACs ship as one pack, `Skyloom7.irpack` (built by `tools/PackIR.cpp`, target Skyloom7_IRPack, into build/): "SK7IRPK1", u32 count, u32 0, then per file u16 name length, name, u64 offset, u64 size (little-endian), then the FLAC data unchanged, each aligned to 16 bytes. The plugin memory-maps it (Library::scanPack) and decodes programs from memory; pack and loose files render bit-identically (golden). Embedding into the binary was built and dropped (user 2026-12-09: pack + installer instead; one shared copy for all formats).

Lookup, first hit wins (Shared::irLocations): SKYLOOM7_IR (a pack file or a folder), beside the plugin (bundle Contents/Resources, the folder holding the .vst3 / .clap, "Skyloom 7 IR"), then per OS: Linux $XDG_DATA_HOME or ~/.local/share, /usr/local/share, /usr/share; macOS ~/Library/Application Support, /Library/Application Support; Windows %APPDATA%, %PROGRAMDATA%; each + "/Skyloom 7". In each place a Skyloom7.irpack, else loose "Category - Name[ ms].flac" files (also in an IR subfolder). SKYLOOM7_DEV_IR=ON (default) adds this repo's resources/ir last; build release installers with -DSKYLOOM7_DEV_IR=OFF.

## Installers

Releases are built by GitHub Actions (.github/workflows/release.yml) on native runners: ubuntu-22.04 (older glibc than local Debian), windows-2022 (MSVC + NSIS), macos-15 (Xcode, universal arm64 + x86_64, deployment 10.15). A pushed tag `v*` builds all three and uploads them to that release (`--clobber` if it exists, else a draft); a manual run (workflow_dispatch) only keeps them as workflow artifacts. The Linux job also runs `Skyloom7Dev plugin` against the pack.

- The impulse responses are not in the repository: the workflow downloads `Skyloom7.irpack` and `Samplicity-README.txt` from the `irpack` pre-release. Rebuild it locally (`cmake --build build --target Skyloom7_IRPack`) and replace those assets if the pack ever changes.
- `installer/package.sh linux|windows|macos <Release artefacts> <irpack> <Samplicity README> <out>` makes one installer; CI and release.sh both use it.
- Linux: `Skyloom7-<v>-linux-x86_64.tar.gz`, a folder with `install.sh` (installer/linux/install.sh). Per user ~/.vst3, ~/.clap, ~/.local/share/Skyloom 7; `--system` /usr/lib/vst3, /usr/lib/clap, /usr/share/Skyloom 7; `--uninstall`. Tested.
- Windows: NSIS (installer/windows/Skyloom7.nsi). Common Files VST3 / CLAP, %PROGRAMDATA%\Skyloom 7, uninstaller registered. Tested under Wine.
- macOS: `.pkg` from pkgbuild/productbuild with a choice per format; bundles not relocatable, ad-hoc codesign. Installs to /Library/Audio/Plug-Ins and /Library/Application Support/Skyloom 7. Not signed or notarised: since macOS 15 users need System Settings → Privacy & Security → Open Anyway (right-click Open no longer works).
- All carry LICENSE.txt, THIRD_PARTY_NOTICES.md, the Samplicity README, licences/ and the manual. Changes go in CHANGELOG.md.

Local fallback, `installer/release.sh`: Linux and Windows through package.sh, macOS as a zip with `Install Skyloom 7.command` (no pkgbuild on Linux; mkbom not installed). Build folders:

    cmake --build build --target Skyloom7_IRPack                                  # the pack, from resources/ir
    cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DSKYLOOM7_DEV_IR=OFF
    cmake -S . -B build/win64 -G "Unix Makefiles" -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/clang-cl-xwin.cmake -DCMAKE_BUILD_TYPE=Release -DSKYLOOM7_DEV_IR=OFF
    PATH=~/osxcross/target/bin:$PATH arm64-apple-darwin23.5-cmake -S . -B build/mac-arm64 -DCMAKE_BUILD_TYPE=Release -DSKYLOOM7_DEV_IR=OFF -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
    PATH=~/osxcross/target/bin:$PATH x86_64-apple-darwin23.5-cmake -S . -B build/mac-x86_64 -DCMAKE_BUILD_TYPE=Release -DSKYLOOM7_DEV_IR=OFF -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15
    (build Skyloom7_VST3 Skyloom7_CLAP, plus Skyloom7_AU on macOS; build the osxcross folders with the same <triple>-cmake --build, or a CMake re-run loses the toolchain)
    sh installer/release.sh

- Cross builds need juceaide built natively first in <build>/libs/JUCE/tools (env -i PATH=/usr/bin:/bin cmake -S libs/JUCE -B <build>/libs/JUCE/tools -DJUCE_BUILD_HELPER_TOOLS=ON -DCMAKE_BUILD_TYPE=Custom, then build juceaide). Cross builds skip LTO and the VST3 manifest; macOS links src/plugin/MacAvailability.c. Recipe from ../hexaverb. release.sh refuses private builds.

## Website and manual

- GitHub Pages from main /docs: docs/index.html, css/, js/ (theme switcher), fonts/ (WOFF2 subsets of the repo fonts), img/<theme>/*.webp. Adapted from ../hexaverb/site. README and the repo About link https://chmaha.github.io/skyloom7/.
- `python3 tools/site_shots.py` renders every theme at 1.5x with `Skyloom7Dev gui --scale 1.5 --theme N` and writes the WebP screenshots (needs Pillow). The `readme` shot (Master EQ on) is also docs/img/skyloom7.png for the README. The gui click checks fail at --scale 1.5 (clicks are in 1x coordinates); the shots are fine.
- Manual: docs/manual/manual.src.html + manual.css -> `WEASYPRINT=<path> sh tools/manual.sh` -> docs/Skyloom7-Manual.pdf (20 pages). @VERSION@ from CMakeLists, tour markers copied from docs/index.html.

## Build and checks

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --target Skyloom7_VST3 Skyloom7_CLAP Skyloom7Dev
    cmake --build build --target Skyloom7_IRPack                       # build/Skyloom7.irpack
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev check [--timings]   # every response: load, neutral design = recording
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev conv                # real-time engine vs the response
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev plugin              # processor: all programs, decay, fuzz, state, CPU
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev gui [--out dir]           # renders every tab to PNG, clicks pills / slider / lock / arrows / decay reset
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev surround            # decorrelation, stereo / mono / 5.1 / 7.1.4: every speaker, correlation, Planes mode, LFE, CPU
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev sursweep [--quick]  # 5.1 every program + rebuild time, ms captures, every Propagation mode, flip / feed centre, trim Off, rates / Low CPU / half rate / quad / LCR / 9.1.6 with CPU
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev rt [program ...]    # ISO 3382 EDT / T20 / T30 per octave (Schroeder, noise-compensated) vs native decay; no names = all + summary
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev golden --out f.f32  # 9 stereo scenes as raw floats; cmp before / after a refactor
    build/Skyloom7Dev_artefacts/Release/Skyloom7Dev vst3 --path ~/.vst3/"Skyloom 7.vst3"   # also quad / 5.1 / 7.1 / 7.1.2 / 7.1.4 buses

## Decisions

- 2026-12-09: free + GPL-3; old repo is ../hexaverb. Keep from Skyloom 7: Master EQ, the Smooth dry/wet law, gate, wet trim/delay/width, tone shelves, VLF reverb with Time, levels card, themes, surround (decorrelated plane variants). From Concert7: decay rebuild and modes, Smooth, Offset, early patterns, roll-offs, delay voices, crossfeed, modulation, ducker with sidechain, Low CPU / half rate, SPACE (advanced tab). Dropped: Freeze, takes, late offset, Concert7's IR VLF and post EQ, LS / WIR / user IR libraries.
- FFTConvolver drops trailing IR samples below 1e-6 (upstream): tail cut near -120 dBFS for a full-scale input; left as upstream.
- 2026-12-09 trim against the Seventh Heaven Professional manual: Mix Curve removed, the dry/wet law is always Smooth (the verified LiquidSonics curve: the louder side at unity, the other (2 m)^1.5). Routing and Crossfeed merged into one Input choice (True Stereo / Mono to Stereo capture / No Crossfeed); the summed Mono In is gone because every program has its own mono-to-stereo capture. Direct Width removed (fixed 100 %). Duck Mode added (SH's Late / Wet): Late ducks the late stream (BuiltIR::late, so the response is split whenever Late ducking is active) and the VLF layer, leaving the early reflections; Wet ducks the whole wet signal after the post-chain, as Concert7 did.
- Tabs (flow): DECAY (mode, multipliers), EARLY (roll-offs, pre-delay sync), ECHOES, TONE (shelves), MOTION, DYNAMICS (gate, ducker, Duck Mode, sidechain), SPACE (hall, distance, direct), OPTIONS (Input, Smooth, IR Offset, Low CPU, Half Rate, Keep). Face: VLF Time under Decay, OUTPUT slider in the Output card. Classic REVERB tab: Pre-delay, Width, Pattern, VLF Time, Output.
- Meters: Concert7 has no separate early stream, so the old EARLY / LATE meters became REVERB (wet after post-chain and ducker) and VLF.
- 2026-12-09 surround (step 4): one plane per speaker pair (or single speaker), each with its own convolver, modulators, post-chain (VLF variant = plane index), distance renderer. Plane 0 (front) plays the response itself; plane p > 0 plays decorrelateIR (STFT phase randomisation with energy match, short frames before the 80 ms split, long after, seed 0x5eed0000 + 7919 p), built in parallel threads and cached per response; single-speaker planes use monoIR (0.7071 x the paths into L and R, fed with L = R). Crossfeed between planes as in hexaverb (level, delay, Feed Centre, Flip). Mono input upmixes to hard centre or phantom (0.7071). LFE passes through untouched. Row trim / delay / width apply in surround only. Surround settings are skipped on program change. Stereo output is bit-identical to before the refactor (golden). Measured at 48 k / 512: decorrelated level within 0.07 dB, correlation with the original 0.028; speaker tails correlated at most 0.05; CPU 2.7 % (5.1, 3 planes), 6.2 % (7.1.4, 6 planes) vs 1.1 % stereo.
- Surround GUI from hexaverb: LEVELS card (flow) or meter block (classic) becomes per-row meters with an Input / Output / Wet Trim / Delay / Width view menu when the output has more than 2 channels; SURROUND tab on a stereo track: name dimmed, no controls, two lines of text (as in Clariana).
- The sidechain bus accepts any width (only its first two channels are read). REAPER asks for a surround sidechain beside a surround main bus; refusing it kept the plugin stereo (VST3), and the unmodified CLAP patch gave no surround configs at all with a second input bus. Hosted checks now request the sidechain at the main width. A minimal CLAP host for this (port configs, configurable ports, offline render) was written in the session scratchpad; not kept in the repo.
- Distance works on the dry/wet ratio: readDirectSettings turns Mix into the linear-law mix with the same ratio (mixToRatioMix), Concert7's distance model runs on that, and the output plays it back through the Smooth law (ratioMixToMix). So switching Distance on at its reference distance changes nothing (checked by the plugin command).
- 2026-12-09 native decay = ISO 3382 T mid (user-approved). Concert7's geometric mean of 500 Hz-2 kHz read low on rooms whose highs die early (West Church 4.55 s vs T30 mid 5.00 s). Now within 3 % of the measured T30 mid on average over the 134 programs; the outliers are curved decays (Europa, Hillside, Bass XXL, Redwood Valley, gated) where any single figure depends on the range. Seventh Heaven shows the M7 program's own Decay setting (manual p. 12: Medium Chamber 1.25 s, sampled times are multiples of it), not a measurement; our Medium Chamber measures T30 mid 1.24 s, native 1.27 s. Golden baseline re-recorded after this change.
- 2026-12-09 convolver: FFTConvolver (as in Concert7, tail on a background thread) vs zita-convolver 4.0 (x42's engine), true stereo, 48 kHz, % of one Ryzen 7 5800X core, blocks 64 / 256 / 1024: Studio A 2.3 s 1.86 / 1.17 / 0.84 vs 1.47 / 1.02 / 0.71; Large Hall 3.9 s 1.95 / 1.24 / 0.92 vs 1.65 / 1.22 / 0.94; West Church 6.7 s 2.07 / 1.35 / 1.02 vs 2.12 / 1.61 / 1.35. No clear winner, FFTConvolver kept. Both are exact convolution (Skyloom's engine is -81 to -83 dB from direct convolution, the conv check).
