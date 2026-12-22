#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace cortexia::wavetables
{
    juce::StringArray getFactoryNames();
    int indexOf (const juce::String& name);                 // -1 when not a factory table

    // Consecutive kWavetableSize-sample cycles, each normalised to a peak of 1.
    std::vector<float> generate (int factoryIndex);
}
