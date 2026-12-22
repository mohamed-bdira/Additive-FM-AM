#include "Panels.h"
#include "EqEditor.h"
#include "StepEditor.h"
#include "DSP/Engines/FactoryWavetables.h"

namespace cortexia::ui
{
    using namespace params;

    static juce::RangedAudioParameter& parameter (CortexiaAudioProcessor& p, int index) { return *p.apvts.getParameter (def (index).id); }
    static float value (CortexiaAudioProcessor& p, int index) { return p.apvts.getRawParameterValue (def (index).id)->load(); }

    //==============================================================================
    ParamChoice::ParamChoice (CortexiaAudioProcessor& p, int index)
    {
        const auto& d = def (index);
        if (d.kind == Kind::Choice)
            addItemList (juce::StringArray::fromTokens (d.choices, "|", {}), 1);
        else
            for (int v = static_cast<int> (d.min); v <= static_cast<int> (d.max); ++v)
                addItem (juce::String (v), v - static_cast<int> (d.min) + 1);
        setTitle (d.name);
        setTooltip (d.name);
        attachment = std::make_unique<juce::ComboBoxParameterAttachment> (parameter (p, index), *this);
    }

    ParamToggle::ParamToggle (CortexiaAudioProcessor& p, int index, const juce::String& label, const juce::Colour& c) : ToggleButton (label)
    {
        tint (*this, juce::ToggleButton::tickColourId, c);
        setTitle (def (index).name);
        attachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (p, index), *this);
    }

    //==============================================================================
    void Panel::paint (juce::Graphics& g)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
    }

    ModKnob& Panel::addKnob (int param, const juce::String& label, const juce::Colour& c)
    {
        auto* k = knobs.add (new ModKnob (processor, param, label, c));
        addAndMakeVisible (k);
        return *k;
    }

    void Panel::layoutRow (juce::Rectangle<int> r, std::initializer_list<juce::Component*> items)
    {
        const float w = static_cast<float> (r.getWidth()) / static_cast<float> (items.size());
        float x = static_cast<float> (r.getX());
        for (auto* c : items)
        {
            if (c != nullptr)
            {
                const auto cell = juce::Rectangle<float> (x, static_cast<float> (r.getY()), w, static_cast<float> (r.getHeight())).toNearestInt();
                c->setBounds (dynamic_cast<ModKnob*> (c) != nullptr ? cell : cell.withSizeKeepingCentre (cell.getWidth() - 6, 24));
            }
            x += w;
        }
    }

    //==============================================================================
    HeaderPanel::HeaderPanel (CortexiaAudioProcessor& p)
        : Panel (p), quality (p, oversampling), polyphony (p, params::polyphony), mpe (p, mpe_enable, "MPE", colours::midi),
          glide (addKnob (glide_time, "Glide", colours::filter)), bend (addKnob (bend_range, "Bend", colours::filter)),
          pan (addKnob (voice_pan, "Pan", colours::filter)), master (addKnob (master_gain, "Master", colours::filter))
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &previous, &next, &name, &save, &random, &undo, &redo, &slotA, &slotB, &copy, &panic, &quality, &polyphony, &mpe, &themes })
            addAndMakeVisible (c);
        previous.setTitle ("Previous preset");
        next.setTitle ("Next preset");
        previous.onClick = [this] { processor.history.perform ("Previous preset", [this] { processor.presets.loadNext (-1); }); };
        next.onClick = [this] { processor.history.perform ("Next preset", [this] { processor.presets.loadNext (1); }); };
        name.onClick = [this] { if (onBrowse) onBrowse(); };
        name.setTooltip ("Browse presets");
        tint (name, juce::TextButton::buttonColourId, colours::well);
        save.onClick = [this] { showSaveDialog(); };
        random.setTooltip ("Make a new sound, keeping the sections you choose");
        random.onClick = [this]
        {
            auto* editor = getEditor();
            juce::CallOutBox::launchAsynchronously (std::make_unique<RandomizePanel> (processor), editor->getLocalArea (&random, random.getLocalBounds()), editor);
        };
        themes.setTooltip ("Theme");
        themes.onClick = [this]
        {
            auto* editor = getEditor();
            juce::CallOutBox::launchAsynchronously (std::make_unique<ThemePanel> ([safe = juce::Component::SafePointer<HeaderPanel> (this)] (int i) { if (safe != nullptr && safe->onTheme) safe->onTheme (i); }),
                                                    editor->getLocalArea (&themes, themes.getLocalBounds()), editor);
        };
        undo.onClick = [this] { processor.history.undo(); timerCallback(); };
        redo.onClick = [this] { processor.history.redo(); timerCallback(); };
        for (auto* b : { &slotA, &slotB })
        {
            b->setRadioGroupId (4);
            b->setClickingTogglesState (true);
            b->setTooltip ("Compare two versions of this patch. Each keeps its own undo history.");
        }
        slotA.setConnectedEdges (juce::Button::ConnectedOnRight);
        slotB.setConnectedEdges (juce::Button::ConnectedOnLeft);
        slotA.onClick = [this] { processor.history.selectCompareSlot (0); timerCallback(); };
        slotB.onClick = [this] { processor.history.selectCompareSlot (1); timerCallback(); };
        copy.onClick = [this] { processor.history.copyToOtherSlot(); };
        panic.onClick = [this] { processor.panic(); };
        panic.setTooltip ("Silence every voice now");
        quality.setTooltip ("Engine B oversampling: higher is cleaner and uses more CPU");
        polyphony.setTooltip ("Maximum voices. 1 plays legato.");
        mpe.setTooltip ("Per-note pitch bend and pressure from an MPE controller");
        timerCallback();
        startTimerHz (10);
    }

    juce::Component* HeaderPanel::getEditor()
    {
        for (auto* c = getParentComponent(); c != nullptr; c = c->getParentComponent())
            if (dynamic_cast<juce::AudioProcessorEditor*> (c) != nullptr)
                return c;
        return getTopLevelComponent();
    }

    void HeaderPanel::timerCallback()
    {
        if (const auto n = processor.presets.getCurrentName(); n != name.getButtonText())
            name.setButtonText (n);

        const auto& h = processor.history;
        undo.setEnabled (h.canUndo());
        redo.setEnabled (h.canRedo());
        undo.setTooltip (h.canUndo() ? "Undo: " + h.getUndoName() : juce::String ("Nothing to undo"));
        redo.setTooltip (h.canRedo() ? "Redo: " + h.getRedoName() : juce::String ("Nothing to redo"));
        const bool a = h.getCompareSlot() == 0;
        (a ? slotA : slotB).setToggleState (true, juce::dontSendNotification);
        copy.setButtonText (juce::String (juce::CharPointer_UTF8 (a ? "A \xe2\x86\x92 B" : "B \xe2\x86\x92 A")));
        copy.setTooltip (a ? "Copy this version over B" : "Copy this version over A");
    }

    RandomizePanel::RandomizePanel (CortexiaAudioProcessor& p) : processor (p)
    {
        tint (go, juce::TextButton::buttonColourId, colours::filter);
        tint (go, juce::TextButton::textColourOffId, colours::well);
        go.onClick = [this]
        {
            processor.history.perform ("Randomize", [this] { processor.randomizer.apply (processor.apvts, processor.state, juce::Random::getSystemRandom()); });
        };
        addAndMakeVisible (go);

        amount.setSliderStyle (juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        amount.setRange (0.05, 1.0);
        amount.setValue (processor.randomizer.amount, juce::dontSendNotification);
        amount.setDoubleClickReturnValue (true, 1.0);
        amount.setTitle ("How much to change");
        amount.onValueChange = [this] { processor.randomizer.amount = static_cast<float> (amount.getValue()); repaint(); };
        addAndMakeVisible (amount);

        for (size_t s = 0; s < Randomizer::kSectionNames.size(); ++s)
        {
            auto* b = keep.add (new juce::ToggleButton (Randomizer::kSectionNames[s]));
            b->getProperties().set ("padlock", true);
            b->setToggleState (processor.randomizer.locked[s], juce::dontSendNotification);
            b->onClick = [this, b, s] { processor.randomizer.locked[s] = b->getToggleState(); };
            addAndMakeVisible (b);
        }
        setSize (220, 346);
    }

    void RandomizePanel::paint (juce::Graphics& g)
    {
        g.setFont (font (13.0f));
        g.setColour (colours::dim);
        g.drawText ("Change", 12, 48, 60, 18, juce::Justification::centredLeft);
        g.drawText (juce::String (juce::roundToInt (amount.getValue() * 100.0)) + "%", getWidth() - 62, 48, 50, 18, juce::Justification::centredRight);
        g.drawText ("Keep as it is", 12, 98, 140, 18, juce::Justification::centredLeft);
    }

    void RandomizePanel::resized()
    {
        go.setBounds (12, 10, getWidth() - 24, 30);
        amount.setBounds (8, 66, getWidth() - 16, 24);
        for (int i = 0; i < keep.size(); ++i)
            keep[i]->setBounds (10, 120 + i * 28, getWidth() - 20, 26);
    }

    void ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
    {
        g.setColour (lift (colours::raised, down ? 0.14f : over && isEnabled() ? 0.07f : 0.0f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);

        // Three quarters of a turn with the arrowhead at the open end, mirrored for redo
        const auto c = getLocalBounds().toFloat().getCentre();
        juce::Path arc, head;
        arc.addCentredArc (c.x, c.y + 1.0f, 5.5f, 5.5f, 0.0f, -juce::MathConstants<float>::halfPi * 0.75f, juce::MathConstants<float>::pi * 0.95f, true);
        head.addTriangle (c.x - 8.5f, c.y - 1.0f, c.x - 7.0f, c.y - 7.5f, c.x - 1.5f, c.y - 3.5f);
        const auto mirror = back ? juce::AffineTransform() : juce::AffineTransform::scale (-1.0f, 1.0f, c.x, c.y);
        g.setColour (colours::text.withAlpha (isEnabled() ? 1.0f : 0.3f));
        g.strokePath (arc, juce::PathStrokeType (1.8f), mirror);
        g.fillPath (head, mirror);
    }

    // Two sine waves, one the other upside down: the mark, and what the theme slides show
    static void paintWaves (juce::Graphics& g, juce::Rectangle<float> r, float thickness, juce::Colour engineA, juce::Colour engineB)
    {
        for (const float sign : { 1.0f, -1.0f })
        {
            juce::Path p;
            for (int i = 0; i <= 40; ++i)
            {
                const float t = static_cast<float> (i) / 40.0f;
                const juce::Point<float> at { r.getX() + t * r.getWidth(), r.getCentreY() + sign * r.getHeight() * 0.5f * std::sin (t * juce::MathConstants<float>::twoPi) };
                i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
            }
            g.setColour (sign > 0.0f ? engineB : engineA);
            g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void ThemeButton::paintButton (juce::Graphics& g, bool over, bool down)
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (lift (colours::raised, down ? 0.14f : over ? 0.07f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        const auto disc = r.withSizeKeepingCentre (14.0f, 14.0f);
        constexpr float pi = juce::MathConstants<float>::pi, tilt = 0.6f;
        for (const bool a : { true, false })
        {
            juce::Path half;
            half.addPieSegment (disc, a ? tilt + pi : tilt, a ? tilt + pi * 2.0f : tilt + pi, 0.0f);
            g.setColour (a ? colours::engineA : colours::engineB);
            g.fillPath (half);
        }
        if (hasKeyboardFocus (true))
        {
            g.setColour (colours::text);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }
    }

    ThemeSlide::ThemeSlide (int index) : Button (theme::all()[static_cast<size_t> (index)].name), theme (theme::all()[static_cast<size_t> (index)])
    {
        setClickingTogglesState (true);
        setRadioGroupId (6);
        setTitle (juce::String (theme.name) + ". " + theme.description);
    }

    void ThemeSlide::paintButton (juce::Graphics& g, bool over, bool)
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (theme.get (Role::Panel));
        g.fillRoundedRectangle (r, 5.0f);

        const auto window = r.reduced (7.0f).withWidth (76.0f);
        g.setColour (theme.get (Role::Well));
        g.fillRoundedRectangle (window, 3.0f);
        paintWaves (g, window.reduced (10.0f, 11.0f), 2.4f, theme.get (Role::EngineA), theme.get (Role::EngineB));

        const auto label = getLocalBounds().withTrimmedLeft (98).withTrimmedRight (10);
        g.setColour (theme.get (Role::Text));
        g.setFont (font (16.0f, true));
        g.drawText (theme.name, label.withHeight (28).translated (0, 5), juce::Justification::centredLeft);
        g.setColour (theme.get (Role::Dim));
        g.setFont (font (13.0f));
        g.drawText (theme.description, label.withHeight (18).translated (0, 29), juce::Justification::centredLeft);

        // The other colours a patch uses: shared, envelopes, LFOs, macros, MIDI
        float x = r.getRight() - 14.0f;
        for (const auto role : { Role::Midi, Role::Macro, Role::Lfo, Role::Envelope, Role::Filter })
        {
            g.setColour (theme.get (role));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, 19.0f }));
            x -= 11.0f;
        }

        // Drawn in the live palette, against the panel behind
        if (getToggleState() || over || hasKeyboardFocus (true))
        {
            g.setColour (getToggleState() ? colours::filter : colours::dim.withAlpha (0.7f));
            g.drawRoundedRectangle (r, 5.0f, getToggleState() ? 2.5f : 1.2f);
        }
    }

    ThemePanel::ThemePanel (std::function<void (int)> onPick)
    {
        setTitle ("Theme");
        for (int i = 0; i < static_cast<int> (theme::all().size()); ++i)
        {
            auto* s = slides.add (new ThemeSlide (i));
            s->setToggleState (i == theme::current(), juce::dontSendNotification);
            s->onClick = [this, i, onPick]
            {
                onPick (i);
                theme::refresh (*(getParentComponent() != nullptr ? getParentComponent() : this));
            };
            addAndMakeVisible (s);
        }
        setWantsKeyboardFocus (true);
        setSize (356, 12 + slides.size() * 62);
    }

    void ThemePanel::resized()
    {
        for (int i = 0; i < slides.size(); ++i)
            slides[i]->setBounds (8, 8 + i * 62, getWidth() - 16, 58);
    }

    bool ThemePanel::keyPressed (const juce::KeyPress& k)
    {
        const int step = k.isKeyCode (juce::KeyPress::downKey) ? 1 : k.isKeyCode (juce::KeyPress::upKey) ? -1 : 0;
        if (step == 0)
            return false;
        auto* next = slides[juce::jlimit (0, slides.size() - 1, theme::current() + step)];
        next->setToggleState (true, juce::dontSendNotification);
        next->onClick();
        if (next->isShowing())
            next->grabKeyboardFocus();
        return true;
    }

    void HeaderPanel::setReadout (int v, float c)
    {
        if (v != voices || std::abs (c - cpu) >= 0.5f)
        {
            voices = v;
            cpu = c;
            repaint();
        }
    }

    void HeaderPanel::showSaveDialog()
    {
        auto* dialog = new juce::AlertWindow ("Save preset", "Saving under an existing name replaces that preset.", juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", processor.presets.getCurrentName(), "Name");
        dialog->addTextEditor ("tags", {}, "Tags, separated by commas (optional)");
        dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        dialog->enterModalState (true, juce::ModalCallbackFunction::create (
            [safe = juce::Component::SafePointer<HeaderPanel> (this), dialog] (int r)
            {
                if (r != 1 || safe == nullptr)
                    return;
                if (const auto result = safe->processor.presets.saveUserPreset (dialog->getTextEditorContents ("name"), dialog->getTextEditorContents ("tags")); result.failed())
                    showError (safe, "Preset not saved", result.getErrorMessage());
            }), true);
    }

    void HeaderPanel::paint (juce::Graphics& g)
    {
        paintWaves (g, { 16.0f, 18.0f, 34.0f, 20.0f }, 3.0f, colours::engineA, colours::engineB);
        g.setColour (colours::text);
        g.setFont (font (27.0f, true));
        g.drawText ("Cortexia", 60, 0, 120, getHeight(), juce::Justification::centredLeft);

        g.setFont (font (12.5f));
        g.setColour (colours::dim);
        g.drawText ("Active", 700, 11, 44, 16, juce::Justification::centredLeft);
        g.drawText ("CPU", 700, 29, 44, 16, juce::Justification::centredLeft);
        g.drawText ("Voices", 794, 4, 54, 15, juce::Justification::centred);
        g.drawText ("Quality", 852, 4, 54, 15, juce::Justification::centred);
        g.setColour (colours::text);
        g.drawText (juce::String (voices), 738, 11, 44, 16, juce::Justification::centredRight);
        g.setColour (cpu > 80.0f ? colours::engineB : colours::text);
        g.drawText (juce::String (juce::roundToInt (cpu)) + "%", 738, 29, 44, 16, juce::Justification::centredRight);
    }

    void HeaderPanel::resized()
    {
        const int y = 15, h = 26;
        previous.setBounds (190, y, 24, h);
        name.setBounds (217, y, 146, h);
        next.setBounds (366, y, 24, h);
        save.setBounds (396, y, 40, h);
        random.setBounds (439, y, 52, h);
        undo.setBounds (500, y, 24, h);
        redo.setBounds (527, y, 24, h);
        slotA.setBounds (560, y, 24, h);
        slotB.setBounds (584, y, 24, h);
        copy.setBounds (611, y, 40, h);
        panic.setBounds (654, y, 42, h);
        polyphony.setBounds (794, 21, 54, 24);
        quality.setBounds (852, 21, 54, 24);
        mpe.setBounds (914, y, 62, h);
        themes.setBounds (984, y, 26, h);
        auto r = getLocalBounds().removeFromRight (266).withTrimmedRight (8).withTrimmedTop (2);
        layoutRow (r, { &glide, &bend, &pan, &master });
    }

    //==============================================================================
    EngineAPanel::EngineAPanel (CortexiaAudioProcessor& p) : Panel (p), power (p, engA_enable, "Additive", colours::engineA), editor (p)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &harmonics, &morph, &curve, &shapes, &editor })
            addAndMakeVisible (c);
        for (auto* b : { &harmonics, &morph, &curve })
        {
            b->setRadioGroupId (1);
            b->setClickingTogglesState (true);
            tint (*b, juce::TextButton::buttonOnColourId, colours::engineA);
        }
        harmonics.setConnectedEdges (juce::Button::ConnectedOnRight);
        morph.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        morph.onClick = [this] { editor.setView (PartialEditor::View::MorphTarget); };
        curve.setConnectedEdges (juce::Button::ConnectedOnLeft);
        harmonics.setToggleState (true, juce::dontSendNotification);
        harmonics.onClick = [this] { editor.setView (PartialEditor::View::Harmonics); };
        curve.onClick = [this] { editor.setView (PartialEditor::View::FilterCurve); };
        shapes.onClick = [this] { showShapeMenu(); };
        shapes.setTooltip ("Fill the partials with a starting shape");

        const auto& c = colours::engineA;
        addKnob (engA_level, "Level", c);
        addKnob (engA_octave, "Octave", c);
        addKnob (engA_semi, "Semi", c);
        addKnob (engA_fine, "Fine", c);
        addKnob (engA_partials, "Partials", c);
        addKnob (engA_odd_even, "Odd / even", c);
        addKnob (engA_prism, "Prism", c);
        addKnob (engA_blur, "Blur", c);
        addKnob (engA_unison_v, "Unison", c);
        addKnob (engA_unison_det, "Detune", c);
        addKnob (engA_unison_wid, "Width", c);
        addKnob (engA_morph, "Morph", c);
    }

    void EngineAPanel::showShapeMenu()
    {
        juce::PopupMenu menu;
        const juce::StringArray names { "Sine", "Triangle", "Sawtooth", "Square", "Bright (1/sqrt k)", "Every third", "Octaves", "Random" };
        for (int i = 0; i < names.size(); ++i)
            menu.addItem (i + 1, names[i]);
        menu.addSeparator();
        menu.addItem (100, "From an audio file...");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (shapes),
            [safe = juce::Component::SafePointer<EngineAPanel> (this)] (int r)
            {
                if (safe == nullptr || r == 0)
                    return;
                if (r == 100)
                {
                    safe->editor.chooseAudio();
                    return;
                }
                auto& random = juce::Random::getSystemRandom();
                safe->editor.setShape ([r, &random] (int k)
                {
                    const float f = static_cast<float> (k);
                    switch (r)
                    {
                        case 1: return k == 1 ? 1.0f : 0.0f;
                        case 2: return k % 2 == 1 ? 1.0f / (f * f) : 0.0f;
                        case 3: return 1.0f / f;
                        case 4: return k % 2 == 1 ? 1.0f / f : 0.0f;
                        case 5: return 1.0f / std::sqrt (f);
                        case 6: return k % 3 == 1 ? 1.0f / f : 0.0f;
                        case 7: return juce::isPowerOfTwo (k) ? 1.0f / std::sqrt (f) : 0.0f;
                        default: return random.nextFloat() / f;
                    }
                });
            });
    }

    void EngineAPanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto top = r.removeFromTop (24);
        power.setBounds (top.removeFromLeft (110));
        shapes.setBounds (top.removeFromRight (64));
        top.removeFromRight (10);
        curve.setBounds (top.removeFromRight (80));
        morph.setBounds (top.removeFromRight (70));
        harmonics.setBounds (top.removeFromRight (76));
        r.removeFromTop (6);
        editor.setBounds (r.removeFromTop (146));
        r.removeFromTop (4);
        auto row = r.removeFromTop (r.getHeight() / 2);
        layoutRow (row, { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4], knobs[11] });
        layoutRow (r, { knobs[5], knobs[6], knobs[7], knobs[8], knobs[9], knobs[10] });
    }

    //==============================================================================
    HubPanel::HubPanel (CortexiaAudioProcessor& p)
        : Panel (p), visualizer (p), mixMode (p, mix_mode), capture (juce::CharPointer_UTF8 ("Capture B \xe2\x86\x92 A"))
    {
        addAndMakeVisible (visualizer);
        addAndMakeVisible (mixMode);
        addAndMakeVisible (capture);
        capture.setTooltip ("Analyse Engine B's current sound and load its harmonics into Engine A");
        capture.onClick = [this] { processor.history.perform ("Capture B to A", [this] { processor.captureEngineB(); }); };
        const auto arrow = juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 "));
        addKnob (xmod_a_to_b_pm, "A" + arrow + "B phase", colours::engineB);
        addKnob (xmod_a_to_b_am, "A" + arrow + "B amp", colours::engineB);
        addKnob (xmod_b_to_a_am, "B" + arrow + "A amp", colours::engineA);
        addKnob (split_freq, "Split at", colours::filter);
    }

    void HubPanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto buttons = r.removeFromBottom (26);
        mixMode.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 4));
        capture.setBounds (buttons.withTrimmedLeft (8));
        r.removeFromBottom (4);
        layoutRow (r.removeFromBottom (74), { knobs[0], knobs[1], knobs[2], knobs[3] });
        r.removeFromBottom (4);
        visualizer.setBounds (r);
    }

    //==============================================================================
    WavetableView::WavetableView (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("Wavetable frames");
        timerCallback();
        startTimerHz (20);
    }

    void WavetableView::timerCallback()
    {
        const int revision = processor.state.revision.load();
        const float position = value (processor, engB_wt_pos);
        if (revision == shownRevision && juce::exactlyEqual (position, shownPosition))
            return;
        shownPosition = position;
        if (revision != shownRevision)
        {
            shownRevision = revision;
            const auto data = processor.state.getWavetableFrames();
            const int total = static_cast<int> (data.size()) / kWavetableSize, shown = std::min (total, 28);
            frames.assign (static_cast<size_t> (shown), std::vector<float> (96));
            for (int f = 0; f < shown; ++f)
            {
                const int source = shown > 1 ? f * (total - 1) / (shown - 1) : 0;
                for (int i = 0; i < 96; ++i)
                    frames[static_cast<size_t> (f)][static_cast<size_t> (i)] = data[static_cast<size_t> (source * kWavetableSize + i * (kWavetableSize - 1) / 95)];
            }
        }
        repaint();
    }

    void WavetableView::paint (juce::Graphics& g)
    {
        g.setColour (colours::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        if (frames.empty())
            return;

        const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
        const int n = static_cast<int> (frames.size());
        const auto trace = [&] (float position)
        {
            // position 0 is at the front, 1 at the back
            const float x = position * static_cast<float> (n - 1);
            const int a = std::min (static_cast<int> (x), n - 1), b = std::min (a + 1, n - 1);
            const float left = w * (0.05f + 0.22f * position), baseline = h * (0.74f - 0.46f * position);
            juce::Path p;
            for (size_t i = 0; i < 96; ++i)
            {
                const float v = math::lerp (frames[static_cast<size_t> (a)][i], frames[static_cast<size_t> (b)][i], x - static_cast<float> (a));
                const juce::Point<float> at { left + w * 0.68f * static_cast<float> (i) / 95.0f, baseline - v * h * 0.18f };
                i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
            }
            return p;
        };

        for (int f = n - 1; f >= 0; --f)
        {
            const float position = n > 1 ? static_cast<float> (f) / static_cast<float> (n - 1) : 0.0f;
            g.setColour (colours::engineB.withAlpha (0.42f - 0.26f * position));
            g.strokePath (trace (position), juce::PathStrokeType (1.0f));
        }
        const auto current = trace (shownPosition);
        g.setColour (colours::engineB.withAlpha (0.25f));
        g.strokePath (current, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved));
        g.setColour (lift (colours::engineB, 0.65f));
        g.strokePath (current, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    }

    //==============================================================================
    EngineBPanel::EngineBPanel (CortexiaAudioProcessor& p)
        : Panel (p), power (p, engB_enable, "Wavetable", colours::engineB), view (p), warpMode (p, engB_warp_mode)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &tables, &edit, &view, &warpMode })
            addAndMakeVisible (c);

        edit.setTooltip ("Draw this wavetable");
        edit.onClick = [this] { if (onEdit) onEdit(); };
        refreshTables();
        tables.setTitle ("Wavetable");
        tables.onChange = [this]
        {
            const int id = tables.getSelectedId();
            if (id == kLoad)
                chooseFile();
            else if (id >= kFirstFile)
                loadFile (files[id - kFirstFile]);
            else if (id > 0)
                processor.state.loadFactoryWavetable (id - 1);
            shownName = {};
            timerCallback();
        };

        const auto& c = colours::engineB;
        addKnob (engB_level, "Level", c);
        addKnob (engB_octave, "Octave", c);
        addKnob (engB_semi, "Semi", c);
        addKnob (engB_fine, "Fine", c);
        addKnob (engB_wt_pos, "Position", c);
        addKnob (engB_warp_amt, "Warp", c);
        addKnob (engB_unison_v, "Unison", c);
        addKnob (engB_unison_det, "Detune", c);
        addKnob (engB_unison_wid, "Width", c);
        timerCallback();
        startTimerHz (5);
    }

    void EngineBPanel::refreshTables()
    {
        tables.clear (juce::dontSendNotification);
        tables.addItemList (wavetables::getFactoryNames(), 1);
        files = processor.presets.getWavetableFolder().findChildFiles (juce::File::findFiles, false, "*.wav");
        files.sort();
        if (! files.isEmpty())
            tables.addSectionHeading ("Yours");
        for (int i = 0; i < std::min (files.size(), kLoad - kFirstFile); ++i)
            tables.addItem (files[i].getFileNameWithoutExtension(), kFirstFile + i);
        tables.addSeparator();
        tables.addItem ("Load audio file...", kLoad);
        shownName = {};
    }

    void EngineBPanel::loadFile (const juce::File& file)
    {
        if (const auto r = processor.state.loadWavetableFile (file); r.failed())
            showError (this, "Wavetable not loaded", r.getErrorMessage());
    }

    void EngineBPanel::timerCallback()
    {
        if (const auto n = processor.state.getWavetableName(); n != shownName)
        {
            shownName = n;
            const int factory = wavetables::indexOf (n);
            if (factory >= 0)
                tables.setSelectedId (factory + 1, juce::dontSendNotification);
            else
            {
                tables.setSelectedId (0, juce::dontSendNotification);
                tables.setText (n, juce::dontSendNotification);
            }
        }
    }

    void EngineBPanel::chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a wavetable (2048 samples per frame), a single cycle or a recorded note", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<EngineBPanel> (this)] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile())
                    safe->loadFile (fc.getResult());
            });
    }

    void EngineBPanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto top = r.removeFromTop (24);
        power.setBounds (top.removeFromLeft (120));
        tables.setBounds (top.removeFromRight (190));
        top.removeFromRight (6);
        edit.setBounds (top.removeFromRight (48));
        r.removeFromTop (6);
        view.setBounds (r.removeFromTop (146));
        r.removeFromTop (4);
        auto row = r.removeFromTop (r.getHeight() / 2);
        layoutRow (row, { knobs[0], knobs[1], knobs[2], knobs[3], knobs[4] });
        layoutRow (r, { &warpMode, knobs[5], knobs[6], knobs[7], knobs[8] });
    }

    //==============================================================================
    FilterCurve::FilterCurve (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("Filter 1 response");
        refresh();
        startTimerHz (30);
    }

    void FilterCurve::refresh()
    {
        const std::array<float, 4> now { value (processor, flt1_type), value (processor, flt1_cutoff), value (processor, flt1_res), value (processor, flt1_enable) };
        if (now != shown)
        {
            shown = now;
            repaint();
        }
    }

    void FilterCurve::paint (juce::Graphics& g)
    {
        g.setColour (colours::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
        const FilterSettings settings { juce::roundToInt (shown[0]), shown[1], shown[2], 0.0f };
        const bool comb = settings.type == VoiceFilter::Comb || settings.type == VoiceFilter::CombOdd;

        // A comb has more peaks than there are pixels at the top, so each point shows the highest one near it.
        const int looks = comb ? 24 : 1;
        juce::Path p;
        for (float x = 0.0f; x <= w; x += 1.5f)
        {
            double gain = 0.0;
            for (int i = 0; i < looks; ++i)
                gain = std::max (gain, VoiceFilter::magnitude (settings, 20.0 * std::pow (1000.0, static_cast<double> ((x + 1.5f * static_cast<float> (i) / static_cast<float> (looks)) / w))));
            const float db = static_cast<float> (20.0 * std::log10 (gain + 1.0e-6));
            const float y = juce::jmap (std::clamp (db, -42.0f, 30.0f), -42.0f, 30.0f, h, 2.0f);
            x <= 0.0f ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        const auto c = colours::filter.withAlpha (shown[3] >= 0.5f ? 1.0f : 0.3f);
        auto fill = p;
        fill.lineTo (w, h);
        fill.lineTo (0.0f, h);
        fill.closeSubPath();
        g.setColour (c.withMultipliedAlpha (0.14f));
        g.fillPath (fill);
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f, comb ? juce::PathStrokeType::beveled : juce::PathStrokeType::curved));

        if (settings.type == VoiceFilter::Formant)
        {
            const float now = FormantFilter::vowel (settings.cutoff);
            g.setFont (font (13.0f, true));
            for (int v = 0; v < FormantFilter::kVowels; ++v)
            {
                const float near = std::max (0.0f, 1.0f - std::abs (now - static_cast<float> (v)));
                g.setColour (colours::dim.interpolatedWith (colours::filter, near).withMultipliedAlpha (0.6f + 0.4f * near));
                g.drawText (FormantFilter::kNames[static_cast<size_t> (v)], juce::Rectangle<float> (w * static_cast<float> (v) / FormantFilter::kVowels, 4.0f, w / FormantFilter::kVowels, 14.0f), juce::Justification::centred);
            }
        }
    }

    SourcePanel::SourcePanel (CortexiaAudioProcessor& p)
        : Panel (p), shape (p, sub_shape), octave (p, sub_octave), direct (p, sub_direct, "Skip filters", colours::filter)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &shape, &octave, &direct })
            addAndMakeVisible (c);
        direct.setTooltip ("Sends the sub past the filter and the resonator, so it stays solid while they move.");
        addKnob (sub_level, "Sub", colours::filter);
        addKnob (noise_level, "Noise", colours::filter);
        addKnob (noise_color, "Color", colours::filter);
    }

    void SourcePanel::paint (juce::Graphics& g)
    {
        Panel::paint (g);
        g.setColour (colours::text);
        g.setFont (font (14.0f, true));
        g.drawText ("Sub and noise", 12, 8, 120, 24, juce::Justification::centredLeft);
    }

    void SourcePanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto left = r.removeFromLeft (112);
        left.removeFromTop (28);
        shape.setBounds (left.removeFromTop (24));
        left.removeFromTop (6);
        octave.setBounds (left.removeFromTop (24));
        left.removeFromTop (6);
        direct.setBounds (left.removeFromTop (24));
        r.removeFromLeft (6);
        layoutRow (r.withSizeKeepingCentre (r.getWidth(), 86), { knobs[0], knobs[1], knobs[2] });
    }

    //==============================================================================
    FilterPanel::FilterPanel (CortexiaAudioProcessor& p)
        : Panel (p), power1 (p, flt1_enable, "Filter", colours::filter), power2 (p, flt2_enable, "Color resonator", colours::filter),
          type (p, flt1_type), scale (p, flt2_scale), routing (p, flt_routing), response (p)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &power1, &power2, &type, &scale, &routing, &response })
            addAndMakeVisible (c);
        scale.setTooltip ("Used when one note is held. Two or more notes tune the resonator to that chord.");
        routing.setTooltip ("Serial: filter into resonator. Parallel: Mix crossfades between them.");
        addKnob (flt1_cutoff, "Cutoff", colours::filter);
        addKnob (flt1_res, "Resonance", colours::filter);
        addKnob (flt1_drive, "Drive", colours::filter);
        addKnob (flt1_keytrack, "Keytrack", colours::filter);
        addKnob (flt2_q, "Q", colours::filter);
        addKnob (flt2_mix, "Mix", colours::filter);
        type.setTooltip ("Ladder: low-pass that thickens when driven. Comb: rings like a string. Comb odd: rings hollow, like a pipe. "
                         "Both play in tune with Pitch at 261.6 Hz and Keytrack at 1. Formant: sings vowels.");
        typeWatch = std::make_unique<juce::ParameterAttachment> (parameter (p, flt1_type), [this] (float v) { showType (juce::roundToInt (v)); });
        typeWatch->sendInitialUpdate();
    }

    // The first knob is named after what it does to the chosen filter.
    void FilterPanel::showType (int t)
    {
        const bool comb = t == VoiceFilter::Comb || t == VoiceFilter::CombOdd;
        knobs[0]->setLabel (comb ? "Pitch" : t == VoiceFilter::Formant ? "Vowel" : "Cutoff");
    }

    void FilterPanel::paint (juce::Graphics& g)
    {
        Panel::paint (g);
        g.setColour (colours::dim);
        g.setFont (font (12.5f));
        g.drawText ("Routing", routing.getBounds().translated (0, -20).withHeight (16), juce::Justification::centred);
    }

    void FilterPanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto left = r.removeFromLeft (572), right = r.removeFromRight (266);

        auto head = left.removeFromLeft (110);
        power1.setBounds (head.removeFromTop (24));
        head.removeFromTop (12);
        type.setBounds (head.removeFromTop (24).withTrimmedRight (8));
        response.setBounds (left.removeFromLeft (184).reduced (0, 2));
        left.removeFromLeft (8);
        layoutRow (left.withSizeKeepingCentre (left.getWidth(), 92), { knobs[0], knobs[1], knobs[2], knobs[3] });

        routing.setBounds (r.withSizeKeepingCentre (96, 24).translated (0, 6));

        auto head2 = right.removeFromLeft (126);
        power2.setBounds (head2.removeFromTop (24));
        head2.removeFromTop (12);
        scale.setBounds (head2.removeFromTop (24).withTrimmedRight (8));
        layoutRow (right.withSizeKeepingCentre (right.getWidth(), 92), { knobs[4], knobs[5] });
    }

    //==============================================================================
    MacroPanel::MacroPanel (CortexiaAudioProcessor& p) : Panel (p)
    {
        for (int m = 0; m < kNumMacros; ++m)
        {
            addKnob (macro_1 + m, {}, colours::macro).onRename = [this, m] { rename (m); };
            addAndMakeVisible (pills.add (new ModSourcePill (static_cast<ModSource> (static_cast<int> (ModSource::Macro1) + m))));
        }
        timerCallback();
        startTimerHz (10);
    }

    void MacroPanel::timerCallback()
    {
        for (int m = 0; m < kNumMacros; ++m)
            knobs[m]->setLabel (processor.state.getMacroName (m));
    }

    void MacroPanel::rename (int m)
    {
        auto* dialog = new juce::AlertWindow ("Name macro " + juce::String (m + 1), "Say what turning it up does. The name is saved with the preset.",
                                              juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", processor.state.getMacroName (m), "Name");
        dialog->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        dialog->enterModalState (true, juce::ModalCallbackFunction::create (
            [safe = juce::Component::SafePointer<MacroPanel> (this), dialog, m] (int r)
            {
                if (r == 1 && safe != nullptr)
                {
                    safe->processor.state.setMacroName (m, dialog->getTextEditorContents ("name"));
                    safe->timerCallback();
                }
            }), true);
    }

    void MacroPanel::resized()
    {
        const auto r = getLocalBounds().reduced (12, 10);
        const int w = r.getWidth() / 4, h = r.getHeight() / 2;
        for (int m = 0; m < kNumMacros; ++m)
        {
            juce::Rectangle<int> cell (r.getX() + (m % 4) * w, r.getY() + (m / 4) * h, w, h);
            pills[m]->setBounds (cell.removeFromBottom (24).reduced (5, 2));
            knobs[m]->setBounds (cell);
        }
    }

    //==============================================================================
    namespace
    {
        class EnvelopeGraph final : public juce::Component, private juce::Timer
        {
        public:
            EnvelopeGraph (CortexiaAudioProcessor& p, int first) : processor (p), base (first)
            {
                timerCallback();
                startTimerHz (20);
            }
            ~EnvelopeGraph() override { stopTimer(); }

            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::well);
                g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
                const auto r = getLocalBounds().toFloat().reduced (6.0f);

                // Square-root time so a 2 ms attack stays visible next to a 2 s release
                const auto length = [] (float ms) { return std::sqrt (ms); };
                const float a = length (shown[0]), h = length (shown[1]), d = length (shown[2]), rel = length (shown[4]);
                const float hold = std::max (6.0f, (a + h + d + rel) * 0.18f);
                const float scale = r.getWidth() / (a + h + d + rel + hold);
                const float k = 0.01f + 6.0f * shown[5];

                juce::Path p;
                float x = r.getX();
                p.startNewSubPath (x, r.getBottom());
                const auto segment = [&] (float len, float from, float to)
                {
                    for (int i = 1; i <= 20; ++i)
                    {
                        const float t = static_cast<float> (i) / 20.0f;
                        const float v = from + (to - from) * (1.0f - std::exp (-k * t)) / (1.0f - std::exp (-k));
                        p.lineTo (x + len * scale * t, r.getBottom() - v * r.getHeight());
                    }
                    x += len * scale;
                };
                segment (a, 0.0f, 1.0f);
                segment (h, 1.0f, 1.0f);
                segment (d, 1.0f, shown[3]);
                segment (hold, shown[3], shown[3]);
                segment (rel, shown[3], 0.0f);

                auto fill = p;
                fill.closeSubPath();
                g.setColour (colours::envelope.withAlpha (0.14f));
                g.fillPath (fill);
                g.setColour (colours::envelope);
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
            }

        private:
            void timerCallback() override
            {
                std::array<float, 6> now;
                for (int i = 0; i < 6; ++i)
                    now[static_cast<size_t> (i)] = value (processor, base + i);
                if (now != shown)
                {
                    shown = now;
                    repaint();
                }
            }
            CortexiaAudioProcessor& processor;
            int base;
            std::array<float, 6> shown {};
        };

        struct EnvelopePage final : Panel
        {
            explicit EnvelopePage (CortexiaAudioProcessor& p) : Panel (p)
            {
                for (int e = 0; e < kNumEnvelopes; ++e)
                {
                    const int base = env1_a + e * (env2_a - env1_a);
                    addAndMakeVisible (graphs.add (new EnvelopeGraph (p, base)));
                    const char* labels[] { "Attack", "Hold", "Decay", "Sustain", "Release", "Curve" };
                    for (int i = 0; i < 6; ++i)
                        addKnob (base + i, labels[i], colours::envelope);
                }
            }
            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::dim);
                g.setFont (font (13.0f));
                const char* names[] { "Env 1, amplitude", "Env 2", "Env 3" };
                for (int e = 0; e < kNumEnvelopes; ++e)
                    g.drawText (names[e], graphs[e]->getX() + 2, 0, 200, 18, juce::Justification::centredLeft);
            }
            void resized() override
            {
                const int w = getWidth() / kNumEnvelopes;
                for (int e = 0; e < kNumEnvelopes; ++e)
                {
                    auto r = juce::Rectangle<int> (e * w, 18, w, getHeight() - 18).reduced (4, 0);
                    auto row = r.removeFromBottom (72);
                    graphs[e]->setBounds (r.withTrimmedBottom (4));
                    layoutRow (row, { knobs[e * 6], knobs[e * 6 + 1], knobs[e * 6 + 2], knobs[e * 6 + 3], knobs[e * 6 + 4], knobs[e * 6 + 5] });
                }
            }
            juce::OwnedArray<EnvelopeGraph> graphs;
        };

        struct LfoPage final : Panel
        {
            explicit LfoPage (CortexiaAudioProcessor& p) : Panel (p), editor (p)
            {
                addAndMakeVisible (editor);
                addAndMakeVisible (shape);
                shape.onClick = [this] { showShapes(); };
                for (int l = 0; l < kNumMsegs; ++l)
                {
                    auto* b = select.add (new juce::TextButton ("LFO " + juce::String (l + 1)));
                    b->setRadioGroupId (2);
                    b->setClickingTogglesState (true);
                    tint (*b, juce::TextButton::buttonOnColourId, colours::lfo);
                    b->onClick = [this, l] { show (l); };
                    addAndMakeVisible (b);
                    const int o = l * (lfo2_rate - lfo1_rate);
                    addKnob (lfo1_rate + o, "Rate", colours::lfo);
                    addAndMakeVisible (sync.add (new ParamChoice (p, lfo1_sync + o)));
                    addAndMakeVisible (mode.add (new ParamChoice (p, lfo1_mode + o)));
                }
                select[0]->setToggleState (true, juce::dontSendNotification);
                show (0);
            }

            void show (int l)
            {
                editor.setIndex (l);
                for (int i = 0; i < kNumMsegs; ++i)
                {
                    knobs[i]->setVisible (i == l);
                    sync[i]->setVisible (i == l);
                    mode[i]->setVisible (i == l);
                }
            }

            void showShapes()
            {
                juce::PopupMenu menu;
                const juce::StringArray names { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Pluck", "Random steps" };
                for (int i = 0; i < names.size(); ++i)
                    menu.addItem (i + 1, names[i]);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (shape), [safe = juce::Component::SafePointer<LfoPage> (this)] (int r)
                {
                    if (safe == nullptr || r == 0)
                        return;
                    MsegShape s;
                    switch (r)
                    {
                        case 1: s = MsegShape::sine(); break;
                        case 2: s = MsegShape::triangle(); break;
                        case 3: s = MsegShape::sawUp(); break;
                        case 4: s = MsegShape::sawDown(); break;
                        case 5: s = MsegShape::square(); break;
                        case 6: s = MsegShape::pluck(); break;
                        default:
                            for (int i = 0; i < 8; ++i)
                            {
                                const float v = juce::Random::getSystemRandom().nextFloat();
                                s.nodes.push_back ({ static_cast<float> (i) / 8.0f, v, 0.0f });
                                s.nodes.push_back ({ static_cast<float> (i + 1) / 8.0f, v, 0.0f });
                            }
                            break;
                    }
                    safe->editor.setShape (std::move (s));
                });
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::dim);
                g.setFont (font (12.5f));
                g.drawText ("Sync", sync[0]->getBounds().translated (0, -17).withHeight (16), juce::Justification::centredLeft);
                g.drawText ("Mode", mode[0]->getBounds().translated (0, -17).withHeight (16), juce::Justification::centredLeft);
                g.drawText ("Double-click adds or removes a point. Drag a line to bend it. Shift snaps.",
                            editor.getX(), 0, editor.getWidth(), 18, juce::Justification::centredLeft);
            }

            void resized() override
            {
                auto r = getLocalBounds();
                auto left = r.removeFromLeft (84);
                for (auto* b : select)
                    b->setBounds (left.removeFromTop (left.getHeight() / (kNumMsegs - select.indexOf (b))).reduced (2, 4));
                auto right = r.removeFromRight (130).withTrimmedLeft (10);
                for (int l = 0; l < kNumMsegs; ++l)
                {
                    knobs[l]->setBounds (right.withHeight (78));
                    sync[l]->setBounds (right.getX(), 96, right.getWidth(), 24);
                    mode[l]->setBounds (right.getX(), 140, right.getWidth(), 24);
                }
                shape.setBounds (right.getX(), getHeight() - 28, right.getWidth(), 26);
                editor.setBounds (r.withTrimmedTop (18).reduced (6, 0));
            }

            MsegEditor editor;
            juce::TextButton shape { "Load shape" };
            juce::OwnedArray<juce::TextButton> select;
            juce::OwnedArray<ParamChoice> sync, mode;
        };

        struct ArpPage final : Panel
        {
            explicit ArpPage (CortexiaAudioProcessor& p) : Panel (p), power (p, arp_enable, "Arpeggiator", colours::filter), hold (p, arp_hold, "Hold", colours::filter),
                                                           mode (p, arp_mode), rate (p, arp_rate), editor (p)
            {
                addKnob (arp_octaves, "Octaves", colours::filter);
                addKnob (arp_gate, "Gate", colours::filter);
                addKnob (arp_swing, "Swing", colours::filter);
                addKnob (arp_steps, "Steps", colours::filter);
                hold.setTooltip ("Keep playing after the keys are released. The sustain pedal does the same.");
                for (auto* c : std::initializer_list<juce::Component*> { &power, &hold, &mode, &rate, &editor })
                    addAndMakeVisible (c);
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::dim);
                g.setFont (font (12.5f));
                g.drawText ("Order", mode.getBounds().translated (0, -17).withHeight (16), juce::Justification::centredLeft);
                g.drawText ("Rate", rate.getBounds().translated (0, -17).withHeight (16), juce::Justification::centredLeft);
                g.drawText ("Level per step, 0 rests. Below: transpose in semitones. Double-click resets a step.", editor.getX(), 0, editor.getWidth(), 18, juce::Justification::centredLeft);
            }

            void resized() override
            {
                auto r = getLocalBounds();
                auto left = r.removeFromLeft (250);
                auto top = left.removeFromTop (28);
                hold.setBounds (top.removeFromRight (90));
                power.setBounds (top);
                left.removeFromTop (20);
                auto row = left.removeFromTop (26);
                mode.setBounds (row.removeFromLeft (140));
                row.removeFromLeft (8);
                rate.setBounds (row.withTrimmedRight (8));
                left.removeFromTop (10);
                layoutRow (left.removeFromTop (std::min (92, left.getHeight())), { knobs[0], knobs[1], knobs[2], knobs[3] });
                editor.setBounds (r.withTrimmedTop (18).withTrimmedLeft (10));
            }

            ParamToggle power, hold;
            ParamChoice mode, rate;
            StepEditor editor;
        };

        // One row of the matrix, always mirroring its slot
        struct MatrixRow final : juce::Component
        {
            MatrixRow (CortexiaAudioProcessor& p, int slotIndex) : processor (p), slot (slotIndex)
            {
                for (int s = 0; s < kNumModSources; ++s)
                    source.addItem (sourceLabel (static_cast<ModSource> (s)), s + 1);
                dest.addItem ("None", 1);
                for (int d = 0; d < params::kCount; ++d)
                    if (isModulatable (d))
                        dest.addItem (def (d).name, d + 2);
                source.setTitle ("Slot " + juce::String (slot + 1) + " source");
                dest.setTitle ("Slot " + juce::String (slot + 1) + " destination");
                depth.setTitle ("Slot " + juce::String (slot + 1) + " depth");
                depth.setSliderStyle (juce::Slider::LinearHorizontal);
                depth.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
                depth.setRange (-1.0, 1.0);
                depth.setDoubleClickReturnValue (true, 0.0);
                bipolar.setButtonText ("+/-");
                bipolar.setClickingTogglesState (true);
                bipolar.setTooltip ("Swing the source both ways around the knob");
                tint (bipolar, juce::TextButton::buttonOnColourId, colours::lfo);
                clear.setTooltip ("Clear this slot");
                source.onChange = dest.onChange = bipolar.onClick = [this] { write(); };
                depth.onValueChange = [this] { write(); };
                clear.onClick = [this] { processor.state.matrix.setSlot (slot, {}); refresh(); };
                for (juce::Component* c : std::initializer_list<juce::Component*> { &source, &depth, &bipolar, &dest, &clear })
                    addAndMakeVisible (c);
                refresh();
            }

            void write()
            {
                processor.state.matrix.setSlot (slot, { static_cast<ModSource> (std::max (0, source.getSelectedId() - 1)), bipolar.getToggleState(),
                                                        static_cast<std::int16_t> (dest.getSelectedId() - 2), static_cast<float> (depth.getValue()) });
                refresh();
            }

            void refresh()
            {
                const auto s = processor.state.matrix.getSlot (slot);
                source.setSelectedId (static_cast<int> (s.source) + 1, juce::dontSendNotification);
                dest.setSelectedId (std::max (1, s.dest + 2), juce::dontSendNotification);
                bipolar.setToggleState (s.bipolar, juce::dontSendNotification);
                tint (depth, juce::Slider::trackColourId, sourceColour (s.source));
                if (! depth.isMouseButtonDown())
                    depth.setValue (s.depth, juce::dontSendNotification);
                if (const int percent = juce::roundToInt (s.depth * 100.0f); percent != shownPercent)
                {
                    shownPercent = percent;
                    repaint();
                }
            }

            void paint (juce::Graphics& g) override
            {
                g.setFont (font (12.5f));
                g.setColour (colours::dim);
                g.drawText (juce::String (slot + 1), 0, 0, 20, getHeight(), juce::Justification::centredRight);
                g.drawText (juce::String (shownPercent) + "%", depth.getRight(), 0, 36, getHeight(), juce::Justification::centredRight);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (0, 2).withTrimmedLeft (26);
                source.setBounds (r.removeFromLeft (96));
                clear.setBounds (r.removeFromRight (22));
                r.removeFromRight (4);
                dest.setBounds (r.removeFromRight (150));
                r.removeFromRight (4);
                bipolar.setBounds (r.removeFromRight (32));
                r.removeFromRight (4);
                depth.setBounds (r.withTrimmedRight (36).withTrimmedLeft (4));
            }

            CortexiaAudioProcessor& processor;
            const int slot;
            int shownPercent = -1000;
            juce::ComboBox source, dest;
            juce::Slider depth;
            juce::TextButton bipolar, clear { "x" };
        };

        struct MatrixPage final : juce::Component, private juce::Timer
        {
            explicit MatrixPage (CortexiaAudioProcessor& p)
            {
                for (int i = 0; i < kMaxModSlots; ++i)
                    list.addAndMakeVisible (rows.add (new MatrixRow (p, i)));
                viewport.setViewedComponent (&list, false);
                viewport.setScrollBarsShown (true, false);
                addAndMakeVisible (viewport);
                startTimerHz (10);
            }
            ~MatrixPage() override { stopTimer(); }
            void timerCallback() override
            {
                if (isShowing())
                    for (auto* r : rows)
                        r->refresh();
            }
            void resized() override
            {
                viewport.setBounds (getLocalBounds());
                const int w = (getWidth() - viewport.getScrollBarThickness()) / 2, h = 28;
                list.setSize (w * 2, h * kMaxModSlots / 2);
                for (int i = 0; i < kMaxModSlots; ++i)
                    rows[i]->setBounds (juce::Rectangle<int> ((i % 2) * w, (i / 2) * h, w, h).reduced (6, 0));
            }
            juce::OwnedArray<MatrixRow> rows;
            juce::Component list;
            juce::Viewport viewport;
        };

        // Six dots: the handle an effect is dragged by. Arrow keys move it too.
        struct Grip final : juce::Component
        {
            explicit Grip (const juce::String& name)
            {
                setTitle ("Move " + name);
                setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                setWantsKeyboardFocus (true);
            }
            void paint (juce::Graphics& g) override
            {
                g.setColour (isMouseOverOrDragging() || hasKeyboardFocus (true) ? colours::text : colours::dim.withAlpha (0.6f));
                const auto c = getLocalBounds().toFloat().getCentre();
                for (int x = 0; x < 2; ++x)
                    for (int y = 0; y < 3; ++y)
                        g.fillEllipse (c.x - 4.0f + 5.0f * static_cast<float> (x), c.y - 6.5f + 5.0f * static_cast<float> (y), 2.6f, 2.6f);
            }
            void mouseEnter (const juce::MouseEvent&) override { repaint(); }
            void mouseExit (const juce::MouseEvent&) override { repaint(); }
            void focusGained (FocusChangeType) override { repaint(); }
            void focusLost (FocusChangeType) override { repaint(); }
            void mouseDrag (const juce::MouseEvent& e) override { onDrag (e.getDistanceFromDragStartX()); }
            void mouseUp (const juce::MouseEvent&) override { onDrop(); repaint(); }
            bool keyPressed (const juce::KeyPress& k) override
            {
                const int step = k == juce::KeyPress::leftKey ? -1 : k == juce::KeyPress::rightKey ? 1 : 0;
                if (step != 0)
                    onStep (step);
                return step != 0;
            }
            std::function<void (int)> onDrag, onStep;
            std::function<void()> onDrop;
        };

        // Hides whatever the lifted effect passes over
        struct Plate final : juce::Component
        {
            void paint (juce::Graphics& g) override
            {
                const auto b = getLocalBounds().toFloat();
                g.setColour (colours::raised);
                g.fillRoundedRectangle (b, 5.0f);
                g.setColour (colours::filter);
                g.drawRoundedRectangle (b.reduced (0.75f), 5.0f, 1.5f);
            }
        };

        struct FxPage final : Panel, private juce::Timer
        {
            struct Module { ParamToggle* power; ParamChoice* choice; std::vector<ModKnob*> knobs; int columns; Grip* grip = nullptr; juce::Rectangle<int> box {}; };

            explicit FxPage (CortexiaAudioProcessor& p) : Panel (p)
            {
                add ("Distortion", dist_enable, dist_mode, { { dist_drive, "Drive" }, { dist_mix, "Mix" } }, 2);
                add ("OTT", ott_enable, -1, { { ott_depth, "Depth" }, { ott_time, "Time" }, { ott_gain, "Output" } }, 2);
                add ("Chorus", chorus_enable, -1, { { chorus_rate, "Rate" }, { chorus_depth, "Depth" }, { chorus_mix, "Mix" } }, 2);
                add ("Delay", delay_enable, delay_sync, { { delay_time, "Time" }, { delay_feedback, "Feedback" }, { delay_blur, "Blur" }, { delay_mix, "Mix" } }, 3);
                add ("Reverb", reverb_enable, -1, { { reverb_size, "Size" }, { reverb_decay, "Decay" }, { reverb_damp, "Damping" }, { reverb_mix, "Mix" } }, 2);
                add ("EQ", eq_enable, -1, {}, 3);
                addAndMakeVisible (eq);
                add ("Limiter", limiter_enable, -1, { { limiter_ceiling, "Ceiling" }, { limiter_release, "Release" } }, 1);

                // All but the limiter, which always comes last to protect the output
                for (int i = 0; i < kNumFx; ++i)
                {
                    auto& m = modules[static_cast<size_t> (i)];
                    const auto fx = static_cast<Fx> (i);
                    m.grip = grips.add (new Grip (m.power->getButtonText()));
                    addAndMakeVisible (m.grip);
                    m.grip->onDrag = [this, fx] (int distance) { drag (fx, distance); };
                    m.grip->onDrop = [this] { dragged = -1; plate.setVisible (false); resized(); repaint(); };
                    m.grip->onStep = [this, fx] (int step)
                    {
                        auto order = processor.state.fxOrder.load();
                        order.move (fx, order.positionOf (fx) + step);
                        setOrder (order);
                    };
                }
                addChildComponent (plate);
                startTimerHz (10);
            }
            ~FxPage() override { stopTimer(); }

            void timerCallback() override
            {
                if (dragged < 0 && ! (shown == processor.state.fxOrder.load()))
                    resized();
            }

            void setOrder (FxOrder order)
            {
                processor.state.fxOrder.store (order);
                resized();
                repaint();
            }

            void drag (Fx fx, int distance)
            {
                auto& m = modules[static_cast<size_t> (fx)];
                if (dragged < 0)
                {
                    dragged = static_cast<int> (fx);
                    dragStart = m.box.getX();
                    plate.setVisible (true);
                    plate.toFront (false);
                    for (juce::Component* c : { static_cast<juce::Component*> (m.power), static_cast<juce::Component*> (m.choice), static_cast<juce::Component*> (m.grip) })
                        if (c != nullptr) c->toFront (false);
                    for (auto* k : m.knobs)
                        k->toFront (false);
                    if (fx == Fx::Eq)
                        eq.toFront (false);
                }
                dragX = juce::jlimit (0, getWidth() - m.box.getWidth(), dragStart + distance);

                // With this effect lifted out and the gap closed, it goes behind each one it covers by half.
                const auto order = processor.state.fxOrder.load();
                int position = 0, x = 0;
                for (int i = 0; i < kNumFx; ++i)
                    if (const auto& other = modules[static_cast<size_t> (order[i])]; order[i] != fx)
                    {
                        const int w = other.box.getWidth() + 6;
                        if (dragX > x + w / 2)
                            ++position;
                        x += w;
                    }
                auto next = order;
                next.move (fx, position);
                setOrder (next);
            }

            void add (const char* name, int enable, int choice, std::initializer_list<std::pair<int, const char*>> list, int columns)
            {
                Module m { powers.add (new ParamToggle (processor, enable, name, colours::filter)), nullptr, {}, columns };
                addAndMakeVisible (m.power);
                if (choice >= 0)
                {
                    m.choice = choices.add (new ParamChoice (processor, choice));
                    addAndMakeVisible (m.choice);
                }
                for (const auto& [param, label] : list)
                    m.knobs.push_back (&addKnob (param, label, colours::filter));
                modules.push_back (std::move (m));
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::raised.withAlpha (0.55f));
                for (size_t i = 0; i < modules.size(); ++i)
                    if (static_cast<int> (i) != dragged)
                        g.fillRoundedRectangle (modules[i].box.toFloat(), 5.0f);
            }

            void resized() override
            {
                shown = processor.state.fxOrder.load();
                // A single column still has to fit its name.
                const auto widthOf = [] (const Module& m) { return std::max (1.4f, static_cast<float> (m.columns)); };
                float units = 0.0f;
                for (const auto& m : modules)
                    units += widthOf (m);
                auto r = getLocalBounds();
                const float unit = static_cast<float> (r.getWidth()) / units;
                float x = 0.0f;
                for (int position = 0; position < static_cast<int> (modules.size()); ++position)
                {
                    const int index = position < kNumFx ? static_cast<int> (shown[position]) : position;
                    auto& m = modules[static_cast<size_t> (index)];
                    auto box = juce::Rectangle<float> (x, 0.0f, unit * widthOf (m), static_cast<float> (r.getHeight())).toNearestInt().reduced (3, 0);
                    x += unit * widthOf (m);
                    if (index == dragged)
                    {
                        box.setX (dragX);
                        plate.setBounds (box);
                    }
                    m.box = box;
                    box.reduce (4, 4);
                    auto head = box.removeFromTop (24);
                    if (m.grip != nullptr)
                        m.grip->setBounds (head.removeFromRight (22));
                    m.power->setBounds (head);
                    if (index == static_cast<int> (Fx::Eq))
                        eq.setBounds (box.reduced (2, 0));
                    auto grid = box;
                    const int columns = m.columns, rowHeight = grid.getHeight() / 2, colWidth = grid.getWidth() / columns;
                    int cell = 0;
                    const auto next = [&]
                    {
                        const juce::Rectangle<int> c (grid.getX() + (cell % columns) * colWidth, grid.getY() + (cell / columns) * rowHeight, colWidth, rowHeight);
                        ++cell;
                        return c;
                    };
                    if (m.choice != nullptr && columns == 2)
                    {
                        // Full-width selector on top, knobs beneath
                        m.choice->setBounds (next().withWidth (grid.getWidth()).withSizeKeepingCentre (grid.getWidth() - 8, 24));
                        ++cell;
                    }
                    else if (m.choice != nullptr)
                        m.choice->setBounds (next().withSizeKeepingCentre (colWidth - 6, 24));
                    for (auto* k : m.knobs)
                        k->setBounds (next().reduced (1, 3));
                }
            }

            std::vector<Module> modules;
            juce::OwnedArray<Grip> grips;
            Plate plate;
            EqEditor eq { processor };
            FxOrder shown;
            int dragged = -1, dragStart = 0, dragX = 0;
            juce::OwnedArray<ParamToggle> powers;
            juce::OwnedArray<ParamChoice> choices;
        };
    }

    DeckPanel::DeckPanel (CortexiaAudioProcessor& p) : Panel (p)
    {
        pages.add (new EnvelopePage (p));
        pages.add (new LfoPage (p));
        pages.add (new MatrixPage (p));
        pages.add (new FxPage (p));
        pages.add (new ArpPage (p));
        for (auto* page : pages)
            addChildComponent (page);

        const char* names[] { "Envelopes", "LFOs", "Matrix", "Effects", "Arp" };
        for (int i = 0; i < pages.size(); ++i)
        {
            auto* b = tabs.add (new juce::TextButton (names[i]));
            b->setRadioGroupId (3);
            b->setClickingTogglesState (true);
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
        }
        for (auto s : { ModSource::Env1, ModSource::Env2, ModSource::Env3, ModSource::Lfo1, ModSource::Lfo2, ModSource::Lfo3, ModSource::Lfo4,
                        ModSource::Velocity, ModSource::ModWheel, ModSource::Aftertouch })
            addAndMakeVisible (pills.add (new ModSourcePill (s)));
        showPage (0);
    }

    void DeckPanel::showPage (int index)
    {
        tabs[index]->setToggleState (true, juce::dontSendNotification);
        for (int i = 0; i < pages.size(); ++i)
            pages[i]->setVisible (i == index);
    }

    void DeckPanel::resized()
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto top = r.removeFromTop (24);
        for (auto* t : tabs)
        {
            t->setBounds (top.removeFromLeft (t == tabs.getLast() ? 44 : 70));
            top.removeFromLeft (3);
        }
        top.removeFromLeft (14);
        const int w = top.getWidth() / pills.size();
        for (auto* p : pills)
            p->setBounds (top.removeFromLeft (w).reduced (2, 2));
        r.removeFromTop (8);
        for (auto* page : pages)
            page->setBounds (r);
    }
}
