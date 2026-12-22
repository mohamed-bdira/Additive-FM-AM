#include "PresetManager.h"
#include "FactoryPresets.h"
#include "DSP/Core/MathApprox.h"
#include "DSP/Filters/VoiceFilter.h"

namespace cortexia
{
    static constexpr int kStateVersion = 1;
    static const char* const kPresetExtension = ".cortexia";
    static const char* const kFavouritesFile = "Favourites.txt";

    namespace
    {
        using Values = std::array<float, params::kCount>;

        Values defaultValues()
        {
            Values v;
            for (int i = 0; i < params::kCount; ++i)
                v[static_cast<size_t> (i)] = params::def (i).def;
            return v;
        }

        // Tags are read off the patch itself, so they are never missing or out of date.
        juce::StringArray describe (const Values& v, bool moving)
        {
            using namespace params;
            const auto on = [&v] (int i) { return v[static_cast<size_t> (i)] >= 0.5f; };
            const auto at = [&v] (int i) { return v[static_cast<size_t> (i)]; };
            const int filter = on (flt1_enable) ? juce::roundToInt (at (flt1_type)) : -1;
            const bool lowpass = filter == VoiceFilter::LP12 || filter == VoiceFilter::LP24 || filter == VoiceFilter::Ladder;
            juce::StringArray t;
            if (on (arp_enable))                                                         t.add ("arp");
            if (at (polyphony) < 1.5f)                                                   t.add ("mono");
            if (lowpass && at (flt1_cutoff) < 1000.0f)                                   t.add ("dark");
            if (! lowpass || at (flt1_cutoff) > 8000.0f)                                 t.add ("bright");
            if (at (env1_s) < 0.21f)                                                     t.add ("short");
            if (at (env1_a) >= 250.0f)                                                   t.add ("slow");
            if ((on (engA_enable) && at (engA_unison_v) > 3.5f) || (on (engB_enable) && at (engB_unison_v) > 3.5f)) t.add ("wide");
            if (moving)                                                                  t.add ("moving");
            if ((on (dist_enable) && at (dist_mix) > 0.2f) || at (flt1_drive) >= 9.5f)   t.add ("gritty");
            if (on (engB_enable) && at (engB_warp_amt) > 0.02f)
            {
                const int mode = juce::roundToInt (at (engB_warp_mode));
                if (mode == 1 || mode == 2)                                              t.add ("FM");
                if (mode == 3 || mode == 4)                                              t.add ("metallic");
                if (mode == 5)                                                           t.add ("sync");
            }
            if (filter == VoiceFilter::Formant)                                          t.add ("vocal");
            if (filter == VoiceFilter::Comb || filter == VoiceFilter::CombOdd)           t.add ("comb");
            if (on (engA_enable) && std::abs (at (engA_prism)) > 0.03f)                  t.add ("inharmonic");
            if (on (flt2_enable))                                                        t.add ("chord color");
            if (at (sub_level) > 0.2f)                                                   t.add ("sub");
            if (at (noise_level) > 0.025f)                                               t.add ("airy");
            if (on (delay_enable) && at (delay_mix) > 0.1f)                              t.add ("echo");
            if (on (reverb_enable) && at (reverb_mix) > 0.28f)                           t.add ("spacious");
            return t;
        }

        juce::StringArray describeFactory (const factory::Preset& p)
        {
            auto v = defaultValues();
            for (const auto& s : p.settings)
                v[static_cast<size_t> (s.param)] = s.value;
            return describe (v, std::any_of (p.mods.begin(), p.mods.end(), [] (const auto& m) { return m.source >= ModSource::Lfo1 && m.source <= ModSource::Lfo4; }));
        }

        juce::StringArray splitTags (const juce::String& text)
        {
            auto t = juce::StringArray::fromTokens (text, ",", {});
            t.trim();
            t.removeEmptyStrings();
            t.removeDuplicates (true);
            return t;
        }

        juce::StringArray describeFile (const juce::File& file)
        {
            const auto xml = juce::parseXML (file.loadFileAsString());
            if (xml == nullptr)
                return {};
            auto v = defaultValues();
            if (const auto* parameters = xml->getChildByName ("Parameters"))
                for (const auto* e : parameters->getChildIterator())
                    if (const int i = params::indexOf (e->getStringAttribute ("id")); i >= 0)
                        v[static_cast<size_t> (i)] = static_cast<float> (e->getDoubleAttribute ("value"));
            bool moving = false;
            if (const auto* data = xml->getChildByName ("SpectralData"))
                if (const auto* mods = data->getChildByName ("ModMatrix"))
                    for (const auto* e : mods->getChildIterator())
                        moving = moving || e->getStringAttribute ("sourceId").startsWith ("Lfo");
            auto tags = splitTags (xml->getStringAttribute ("tags"));
            tags.addArray (describe (v, moving));
            tags.removeDuplicates (true);
            return tags;
        }

        juce::String favouriteId (const PresetManager::Info& i) { return (i.file == juce::File() ? "factory: " : "user: ") + i.name; }
    }

