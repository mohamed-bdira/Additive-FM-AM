#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace cortexia::ui
{
    enum class Role { Background, Panel, Well, Raised, Line, Text, Dim, EngineA, EngineB, Filter, Envelope, Lfo, Macro, Midi, Bright, Count };
    using Palette = std::array<juce::Colour, static_cast<size_t> (Role::Count)>;

    struct Theme
    {
        const char* name;
        const char* description;
        Palette palette;
        juce::Colour get (Role r) const noexcept { return palette[static_cast<size_t> (r)]; }
    };

    namespace detail { extern Palette live; }

    // The palette in use, by what each colour means. A colour says where a sound comes from: one for
    // Engine A, one for Engine B, and they only appear together where the two meet.
    namespace colours
    {
        inline const juce::Colour& background = detail::live[static_cast<size_t> (Role::Background)];
        inline const juce::Colour& panel      = detail::live[static_cast<size_t> (Role::Panel)];
        inline const juce::Colour& well       = detail::live[static_cast<size_t> (Role::Well)];         // displays, and text on a lit button
        inline const juce::Colour& raised     = detail::live[static_cast<size_t> (Role::Raised)];
        inline const juce::Colour& line       = detail::live[static_cast<size_t> (Role::Line)];
        inline const juce::Colour& text       = detail::live[static_cast<size_t> (Role::Text)];
        inline const juce::Colour& dim        = detail::live[static_cast<size_t> (Role::Dim)];
        inline const juce::Colour& engineA    = detail::live[static_cast<size_t> (Role::EngineA)];
        inline const juce::Colour& engineB    = detail::live[static_cast<size_t> (Role::EngineB)];
        inline const juce::Colour& filter     = detail::live[static_cast<size_t> (Role::Filter)];       // everything both engines share
        inline const juce::Colour& envelope   = detail::live[static_cast<size_t> (Role::Envelope)];
        inline const juce::Colour& lfo        = detail::live[static_cast<size_t> (Role::Lfo)];
        inline const juce::Colour& macro      = detail::live[static_cast<size_t> (Role::Macro)];
        inline const juce::Colour& midi       = detail::live[static_cast<size_t> (Role::Midi)];
        inline const juce::Colour& bright     = detail::live[static_cast<size_t> (Role::Bright)];       // strongest contrast: white, or ink on a light theme
    }

    // Moves a colour towards the strongest contrast: lighter on a dark theme, darker on a light one.
    inline juce::Colour lift (juce::Colour c, float amount) { return c.interpolatedWith (colours::bright, amount); }

    // Like setColour, but follows the theme. The colour must be one of colours:: itself, not a copy.
    void tint (juce::Component&, int colourId, const juce::Colour& role);

    // One choice for every open Cortexia window. Message thread only.
    namespace theme
    {
        const std::vector<Theme>& all();
        int current() noexcept;
        void select (int index);
        void refresh (juce::Component& root);       // re-applies tints and repaints, after select()

        void setFile (const juce::File&);           // where the choice is remembered
        void load();
        juce::Result save();
    }
}
