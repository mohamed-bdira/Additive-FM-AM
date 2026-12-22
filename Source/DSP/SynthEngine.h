#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Core/RenderContext.h"
#include "DSP/FX/MasterFxChain.h"
#include "DSP/Modulation/Arpeggiator.h"
#include "DSP/Voice/VoiceManager.h"
#include "UI/VisualizationFifo.h"

namespace cortexia
{
    // Owns the whole signal path: parameter smoothing, MIDI timing, voices and the master bus.
    class SynthEngine
    {
    public:
        SynthEngine (const params::RawValues& raw, SynthState& state);

        void prepare (double sampleRate, int maxBlockSize);
        void reset() noexcept;
        void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&, double bpm, std::optional<double> ppq) noexcept;   // ppq: only while the host plays
        void panic() noexcept { panicRequested.store (true); }

        // Partials above 16 use the iFFT and cost one hop of latency; without them there is none.
        bool needsCompensation() const noexcept { return raw[params::engA_partials] > static_cast<float> (kSimdPartials) + 0.5f; }
        int getLatencySamples() const noexcept { return needsCompensation() ? kIfftHopSize : 0; }

        // Audio thread only: a message that does not come from the host (on-screen or typing keyboard).
        void handleMidiNow (const std::uint8_t* data, int size) noexcept { handleMidi (data, size); }

        int getArpStep() const noexcept { return arpStep.load (std::memory_order_relaxed); }    // -1 = not running

        void setCpuLoad (float percent) noexcept { cpuLoad = percent; }
        VisualizationFifo visuals;

        int getNumActiveVoices() const noexcept { return voices.getNumActiveVoices(); }

    private:
        void updateParameters() noexcept;
        void updateArpeggiator (std::optional<double> ppq) noexcept;
        void handleMidi (const std::uint8_t* data, int size) noexcept;
        void playNote (int channel, int note, int velocity) noexcept;
        void advanceSmoothing (int numSamples) noexcept;
        void captureVisuals (const float* left, const float* right, int numSamples) noexcept;
        void renderChunk (float* left, float* right, int numSamples) noexcept;

        const params::RawValues& raw;
        SynthState& state;
        RenderContext ctx;
        VoiceManager voices;
        Arpeggiator arp;
        std::atomic<int> arpStep { -1 };
        MasterFxChain fx;
        ModSourceValues masterSources {};
        ParamValues masterParams {};
        std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, params::kCount> smoothed;
        // Recent output for the oscilloscope
        std::array<float, 8192> scope {};
        int scopeWrite = 0, samplesToSnapshot = 0;
        float cpuLoad = 0.0f;
        VisualSnapshot snapshot;

        std::atomic<bool> panicRequested { false };
    };
}
