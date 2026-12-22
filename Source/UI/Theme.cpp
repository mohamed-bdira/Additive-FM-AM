#include "Theme.h"
#include "State/PresetManager.h"

namespace cortexia::ui
{
    static const char* const kTintPrefix = "tint";

    namespace detail
    {
        static std::vector<Theme> build()
        {
            const auto palette = [] (std::initializer_list<juce::uint32> rgb)
            {
                Palette p;
                jassert (rgb.size() == p.size());
                std::transform (rgb.begin(), rgb.end(), p.begin(), [] (juce::uint32 c) { return juce::Colour (0xff000000 | c); });
                return p;
            };
            // Named after ways of making neurons visible, and coloured like what you see down the microscope.
            // Order: background, panel, well, raised, line, text, dim, Engine A, Engine B, filter, envelope, LFO, macro, MIDI, bright
            return {
                { "Cortex", "Cyan and magenta on deep violet",
                  palette ({ 0x100c1c, 0x191429, 0x0c0916, 0x282041, 0x3a3059, 0xece7fa, 0xa69cc6, 0x2fe0f0, 0xff4d9d, 0xc9bbff, 0xffc044, 0x7deb9b, 0xff8a5c, 0x8fb4ff, 0xffffff }) },
                { "Nissl", "Violet dye on pale tissue, for bright rooms",
                  palette ({ 0xb9b2d4, 0xe4e1ef, 0xf8f7fc, 0xd2cde4, 0xb8b1d3, 0x1e1540, 0x493f6d, 0x00808c, 0x8c0850, 0x6a42d0, 0x7d6000, 0x2f7a1c, 0xc4401a, 0x1d5fb0, 0x0b0620 }) },
                { "Golgi", "Silver and amber on dark umber",
                  palette ({ 0x1a110a, 0x271b10, 0x100a05, 0x3b2a1a, 0x5c452d, 0xf8ecd8, 0xc4ac8c, 0xa4eef2, 0xffa22e, 0xead9b5, 0xf5e04a, 0xa3d468, 0xff7660, 0xaaa6f5, 0xffffff }) },
                { "Brainbow", "Every color at full strength on black",
                  palette ({ 0x000000, 0x131315, 0x000000, 0x27272b, 0x45454d, 0xffffff, 0xb4b4be, 0xffe02e, 0xff3f70, 0xdcdce6, 0xff9430, 0x3fdc70, 0xc884ff, 0x42b4ff, 0xffffff }) },
                { "Scan", "Orange and blue on gray, easiest to tell apart",
                  palette ({ 0x25272a, 0x323539, 0x1b1d1f, 0x43474c, 0x5a5f66, 0xf4f5f6, 0xc4c9ce, 0xffa040, 0x55aeff, 0xdfe4ea, 0xffe36b, 0x62d9ac, 0xff8ab4, 0xbda4ff, 0xffffff }) },
                { "Fluorescence", "Green and red proteins glowing in blue",
                  palette ({ 0x070c26, 0x0e163a, 0x040819, 0x1c2758, 0x304080, 0xe9eeff, 0xa3b0dc, 0x4dff8c, 0xff5c50, 0xb4c8ff, 0xffd54a, 0x30d6e0, 0xff9ccb, 0xbd86ff, 0xffffff }) },
            };
        }

        static const std::vector<Theme>& themes()
        {
            static const auto list = build();
            return list;
        }

        Palette live = themes().front().palette;
    }

    void tint (juce::Component& c, int colourId, const juce::Colour& role)
    {
        const auto index = &role - detail::live.data();
        jassert (index >= 0 && index < static_cast<std::ptrdiff_t> (detail::live.size()));
        c.getProperties().set (kTintPrefix + juce::String (colourId), static_cast<int> (index));
        c.setColour (colourId, role);
    }

    namespace theme
    {
        static int selected = 0;

        static juce::File& file()
        {
            static juce::File f = PresetManager::getDefaultFolder().getSiblingFile ("Theme.txt");
            return f;
        }

        const std::vector<Theme>& all() { return detail::themes(); }
        int current() noexcept { return selected; }

        void select (int index)
        {
            selected = juce::jlimit (0, static_cast<int> (all().size()) - 1, index);
            detail::live = all()[static_cast<size_t> (selected)].palette;
        }

        static void applyTints (juce::Component& c)
        {
            const auto properties = c.getProperties();
            for (const auto& p : properties)
                if (const auto name = p.name.toString(); name.startsWith (kTintPrefix))
                    c.setColour (name.substring (static_cast<int> (std::strlen (kTintPrefix))).getIntValue(), detail::live[static_cast<size_t> (static_cast<int> (p.value))]);
            for (auto* child : c.getChildren())
                applyTints (*child);
        }

        void refresh (juce::Component& root)
        {
            applyTints (root);
            root.sendLookAndFeelChange();
        }

        void setFile (const juce::File& f) { file() = f; }

        void load()
        {
            const auto name = file().loadFileAsString().trim();
            for (size_t i = 0; i < all().size(); ++i)
                if (name == all()[i].name)
                    select (static_cast<int> (i));
        }

        juce::Result save()
        {
            if (const auto r = file().getParentDirectory().createDirectory(); r.failed())
                return r;
            return file().replaceWithText (all()[static_cast<size_t> (selected)].name) ? juce::Result::ok()
                                                                                    : juce::Result::fail ("Could not write " + file().getFullPathName());
        }
    }
}
