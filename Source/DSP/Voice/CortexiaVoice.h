#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "DSP/Core/RenderContext.h"
#include "DSP/Core/VoiceModBus.h"
#include "DSP/Engines/SimdAdditiveBank.h"
#include "DSP/Engines/SpectralIfftEngine.h"
#include "DSP/Engines/SpectralWarps.h"
#include "DSP/Engines/SubAndNoise.h"
#include "DSP/Engines/WavetableFmEngine.h"
#include "DSP/Filters/ColorBassResonator.h"
#include "DSP/Filters/LinkwitzRileyCrossover.h"
#include "DSP/Filters/ZdfSvfFilter.h"
#include "DSP/Modulation/AhdsrEnvelope.h"
#include "DSP/Modulation/ModulationMatrix.h"

namespace cortexia
{
    // One polyphonic voice. It always renders whole 32-sample sub-blocks from its own note start
    // and hands them out in whatever chunk sizes the host asks for, so note-ons stay sample-accurate
    // while every DSP stage sees a fixed block length.
    class CortexiaVoice
    {
    public:
        CortexiaVoice();

        void prepare (double sampleRate, int voiceIndex);
        void reset() noexcept;

        // glideFrom is the pitch to slide from, in MIDI notes; pass note itself for no glide.
        void start (int note, float velocity, int channel, float glideFrom, const RenderContext&) noexcept;
        void changeNote (int note, float velocity, int channel) noexcept;   // legato
        void release() noexcept;
        void fadeOutFast() noexcept;

        // Adds numSamples of stereo output.
        void render (float* left, float* right, int numSamples, const RenderContext&) noexcept;

        bool isActive() const noexcept { return active; }
        bool isStealing() const noexcept { return stealing; }
        bool isReleasing() const noexcept { return releasing; }
        int getNote() const noexcept { return noteNumber; }
        int getChannel() const noexcept { return midiChannel; }
        float getCurrentPitch() const noexcept { return glidePitch; }
        float getLevel() const noexcept { return envs[0].getValue(); }
        float getFrequency() const noexcept { return f0A; }

        void setPolyPressure (float p) noexcept { polyPressure = p; }

        // MIDI bookkeeping owned by VoiceManager
        std::uint32_t age = 0;
        bool heldBySustain = false;
        bool keyDown = false;

        const std::array<float, kMaxPartials>& getPartialMags() const noexcept { return partialMags; }
        const ModSourceValues& getSources() const noexcept { return sources; }

    private:
        using SubBlock = std::array<float, kSubBlockSize>;

        // Settings consumed after the latency compensation, stored with the sub-block they belong to.
        struct ControlFrame
        {
            alignas (32) SubBlock ampGain {};      // envelope * velocity
            float levelA = 0.0f, levelB = 0.0f, bToA = 0.0f;
            float splitFreq = 200.0f;
            float panL = 1.0f, panR = 1.0f;
            int mixMode = 0;
            bool filterOn = true, resonatorOn = false, parallelFilters = false;
            ZdfSvfFilter::Settings filter;
            float subLevel = 0.0f, subHz = 50.0f, subDirect = 1.0f;    // subDirect: 1 skips the filters
            int subShape = 0;
            float noiseLevel = 0.0f, noiseColor = 0.0f;
            float resonatorQ = 25.0f, resonatorMix = 0.0f, bendRatio = 1.0f;
        };

        void renderSubBlock (const RenderContext&) noexcept;
        MsegLfo::Mode lfoMode (int lfo) const noexcept;
        void updateModulation (const RenderContext&) noexcept;
        void updatePitch (const RenderContext&) noexcept;
        void renderEngineA (const RenderContext&) noexcept;
        void renderEngineB (const RenderContext&) noexcept;
        void mixEngines (const ControlFrame&) noexcept;
        void addSubAndNoise (const ControlFrame&) noexcept;
        void applyFilters (const ControlFrame&, const RenderContext&) noexcept;
        const ControlFrame& exchangeControls() noexcept;
        void delayGenerators() noexcept;

        float p (int index) const noexcept { return mod[static_cast<size_t> (index)]; }
        int pi (int index) const noexcept { return static_cast<int> (std::lround (mod[static_cast<size_t> (index)])); }

        double sampleRate = 48000.0;
        bool active = false, releasing = false, stealing = false;
        int noteNumber = 60, midiChannel = 1;
        float velocity = 1.0f, polyPressure = 0.0f;
        float glidePitch = 60.0f, glideStep = 0.0f;
        int glideSubBlocks = 0;
        bool glidePending = false;
        float f0A = 440.0f, f0B = 440.0f, bendSemitones = 0.0f;

        ParamValues mod {};                       // modulated parameter values for this sub-block
        ModSourceValues sources {};
        std::array<AhdsrEnvelope, kNumEnvelopes> envs;
        std::array<MsegLfo, kNumMsegs> lfos;

        std::array<SimdAdditiveBank, kMaxSpectralUnison> banks;
        std::array<SpectralIfftEngine::UnisonCopy, kMaxSpectralUnison> copies {};
        SpectralIfftEngine spectral;
        int spectralSlot = 0;
        int activeUnisonA = 1;
        std::array<float, kMaxPartials> partialMags {};
        WavetableFmEngine engineB;
        VoiceModBus bus;
        std::array<LinkwitzRileyCrossover, 2> splitA, splitB;   // left, right
        ZdfSvfFilter filter1;
        ColorBassResonator resonator;
        SubOscillator sub;
        NoiseGenerator noise;

        // Partials 17+ come out kIfftHopSize samples late, so everything else is delayed to match.
        // Latched per note: changing the partial count never shifts a sounding voice.
        bool compensated = false;
        int subBlockIndex = 0, drain = 0;
        std::array<ControlFrame, kHopSubBlocks + 1> controls;
        ControlFrame lastFrame;                 // previously consumed frame, start point for ramps
        static constexpr int kDelaySize = 512;  // power of two above the hop size
        std::array<std::array<float, kDelaySize>, 4> delays {};   // A left/right, B left/right
        int delayWrite = 0;

        alignas (32) SubBlock aLeft {}, aRight {}, bLeft {}, bRight {}, subDry {};
        alignas (32) SubBlock outLeft {}, outRight {};
        int outRead = kSubBlockSize;
        bool firstSubBlock = true;
        juce::Random random;
    };
}
