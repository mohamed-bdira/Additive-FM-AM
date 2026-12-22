# Cortexia: Complete End-to-End Engineering & Implementation Specification
**A Hybrid Parallel Additive + FM/AM Synthesizer (Harmor × Serum 2 Fusion)**

> **Instructions for AI Coding Assistant / Developer:**
> This document is the single source of truth for building **Cortexia** in C++20 and JUCE 8+. Do not leave placeholder `// TODO` stubs for core DSP math, thread synchronization, or state serialization. Every module below includes exact formulas, data structures, buffer lifecycles, and parameter IDs required to compile and run a real-time-safe audio plugin.

---

## 1. System Architecture & Signal Flow

**Cortexia** is a polyphonic software synthesizer (VST3 / AU / Standalone) that runs an **Additive/Spectral Engine (Engine A)** and an **Oversampled Wavetable + FM/PM/AM Engine (Engine B)** in parallel, linked by an audio-rate cross-modulation bus and spectral crossover routing.

### Master Audio & Modulation Signal Graph (Per Voice)
```text
[MIDI Note On/Off, Pitch Bend, CC, MPE]
       │
       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│ CortexiaVoice (Sub-Block Size = 32 samples)                                 │
│                                                                             │
│  [Modulation Engine: 3x AHDSR, 4x MSEG/LFO, 8x Macros, Velocity, Keytrack]   │
│       │ (Control-rate per 32-sample sub-block + linear ramp smoothing)      │
│       ▼                                                                     │
│  ┌──────────────────────────────┐      ┌─────────────────────────────────┐  │
│  │ ENGINE A: Hybrid Additive    │      │ ENGINE B: Oversampled WT/FM     │  │
│  │ • Partials 1-16: SIMD Sine   │─┐    │ • Mipmapped Bandlimited WT      │  │
│  │ • Partials 17-512: Stereo    │ │    │ • 1x / 2x / 4x Oversampling     │  │
│  │   iFFT Overlap-Add (Hop 256) │ │    │ • Audio-Rate PM / FM / AM / RM  │  │
│  │ • Spectral Warps & Filter    │ │    │ • Hard Sync & Unison (1-16v)    │  │
│  └──────────────┬───────────────┘ │    └────────────────┬────────────────┘  │
│                 │                 │                     │                   │
│                 │   ┌─────────────▼──────────────┐      │                   │
│                 │   │ VoiceModBus (Sample-Exact) │◄─────┘ (B->A Cross-Mod)  │
│                 │   │ • A->B PM / FM / AM / Sync │                          │
│                 │   │ • B->A Phase/Amp Mod       │                          │
│                 │   └────────────────────────────┘                          │
│                 ▼                                       ▼                   │
│  ┌───────────────────────────────────────────────────────────────────────┐  │
│  │ Parallel Mixer & Linkwitz-Riley 24dB/oct Spectral Crossover Split     │  │
│  │ • Mode 0: Linear Blend (Gain A + Gain B)                              │  │
│  │ • Mode 1: Crossover Split (Engine A < SplitFreq, Engine B > SplitFreq)│  │
│  └──────────────────────────────────┬────────────────────────────────────┘  │
│                                     ▼                                       │
│  ┌───────────────────────────────────────────────────────────────────────┐  │
│  │ Dual Voice Filter Bank (Serial or Parallel Routing)                   │  │
│  │ • Filter 1: Cytomic Zero-Delay Feedback (ZDF) SVF + Tanh Drive        │  │
│  │ • Filter 2: Pitch-Tracked Color Bass Resonator (16-Band Scale Comb)   │  │
│  └──────────────────────────────────┬────────────────────────────────────┘  │
│                                     ▼                                       │
│  ┌───────────────────────────────────────────────────────────────────────┐  │
│  │ Voice VCA (Env 1 Amp Gain + Velocity + Pan Law)                       │  │
│  └──────────────────────────────────┬────────────────────────────────────┘  │
└─────────────────────────────────────┼───────────────────────────────────────┘
                                      ▼ (Sum all active voices)
┌─────────────────────────────────────────────────────────────────────────────┐
│ Master Bus & FX Chain (Stereo, Host Sample Rate)                            │
│  [Waveshaper Distortion] -> [3-Band Multiband OTT] -> [Chorus/Dimension]    │
│  -> [Spectral Blur Delay] -> [Algorithmic Reverb] -> [Brickwall Limiter]    │
└─────────────────────────────────────┬───────────────────────────────────────┘
                                      ▼
                     [Audio Output] + [Lock-Free UI FIFO]
```

---

## 2. Project Configuration & Build System

### Toolchain Requirements
* **C++ Standard:** C++20 (`CMAKE_CXX_STANDARD 20`)
* **Framework:** JUCE 8.0.0 or newer
* **Compiler Flags:**
  * MSVC: `/O2 /arch:AVX2 /fp:fast`
  * Clang/GCC (macOS/Linux): `-O3 -ffast-math` (and `-mavx2 -mfma` on x86_64)

