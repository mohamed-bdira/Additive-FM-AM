# Cortexia

A polyphonic hybrid synthesizer for macOS, Windows and Linux (VST3, Audio Unit, standalone).
Two engines play every note together and can modulate each other at audio rate:

- **Engine A, additive.** Up to 512 partials per voice. The first 16 come from a SIMD
  oscillator bank, the rest from an inverse-FFT spectral engine locked to it in phase.
  Prism (inharmonic stretch), odd/even balance, blur, spectral unison and a drawable filter curve.
  Drop in a recorded note and its partials are read into the engine, or into a second shape to morph towards.
- **Engine B, wavetable and FM.** Ten factory tables, your own WAV files or tables you draw
  in the built-in editor, with PM, FM, AM, RM and hard sync, eight-voice unison and 1x/2x/4x oversampling.

Beside them sit a clean sub oscillator, which can skip the filters, and a noise source with a color control.

After the engines: a filter with nine modes (state variable, saturating ladder, tuned combs and vowels), a 16-band resonator that follows the chord you
play, a 32-slot modulation matrix with three envelopes, four drawable LFOs and eight macros, an arpeggiator with a 16-step pattern that follows the host's beat, and a master rack
you can reorder, with distortion, OTT, chorus, spectral-blur delay, reverb, four-band EQ and limiter. 104 factory presets are included, in a
browser with search, tags and favourites, each with four named macros. 
Randomize makes new patches while keeping the sections you lock. Every edit can be undone, and A/B compare keeps two versions of a patch side by side.

![Cortexia](docs/images/cortexia.png)

## Build

You need CMake 3.22 or newer and a C++20 compiler (Xcode 14+, Visual Studio 2022, GCC 11+ or Clang 14+).

