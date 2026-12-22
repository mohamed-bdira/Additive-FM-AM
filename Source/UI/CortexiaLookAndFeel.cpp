#include "CortexiaLookAndFeel.h"
#include <BinaryData.h>

namespace cortexia::ui
{
    const juce::Colour& sourceColour (ModSource s)
    {
        if (s >= ModSource::Env1 && s <= ModSource::Env3)     return colours::envelope;
        if (s >= ModSource::Lfo1 && s <= ModSource::Lfo4)     return colours::lfo;
        if (s >= ModSource::Macro1 && s <= ModSource::Macro8) return colours::macro;
        return s == ModSource::None ? colours::dim : colours::midi;
    }

    juce::String sourceLabel (ModSource s)
    {
        static const char* const labels[] { "None", "Env 1", "Env 2", "Env 3", "LFO 1", "LFO 2", "LFO 3", "LFO 4",
            "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
            "Velocity", "Mod wheel", "Aftertouch" };
        static_assert (std::size (labels) == kNumModSources);
        return labels[static_cast<size_t> (s)];
    }

    static juce::Typeface::Ptr typeface (bool strong)
    {
        static const auto medium = juce::Typeface::createSystemTypefaceFor (BinaryData::SairaSemiCondensedMedium_ttf, BinaryData::SairaSemiCondensedMedium_ttfSize);
        static const auto semiBold = juce::Typeface::createSystemTypefaceFor (BinaryData::SairaSemiCondensedSemiBold_ttf, BinaryData::SairaSemiCondensedSemiBold_ttfSize);
        return strong ? semiBold : medium;
    }

    juce::Font font (float height, bool strong) { return juce::Font (juce::FontOptions (typeface (strong)).withHeight (height)); }