### Complete Directory Layout
```text
Cortexia/
├── CMakeLists.txt
├── Source/
│   ├── PluginProcessor.h
│   ├── PluginProcessor.cpp
│   ├── PluginEditor.h
│   ├── PluginEditor.cpp
│   ├── State/
│   │   ├── ParameterIDs.h              # All APVTS string IDs, ranges, defaults
│   │   └── PresetManager.h / .cpp      # XML ValueTree serialization & factory presets
│   ├── DSP/
│   │   ├── Core/
│   │   │   ├── DspConstants.h          # Max voices, block sizes, FFT orders, SIMD widths
│   │   │   ├── MathApprox.h            # Fast tanh, sin/cos, pow2 approximations
│   │   │   └── VoiceModBus.h           # Per-voice audio-rate modulation buffers
│   │   ├── Voice/
│   │   │   ├── CortexiaVoice.h / .cpp  # Single voice DSP orchestration
│   │   │   └── VoiceManager.h / .cpp   # Polyphony, voice stealing, glide/portamento
│   │   ├── Engines/
│   │   │   ├── SimdAdditiveBank.h      # Sample-accurate partials 1-16 (or 1-64)
│   │   │   ├── SpectralIfftEngine.h    # Partials 17-512 stereo iFFT overlap-add
│   │   │   ├── SpectralWarps.h         # Prism, Harmonic Blur, Formant/EQ mask
│   │   │   ├── MipmapWavetable.h       # Band-limited FFT-generated wavetable storage
│   │   │   └── WavetableFmEngine.h     # Oversampled WT + FM/PM/AM/RM/Sync
│   │   ├── Filters/
│   │   │   ├── ZdfSvfFilter.h          # Cytomic Zero-Delay Feedback SVF
│   │   │   ├── LinkwitzRileyCrossover.h# 4th-order phase-coherent crossover
│   │   │   └── ColorBassResonator.h    # MIDI chord/scale-locked bandpass bank
│   │   ├── Modulation/
│   │   │   ├── AhdsrEnvelope.h         # Exponential/linear curve AHDSR
│   │   │   ├── MsegLfo.h               # Multi-segment drawable LFO/envelope
│   │   │   └── ModulationMatrix.h      # Lock-free 32-slot mod matrix
│   │   └── FX/
│   │       ├── DistortionEffect.h
│   │       ├── MultibandOtt.h
│   │       ├── DimensionChorus.h
│   │       ├── SpectralDelay.h
│   │       └── MasterLimiter.h
│   └── UI/
│       ├── VisualizationFifo.h         # Lock-free SPSC ring buffer (Audio -> UI)
│       ├── CortexiaLookAndFeel.h / .cpp# Custom vector knob, slider, dark neon theme
│       ├── NeuralVisualizer.h / .cpp   # Layered 3D waveform + 512 partial bars
│       ├── PartialEditor.h / .cpp      # Interactive partial & spectral curve canvas
│       ├── MsegEditor.h / .cpp         # Interactive node/curve editor for MSEGs
│       └── ModDragOverlay.h / .cpp     # Drag-and-drop mod source pills & target rings
```

### Complete `CMakeLists.txt`
```cmake
cmake_minimum_required(VERSION 3.22)
project(Cortexia VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(Cortexia
    COMPANY_NAME "CortexiaAudio"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE Crtx
    PLUGIN_CODE Crx1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Cortexia"
)

file(GLOB_RECURSE CORTEXIA_SOURCES CONFIGURE_DEPENDS "Source/*.cpp" "Source/*.h")
target_sources(Cortexia PRIVATE ${CORTEXIA_SOURCES})
target_include_directories(Cortexia PRIVATE Source)

target_compile_definitions(Cortexia PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_BUSINESS_NAME_WITH_COMPANY_NAME=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(Cortexia PRIVATE /O2 /arch:AVX2 /fp:fast)
else()
    target_compile_options(Cortexia PRIVATE -O3 -ffast-math)
endif()

target_link_libraries(Cortexia PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_opengl
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
```

---

## 3. Parameter Specification (`ParameterIDs.h`)

All parameters must be registered in `juce::AudioProcessorValueTreeState` (APVTS) so DAW automation, preset saving, and modulation targets share deterministic string IDs.

