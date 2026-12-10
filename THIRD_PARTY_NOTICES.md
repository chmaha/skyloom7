# Third-party notices

Skyloom 7 is GPL-3.0-or-later (see LICENSE). It includes or builds on:

- **Concert7** by Philip Schopen, GPL-3.0-or-later: `src/concert7` (DSP and parameters from commit 6054f9f; changed since: `IRDesigner.cpp` reports the native decay as the ISO 3382 T mid) and the processor in `src/plugin/Processor.*`, which is adapted from it. https://github.com/pschopen/concert7
- **FFTConvolver** and **AudioFFT** by HiFi-LoFi, MIT licence (text in each file): `libs/FFTConvolver`. AudioFFT's fallback FFT is based on Takuya Ooura's radix-4 routines.
- **JUCE** 8, used under AGPL-3.0: `libs/JUCE`.
- **clap-juce-extensions** (MIT) and the **CLAP** SDK (MIT): `libs/clap-juce-extensions`.
- **stb_truetype** by Sean Barrett, public domain or MIT: `libs/stb`.
- **Fira Sans**, **Doto** and **Liberation Sans**, SIL Open Font License 1.1 (licence texts beside the fonts): `resources/fonts`. The title lettering is outlines of League Spartan Bold (SIL OFL 1.1, `resources/fonts/leaguespartan/OFL.txt`), made by `tools/title.py`.
- **Samplicity's M7 impulse responses**, in the FLAC edition from x42 (`samplicity-m7-ir.lv2`). They are not in this repository: the installers carry them packed into `Skyloom7.irpack`, with Samplicity's README beside it. Samplicity's terms: the library is free, and the impulse responses may not be included in any commercial product. Skyloom 7 is free.
- The interface, the processing after the convolution (VLF layer, tone, gate, width, Master Equaliser) and surround are by chmaha.
