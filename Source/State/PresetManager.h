#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthState.h"

namespace cortexia
{
    // Serialises patches as <CortexiaState version="1">: the APVTS tree plus <SpectralData>.
    class PresetManager
    {
    public:
        PresetManager (juce::AudioProcessorValueTreeState&, SynthState&);

        std::unique_ptr<juce::XmlElement> createStateXml();
        bool restoreStateXml (const juce::XmlElement&);

        static juce::File getUserPresetFolder();
        juce::Result saveUserPreset (const juce::String& name);

        juce::StringArray getPresetNames() const;   // factory first, then user files
        juce::String getCategory (int index) const;  // empty for Init and user presets
        int getNumFactoryPresets() const noexcept;
        void refreshUserPresets();
        bool loadPreset (int index);
        bool loadPresetFile (const juce::File&);
        void loadNext (int delta);

        juce::String getCurrentName() const;
        int getCurrentIndex() const noexcept { return currentIndex; }
        void setCurrent (const juce::String& name, int index) { setCurrentName (name); currentIndex = index; }

    private:
        void setCurrentName (const juce::String&);
        void resetParameters();

        juce::AudioProcessorValueTreeState& apvts;
        SynthState& state;
        juce::Array<juce::File> userPresets;
        int currentIndex = 0;
        juce::String currentName { "Init" };
        mutable juce::CriticalSection nameLock;
    };
}