| Category | Parameter ID | Display Name | Range / Choices | Default | Skew / Curve |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Global** | `master_gain` | Master Gain | `-60.0 dB` to `+6.0 dB` | `-6.0 dB` | dB linear |
| | `polyphony` | Max Voices | `1` to `16` (int) | `8` | Linear |
| | `oversampling` | Quality | `1x`, `2x`, `4x` | `2x` | Choice |
| | `glide_time` | Portamento | `0.0 ms` to `2000.0 ms` | `0.0 ms` | Skew 0.3 |
| **Engine A** | `engA_enable` | Additive On | `false`, `true` | `true` | Bool |
| | `engA_level` | Additive Level | `0.0` to `1.0` | `0.8` | Linear |
| | `engA_octave` | Additive Octave | `-3` to `+3` (int) | `0` | Linear |
| | `engA_semi` | Additive Semitone | `-12` to `+12` (int) | `0` | Linear |
| | `engA_fine` | Additive Fine | `-100.0` to `+100.0 ct` | `0.0 ct` | Linear |
| | `engA_partials` | Active Partials | `16` to `512` (int) | `256` | Linear |
| | `engA_odd_even` | Odd/Even Balance | `-1.0` (Odd) to `+1.0` (Even)| `0.0` | Linear |
| | `engA_prism` | Spectral Prism | `-1.0` to `+1.0` | `0.0` | Linear |
| | `engA_blur` | Harmonic Blur | `0.0` to `1.0` | `0.0` | Skew 0.5 |
| | `engA_unison_v` | Spectral Unison | `1` to `8` (int) | `1` | Linear |
| | `engA_unison_det`| Spectral Detune | `0.0` to `1.0` | `0.2` | Skew 0.5 |
| | `engA_unison_wid`| Spectral Width | `0.0` to `1.0` | `0.8` | Linear |
| **Engine B** | `engB_enable` | WT/FM On | `false`, `true` | `true` | Bool |
| | `engB_level` | WT/FM Level | `0.0` to `1.0` | `0.8` | Linear |
| | `engB_octave` | WT/FM Octave | `-3` to `+3` (int) | `0` | Linear |
| | `engB_semi` | WT/FM Semitone | `-12` to `+12` (int) | `0` | Linear |
| | `engB_fine` | WT/FM Fine | `-100.0` to `+100.0 ct` | `0.0 ct` | Linear |
| | `engB_wt_pos` | WT Position | `0.0` to `1.0` | `0.0` | Linear |
| | `engB_warp_mode` | Warp Mode | `None, PM, FM, AM, RM, Sync`| `PM` | Choice |
| | `engB_warp_amt` | Warp Amount | `0.0` to `1.0` | `0.0` | Linear |
| | `engB_unison_v` | WT Unison Voices | `1` to `16` (int) | `1` | Linear |
| | `engB_unison_det`| WT Unison Detune | `0.0` to `1.0` | `0.2` | Skew 0.5 |
| **Cross-Mod** | `xmod_a_to_b_pm`| A -> B Phase Mod | `0.0` to `1.0` | `0.0` | Skew 0.5 |
| | `xmod_a_to_b_am`| A -> B Amp Mod | `0.0` to `1.0` | `0.0` | Linear |
| | `xmod_b_to_a_am`| B -> A Amp Mod | `0.0` to `1.0` | `0.0` | Linear |
| | `mix_mode` | Parallel Mix Mode | `Blend`, `Crossover Split`| `Blend` | Choice |
| | `split_freq` | Crossover Freq | `40.0 Hz` to `2000.0 Hz` | `200.0 Hz`| Log |
| **Filter 1** | `flt1_type` | Filter 1 Mode | `LP12, LP24, BP, HP, Notch` | `LP24` | Choice |
| | `flt1_cutoff` | Filter 1 Cutoff | `20.0 Hz` to `20000.0 Hz`| `12000 Hz`| Log |
| | `flt1_res` | Filter 1 Resonance| `0.0` to `1.0` | `0.15` | Linear |
| | `flt1_drive` | Filter 1 Drive | `0.0 dB` to `24.0 dB` | `0.0 dB` | Linear |
| **Filter 2** | `flt2_enable` | Color Resonator On| `false`, `true` | `false` | Bool |
| | `flt2_scale` | Resonator Scale | `Chromatic, Major, Minor, Fifths` | `Minor` | Choice |
| | `flt2_q` | Resonator Q | `5.0` to `80.0` | `25.0` | Log |
| | `flt2_mix` | Resonator Mix | `0.0` to `1.0` | `0.5` | Linear |
| **Envelopes** | `env1_a/h/d/s/r`| Amp Envelope | `0.1ms–10s`, `0–1` | `2ms/0/200ms/0.8/150ms`| Log |
| | `env2_a/h/d/s/r`| Mod Envelope 2 | `0.1ms–10s`, `0–1` | `5ms/0/300ms/0.0/200ms`| Log |
| **Macros** | `macro_1`..`8` | Macro 1–8 | `0.0` to `1.0` | `0.0` | Linear |

---

## 4. Complete DSP Engine Specifications

