#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include "DSP/Core/DspConstants.h"
#include "DSP/Modulation/ModulationMatrix.h"
#include "DSP/Modulation/MsegLfo.h"

namespace cortexia
{
    // Everything a patch contains besides the APVTS parameters. The audio thread reads only the
    // atomic members; editable shapes are guarded by a lock that it never touches.
    class SynthState
    {
    public:
        SynthState();

        // Partial amplitudes, index 0 = fundamental, 0..1
        std::array<std::atomic<float>, kMaxPartials> partialAmps;
        // Gain over 20 Hz..20 kHz (log), 0..2, 1 = unchanged
        std::array<std::atomic<float>, kSpectralCurveSize> spectralCurve;
        ModulationMatrix matrix;
        std::array<MsegTable, kNumMsegs> msegTables;

        MsegShape getMseg (int index) const;
        void setMseg (int index, MsegShape shape);

        void setPartial (int index, float amp) noexcept;
        void setCurvePoint (int index, float gain) noexcept;
        void resetToDefaults();

        std::unique_ptr<juce::XmlElement> createXml() const;
        void restoreFromXml (const juce::XmlElement*); // null or malformed parts fall back to defaults

        // Bumped on every bulk change so editors know to repaint.
        std::atomic<int> revision { 0 };

    private:
        mutable juce::CriticalSection editLock;
        std::array<MsegShape, kNumMsegs> msegs;
    };
}
