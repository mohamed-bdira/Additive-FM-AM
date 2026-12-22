#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "DSP/Core/RenderContext.h"
#include "DSP/Core/VoiceModBus.h"
#include "DSP/Engines/SimdAdditiveBank.h"
#include "DSP/Engines/WavetableFmEngine.h"
#include "DSP/Filters/LinkwitzRileyCrossover.h"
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

        void prepare (double sampleRate);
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

        const ModSourceValues& getSources() const noexcept { return sources; }

    private:
        void renderSubBlock (const RenderContext&) noexcept;
        void updateModulation (const RenderContext&) noexcept;
        void updatePitch (const RenderContext&) noexcept;
        void renderEngineA() noexcept;
        void renderEngineB (const RenderContext&) noexcept;
        void mixEngines() noexcept;

        float p (int index) const noexcept { return mod[static_cast<size_t> (index)]; }
        int pi (int index) const noexcept { return static_cast<int> (std::lround (mod[static_cast<size_t> (index)])); }

        double sampleRate = 48000.0;
        bool active = false, releasing = false, stealing = false;
        int noteNumber = 60, midiChannel = 1;
        float velocity = 1.0f, polyPressure = 0.0f;
        float glidePitch = 60.0f, glideStep = 0.0f;
        int glideSubBlocks = 0;
        bool glidePending = false;
        float f0A = 440.0f, f0B = 440.0f;

        ParamValues mod {};                       // modulated parameter values for this sub-block
        ModSourceValues sources {};
        std::array<AhdsrEnvelope, kNumEnvelopes> envs;

        std::array<SimdAdditiveBank, kMaxSpectralUnison> banks;
        std::array<float, kMaxSpectralUnison> unisonPhase {};
        int activeUnisonA = 1;
        std::array<float, kMaxPartials> partialMags {};
        WavetableFmEngine engineB;
        VoiceModBus bus;
        std::array<LinkwitzRileyCrossover, 2> splitA, splitB;   // left, right

        using SubBlock = std::array<float, kSubBlockSize>;
        alignas (32) SubBlock aLeft {}, aRight {}, bLeft {}, bRight {}, ampGain {};
        alignas (32) SubBlock outLeft {}, outRight {};
        int outRead = kSubBlockSize;
        float lastLevelA = 0.0f, lastLevelB = 0.0f, lastBtoA = 0.0f, panL = 1.0f, panR = 1.0f;
        bool firstSubBlock = true;
        juce::Random random;
    };
}