### 4.1 Constants & Latency Compensation (`DspConstants.h`)
```cpp
#pragma once
#include <cstddef>

namespace cortexia {
    static constexpr int kMaxVoices = 16;
    static constexpr int kSubBlockSize = 32;        // Control-rate modulation update interval
    static constexpr int kSimdPartials = 16;        // Sample-accurate low partials
    static constexpr int kMaxPartials = 512;        // Total additive partials
    static constexpr int kIfftOrder = 10;           // 2^10 = 1024 samples
    static constexpr int kIfftSize = 1 << kIfftOrder;
    static constexpr int kIfftHopSize = kIfftSize / 4; // 256 samples (75% overlap)
    static constexpr int kWavetableSize = 2048;     // Single cycle samples
    static constexpr int kWavetableFrames = 256;    // Frames per wavetable
    static constexpr int kMaxModSlots = 32;
}
```

> **CRITICAL LATENCY RULE:**
> Because `SpectralIfftEngine` processes frames in hops of `kIfftHopSize` (256 samples), **Engine A's upper partials (17–512)** naturally introduce a fixed latency of `kIfftHopSize` samples (`5.33 ms` at 48 kHz).
> **Mandatory Fix:** Delay both `SimdAdditiveBank` (Partials 1–16) and `WavetableFmEngine` (Engine B) by `kIfftHopSize` samples using a pre-allocated ring buffer *unless* `engA_partials <= 16` (in which case iFFT is bypassed and total plugin latency is `0` samples). Report this exact value via `AudioProcessor::setLatencySamples()`.

---

### 4.2 Engine A — Part 1: SIMD Complex Rotation Sine Bank (`SimdAdditiveBank.h`)
Computes partials `1..16` (or `1..64` in zero-latency mode) sample-by-sample using AVX2/NEON complex rotation. Provides sample-accurate audio for `VoiceModBus` FM/PM.

```cpp
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>

class SimdAdditiveBank {
public:
    static constexpr size_t kNumPartials = 16;
    using Vec = juce::dsp::SIMDRegister<float>;
    static constexpr size_t kSimdWidth = Vec::size();
    static constexpr size_t kNumVectors = kNumPartials / kSimdWidth;

    void reset() noexcept {
        for (size_t v = 0; v < kNumVectors; ++v) {
            zReal[v] = Vec::expand(1.0f);
            zImag[v] = Vec::expand(0.0f);
            currentAmp[v] = Vec::expand(0.0f);
        }
    }

    void prepareSubBlock(const float* freqs, const float* targetAmps, double sampleRate, int numSamples) noexcept {
        const float twoPiOverSr = static_cast<float>(juce::MathConstants<double>::twoPi / sampleRate);
        const float invSamples = 1.0f / static_cast<float>(numSamples);
        const float nyquistLimit = static_cast<float>(sampleRate * 0.48);

        for (size_t v = 0; v < kNumVectors; ++v) {
            alignas(32) float cosStep[kSimdWidth], sinStep[kSimdWidth], tgtAmp[kSimdWidth];
            for (size_t i = 0; i < kSimdWidth; ++i) {
                const size_t idx = v * kSimdWidth + i;
                const float f = freqs[idx];
                if (f <= 0.0f || f >= nyquistLimit) {
                    cosStep[i] = 1.0f;
                    sinStep[i] = 0.0f;
                    tgtAmp[i] = 0.0f;
                } else {
                    const float omega = f * twoPiOverSr;
                    cosStep[i] = std::cos(omega);
                    sinStep[i] = std::sin(omega);
                    tgtAmp[i] = targetAmps[idx];
                }
            }
            wReal[v] = Vec::fromRawArray(cosStep);
            wImag[v] = Vec::fromRawArray(sinStep);
            Vec targetVec = Vec::fromRawArray(tgtAmp);
            ampStep[v] = (targetVec - currentAmp[v]) * Vec::expand(invSamples);
        }
    }

    void processSubBlock(float* monoOutput, int numSamples) noexcept {
        for (int s = 0; s < numSamples; ++s) {
            Vec sum = Vec::expand(0.0f);
            for (size_t v = 0; v < kNumVectors; ++v) {
                Vec nextR = (zReal[v] * wReal[v]) - (zImag[v] * wImag[v]);
                Vec nextI = (zReal[v] * wImag[v]) + (zImag[v] * wReal[v]);
                zReal[v] = nextR;
                zImag[v] = nextI;
                currentAmp[v] += ampStep[v];
                sum += zImag[v] * currentAmp[v];
            }
            monoOutput[s] += sum.sum();
        }
        // Stabilize oscillator amplitude drift every sub-block (32 samples)
        for (size_t v = 0; v < kNumVectors; ++v) {
            Vec magSq = (zReal[v] * zReal[v]) + (zImag[v] * zImag[v]);
            // Fast Newton-Raphson reciprocal sqrt: 0.5 * x * (3 - magSq * x^2)
            Vec invMag = Vec::expand(1.0f) / juce::dsp::SIMDRegister<float>::sqrt(magSq);
            zReal[v] *= invMag;
            zImag[v] *= invMag;
        }
    }

private:
    std::array<Vec, kNumVectors> zReal{}, zImag{};
    std::array<Vec, kNumVectors> wReal{}, wImag{};
    std::array<Vec, kNumVectors> currentAmp{}, ampStep{};
};
```

