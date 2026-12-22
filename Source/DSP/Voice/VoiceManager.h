#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "CortexiaVoice.h"

namespace cortexia
{
    // Polyphony, stealing, sustain, legato/portamento and per-channel controller state.
    class VoiceManager
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;

        void handleMidi (const std::uint8_t* data, int size, RenderContext&) noexcept;
        void allNotesOff (bool immediately) noexcept;

        // Adds all active voices to the output.
        void render (float* left, float* right, int numSamples, const RenderContext&) noexcept;

        // Retunes the resonator to the keys currently held (or sustained), plus any extra ones.
        void updateResonatorTuning (RenderContext&, std::array<bool, 128> notes) const noexcept;

        int getNumActiveVoices() const noexcept;
        const CortexiaVoice* getLeadVoice() const noexcept { return lead; }   // most recent note, may be silent

    private:
        void noteOn (int channel, int note, float velocity, const RenderContext&) noexcept;
        void noteOff (int channel, int note, const RenderContext&) noexcept;
        void setSustain (int channel, bool down, RenderContext&) noexcept;
        CortexiaVoice& allocate (int maxVoices) noexcept;

        struct HeldNote { int note, channel; float velocity; };
        void removeHeld (int channel, int note) noexcept;

        std::array<CortexiaVoice, kMaxVoices + kStealVoices> voices;
        std::array<HeldNote, 32> held {};   // physically held keys, oldest first (mono retrigger)
        int numHeld = 0;
        std::uint32_t noteCounter = 0;
        float lastPitch = -1.0f;
        CortexiaVoice* lead = nullptr;
    };
}
