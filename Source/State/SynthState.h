#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include "DSP/Core/DspConstants.h"
#include "DSP/Engines/MipmapWavetable.h"
#include "DSP/FX/FxOrder.h"
#include "DSP/Modulation/ModulationMatrix.h"
#include "DSP/Modulation/MsegLfo.h"
#include "WavetableTools.h"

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
        // A second set of the same kind. engA_morph blends from partialAmps to these.
        std::array<std::atomic<float>, kMaxPartials> morphAmps;
        // Gain over 20 Hz..20 kHz (log), 0..2, 1 = unchanged
        std::array<std::atomic<float>, kSpectralCurveSize> spectralCurve;
        // Arpeggiator pattern: level 0..1 (0 = rest) and semitones -12..12 for each step
        std::array<std::atomic<float>, kArpSteps> arpLevels;
        std::array<std::atomic<int>, kArpSteps> arpTransposes;
        std::atomic<FxOrder> fxOrder;
        ModulationMatrix matrix;
        std::array<MsegTable, kNumMsegs> msegTables;

        WavetableSlot wavetable;

        // Editable wavetable content. Factory tables are stored by name, anything else by value.
        struct WavetableSource
        {
            juce::String name;
            wavetables::Frames frames;      // unchanged frames are shared between edits, undo steps and tables
            bool operator== (const WavetableSource&) const = default;
        };
        void loadFactoryWavetable (int index);
        juce::Result loadWavetableFile (const juce::File&);      // a table, a single cycle or a recorded note
        juce::Result saveWavetableFile (const juce::File&) const;
        void setUserWavetable (const juce::String& name, const std::vector<float>& frames);    // consecutive cycles
        // Only frames that are not in the current table yet have to be prepared. Editing a factory
        // table renames it, because those are saved by name alone.
        void setWavetable (const juce::String& name, wavetables::Frames);
        WavetableSource getWavetable() const;
        juce::String getWavetableName() const;
        std::vector<float> getWavetableFrames() const;   // copy, for display and analysis

        MsegShape getMseg (int index) const;
        void setMseg (int index, MsegShape shape);

        // What each macro does in this patch. Empty = no name given.
        juce::String getMacroName (int index) const;
        void setMacroName (int index, const juce::String& name);

        void setPartial (int index, float amp) noexcept;
        void setMorphPartial (int index, float amp) noexcept;
        void setCurvePoint (int index, float gain) noexcept;
        void setArpLevel (int step, float level) noexcept;
        void setArpTranspose (int step, int semitones) noexcept;
        void resetToDefaults();

        // Cheap copies for undo and A/B compare: wavetable frames are shared, not duplicated.
        struct Snapshot
        {
            std::array<float, kMaxPartials> partials, morph;
            std::array<float, kSpectralCurveSize> curve;
            std::array<float, kArpSteps> arpLevels;
            std::array<int, kArpSteps> arpTransposes;
            FxOrder fxOrder;
            std::array<ModSlot, kMaxModSlots> mods;
            std::array<MsegShape, kNumMsegs> msegs;
            std::array<juce::String, kNumMacros> macroNames;
            WavetableSource wavetable;
        };
        Snapshot capture() const;
        void apply (const Snapshot& from, const Snapshot& to);    // writes only what differs
        static juce::String describeChange (const Snapshot&, const Snapshot&);    // empty when equal

        std::unique_ptr<juce::XmlElement> createXml() const;
        void restoreFromXml (const juce::XmlElement*); // null or malformed parts fall back to defaults

        // Bumped on every bulk change so editors know to repaint.
        std::atomic<int> revision { 0 };

    private:
        void installWavetable (WavetableSource);

        mutable juce::CriticalSection editLock;
        std::array<MsegShape, kNumMsegs> msegs;
        WavetableSource wavetableSource;
        std::array<juce::String, kNumMacros> macroNames;
    };
}