    void showError (juce::Component* c, const juce::String& title, const juce::String& message)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (title).withMessage (message)
                                          .withButton ("OK").withAssociatedComponent (c), nullptr);
    }

    CortexiaLookAndFeel::CortexiaLookAndFeel() { applyPalette(); }

    void CortexiaLookAndFeel::applyPalette()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, well);
        setColour (juce::TextButton::buttonColourId, raised);
        setColour (juce::TextButton::buttonOnColourId, filter);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, filter);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, dim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, line);
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::Slider::rotarySliderFillColourId, filter);
        setColour (juce::Slider::trackColourId, filter);
        setColour (juce::TextEditor::backgroundColourId, well);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::TextEditor::focusedOutlineColourId, filter);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line);
    }

    juce::Typeface::Ptr CortexiaLookAndFeel::getTypefaceForFont (const juce::Font& f)
    {
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            return typeface (f.isBold());
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    void CortexiaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float size = std::min (area.getWidth(), area.getHeight()) - 8.0f;
        const auto dial = area.withSizeKeepingCentre (size, size);
        const auto centre = dial.getCentre();
        const float radius = size * 0.5f;
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedSaturation (s.isEnabled() ? 1.0f : 0.2f);
        const float angle = start + pos * (end - start);
        const bool hot = s.isMouseOverOrDragging() || s.hasKeyboardFocus (true);

        const float body = radius * 0.72f;
        g.setColour (hot ? lift (colours::raised, 0.08f) : colours::raised);
        g.fillEllipse (juce::Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (centre));

        const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt);
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius - 1.5f, radius - 1.5f, 0.0f, start, end, true);
        g.setColour (colours::line);
        g.strokePath (track, stroke);

        // Bipolar parameters fill from their own zero, not from the left stop.
        const bool bipolar = s.getMinimum() < 0.0 && juce::approximatelyEqual (s.getMinimum(), -s.getMaximum());
        const float zero = bipolar ? static_cast<float> (s.valueToProportionOfLength (0.0)) : 0.0f;
        const float zeroAngle = start + zero * (end - start);
        if (std::abs (angle - zeroAngle) > 0.01f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, radius - 1.5f, radius - 1.5f, 0.0f, std::min (angle, zeroAngle), std::max (angle, zeroAngle), true);
            g.setColour (accent);
            g.strokePath (value, stroke);
        }

        const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
        g.setColour (hot ? colours::bright : colours::text);
        g.drawLine ({ centre + dir * (body * 0.35f), centre + dir * (body * 0.92f) }, 2.2f);
    }

    void CortexiaLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                                juce::Slider::SliderStyle, juce::Slider& s)
    {
        const auto r = juce::Rectangle<int> (x, y, w, h).toFloat().withSizeKeepingCentre (static_cast<float> (w), 4.0f);
        g.setColour (colours::line);
        g.fillRoundedRectangle (r, 2.0f);
        const float zeroX = s.getMinimum() < 0.0 ? r.getX() + r.getWidth() * static_cast<float> (s.valueToProportionOfLength (0.0)) : r.getX();
        g.setColour (s.findColour (juce::Slider::trackColourId));
        g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (std::min (zeroX, pos), r.getY(), std::max (zeroX, pos), r.getBottom()), 2.0f);
        g.setColour (s.isMouseOverOrDragging() || s.hasKeyboardFocus (true) ? colours::bright : colours::text);
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ pos, r.getCentreY() }));
    }

    void CortexiaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (lift (c, down ? 0.16f : over ? 0.08f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        if (b.hasKeyboardFocus (true))
        {
            g.setColour (colours::text);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }
    }

    void CortexiaLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
    {
        g.setFont (font (13.0f, b.getToggleState()));
        g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                         .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
    }

    // A power switch: ring and stem, lit in the module's own colour.
    void CortexiaLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
    {
        auto area = b.getLocalBounds().toFloat();
        const auto icon = area.removeFromLeft (area.getHeight()).withSizeKeepingCentre (13.0f, 13.0f);
        const auto on = b.findColour (juce::ToggleButton::tickColourId);
        g.setColour (b.getToggleState() ? on : over || b.hasKeyboardFocus (true) ? colours::text : colours::dim.withAlpha (0.7f));
        if (b.getProperties()["padlock"])
        {
            // Closed when on; the shackle swings open when off
            const bool closed = b.getToggleState();
            const auto body = icon.withTrimmedTop (6.0f).reduced (1.0f, 0.0f);
            juce::Path shackle;
            const float x = body.getCentreX() + (closed ? 0.0f : 5.0f), y = body.getY() - 1.5f;
            shackle.startNewSubPath (x - 3.0f, body.getY() + 0.5f);
            shackle.lineTo (x - 3.0f, y);
            shackle.addCentredArc (x, y, 3.0f, 3.5f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
            if (closed)
                shackle.lineTo (x + 3.0f, body.getY() + 0.5f);
            g.strokePath (shackle, juce::PathStrokeType (1.6f));
            closed ? g.fillRoundedRectangle (body, 1.5f) : g.drawRoundedRectangle (body.reduced (0.7f), 1.5f, 1.4f);
            g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (closed ? 1.0f : 0.7f));
            g.setFont (font (14.0f));
            g.drawText (b.getButtonText(), area.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
            return;
        }

        juce::Path p;
        p.addCentredArc (icon.getCentreX(), icon.getCentreY(), 6.0f, 6.0f, 0.0f, 0.65f, juce::MathConstants<float>::twoPi - 0.65f, true);
        p.startNewSubPath (icon.getCentreX(), icon.getY() - 1.0f);
        p.lineTo (icon.getCentreX(), icon.getCentreY() - 0.5f);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (b.getToggleState() ? colours::text : colours::dim);
        g.setFont (font (15.0f, true));
        g.drawText (b.getButtonText(), area.withTrimmedLeft (3.0f), juce::Justification::centredLeft);
    }

    void CortexiaLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
        g.setColour (box.isMouseOver (true) ? lift (colours::raised, 0.07f) : colours::raised);
        g.fillRoundedRectangle (r, 4.0f);
        if (box.hasKeyboardFocus (true))
        {
            g.setColour (colours::text);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }
        juce::Path arrow;
        const float cx = static_cast<float> (w) - 11.0f, cy = static_cast<float> (h) * 0.5f;
        arrow.addTriangle (cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 2.5f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.fillPath (arrow);
    }

    void CortexiaLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
        label.setFont (getComboBoxFont (box));
    }

    void CortexiaLookAndFeel::drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& outline, juce::Image&)
    {
        g.setColour (colours::panel);
        g.fillPath (outline);
        g.setColour (colours::line);
        g.strokePath (outline, juce::PathStrokeType (1.5f));
    }

    void CortexiaLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
    {
        g.fillAll (colours::panel);
        g.setColour (colours::line);
        g.drawRect (0, 0, w, h);
    }

    void CortexiaLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumb, int size, bool over, bool)
    {
        const auto r = vertical ? juce::Rectangle<int> (x + 2, thumb, w - 4, size) : juce::Rectangle<int> (thumb, y + 2, size, h - 4);
        g.setColour (over ? colours::dim : colours::line);
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }
}
