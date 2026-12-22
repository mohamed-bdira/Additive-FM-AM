#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "DSP/Modulation/ModulationMatrix.h"

namespace cortexia::ui
{
    // Colour says where a sound comes from: cyan is Engine A, magenta is Engine B, and they only
    // appear together where the two meet. Everything else stays neutral violet.
    namespace colours
    {
        inline const juce::Colour background { 0xff100c1c };
        inline const juce::Colour panel      { 0xff191429 };
        inline const juce::Colour well       { 0xff0c0916 };
        inline const juce::Colour raised     { 0xff282041 };
        inline const juce::Colour line       { 0xff3a3059 };
        inline const juce::Colour text       { 0xffece7fa };
        inline const juce::Colour dim        { 0xffa69cc6 };
        inline const juce::Colour engineA    { 0xff2fe0f0 };
        inline const juce::Colour engineB    { 0xffff4d9d };
        inline const juce::Colour filter     { 0xffc9bbff };
        inline const juce::Colour envelope   { 0xffffc044 };
        inline const juce::Colour lfo        { 0xff7deb9b };
        inline const juce::Colour macro      { 0xffff8a5c };
        inline const juce::Colour midi       { 0xff8fb4ff };
    }

    juce::Colour sourceColour (ModSource);
    juce::String sourceLabel (ModSource);

    juce::Font font (float height, bool strong = false);

    class CortexiaLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        CortexiaLookAndFeel();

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
