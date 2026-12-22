#include "ModDragOverlay.h"
#include "EqEditor.h"

namespace cortexia::ui
{
    static constexpr float kRotaryStart = juce::MathConstants<float>::pi * 1.25f;
    static constexpr int kCaptionHeight = 15;
    static constexpr float kRotaryEnd = juce::MathConstants<float>::pi * 2.75f;

    juce::var makeModPayload (ModSource s) { return "mod:" + juce::String (static_cast<int> (s)); }

    ModSource parseModPayload (const juce::var& v)
    {
        const auto text = v.toString();
        const int i = text.startsWith ("mod:") ? text.substring (4).getIntValue() : 0;
        return juce::isPositiveAndBelow (i, kNumModSources) ? static_cast<ModSource> (i) : ModSource::None;
    }

    void connectSource (CortexiaAudioProcessor& processor, ModSource source, int paramIndex, juce::Component* target)
    {
        const int slot = processor.state.matrix.findOrAllocate (source, paramIndex);
        if (slot < 0)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Modulation matrix is full")
                .withMessage ("All 32 slots are in use. Clear one in the Matrix tab, then try again.").withButton ("OK")
                .withAssociatedComponent (target), nullptr);
            return;
        }
        if (! processor.state.matrix.getSlot (slot).isActive())
        {
            // LFOs swing both ways around the knob by default; everything else pushes it up.
            const bool lfo = source >= ModSource::Lfo1 && source <= ModSource::Lfo4;
            processor.state.matrix.setSlot (slot, { source, lfo, static_cast<std::int16_t> (paramIndex), lfo ? 0.15f : 0.3f });
        }
    }

    //==============================================================================
    ModSourcePill::ModSourcePill (ModSource s, juce::String label)
        : source (s), text (label.isNotEmpty() ? label : sourceLabel (s))
    {
        setTooltip ("Drag onto a knob to modulate it with " + sourceLabel (s));
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTitle (sourceLabel (s));
    }

    void ModSourcePill::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto c = sourceColour (source);
        g.setColour (c.withAlpha (isMouseOverOrDragging() ? 0.38f : 0.2f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (lift (c, 0.25f));
        g.setFont (font (12.0f));
        g.drawFittedText (text, getLocalBounds(), juce::Justification::centred, 1);
    }

    void ModSourcePill::mouseDrag (const juce::MouseEvent& e)
    {
        auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this);
        if (container != nullptr && ! container->isDragAndDropActive() && e.getDistanceFromDragStart() > 3)
            container->startDragging (makeModPayload (source), this, juce::ScaledImage (createComponentSnapshot (getLocalBounds())));
    }

    //==============================================================================
    ModKnob::ModKnob (CortexiaAudioProcessor& p, int paramIndex, juce::String text, const juce::Colour& accent)
        : processor (p), index (paramIndex), label (std::move (text))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (kRotaryStart, kRotaryEnd, true);
        tint (slider, juce::Slider::rotarySliderFillColourId, accent);
        slider.setTitle (params::def (index).name);
        slider.setMouseDragSensitivity (180);
        slider.onContextMenu = [this] { showMenu(); };
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);
        addAndMakeVisible (dots);

        auto* param = processor.apvts.getParameter (params::def (index).id);
        attachment = std::make_unique<juce::SliderParameterAttachment> (*param, slider);
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        refreshConnections();
        startTimerHz (15);
    }

    ModKnob::~ModKnob() { stopTimer(); }

    void ModKnob::setLabel (const juce::String& text)
    {
        if (text != label)
        {
            label = text;
            slider.setTitle (label.isEmpty() ? juce::String (params::def (index).name) : params::def (index).name + (": " + label));
            repaint();
        }
    }

    void ModKnob::resized()
    {
        // Dial and caption stay together however tall the cell is.
        const int dial = std::min (getWidth(), getHeight() - kCaptionHeight);
        const auto r = getLocalBounds().withSizeKeepingCentre (dial, dial + kCaptionHeight).removeFromTop (dial);
        slider.setBounds (r);
        dots.setBounds (r);
    }

    bool ModKnob::showingValue() const { return slider.isMouseOverOrDragging() || slider.hasKeyboardFocus (true); }

    void ModKnob::paint (juce::Graphics& g)
    {
        const bool value = showingValue() || label.isEmpty();
        g.setFont (font (12.5f));
        g.setColour (value ? colours::text : colours::dim);
        g.drawFittedText (value ? params::formatValue (index, static_cast<float> (slider.getValue())) : label,
                          getLocalBounds().withTop (slider.getBottom()).withHeight (kCaptionHeight), juce::Justification::centred, 1, 0.8f);
    }

    void ModKnob::paintOverChildren (juce::Graphics& g)
    {
        if (connections.empty() && ! hovering)
            return;

        const auto area = slider.getBounds().toFloat();
        const float radius = std::min (area.getWidth(), area.getHeight()) * 0.5f - 1.5f;
        const auto c = area.getCentre();
        const float base = static_cast<float> (slider.valueToProportionOfLength (slider.getValue()));

        for (const auto& m : connections)
        {
            const float from = m.mod.bipolar ? base - m.mod.depth : base;
            const float lo = std::clamp (std::min (from, base + m.mod.depth), 0.0f, 1.0f);
            const float hi = std::clamp (std::max (from, base + m.mod.depth), 0.0f, 1.0f);
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, kRotaryStart + lo * (kRotaryEnd - kRotaryStart),
                               kRotaryStart + hi * (kRotaryEnd - kRotaryStart), true);
            g.setColour (sourceColour (m.mod.source).withAlpha (0.9f));
            g.strokePath (arc, juce::PathStrokeType (2.0f));
        }
        if (hovering)
        {
            g.setColour (colours::text);
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c), 2.0f);
        }
    }

    void ModKnob::refreshConnections()
    {
        std::vector<Connection> now;
        for (int i = 0; i < kMaxModSlots; ++i)
            if (const auto s = processor.state.matrix.getSlot (i); s.source != ModSource::None && s.dest == index)
                now.push_back ({ i, s });
        if (now != connections)
        {
            connections = std::move (now);
            repaint();
        }
    }

    void ModKnob::timerCallback()
    {
        refreshConnections();
        if (const bool v = showingValue(); v != wasShowingValue)
        {
            wasShowingValue = v;
            repaint();
        }
    }

    bool ModKnob::isInterestedInDragSource (const SourceDetails& d)
    {
        return acceptsModulation() && parseModPayload (d.description) != ModSource::None;
    }

    void ModKnob::itemDropped (const SourceDetails& d)
    {
        hovering = false;
        connectSource (processor, parseModPayload (d.description), index, this);
        refreshConnections();
        repaint();
    }

    void ModKnob::showMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (params::def (index).name);
        menu.addItem (1, "Reset to default");
        if (onRename)
            menu.addItem (2, "Rename...");
        for (size_t i = 0; i < connections.size(); ++i)
        {
            juce::PopupMenu sub;
            const int base = 100 + static_cast<int> (i) * 10;
            sub.addItem (base, "Swing both ways", true, connections[i].mod.bipolar);
            sub.addItem (base + 1, "Invert depth");
            sub.addItem (base + 2, "Remove");
            menu.addSubMenu (sourceLabel (connections[i].mod.source) + "  " + juce::String (juce::roundToInt (connections[i].mod.depth * 100.0f)) + "%", sub);
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
            [safe = juce::Component::SafePointer<ModKnob> (this), copy = connections] (int r)
            {
                if (safe == nullptr || r == 0)
                    return;
                if (r == 1)
                {
                    // A gesture of its own, so hosts and the undo history see it as an edit
                    auto* param = safe->processor.apvts.getParameter (params::def (safe->index).id);
                    param->beginChangeGesture();
                    param->setValueNotifyingHost (param->getDefaultValue());
                    param->endChangeGesture();
                    return;
                }
                if (r == 2)
                {
                    safe->onRename();
                    return;
                }
                auto c = copy[static_cast<size_t> ((r - 100) / 10)];
                switch ((r - 100) % 10)
                {
                    case 0: c.mod.bipolar = ! c.mod.bipolar; break;
                    case 1: c.mod.depth = -c.mod.depth; break;
                    default: c.mod = {}; break;
                }
                safe->processor.state.matrix.setSlot (c.slot, c.mod);
                safe->refreshConnections();
            });
    }

    //==============================================================================
    juce::Rectangle<float> ModKnob::DepthDots::dotBounds (int i) const
    {
        const float n = static_cast<float> (owner.connections.size());
        const float x = static_cast<float> (getWidth()) * 0.5f + (static_cast<float> (i) - (n - 1.0f) * 0.5f) * 10.0f;
        return juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x, static_cast<float> (getHeight()) - 6.0f });
    }

    int ModKnob::DepthDots::dotAt (int x, int y) const
    {
        for (int i = 0; i < static_cast<int> (owner.connections.size()); ++i)
            if (dotBounds (i).expanded (1.0f, 2.0f).contains (static_cast<float> (x), static_cast<float> (y)))
                return i;
        return -1;
    }

    void ModKnob::DepthDots::paint (juce::Graphics& g)
    {
        for (int i = 0; i < static_cast<int> (owner.connections.size()); ++i)
        {
            const auto r = dotBounds (i);
            g.setColour (colours::panel);
            g.fillEllipse (r);
            g.setColour (sourceColour (owner.connections[static_cast<size_t> (i)].mod.source));
            g.fillEllipse (r.reduced (1.2f));
        }
    }

    void ModKnob::DepthDots::mouseMove (const juce::MouseEvent& e)
    {
        if (const int i = dotAt (e.x, e.y); i >= 0)
        {
            const auto& m = owner.connections[static_cast<size_t> (i)].mod;
            setTooltip (sourceLabel (m.source) + ": " + juce::String (juce::roundToInt (m.depth * 100.0f)) + "%. Drag up or down to change it.");
        }
    }

    void ModKnob::DepthDots::mouseDown (const juce::MouseEvent& e)
    {
        dragging = e.mods.isPopupMenu() ? -1 : dotAt (e.x, e.y);
        if (dragging >= 0)
            startDepth = owner.connections[static_cast<size_t> (dragging)].mod.depth;
        else
            owner.showMenu();
    }

    void ModKnob::DepthDots::mouseDrag (const juce::MouseEvent& e)
    {
        if (! juce::isPositiveAndBelow (dragging, static_cast<int> (owner.connections.size())))
            return;
        auto& c = owner.connections[static_cast<size_t> (dragging)];
        c.mod.depth = std::clamp (startDepth - static_cast<float> (e.getDistanceFromDragStartY()) / 150.0f, -1.0f, 1.0f);
        owner.processor.state.matrix.setSlot (c.slot, c.mod);
        owner.repaint();
    }

    void ModKnob::DepthDots::mouseUp (const juce::MouseEvent&) { dragging = -1; }

    //==============================================================================
    ModDragOverlay::ModDragOverlay (juce::Component& r) : root (r)
    {
        setInterceptsMouseClicks (false, false);
        setVisible (false);
    }

    void ModDragOverlay::begin (ModSource s)
    {
        active = s;
        setVisible (s != ModSource::None);
        toFront (false);
        repaint();
    }

    void ModDragOverlay::end()
    {
        active = ModSource::None;
        setVisible (false);
    }

    static void visitTargets (juce::Component& c, const std::function<void (juce::Component&, juce::Rectangle<int> dial)>& fn)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible())
                continue;
            if (auto* knob = dynamic_cast<ModKnob*> (child))
            {
                if (knob->acceptsModulation())
                    fn (*knob, knob->getDialBounds());
            }
            else if (auto* point = dynamic_cast<EqEditor::Point*> (child))
                fn (*point, point->getLocalBounds());
            else
                visitTargets (*child, fn);
        }
    }

    void ModDragOverlay::paint (juce::Graphics& g)
    {
        g.setColour (sourceColour (active).withAlpha (0.75f));
        visitTargets (root, [&] (juce::Component& c, juce::Rectangle<int> dial)
        {
            const auto r = getLocalArea (&c, dial).toFloat();
            const float d = std::min (r.getWidth(), r.getHeight()) - 1.0f;
            g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (r.getCentre()), 1.5f);
        });
    }
}
