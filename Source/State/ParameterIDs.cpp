#include "ParameterIDs.h"

namespace cortexia::params
{
    juce::String formatValue (int index, float v)
    {
        const auto& d = def (index);
        const juce::String unit (d.unit);

        switch (d.kind)
        {
            case Kind::Bool:   return v >= 0.5f ? "On" : "Off";
            case Kind::Choice: return juce::StringArray::fromTokens (d.choices, "|", {})[juce::roundToInt (v)];
            case Kind::Int:    return juce::String (juce::roundToInt (v));
            case Kind::Float:  break;
        }

        if (unit == "Hz")
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (v, v < 10.0f ? 2 : 1) + " Hz";
        if (unit == "ms")
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10.0f ? 2 : 1) + " ms";
        if (unit == "dB" || unit == "ct")
            return juce::String (v, 1) + " " + unit;
        if (unit == "s" || unit == "x")
            return juce::String (v, 2) + " " + unit;
        if (index == flt2_q)
            return juce::String (v, 1);
        if (unit == "Q")
            return juce::String (v, 2);
        return juce::String (juce::roundToInt (v * 100.0f)) + "%";
    }

    static float parseValue (int index, const juce::String& text)
    {
        const auto& d = def (index);
        const auto t = text.trim().toLowerCase();

        if (d.kind == Kind::Bool)
            return (t == "on" || t == "true" || t.getFloatValue() >= 0.5f) ? 1.0f : 0.0f;

        float v = t.getFloatValue();
        const juce::String unit (d.unit);
        if (unit == "Hz" && t.contains ("k"))
            v *= 1000.0f;
        else if (unit == "ms" && t.endsWith ("s") && ! t.endsWith ("ms"))
            v *= 1000.0f;
        else if (d.kind == Kind::Float && unit.isEmpty() && index != flt2_q)
            v *= 0.01f;
        return v;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        for (int i = 0; i < kCount; ++i)
        {
            const auto& d = def (i);
            const juce::ParameterID pid (d.id, 1);

            switch (d.kind)
            {
                case Kind::Bool:
                    layout.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def >= 0.5f));
                    break;

                case Kind::Choice:
                    layout.add (std::make_unique<juce::AudioParameterChoice> (
                        pid, d.name, juce::StringArray::fromTokens (d.choices, "|", {}), static_cast<int> (d.def)));
                    break;

                case Kind::Int:
                    layout.add (std::make_unique<juce::AudioParameterInt> (
                        pid, d.name, static_cast<int> (d.min), static_cast<int> (d.max), static_cast<int> (d.def)));
                    break;

                case Kind::Float:
                {
                    // The host sees exactly the mapping the modulation matrix uses.
                    juce::NormalisableRange<float> range (d.min, d.max,
                        [i] (float, float, float n) { return fromNormalised (def (i), n); },
                        [i] (float, float, float v) { return toNormalised (def (i), v); },
                        [] (float lo, float hi, float v) { return juce::jlimit (lo, hi, v); });

                    layout.add (std::make_unique<juce::AudioParameterFloat> (
                        pid, d.name, std::move (range), d.def,
                        juce::AudioParameterFloatAttributes()
                            .withStringFromValueFunction ([i] (float v, int) { return formatValue (i, v); })
                            .withValueFromStringFunction ([i] (const juce::String& s) { return parseValue (i, s); })));
                    break;
                }
            }
        }
        return layout;
    }

    void RawValues::attach (juce::AudioProcessorValueTreeState& apvts)
    {
        for (int i = 0; i < kCount; ++i)
        {
            ptr[static_cast<size_t> (i)] = apvts.getRawParameterValue (def (i).id);
            jassert (ptr[static_cast<size_t> (i)] != nullptr);
        }
    }
}
