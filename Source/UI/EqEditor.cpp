#include "EqEditor.h"

namespace cortexia::ui
{
    using namespace params;

    static constexpr float kPointSize = 18.0f;
    static constexpr int kReadoutHeight = 30;

    const std::array<EqEditor::BandParams, ParametricEq::kNumBands> EqEditor::bands { {
        { eq_low_freq, eq_low_gain, -1, "Low shelf" },
        { eq_mid1_freq, eq_mid1_gain, eq_mid1_q, "Low mid" },
        { eq_mid2_freq, eq_mid2_gain, eq_mid2_q, "High mid" },
        { eq_high_freq, eq_high_gain, -1, "High shelf" } } };

    EqEditor::EqEditor (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("EQ response");
        for (int i = 0; i < ParametricEq::kNumBands; ++i)
            addAndMakeVisible (points.add (new Point (*this, i)));
        timerCallback();
        startTimerHz (30);
    }

    void EqEditor::timerCallback()
    {
        std::array<float, 11> now;
        for (int i = 0; i < 11; ++i)
            now[static_cast<size_t> (i)] = processor.apvts.getRawParameterValue (def (eq_enable + i).id)->load();
        std::array<ModSource, ParametricEq::kNumBands> sources {};
        for (int i = 0; i < kMaxModSlots; ++i)
            if (const auto s = processor.state.matrix.getSlot (i); s.isActive())
                for (size_t b = 0; b < bands.size(); ++b)
                    if (s.dest == bands[b].freq || s.dest == bands[b].gain || s.dest == bands[b].q)
                        sources[b] = s.source;
        if (now != shown || sources != modulated)
        {
            shown = now;
            modulated = sources;
            placePoints();
            repaint();
        }
    }

    juce::Rectangle<float> EqEditor::plot() const { return getLocalBounds().withTrimmedBottom (kReadoutHeight).toFloat(); }

    juce::Point<float> EqEditor::positionOf (int band) const
    {
        const auto& b = bands[static_cast<size_t> (band)];
        const auto r = plot().reduced (kPointSize * 0.5f);
        const auto at = [this] (int i) { const auto* p = processor.apvts.getParameter (def (i).id); return p->getValue(); };
        return { r.getX() + r.getWidth() * at (b.freq), r.getBottom() - r.getHeight() * at (b.gain) };
    }

    void EqEditor::placePoints()
    {
        for (int i = 0; i < points.size(); ++i)
            points[i]->setBounds (juce::Rectangle<float> (kPointSize, kPointSize).withCentre (positionOf (i)).toNearestInt());
    }

    void EqEditor::resized() { placePoints(); }

    void EqEditor::setActive (int band)
    {
        active = band;
        repaint();
    }