---

### 4.3 Engine A — Part 2: Exact-Pitch iFFT Overlap-Add Engine (`SpectralIfftEngine.h`)
Standard iFFT snaps frequencies to integer bins (`bin = round(f / binWidth)`), causing out-of-tune harmonics. To achieve **Harmor-grade exact non-integer pitch accuracy**, spread each partial across **5 adjacent bins** using the analytical Fourier transform of the Hann window:

$$W(\delta) = rac{\sin(\pi \delta)}{\pi \delta (1 - \delta^2)}$$

where $\delta = rac{f_{	ext{partial}}}{\Delta f_{	ext{bin}}} - k_{	ext{bin}}$ is the fractional bin offset ($\delta \in [-2.5, +2.5]$).

```cpp
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include "DspConstants.h"

class SpectralIfftEngine {
public:
    SpectralIfftEngine() : fft(cortexia::kIfftOrder) {
        for (int i = 0; i < cortexia::kIfftSize; ++i) {
            // Periodic Hann window for exact Constant Overlap-Add (COLA) at 75% overlap
            const float phase = juce::MathConstants<float>::twoPi * static_cast<float>(i) / static_cast<float>(cortexia::kIfftSize);
            window[i] = 0.5f * (1.0f - std::cos(phase));
        }
        reset();
    }

    void reset() noexcept {
        fftBufferL.fill(0.0f);
        fftBufferR.fill(0.0f);
        olaRingL.fill(0.0f);
        olaRingR.fill(0.0f);
        partialPhases.fill(0.0f);
        olaReadPos = 0;
        samplesUntilNextHop = 0;
    }

    // Call per 32-sample sub-block; internally triggers iFFT every 256 samples
    void processSubBlock(float* outL, float* outR, int numSamples,
                         const float* partialFreqs, const float* partialMagsL, const float* partialMagsR,
                         int activePartials, double sampleRate) noexcept {
        for (int s = 0; s < numSamples; ++s) {
            if (samplesUntilNextHop == 0) {
                synthesizeHop(partialFreqs, partialMagsL, partialMagsR, activePartials, sampleRate);
                samplesUntilNextHop = cortexia::kIfftHopSize;
            }

            // Read and clear overlap-add ring buffer (COLA gain factor for 75% Hann overlap = 1.5)
            constexpr float kColaScale = 1.0f / 1.5f;
            outL[s] += olaRingL[olaReadPos] * kColaScale;
            outR[s] += olaRingR[olaReadPos] * kColaScale;
            olaRingL[olaReadPos] = 0.0f;
            olaRingR[olaReadPos] = 0.0f;

            olaReadPos = (olaReadPos + 1) & (cortexia::kIfftSize - 1);
            --samplesUntilNextHop;
        }
    }

private:
    static float hannKernel(float delta) noexcept {
        if (std::abs(delta) < 1e-5f) return 1.0f;
        if (std::abs(std::abs(delta) - 1.0f) < 1e-5f) return 0.5f;
        const float piDelta = juce::MathConstants<float>::pi * delta;
        return std::sin(piDelta) / (piDelta * (1.0f - delta * delta));
    }

    void synthesizeHop(const float* freqs, const float* magsL, const float* magsR,
                       int activePartials, double sampleRate) noexcept {
        fftBufferL.fill(0.0f);
        fftBufferR.fill(0.0f);

        const float binWidth = static_cast<float>(sampleRate) / static_cast<float>(cortexia::kIfftSize);
        const float nyquist = static_cast<float>(sampleRate * 0.48);
        const float normScale = static_cast<float>(cortexia::kIfftSize) * 0.5f;

        // Start at partial index 16 (partials 0..15 are handled by SimdAdditiveBank)
        for (int p = cortexia::kSimdPartials; p < activePartials; ++p) {
            const float f = freqs[p];
            const float mL = magsL[p];
            const float mR = magsR[p];
            if (f <= 0.0f || f >= nyquist || (mL + mR) < 1e-6f) continue;

            // Advance phase accurately across hopSize
            partialPhases[p] += static_cast<float>(juce::MathConstants<double>::twoPi * f * cortexia::kIfftHopSize / sampleRate);
            partialPhases[p] = std::fmod(partialPhases[p], juce::MathConstants<float>::twoPi);

            const float cosP = std::cos(partialPhases[p]);
            const float sinP = std::sin(partialPhases[p]);
            const float exactBin = f / binWidth;
            const int centerBin = static_cast<int>(std::round(exactBin));

            // Spread energy across 5 bins [-2..+2] for exact non-integer pitch
            for (int offset = -2; offset <= 2; ++offset) {
                const int bin = centerBin + offset;
                if (bin <= 1 || bin >= (cortexia::kIfftSize / 2) - 1) continue;

                // Alternating sign accounts for Hann window phase center
                const float sign = (offset & 1) ? -1.0f : 1.0f;
                const float w = hannKernel(exactBin - static_cast<float>(bin)) * sign * normScale;

                const float ampL = mL * w;
                const float ampR = mR * w;
                fftBufferL[bin * 2]     += ampL * cosP;
                fftBufferL[bin * 2 + 1] += ampL * sinP;
                fftBufferR[bin * 2]     += ampR * cosP;
                fftBufferR[bin * 2 + 1] += ampR * sinP;
            }
        }

        fft.performRealOnlyInverseTransform(fftBufferL.data());
        fft.performRealOnlyInverseTransform(fftBufferR.data());

        for (int i = 0; i < cortexia::kIfftSize; ++i) {
            const int writeIdx = (olaReadPos + i) & (cortexia::kIfftSize - 1);
            olaRingL[writeIdx] += fftBufferL[i] * window[i];
            olaRingR[writeIdx] += fftBufferR[i] * window[i];
        }
    }

    juce::dsp::FFT fft;
    std::array<float, cortexia::kIfftSize> window{};
    std::array<float, cortexia::kIfftSize * 2> fftBufferL{}, fftBufferR{};
    std::array<float, cortexia::kIfftSize> olaRingL{}, olaRingR{};
    std::array<float, cortexia::kMaxPartials> partialPhases{};
    int olaReadPos = 0;
    int samplesUntilNextHop = 0;
};
```

