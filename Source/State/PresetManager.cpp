#include "PresetManager.h"
#include "FactoryPresets.h"
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    static constexpr int kStateVersion = 1;
    static const char* const kPresetExtension = ".cortexia";

    PresetManager::PresetManager (juce::AudioProcessorValueTreeState& a, SynthState& s) : apvts (a), state (s)
    {
        refreshUserPresets();
    }

    std::unique_ptr<juce::XmlElement> PresetManager::createStateXml()
    {
        auto root = std::make_unique<juce::XmlElement> ("CortexiaState");
        root->setAttribute ("version", kStateVersion);
        root->setAttribute ("presetName", getCurrentName());
        root->addChildElement (apvts.copyState().createXml().release());
        root->addChildElement (state.createXml().release());
        return root;
    }

    bool PresetManager::restoreStateXml (const juce::XmlElement& root)
    {
        if (! root.hasTagName ("CortexiaState") || root.getIntAttribute ("version") > kStateVersion)
            return false;
        auto* paramXml = root.getChildByName (apvts.state.getType());
        if (paramXml == nullptr)
            return false;

        // Parameters missing from an older patch must land on their defaults, not on whatever
        // the previous patch left behind.
        resetParameters();
        auto parameters = juce::ValueTree::fromXml (*paramXml);
        for (int i = parameters.getNumChildren(); --i >= 0;)
            if (! math::isFinite (static_cast<float> (parameters.getChild (i)["value"])))
                parameters.removeChild (i, nullptr);
        apvts.replaceState (parameters);
        state.restoreFromXml (root.getChildByName ("SpectralData"));
        setCurrentName (root.getStringAttribute ("presetName", "Init"));
        return true;
    }

    void PresetManager::resetParameters()
    {
        for (int i = 0; i < params::kCount; ++i)
            if (auto* p = apvts.getParameter (params::def (i).id))
                p->setValueNotifyingHost (p->getDefaultValue());
    }

    juce::File PresetManager::getUserPresetFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
           #if JUCE_MAC
            .getChildFile ("Audio").getChildFile ("Presets")
           #endif
            .getChildFile ("CortexiaAudio").getChildFile ("Cortexia").getChildFile ("Presets");
    }

    juce::Result PresetManager::saveUserPreset (const juce::String& name)
    {
        const auto clean = juce::File::createLegalFileName (name.trim());
        if (clean.isEmpty())
            return juce::Result::fail ("Enter a preset name.");

        const auto folder = getUserPresetFolder();
        if (const auto r = folder.createDirectory(); r.failed())
            return r;

        const auto file = folder.getChildFile (clean + kPresetExtension);
        const auto previous = getCurrentName();
        setCurrentName (clean);
        if (! createStateXml()->writeTo (file))
        {
            setCurrentName (previous);
            return juce::Result::fail ("Could not write " + file.getFullPathName());
        }
        refreshUserPresets();
        currentIndex = getNumFactoryPresets() + userPresets.indexOf (file);
        return juce::Result::ok();
    }

    juce::String PresetManager::getCategory (int index) const
    {
        return index >= 1 && index < getNumFactoryPresets() ? juce::String (factory::getPresets()[static_cast<size_t> (index - 1)].category) : juce::String();
    }

    int PresetManager::getNumFactoryPresets() const noexcept { return 1 + static_cast<int> (factory::getPresets().size()); }

    juce::StringArray PresetManager::getPresetNames() const
    {
        juce::StringArray names { "Init" };
        for (const auto& p : factory::getPresets())
            names.add (p.name);
        for (const auto& f : userPresets)
            names.add (f.getFileNameWithoutExtension());
        return names;
    }

    void PresetManager::refreshUserPresets()
    {
        userPresets = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kPresetExtension);
        userPresets.sort();
    }

    bool PresetManager::loadPreset (int index)
    {
        if (juce::isPositiveAndBelow (index, getNumFactoryPresets()))
        {
            resetParameters();
            state.resetToDefaults();
            if (index > 0)
                factory::apply (factory::getPresets()[static_cast<size_t> (index - 1)], apvts, state);
            setCurrentName (getPresetNames()[index]);
        }
        else
        {
            const int userIndex = index - getNumFactoryPresets();
            if (! juce::isPositiveAndBelow (userIndex, userPresets.size()))
                return false;
            if (! loadPresetFile (userPresets[userIndex]))
                return false;
            setCurrentName (userPresets[userIndex].getFileNameWithoutExtension());
        }
        currentIndex = index;
        return true;
    }

    bool PresetManager::loadPresetFile (const juce::File& file)
    {
        // Parsed as text: given the file itself, JUCE would open whatever paths its DOCTYPE names,
        // which on Windows can include network shares.
        const auto xml = juce::parseXML (file.loadFileAsString());
        return xml != nullptr && restoreStateXml (*xml);
    }

    void PresetManager::loadNext (int delta)
    {
        const int total = getNumFactoryPresets() + userPresets.size();
        loadPreset ((currentIndex + delta + total) % total);
    }

    juce::String PresetManager::getCurrentName() const
    {
        const juce::ScopedLock sl (nameLock);
        return currentName;
    }

    void PresetManager::setCurrentName (const juce::String& n)
    {
        const juce::ScopedLock sl (nameLock);
        currentName = n;
    }
}
