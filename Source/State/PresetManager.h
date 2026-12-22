#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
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

        static juce::File getDefaultFolder();
        const juce::File& getFolder() const noexcept { return folder; }
        juce::File getWavetableFolder() const { return folder.getSiblingFile ("Wavetables"); }
        void setFolder (const juce::File&);          // where user presets and favourites live

        // tags: separated by commas
        juce::Result saveUserPreset (const juce::String& name, const juce::String& tags = {});
        juce::Result deleteUserPreset (int index);   // moves the file to the bin

        struct Info
        {
            juce::String name, category;             // category is "Yours" for user presets
            juce::StringArray tags;
            juce::File file;                         // user presets only
            bool favourite = false;
        };
        static constexpr const char* kUserCategory = "Yours";

        // Init, then the factory presets, then user files. Indices match loadPreset.
        const std::vector<Info>& getLibrary() const noexcept { return library; }
        int getNumFactoryPresets() const noexcept;
        void refreshUserPresets();                   // re-reads the folder and the favourites
        juce::Result setFavourite (int index, bool);

        // Every word must appear in the name, category or tags. Matches in the name come first.
        std::vector<int> search (const juce::String& text, const juce::String& category = {}, bool favouritesOnly = false) const;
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
        std::vector<Info> library;
        juce::File folder;
        struct UserTags { juce::Time modified; juce::StringArray tags; };
        std::map<juce::String, UserTags> userTags;   // by path, so unchanged files are read once
        int currentIndex = 0;
        juce::String currentName { "Init" };
        mutable juce::CriticalSection nameLock;
    };
}