---

### 4.4 Spectral Warps & Harmonic Modifiers (`SpectralWarps.h`)
Applied to `partialFreqs[]` and `partialMags[]` once per 32-sample sub-block before feeding `SimdAdditiveBank` and `SpectralIfftEngine`:

1. **Odd / Even Harmonic Balance (`oddEven` in `[-1, 1]`):**
   * For partial $k$ (1-indexed, where $k=1$ is fundamental):
   * If $k > 1$ and $k$ is even: `mag *= std::clamp(1.0f + oddEven, 0.0f, 1.0f);`
   * If $k > 1$ and $k$ is odd: `mag *= std::clamp(1.0f - oddEven, 0.0f, 1.0f);`
2. **Spectral Prism (`prism` in `[-1, 1]`):**
   * Shifts partial ratios non-linearly: `freq[k] = f0 * (k + prism * 2.5f * std::sin(k * 0.35f));`
3. **Harmonic Blur (`blur` in `[0, 1]`):**
   * Applies a 3-tap weighted neighbor blend on `partialMags[]` (`0.5 * m[k] + 0.25 * (m[k-1] + m[k+1])`), iterated `1` to `4` passes based on `blur` amount.
4. **Spectral Filter / Formant Curve:**
   * Evaluates a 256-point user-editable lookup table (`spectralFilterLut[0..255]`) mapped logarithmically from `20 Hz` to `20 kHz` at `freq[k]`, multiplying `partialMags[k]`.

---

### 4.5 Engine B: Oversampled Mipmapped Wavetable + FM/PM/AM (`WavetableFmEngine.h`)
1. **Band-Limited Mipmap Generation (At Wavetable Load Time):**
   * Given a `2048`-sample frame, run forward FFT (`fftOrder = 11`).
   * Create **10 octave mipmap tables** (Table $m$ zeroes all FFT harmonics above $rac{1024}{2^m}$ before running inverse FFT).
   * At runtime, select mipmap $m = \max(0, \lfloor \log_2(f_0 / 27.5) floor)$ so higher notes never alias.
2. **Cubic Hermite Interpolation:**
   * Read 4 adjacent samples (`y[-1], y[0], y[1], y[2]`) at fractional phase `pos * 2048.0f` and interpolate across both **phase** and **wavetable frame position (`wt_pos`)**.
3. **Warp Modes (Executed Inside `juce::dsp::Oversampling<float>`):**
   * **PM (Phase Modulation):** `sample = lookupWavetable(basePhase + modBus.engineAAudio[s] * warpAmt * 2.0f, wtPos);`
   * **FM (Through-Zero Frequency Modulation):** `phaseInc = baseInc * (1.0f + modBus.engineAAudio[s] * warpAmt * 4.0f);`
   * **AM (Amplitude Modulation):** `sample = lookupWavetable(basePhase, wtPos) * (1.0f - warpAmt + warpAmt * (0.5f + 0.5f * modBus.engineAAudio[s]));`
   * **RM (Ring Modulation):** `sample = lookupWavetable(basePhase, wtPos) * juce::jmap(warpAmt, 1.0f, modBus.engineAAudio[s]);`
   * **Sync:** Hard-resets `basePhase = 0.0f` whenever `modBus.engineAAudio[s - 1] <= 0.0f && modBus.engineAAudio[s] > 0.0f`.

---

