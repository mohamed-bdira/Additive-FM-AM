#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "DSP/Modulation/ModulationMatrix.h"
#include "Theme.h"

namespace cortexia::ui
{
    const juce::Colour& sourceColour (ModSource);
    juce::String sourceLabel (ModSource);

    juce::Font font (float height, bool strong = false);

    void showError (juce::Component*, const juce::String& title, const juce::String& message);

    class CortexiaLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        CortexiaLookAndFeel();
        void applyPalette();        // call after the theme changes

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.0f); }
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override { return font (14.0f); }
        juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
        void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
        int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 12; }
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumb, int size, bool, bool) override;
    };
}