    void EqEditor::paint (juce::Graphics& g)
    {
        const auto r = plot();
        g.setColour (colours::well);
        g.fillRoundedRectangle (r, 4.0f);

        const auto area = r.reduced (kPointSize * 0.5f);
        const float zero = area.getCentreY();
        g.setColour (colours::dim.withAlpha (0.25f));
        g.drawHorizontalLine (juce::roundToInt (zero), r.getX(), r.getRight());

        const auto value = [this] (int i) { return shown[static_cast<size_t> (i - eq_enable)]; };
        const float sampleRate = processor.getSampleRate() > 0.0 ? static_cast<float> (processor.getSampleRate()) : 48000.0f;
        std::array<ParametricEq::Coefs, ParametricEq::kNumBands> coefs;
        for (int b = 0; b < ParametricEq::kNumBands; ++b)
        {
            const auto& p = bands[static_cast<size_t> (b)];
            coefs[static_cast<size_t> (b)] = ParametricEq::Coefs::make (b, { value (p.freq), value (p.gain), p.q < 0 ? ParametricEq::kShelfQ : value (p.q) }, sampleRate);
        }

        const auto& range = def (eq_low_freq);
        const float maxDb = def (eq_low_gain).max;
        juce::Path curve;
        for (float x = r.getX(); x <= r.getRight(); x += 1.0f)
        {
            const float hz = range.min * std::pow (range.max / range.min, (x - area.getX()) / area.getWidth());
            float gain = 1.0f;
            for (const auto& c : coefs)
                gain *= c.gainAt (hz, sampleRate);
            const float y = juce::jlimit (r.getY() + 1.0f, r.getBottom() - 1.0f, zero - area.getHeight() * 0.5f * juce::Decibels::gainToDecibels (gain) / maxDb);
            x <= r.getX() ? curve.startNewSubPath (x, y) : curve.lineTo (x, y);
        }
        const auto colour = colours::filter.withAlpha (value (eq_enable) >= 0.5f ? 1.0f : 0.3f);
        auto fill = curve;
        fill.lineTo (r.getRight(), zero);
        fill.lineTo (r.getX(), zero);
        fill.closeSubPath();
        g.setColour (colour.withMultipliedAlpha (0.14f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));

        auto text = getLocalBounds().removeFromBottom (kReadoutHeight - 2);
        g.setFont (font (12.0f));
        g.setColour (colours::dim);
        if (active < 0)
        {
            g.drawFittedText ("Drag a point. Scroll on a middle one to change its width.", text, juce::Justification::centred, 2);
            return;
        }
        const auto& b = bands[static_cast<size_t> (active)];
        g.drawText (b.name + (b.q < 0 ? juce::String() : "   Q " + formatValue (b.q, value (b.q))), text.removeFromTop (14), juce::Justification::centred);
        g.setColour (colours::text);
        const float db = value (b.gain);
        g.drawText (formatValue (b.freq, value (b.freq)) + "   " + (db > 0.0f ? "+" : "") + formatValue (b.gain, db), text, juce::Justification::centred);
    }

    //==============================================================================
    EqEditor::Point::Point (EqEditor& o, int b) : owner (o), band (b)
    {
        setTitle ("EQ " + juce::String (bands[static_cast<size_t> (b)].name).toLowerCase());
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setRepaintsOnMouseActivity (true);
    }

    juce::RangedAudioParameter& EqEditor::Point::param (int index) const { return *owner.processor.apvts.getParameter (def (index).id); }