### 4.6 Dual Filter Bank & Color Bass Resonator
1. **Filter 1 — Cytomic ZDF SVF (`ZdfSvfFilter.h`):**
   * Implements Andy Simper's trapezoidal integration State Variable Filter with pre-warped cutoff $g = 	an(\pi f_c / f_s)$ and damping $k = 2 - 2 \cdot 	ext{res}$.
   * Adds soft saturation (`std::tanh`) inside the bandpass feedback path for warm analog self-oscillation.
2. **Filter 2 — Pitch-Tracked Color Bass Resonator (`ColorBassResonator.h`):**
   * Maintains **16 parallel bandpass `juce::dsp::StateVariableTPTFilter<float>` instances**.
   * Whenever MIDI notes change (or scale parameter changes), computes the lowest 16 frequencies belonging to the active MIDI chord (or quantized to the selected scale above the root note) up to `12 kHz`.
   * Sets each bandpass filter to `Q = flt2_q` (default `25.0`) and sums their outputs, instantly turning noisy FM basses into lush harmonic chords.

---

## 5. Modulation System & Preset Serialization

### 5.1 Lock-Free Modulation Matrix (`ModulationMatrix.h`)
* **Sources (18 Total):** `Env1, Env2, Env3, Lfo1, Lfo2, Lfo3, Lfo4, Macro1..8, Velocity, ModWheel, Aftertouch`.
* **Destinations:** Any `float` parameter in `ParameterIDs.h` plus per-partial range targets (`Prism, Blur, OddEven, WtPos, WarpAmt, Filter1Cutoff, Filter2Mix`).
* **Evaluation:** Runs once per 32-sample sub-block:
  $$	ext{ModulatedValue} = 	ext{clamp}\left(	ext{BaseValue} + \sum_{i=1}^{32} 	ext{Source}_i \cdot 	ext{Depth}_i \cdot 	ext{Range}, 	ext{Min}, 	ext{Max}ight)$$

### 5.2 Preset & State Serialization (`PresetManager.cpp`)
* Uses `apvts.copyState()` wrapped in a parent `<CortexiaState version="1">` XML element.
* Appends child `<SpectralData>` containing Base64-encoded binary blobs for:
  * Custom 512-float partial amplitude array (`2048 bytes`).
  * Custom 256-float spectral filter curve (`1024 bytes`).
  * 4 MSEG node arrays (`time, value, curveTension`).
  * 32 Mod Matrix slot definitions (`sourceId, destId, depth, bipolar`).

---

## 6. UI/UX Architecture & Lock-Free 60 FPS Visualizer

### 6.1 Thread-Safe Audio-to-UI Bridge (`VisualizationFifo.h`)
```cpp
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include "DspConstants.h"

struct VisualSnapshot {
    std::array<float, 256> timeWaveform{};
    std::array<float, cortexia::kMaxPartials> partialMags{};
    int activeVoices = 0;
    float cpuLoadPercent = 0.0f;
};

class VisualizationFifo {
public:
    static constexpr int kCapacity = 8;

    void push(const VisualSnapshot& snapshot) noexcept {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 > 0) {
            buffer[scope.startIndex1] = snapshot;
        }
    }

    bool popLatest(VisualSnapshot& dest) noexcept {
        const int ready = fifo.getNumReady();
        if (ready <= 0) return false;
        const auto scope = fifo.read(ready);
        if (scope.blockSize2 > 0) {
            dest = buffer[scope.startIndex2 + scope.blockSize2 - 1];
        } else if (scope.blockSize1 > 0) {
            dest = buffer[scope.startIndex1 + scope.blockSize1 - 1];
        }
        return true;
    }

private:
    juce::AbstractFifo fifo{kCapacity};
    std::array<VisualSnapshot, kCapacity> buffer{};
};
```

### 6.2 UI Layout & Component Hierarchy (`1280 × 800`, Resizable)
* **Top Header (`0, 0, 1280, 56`):** Logo, Preset Selector (`<` `Preset Name` `>` `Save`), Panic/All-Notes-Off button, Active Voice readout, CPU meter, Quality selector (`1x/2x/4x`), Master Gain knob.
* **Upper Left — Engine A Additive (`0, 56, 460, 340`):**
  * Interactive 512-bar `PartialEditor` (click-and-drag to draw harmonics, right-click to snap to harmonic series).
  * Toggle tab between **Harmonics View** and **Spectral Filter Curve View**.
  * Knobs: `Level, Octave, Semi, Fine, Partials, Odd/Even, Prism, Blur, Unison Voices/Detune/Width`.
* **Upper Center — Neural Hub (`460, 56, 360, 340`):**
  * `NeuralVisualizer`: GPU-accelerated (`juce::OpenGLContext`) layered display rendering glowing cyan/magenta partial bars behind a real-time 3D time-domain oscilloscope.
  * Cross-Modulation & Routing Controls: `A->B PM`, `A->B AM`, `B->A AM`, `Mix Mode (Blend / Split)`, `Crossover Freq`, and **"Capture B -> A" Resynthesis Button**.