```bash
git clone --recurse-submodules https://github.com/mohamed-bdira/Additive-FM-AM
cd Additive-FM-AM
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

On Linux, first install the JUCE dependencies:

```bash
sudo apt-get install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev
```

The results are in `build/Cortexia_artefacts`, and on macOS and Linux the plugins are also copied to your
user plugin folder. On Windows, copy `Cortexia.vst3` to `C:\Program Files\Common Files\VST3` yourself: that folder
needs administrator rights. x86-64 builds need a CPU with AVX2 and FMA (Intel Haswell or AMD Excavator, and newer).

| CMake option | Default | |
|---|---|---|
| `CORTEXIA_BUILD_TESTS` | `ON` | Build `CortexiaTests` |
| `CORTEXIA_COPY_PLUGIN` | `ON`, on Windows `OFF` | Copy plugins to the plugin folder after building |
| `CORTEXIA_LTO` | `ON` | Link-time optimisation |
| `CORTEXIA_ASAN` | `OFF` | AddressSanitizer and UBSan |

## Tests

`CortexiaTests` runs everything. Name one or more categories to run only those: `state`, `voice`,
`engineB`, `spectral`, `filter`, `modulation`, `fx`, `ui`, `theme`, `wavetable`, `preset`, `macro`, `history`, `arp`, `analysis`, `realtime`. The UI, theme and wavetable tests need a
display, or `xvfb-run` on Linux.

`CortexiaTests bench` measures CPU load per audio block, and the worst block at small buffer sizes.

## Using it

- Drag a coloured modulation source onto any knob to connect it. Drag the dot under the knob to change the depth.
- Draw in the partial editor to shape Engine A, and in the LFO editor to shape an LFO.
- **Capture B → A** analyses what Engine B is playing and copies its spectrum to Engine A's partials.
- The letter keys play notes when the window has focus.
- **Edit** above Engine B's display opens the wavetable editor. Draw the wave on the left or its harmonics on the
  right, start from a shape or from Engine A's partials, and arrange up to 256 frames below. **Morph** fills in the
  frames between the ones you drew. Load a recorded note to turn it into a table that follows how the note changes.
  Tables saved as WAV show up in Engine B's list, and every preset keeps its own copy.

  ![The wavetable editor](docs/images/wavetable-editor.png)

- The two-colored disc in the header opens the themes. Your choice is remembered and shared by every Cortexia window.

## Themes

| Theme | |
|---|---|
| Cortex | The default. Cyan and magenta on deep violet |
| Nissl | A light theme for bright rooms, violet dye on pale tissue |
| Golgi | Silver and amber on dark umber |
| Brainbow | Every color at full strength on black, for the most contrast |
| Scan | Orange and blue on gray, the easiest pair to tell apart if you are red-green color-blind |
| Fluorescence | Green and red on deep blue |

![Four of the themes](docs/images/themes.png)

A theme is one line of 15 colors in `Source/UI/Theme.cpp`. The `theme` tests check that each one is readable and that
the two engines, filters, envelopes, LFOs, macros and MIDI sources stay distinguishable.

## Source layout

| Folder | Contents |
|---|---|
| `Source/State` | Parameter table, non-parameter state, presets |
| `Source/DSP/Engines` | SIMD additive bank, iFFT engine, wavetable and FM engine |
| `Source/DSP/Voice` | Voice rendering, allocation and stealing |
| `Source/DSP/Filters`, `FX`, `Modulation` | Filters and resonator, master rack, envelopes, LFOs, matrix |
| `Source/UI` | Look and feel, visualizer, editors, panels |
| `Tests`, `packaging` | Tests and benchmark, installers |

Every parameter is declared once, in `Source/State/ParameterIDs.h`.

## Installers and signing

The Build workflow compiles, tests and validates the plugins on all three systems and uploads an
installer for each. Pushing a tag such as `v1.0.0` also creates a draft release.

Installers are unsigned until these repository secrets exist:

| Secret | Value |
|---|---|
| `APPLE_CERTIFICATES_P12` | Base64 of a .p12 holding the Developer ID Application and Installer certificates |
| `APPLE_CERTIFICATES_PASSWORD` | Its password |
| `APPLE_APP_IDENTITY`, `APPLE_INSTALLER_IDENTITY` | Full certificate names |
| `APPLE_ID`, `APPLE_TEAM_ID`, `APPLE_APP_PASSWORD` | Account used for notarisation |
| `WINDOWS_CERTIFICATE_PFX`, `WINDOWS_CERTIFICATE_PASSWORD` | Base64 of the code-signing .pfx and its password |

## Differences from the specification

[docs/SPECIFICATION.md](docs/SPECIFICATION.md) is the original brief. The code departs from it where
the brief would not compile or would sound wrong:

- **iFFT scaling and phase.** The spectral frames are scaled by N/4, because N/2 would play the upper
  partials twice as loud as the lower ones. The alternating sign follows the absolute bin number, and phase is
  integrated exactly, so partials stay in tune and in phase during pitch bends.
- **Even load.** Voices take turns with their iFFTs, one time slot each, and a new note spreads its first
  frames over the 256 samples before it is heard. Otherwise a chord's work would land in a single block.
- **SIMD oscillator drift.** JUCE's `SIMDRegister` has no `sqrt`, so amplitude is corrected with a Newton step.
- **Wavetable mip level** is chosen from the number of harmonics that fit below Nyquist. The formula in the
  brief aliases without oversampling.
- **Modulation** is summed in each parameter's normalised range, so depth on a frequency knob works in octaves.
- **Resonator** uses one SIMD filter bank instead of 16 separate JUCE filters.
- **Limiter** has no lookahead, which keeps the zero-latency mode at zero.
- **Extra parameters** cover what the brief describes without naming: LFO rates and sync, effect
  settings, bend range, MPE and filter routing.

## Licence

JUCE is used under its AGPLv3 or commercial licence, so distributing Cortexia requires complying with
one of them. The Saira Semi Condensed font is under the SIL Open Font License (`Resources/Saira-OFL.txt`).
