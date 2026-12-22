#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>
#include "ParameterIDs.h"
#include "PresetManager.h"
#include "SynthState.h"

namespace cortexia
{
    // Undo, redo and A/B compare for the whole patch: knobs, partials, curves, LFO shapes, the
    // matrix, macro names and the wavetable.
    //
    // Edits are found by comparing the patch with how it last looked, a few times a second and
    // never in the middle of a mouse drag, so one drag is one step. Host automation is not an edit:
    // only parameters that were moved through a gesture count, and undoing a step writes back
    // nothing but what that step changed.
    //
    // Message thread only, except where noted.
    class PatchHistory final : private juce::AudioProcessorParameter::Listener
    {
    public:
        PatchHistory (juce::AudioProcessorValueTreeState&, SynthState&, PresetManager&);
        ~PatchHistory() override;

        // Records edits made since the last call. Does nothing while a control is being dragged.
        void update();

        // Runs an action that changes many things at once and records it as a single step.
        void perform (const juce::String& name, const std::function<void()>& action);

        void undo();
        void redo();
        bool canUndo() const noexcept { return slot().position > 0; }
        bool canRedo() const noexcept { return slot().position < slot().steps.size(); }
        juce::String getUndoName() const { return canUndo() ? slot().steps[slot().position - 1].name : juce::String(); }
        juce::String getRedoName() const { return canRedo() ? slot().steps[slot().position].name : juce::String(); }

        // Two versions of the patch, each with its own history. B starts as a copy of A.
        int getCompareSlot() const noexcept { return active; }
        void selectCompareSlot (int index);
        void copyToOtherSlot();

        // Any thread. The host loaded a session, so what came before no longer applies.
        void requestReset() noexcept { resetRequested.store (true); }

        static constexpr size_t kMaxSteps = 200;

    private:
        struct Snapshot
        {
            std::array<float, params::kCount> values;
            SynthState::Snapshot content;
            juce::String presetName;
            int presetIndex = 0;
        };
        using Shot = std::shared_ptr<const Snapshot>;
        struct Step { juce::String name; Shot before, after; };
        struct Slot
        {
            std::vector<Step> steps;
            size_t position = 0;     // steps before this one are done, the rest can be redone
            Shot patch;              // only current while the other slot is selected
            void push (Step);
        };

        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int index, bool starting) override;

        Slot& slot() noexcept { return slots[static_cast<size_t> (active)]; }
        const Slot& slot() const noexcept { return slots[static_cast<size_t> (active)]; }
        std::shared_ptr<Snapshot> capture() const;
        void apply (const Snapshot& from, const Snapshot& to);
        void record (bool everything, const juce::String& name);
        static juce::String describe (const Snapshot&, const Snapshot&);
        void reset();

        juce::AudioProcessorValueTreeState& apvts;
        SynthState& state;
        PresetManager& presets;
        params::RawValues raw;

        std::array<Slot, 2> slots;
        int active = 0;
        Shot last;                                                  // the patch as of the last update
        std::array<std::atomic<bool>, params::kCount> touched {};   // moved by a person since then
        std::atomic<int> gestures { 0 };
        std::atomic<bool> resetRequested { false };
        bool applying = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchHistory)
    };
}