* **Upper Right — Engine B Wavetable/FM (`820, 56, 460, 340`):**
  * 3D Wavetable frame viewer + Wavetable loader dropdown.
  * Knobs: `Level, Octave, Semi, Fine, WT Position, Warp Mode selector, Warp Amount, Unison Voices/Detune`.
* **Middle Strip — Dual Filters (`0, 396, 1280, 134`):**
  * Left: **Filter 1 (ZDF Analog)** — Mode selector, Cutoff, Resonance, Drive, Keytrack.
  * Right: **Filter 2 (Color Bass Resonator)** — Enable toggle, Scale selector, Q, Mix, Dry/Wet.
* **Bottom Deck (`0, 530, 1280, 270`):**
  * Left (`0..320`): **8 Macro Knobs** with draggable modulation pills.
  * Right (`320..1280`): Tabbed container for **Envelopes (AHDSR 1–3)**, **MSEG / LFOs (1–4)**, **Mod Matrix (32 slots)**, and **Master FX Rack**.

---

## 7. CPU Optimization & Real-Time Safety Checklist

### Performance Targets (48 kHz, 256 Buffer, 8 Voices)
* **Additive Low (16 SIMD Partials):** `~1.2%` CPU
* **Additive High (512 Stereo iFFT):** `~5.2%` CPU
* **Wavetable + 2x Oversampled PM:** `~6.4%` CPU
* **Dual ZDF + Color Resonator Filters:** `~3.5%` CPU
* **Master FX Rack (OTT + Delay + Reverb):** `~3.5%` CPU
* **Total Target Load:** **`< 20%` single-core CPU**

### Mandatory Real-Time Audio Thread Rules
1. **No Allocations:** All `std::vector`, `juce::AudioBuffer`, `juce::dsp::FFT`, and `juce::dsp::Oversampling` objects must be allocated exclusively in `prepareToPlay()`.
2. **No Locks:** Never use `std::mutex` in `processBlock()`. Use `std::atomic` for flags/parameters and `VisualizationFifo` for UI data.
3. **Denormal Protection:** Place `juce::ScopedNoDenormals noDenormals;` as line 1 of `processBlock()`.
4. **Silence Bypass:** If a voice's Amp Envelope is in `Idle` state, skip it completely in `VoiceManager::renderNextBlock()`. If Engine A or Engine B is toggled off (`engA_enable == false`), bypass its DSP loop and zero its output buffer.
5. **Parameter Smoothing:** Wrap fast-moving parameters (`flt1_cutoff`, `engB_warp_amt`, `xmod_a_to_b_pm`, `master_gain`) in `juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>` with a `5 ms` ramp time to prevent zipper noise.

---

## 8. Step-by-Step Build & Verification Order

Execute these milestones strictly in sequence. Verify audio output and zero memory leaks (ASan / AddressSanitizer) at each step before proceeding:

1. **Step 1 — Skeleton & Parameter Tree:** Create CMake project, `ParameterIDs.h`, `PluginProcessor`, and basic `PluginEditor`. Verify plugin loads in DAW / Standalone and saves/restores XML state.
2. **Step 2 — SIMD Additive Core & Voice Manager:** Implement `SimdAdditiveBank`, `AhdsrEnvelope`, and `CortexiaVoice` (16 partials). Verify polyphonic MIDI playback, pitch bend, and clean voice stealing.
3. **Step 3 — Engine B & Cross-Modulation:** Implement `MipmapWavetable`, `WavetableFmEngine` with 2x oversampling, and `VoiceModBus`. Verify Engine A -> Engine B audio-rate Phase Modulation and Linkwitz-Riley Crossover Split.
4. **Step 4 — Exact-Pitch iFFT Spectral Engine:** Implement `SpectralIfftEngine` (partials 17–512) with 5-bin Hann kernel spreading, `SpectralWarps`, and `kIfftHopSize` latency compensation on Engine B and `SimdAdditiveBank`. Verify phase-coherent blending across partial 16 and partial 17.
5. **Step 5 — Dual Filters & Color Bass Resonator:** Implement `ZdfSvfFilter` and `ColorBassResonator`. Verify scale-quantized chord resonance on FM bass patches.
6. **Step 6 — Modulation Matrix & Master FX:** Wire up 4x `MsegLfo`, 32-slot `ModulationMatrix`, and the Master FX chain (`Distortion -> MultibandOTT -> DimensionChorus -> SpectralDelay -> Reverb`).
7. **Step 7 — Neural Visualizer & Custom UI:** Implement `VisualizationFifo`, `NeuralVisualizer` (with `juce::OpenGLContext`), `PartialEditor`, `MsegEditor`, and drag-and-drop modulation rings.
8. **Step 8 — Profiling & Release Packaging:** Profile `processBlock()` under 16-voice stress test, build 50 factory presets, and package signed VST3/AU installers.
