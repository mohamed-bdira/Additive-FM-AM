#include "PatchHistory.h"

namespace cortexia
{
    PatchHistory::PatchHistory (juce::AudioProcessorValueTreeState& a, SynthState& s, PresetManager& p)
        : apvts (a), state (s), presets (p)
    {
        raw.attach (apvts);
        for (int i = 0; i < params::kCount; ++i)
            apvts.getParameter (params::def (i).id)->addListener (this);
        last = capture();
    }

    PatchHistory::~PatchHistory()
    {
        for (int i = 0; i < params::kCount; ++i)
            apvts.getParameter (params::def (i).id)->removeListener (this);
    }

    void PatchHistory::parameterGestureChanged (int index, bool starting)
    {
        if (applying)
            return;
        // Parameters are registered in table order, so their index is the table's index.
        if (juce::isPositiveAndBelow (index, static_cast<int> (params::kCount)))
            touched[static_cast<size_t> (index)].store (true);
        gestures += starting ? 1 : -1;
    }

    void PatchHistory::Slot::push (Step s)
    {
        steps.resize (position);
        steps.push_back (std::move (s));
        if (steps.size() > kMaxSteps)
            steps.erase (steps.begin());
        position = steps.size();
    }

    std::shared_ptr<PatchHistory::Snapshot> PatchHistory::capture() const
    {
        auto s = std::make_shared<Snapshot>();
        for (int i = 0; i < params::kCount; ++i)
            s->values[static_cast<size_t> (i)] = raw[i];
        s->content = state.capture();
        s->presetName = presets.getCurrentName();
        s->presetIndex = presets.getCurrentIndex();
        return s;
    }

    void PatchHistory::apply (const Snapshot& from, const Snapshot& to)
    {
        const juce::ScopedValueSetter<bool> guard (applying, true);
        for (int i = 0; i < params::kCount; ++i)
        {
            const float value = to.values[static_cast<size_t> (i)];
            if (juce::exactlyEqual (from.values[static_cast<size_t> (i)], value))
                continue;
            auto* p = apvts.getParameter (params::def (i).id);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
        state.apply (from.content, to.content);
        if (from.presetName != to.presetName || from.presetIndex != to.presetIndex)
            presets.setCurrent (to.presetName, to.presetIndex);
        last = capture();
    }

    juce::String PatchHistory::describe (const Snapshot& a, const Snapshot& b)
    {
        juce::String name;
        int changes = 0;
        for (int i = 0; i < params::kCount; ++i)
            if (! juce::exactlyEqual (a.values[static_cast<size_t> (i)], b.values[static_cast<size_t> (i)]))
            {
                name = params::def (i).name;
                ++changes;
            }
        if (const auto content = SynthState::describeChange (a.content, b.content); content.isNotEmpty())
        {
            name = content;
            ++changes;
        }
        return changes == 1 ? name : juce::String (changes) + " changes";
    }

    void PatchHistory::record (bool everything, const juce::String& name)
    {
        auto now = capture();
        auto before = std::make_shared<Snapshot> (*last);
        bool changed = SynthState::describeChange (before->content, now->content).isNotEmpty()
                       || (everything && before->presetName != now->presetName);
        for (size_t i = 0; i < touched.size(); ++i)
        {
            const bool byHand = touched[i].exchange (false) || everything;
            if (juce::exactlyEqual (before->values[i], now->values[i]))
                continue;
            if (byHand)
                changed = true;
            else
                before->values[i] = now->values[i];     // automation: not part of the step
        }
        if (changed)
            slot().push ({ name.isNotEmpty() ? name : describe (*before, *now), before, now });
        last = std::move (now);
    }

    void PatchHistory::reset()
    {
        for (auto& s : slots)
            s = {};
        active = 0;
        for (auto& t : touched)
            t.store (false);
        last = capture();
    }

    void PatchHistory::update()
    {
        if (resetRequested.exchange (false))
            reset();
        else if (gestures.load() <= 0 && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
            record (false, {});
    }

    void PatchHistory::perform (const juce::String& name, const std::function<void()>& action)
    {
        if (resetRequested.exchange (false))
            reset();
        record (false, {});
        action();
        record (true, name);
    }

    void PatchHistory::undo()
    {
        update();
        if (canUndo())
        {
            const auto step = slot().steps[--slot().position];
            apply (*step.after, *step.before);
        }
    }

    void PatchHistory::redo()
    {
        update();
        if (canRedo())
        {
            const auto step = slot().steps[slot().position++];
            apply (*step.before, *step.after);
        }
    }

    void PatchHistory::selectCompareSlot (int index)
    {
        if (index == active)
            return;
        update();
        slot().patch = last;
        active = index;
        if (slot().patch == nullptr)
            slot().patch = last;
        const auto from = last, to = slot().patch;
        apply (*from, *to);
    }

    void PatchHistory::copyToOtherSlot()
    {
        update();
        auto& other = slots[static_cast<size_t> (1 - active)];
        if (other.patch != nullptr)
            other.push ({ active == 0 ? "Copy from A" : "Copy from B", other.patch, last });
        other.patch = last;
    }
}
