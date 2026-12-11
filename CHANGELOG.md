# Changelog

## 1.4.0 (2026-12-11)

- The LiquidSonics programs now play their early reflections and tail at the levels LiquidSonics chose for each program (from their free Bricasti M7 pack for VerbSuite Classics), instead of both at full level. Many halls had early reflections up to 15 dB too loud, and some rooms and spaces a tail up to 12 dB too loud; three programs (Nonlin A, Long Vox Space, Ice Beads) have no separate early reflections. The levels are built in.
- Right-click the library pill to see the LiquidSonics setup again, with the folder in use.

## 1.3.1 (2026-12-11)

- The LiquidSonics setup's **Download** button starts the archive download directly (after a short check on the LiquidSonics site); the line under it opens the LiquidSonics Knowledge Base page as a fallback. The README, website and manual give the same direct link.

## 1.3.0 (2026-12-11)

- Adding the LiquidSonics captures from inside the plugin: until they are found, the header pill reads **+ LS CAPTURES** and opens a setup that links to the LiquidSonics download, finds the downloaded archive in Downloads (or takes it dropped on the window or chosen), checks it and unpacks it into Skyloom 7's own folder, with progress and Cancel. No need to unpack the archive yourself; an unpacked folder can still be chosen. The instance switches to the captures when they are in.
- Opening a session keeps the library its program comes from, also when the captures are added later.
- Corrected the LiquidSonics download link (the old direct link no longer works): it is on the LiquidSonics Knowledge Base.
- Manual: readable numbers in the main window legend, and chapters no longer each start a new page.

## 1.2.0 (2026-12-11)

- LiquidSonics captures: if the free LiquidSonics Fusion-IR sources for the Bricasti M7 are on your computer (unpacked in Downloads, Music or Documents, or pointed to with the `SKYLOOM7_LS` environment variable), Skyloom 7 finds them and plays their 221 programs, including the M7's second banks (Halls 2, Plates 2, Rooms 2, Spaces 2) and Nonlin. They are not included in the installers.
- Weave on the LiquidSonics programs moves between each program's eight real captures, early reflections and tail together, so the second banks' tails move as the hardware's do.
- The pill in the header switches each instance between the LiquidSonics captures and Samplicity, keeping the program where both have it. The choice is saved with the session.
- Weave now has eight versions per program (was seven).
- Faster response on LiquidSonics programs: a change is heard from the first capture at once and the eight captures follow; no dropouts at small buffer sizes when a new response takes over.

## 1.0.0 (2026-12-09)

First release.

- True stereo convolution reverb with the 134 Samplicity M7 programs in six categories, built on Concert7's engine: decay rebuilding from 0.2 to 30 s with five decay modes, early patterns, echoes, tone, modulation, gate and ducker, the hall model and source distance, Low CPU and Half Rate modes.
- Very-low-frequency reverb layer with its own time, Early / Late balance, Lock and Keep On Preset groups.
- Master Equaliser: Lo Cut, Low and High (shelf or bell), Mid and Hi Cut.
- Surround from quad to 9.1.6: a decorrelated reverb per speaker pair, eight propagation modes, crossfeed with delay, trim, delay and width per speaker row, meters per row.
- Six colour themes plus Auto, which colours each category; new instances start on Halls 01 Amsterdam Hall with Auto.
- VST3 and CLAP on Linux, Windows and macOS, plus AU on macOS. The installers include the impulse responses and the PDF manual.