    PresetManager::PresetManager (juce::AudioProcessorValueTreeState& a, SynthState& s) : apvts (a), state (s), folder (getDefaultFolder())
    {
        library.push_back ({ "Init", {}, {}, {}, false });
        for (const auto& p : factory::getPresets())
            library.push_back ({ p.name, p.category, describeFactory (p), {}, false });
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

    juce::File PresetManager::getDefaultFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
           #if JUCE_MAC
            .getChildFile ("Audio").getChildFile ("Presets")
           #endif
            .getChildFile ("CortexiaAudio").getChildFile ("Cortexia").getChildFile ("Presets");
    }

    void PresetManager::setFolder (const juce::File& f)
    {
        folder = f;
        refreshUserPresets();
    }

    juce::Result PresetManager::saveUserPreset (const juce::String& name, const juce::String& tags)
    {
        const auto clean = juce::File::createLegalFileName (name.trim());
        if (clean.isEmpty())
            return juce::Result::fail ("Enter a preset name.");
        if (const auto r = folder.createDirectory(); r.failed())
            return r;

        const auto file = folder.getChildFile (clean + kPresetExtension);
        const auto previous = getCurrentName();
        setCurrentName (clean);
        const auto xml = createStateXml();
        if (const auto t = splitTags (tags); ! t.isEmpty())
            xml->setAttribute ("tags", t.joinIntoString (", "));
        if (! xml->writeTo (file))
        {
            setCurrentName (previous);
            return juce::Result::fail ("Could not write " + file.getFullPathName());
        }
        userTags.erase (file.getFullPathName());
        refreshUserPresets();
        for (size_t i = 0; i < library.size(); ++i)
            if (library[i].file == file)
                currentIndex = static_cast<int> (i);
        return juce::Result::ok();
    }

    juce::Result PresetManager::deleteUserPreset (int index)
    {
        if (index < getNumFactoryPresets() || index >= static_cast<int> (library.size()))
            return juce::Result::fail ("Factory presets cannot be deleted.");
        const auto file = library[static_cast<size_t> (index)].file;
        if (! file.moveToTrash())
            return juce::Result::fail ("Could not move " + file.getFullPathName() + " to the bin.");
        refreshUserPresets();
        return juce::Result::ok();
    }

    int PresetManager::getNumFactoryPresets() const noexcept { return 1 + static_cast<int> (factory::getPresets().size()); }

    void PresetManager::refreshUserPresets()
    {
        const auto current = juce::isPositiveAndBelow (currentIndex, static_cast<int> (library.size())) ? library[static_cast<size_t> (currentIndex)].file : juce::File();
        library.resize (static_cast<size_t> (getNumFactoryPresets()));

        auto files = folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kPresetExtension);
        files.sort();
        for (const auto& f : files)
        {
            auto& cached = userTags[f.getFullPathName()];
            if (const auto modified = f.getLastModificationTime(); cached.modified != modified)
                cached = { modified, describeFile (f) };
            library.push_back ({ f.getFileNameWithoutExtension(), kUserCategory, cached.tags, f, false });
            if (f == current)
                currentIndex = static_cast<int> (library.size()) - 1;
        }
        if (currentIndex >= static_cast<int> (library.size()))
            currentIndex = 0;

        juce::StringArray lines;
        folder.getChildFile (kFavouritesFile).readLines (lines);
        for (auto& i : library)
            i.favourite = lines.contains (favouriteId (i));
    }

    juce::Result PresetManager::setFavourite (int index, bool on)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (library.size())))
            return juce::Result::fail ("No such preset.");
        // Start from the file, which another instance may have changed since it was last read.
        const auto id = favouriteId (library[static_cast<size_t> (index)]);
        const auto file = folder.getChildFile (kFavouritesFile);
        juce::StringArray lines;
        file.readLines (lines);
        lines.removeEmptyStrings();
        lines.removeString (id);
        if (on)
            lines.add (id);
        if (const auto r = folder.createDirectory(); r.failed())
            return r;
        if (! file.replaceWithText (lines.joinIntoString ("\n") + "\n"))
            return juce::Result::fail ("Could not write " + file.getFullPathName());
        library[static_cast<size_t> (index)].favourite = on;
        return juce::Result::ok();
    }

    std::vector<int> PresetManager::search (const juce::String& text, const juce::String& category, bool favouritesOnly) const
    {
        const auto words = juce::StringArray::fromTokens (text.trim(), " ", {});
        std::vector<int> byName, byTag;
        for (size_t i = 0; i < library.size(); ++i)
        {
            const auto& info = library[i];
            if ((category.isNotEmpty() && info.category != category) || (favouritesOnly && ! info.favourite))
                continue;
            const auto rest = info.category + " " + info.tags.joinIntoString (" ");
            bool all = true, inName = true;
            for (const auto& w : words)
            {
                const bool name = info.name.containsIgnoreCase (w);
                inName = inName && name;
                all = all && (name || rest.containsIgnoreCase (w));
            }
            if (all)
                (inName ? byName : byTag).push_back (static_cast<int> (i));
        }
        byName.insert (byName.end(), byTag.begin(), byTag.end());
        return byName;
    }

    bool PresetManager::loadPreset (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (library.size())))
            return false;
        const auto info = library[static_cast<size_t> (index)];
        if (index < getNumFactoryPresets())
        {
            resetParameters();
            state.resetToDefaults();
            if (index > 0)
                factory::apply (factory::getPresets()[static_cast<size_t> (index - 1)], apvts, state);
        }
        else if (! loadPresetFile (info.file))
            return false;
        setCurrentName (info.name);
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
        const int total = static_cast<int> (library.size());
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