    void EqEditor::Point::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat();
        const bool lit = isMouseOverOrDragging() || hasKeyboardFocus (true) || hovering;
        const bool on = owner.shown[0] >= 0.5f;
        g.setColour (colours::well);
        g.fillEllipse (r.reduced (3.0f));
        g.setColour (lit ? colours::text : colours::filter.withAlpha (on ? 1.0f : 0.5f));
        g.fillEllipse (r.reduced (5.0f));
        if (const auto source = owner.modulated[static_cast<size_t> (band)]; source != ModSource::None)
        {
            g.setColour (sourceColour (source));
            g.drawEllipse (r.reduced (2.5f), 1.5f);
        }
        else if (lit)
            g.drawEllipse (r.reduced (2.5f), 1.0f);
    }

    void EqEditor::Point::mouseEnter (const juce::MouseEvent&) { owner.setActive (band); }
    void EqEditor::Point::mouseExit (const juce::MouseEvent&) { if (! dragging) owner.setActive (-1); }
    void EqEditor::Point::focusGained (FocusChangeType) { owner.setActive (band); repaint(); }
    void EqEditor::Point::focusLost (FocusChangeType) { owner.setActive (-1); repaint(); }

    void EqEditor::Point::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }
        const auto& b = bands[static_cast<size_t> (band)];
        dragging = true;
        grabbed = { param (b.freq).getValue(), param (b.gain).getValue() };
        param (b.freq).beginChangeGesture();
        param (b.gain).beginChangeGesture();
        owner.setActive (band);
    }

    void EqEditor::Point::mouseDrag (const juce::MouseEvent& e)
    {
        if (! dragging)
            return;
        // Measured in the editor, because the point itself moves along
        const auto area = owner.plot().reduced (kPointSize * 0.5f);
        const auto moved = e.getEventRelativeTo (&owner).getOffsetFromDragStart().toFloat() * (e.mods.isShiftDown() ? 0.2f : 1.0f);
        const auto& b = bands[static_cast<size_t> (band)];
        param (b.freq).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, grabbed.x + moved.x / area.getWidth()));
        param (b.gain).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, grabbed.y - moved.y / area.getHeight()));
        owner.timerCallback();
    }

    void EqEditor::Point::mouseUp (const juce::MouseEvent&)
    {
        if (! std::exchange (dragging, false))
            return;
        const auto& b = bands[static_cast<size_t> (band)];
        param (b.freq).endChangeGesture();
        param (b.gain).endChangeGesture();
        if (! isMouseOver())
            owner.setActive (-1);
    }

    static void nudge (juce::RangedAudioParameter& p, float by)
    {
        p.beginChangeGesture();
        p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p.getValue() + by));
        p.endChangeGesture();
    }

    void EqEditor::Point::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        if (const int q = bands[static_cast<size_t> (band)].q; q >= 0)
            nudge (param (q), (w.isReversed ? -w.deltaY : w.deltaY) * 0.25f);
        owner.timerCallback();
    }

    bool EqEditor::Point::keyPressed (const juce::KeyPress& k)
    {
        const auto& b = bands[static_cast<size_t> (band)];
        if (k == juce::KeyPress::leftKey)       nudge (param (b.freq), -0.01f);
        else if (k == juce::KeyPress::rightKey) nudge (param (b.freq), 0.01f);
        else if (k == juce::KeyPress::downKey)  nudge (param (b.gain), -0.5f / (2.0f * def (b.gain).max));
        else if (k == juce::KeyPress::upKey)    nudge (param (b.gain), 0.5f / (2.0f * def (b.gain).max));
        else return false;
        owner.timerCallback();
        return true;
    }

    void EqEditor::Point::resetBand()
    {
        const auto& b = bands[static_cast<size_t> (band)];
        for (int i : { b.freq, b.gain, b.q })
            if (i >= 0)
                nudge (param (i), param (i).getDefaultValue() - param (i).getValue());
        owner.timerCallback();
    }

    bool EqEditor::Point::isInterestedInDragSource (const SourceDetails& d) { return parseModPayload (d.description) != ModSource::None; }

    void EqEditor::Point::itemDropped (const SourceDetails& d)
    {
        hovering = false;
        repaint();
        const auto& b = bands[static_cast<size_t> (band)];
        const auto source = parseModPayload (d.description);
        juce::PopupMenu menu;
        menu.addSectionHeader (sourceLabel (source) + " moves the " + juce::String (b.name).toLowerCase());
        const auto add = [&] (int index, const char* name)
        {
            menu.addItem (name, [safe = juce::Component::SafePointer<Point> (this), source, index]
            {
                if (safe != nullptr)
                    connectSource (safe->owner.processor, source, index, safe);
            });
        };
        add (b.freq, "Frequency");
        add (b.gain, "Gain");
        if (b.q >= 0)
            add (b.q, "Width");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void EqEditor::Point::showMenu()
    {
        const auto& b = bands[static_cast<size_t> (band)];
        juce::PopupMenu menu;
        menu.addSectionHeader (b.name);
        menu.addItem ("Reset to default", [safe = juce::Component::SafePointer<Point> (this)] { if (safe != nullptr) safe->resetBand(); });
        for (int i = 0; i < kMaxModSlots; ++i)
            if (const auto s = owner.processor.state.matrix.getSlot (i); s.isActive() && (s.dest == b.freq || s.dest == b.gain || s.dest == b.q))
            {
                const juce::String what = s.dest == b.freq ? "frequency" : s.dest == b.gain ? "gain" : "width";
                menu.addItem ("Remove " + sourceLabel (s.source) + " from " + what, [safe = juce::Component::SafePointer<Point> (this), i]
                {
                    if (safe != nullptr)
                        safe->owner.processor.state.matrix.setSlot (i, {});
                });
            }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }
}
