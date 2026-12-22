#include "WavetableEditor.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    using namespace wavetables;
    static constexpr const char* kAudioFiles = "*.wav;*.aif;*.aiff;*.flac;*.ogg";

    //==============================================================================
    class WavetableEditor::WaveCanvas final : public juce::Component
    {
    public:
        explicit WaveCanvas (WavetableEditor& e) : owner (e)
        {
            setTitle ("Waveform");
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.drawing = true;
            work = original = *owner.table.frames[static_cast<size_t> (owner.frame)];
            press = last = e.position;
            mouseDrag (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (work.empty())
                return;
            if (e.mods.isPopupMenu())
                smooth (last.x, e.position.x);
            else if (e.mods.isShiftDown())
            {
                work = original;
                line (press, e.position);
            }
            else
                line (last, e.position);
            last = e.position;
            owner.replaceFrame (work);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            owner.drawing = false;
            work.clear();
        }

        void paint (juce::Graphics& g) override
        {
            const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
            g.setColour (colours::well);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            for (int i = 1; i < 8; ++i)
            {
                g.setColour (colours::line.withAlpha (i == 4 ? 0.6f : 0.25f));
                g.fillRect (w * static_cast<float> (i) / 8.0f, 0.0f, 1.0f, h);
            }
            for (const float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
            {
                g.setColour (colours::line.withAlpha (juce::exactlyEqual (v, 0.0f) ? 0.8f : 0.25f));
                g.fillRect (0.0f, toY (v), w, 1.0f);
            }

            // The neighbours, to draw towards or away from
            for (const int step : { -1, 1 })
                if (const int n = owner.frame + step; juce::isPositiveAndBelow (n, owner.getNumFrames()))
                {
                    g.setColour (colours::engineB.withAlpha (0.28f));
                    g.strokePath (trace (*owner.table.frames[static_cast<size_t> (n)]), juce::PathStrokeType (1.0f));
                }
            const auto current = trace (*owner.table.frames[static_cast<size_t> (owner.frame)]);
            auto fill = current;
            fill.lineTo (w, toY (0.0f));
            fill.lineTo (0.0f, toY (0.0f));
            fill.closeSubPath();
            g.setColour (colours::engineB.withAlpha (0.12f));
            g.fillPath (fill);
            g.setColour (colours::engineB);
            g.strokePath (current, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));

            g.setColour (colours::dim);
            g.setFont (font (12.0f));
            g.drawText ("Drag to draw. Shift draws a straight line, right-drag smooths", getLocalBounds().reduced (8, 4), juce::Justification::topRight);
        }

    private:
        static constexpr float kMargin = 22.0f;     // the hint sits above the highest value
        float toY (float v) const noexcept { return juce::jmap (v, -1.0f, 1.0f, static_cast<float> (getHeight()) - 8.0f, kMargin); }
        float toValue (float y) const noexcept { return juce::jlimit (-1.0f, 1.0f, juce::jmap (y, static_cast<float> (getHeight()) - 8.0f, kMargin, -1.0f, 1.0f)); }
        int toSample (float x) const noexcept { return juce::jlimit (0, kWavetableSize - 1, static_cast<int> (x / static_cast<float> (getWidth()) * kWavetableSize)); }

        juce::Path trace (const std::vector<float>& f) const
        {
            juce::Path p;
            for (int i = 0; i < kWavetableSize; i += 2)
            {
                const juce::Point<float> at { static_cast<float> (i) / kWavetableSize * static_cast<float> (getWidth()), toY (f[static_cast<size_t> (i)]) };
                i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
            }
            p.lineTo (static_cast<float> (getWidth()), toY (f.back()));
            return p;
        }

        void line (juce::Point<float> from, juce::Point<float> to)
        {
            if (from.x > to.x)
                std::swap (from, to);
            const int a = toSample (from.x), b = toSample (to.x);
            const float va = toValue (from.y), vb = toValue (to.y);
            // One pixel covers a few samples, so a click fills all of them
            const int end = std::min (kWavetableSize - 1, std::max (b, a + kWavetableSize / std::max (1, getWidth())));
            for (int i = a; i <= end; ++i)
                work[static_cast<size_t> (i)] = a == b ? vb : juce::jmap (std::min (1.0f, static_cast<float> (i - a) / static_cast<float> (b - a)), va, vb);
        }

        void smooth (float fromX, float toX)
        {
            constexpr int brush = 60, reach = 12;
            const int a = toSample (std::min (fromX, toX)) - brush, b = toSample (std::max (fromX, toX)) + brush;
            const auto before = work;
            const auto wrap = [] (int i) { return static_cast<size_t> ((i + kWavetableSize) % kWavetableSize); };
            for (int i = a; i <= b; ++i)
            {
                float sum = 0.0f;
                for (int j = -reach; j <= reach; ++j)
                    sum += before[wrap (i + j)];
                work[wrap (i)] = sum / static_cast<float> (2 * reach + 1);
            }
        }

        WavetableEditor& owner;
        std::vector<float> work, original;
        juce::Point<float> press, last;
    };

    //==============================================================================
    class WavetableEditor::HarmonicCanvas final : public juce::Component
    {
    public:
        static constexpr int kShown = 64;

        explicit HarmonicCanvas (WavetableEditor& e) : owner (e)
        {
            setTitle ("Harmonics");
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
        }

        // Bars are measured against the loudest harmonic. That stays put during a drag, so the ones
        // you are not touching do not move.
        void show (const std::vector<float>& samples)
        {
            if (! dragging)
            {
                spectrum = analyse (samples);
                loudest = *std::max_element (spectrum.amps.begin(), spectrum.amps.end());
                if (loudest < 1.0e-5f)
                    loudest = 1.0f;
            }
            repaint();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = owner.drawing = true;
            last = e.position;
            mouseDrag (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const int a = barAt (last.x), b = barAt (e.position.x);
            for (int i = std::min (a, b); i <= std::max (a, b); ++i)
            {
                const float y = a == b ? e.position.y : juce::jmap (static_cast<float> (i), static_cast<float> (a), static_cast<float> (b), last.y, e.position.y);
                const float height = juce::jlimit (0.0f, 1.0f, (static_cast<float> (getHeight()) - y) / full());
                spectrum.amps[static_cast<size_t> (i)] = e.mods.isPopupMenu() || height < 0.02f ? 0.0f : height * height * height * loudest;
            }
            last = e.position;
            hovered = b;
            owner.replaceFrame (synthesise (spectrum));
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            dragging = owner.drawing = false;
            show (*owner.table.frames[static_cast<size_t> (owner.frame)]);
        }

        void mouseMove (const juce::MouseEvent& e) override { hovered = barAt (e.position.x); repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hovered = -1; repaint(); }

        void paint (juce::Graphics& g) override
        {
            const float h = static_cast<float> (getHeight()), w = static_cast<float> (getWidth()) / kShown;
            g.setColour (colours::well);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            for (int i = 0; i < kShown; ++i)
            {
                const float height = std::cbrt (std::min (1.0f, spectrum.amps[static_cast<size_t> (i)] / loudest)) * full();
                const float x = static_cast<float> (i) * w;
                if (i == hovered)
                {
                    g.setColour (colours::bright.withAlpha (0.12f));
                    g.fillRect (x, 0.0f, w, h);
                }
                // Octaves of the fundamental a little stronger, to find your way by
                g.setColour (colours::engineB.withMultipliedAlpha (juce::isPowerOfTwo (i + 1) ? 1.0f : 0.7f));
                if (height > 0.5f)
                    g.fillRect (x + 0.5f, h - height, w - 1.0f, height);
            }
            juce::String text ("Drag to set harmonics, right-drag to remove");
            if (hovered >= 0)
            {
                const float amp = spectrum.amps[static_cast<size_t> (hovered)] / loudest;
                text = "Harmonic " + juce::String (hovered + 1) + "   " + (amp > 1.0e-4f ? juce::String (juce::Decibels::gainToDecibels (amp), 1) + " dB" : juce::String ("silent"));
            }
            g.setColour (colours::dim);
            g.setFont (font (12.0f));
            g.drawText (text, getLocalBounds().reduced (8, 4), juce::Justification::topRight);
        }

    private:
        int barAt (float x) const noexcept { return juce::jlimit (0, kShown - 1, static_cast<int> (x * kShown / static_cast<float> (getWidth()))); }
        float full() const noexcept { return static_cast<float> (getHeight()) - 24.0f; }

        WavetableEditor& owner;
        Harmonics spectrum;
        float loudest = 1.0f;
        bool dragging = false;
        int hovered = -1;
        juce::Point<float> last;
    };

    //==============================================================================
    class WavetableEditor::FrameStrip final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        static constexpr int kStep = 68;

        explicit FrameStrip (WavetableEditor& e) : owner (e)
        {
            setTitle ("Frames");
            setTooltip ("Click a frame to edit and hear it. Drag to move it. Arrow keys step through them.");
        }

        void reveal()
        {
            const int x = owner.frame * kStep;
            if (x < offset || x + kStep > offset + getWidth())
                offset = x + kStep / 2 - getWidth() / 2;
            clampOffset();
        }

        void clampOffset()
        {
            offset = juce::jlimit (0, std::max (0, owner.getNumFrames() * kStep - getWidth()), offset);
            repaint();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            moving = false;
            pressed = (e.x + offset) / kStep;
            if (juce::isPositiveAndBelow (pressed, owner.getNumFrames()))
                owner.selectFrame (pressed);
            else
                pressed = -1;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (pressed < 0 || (! moving && std::abs (e.getDistanceFromDragStartX()) < 8))
                return;
            moving = true;
            if (e.x < 0 || e.x > getWidth())
                offset += e.x < 0 ? -12 : 12;
            gap = juce::jlimit (0, owner.getNumFrames(), (e.x + offset + kStep / 2) / kStep);
            clampOffset();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (moving, false))
                owner.moveFrame (pressed, gap > pressed ? gap - 1 : gap);
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d) override
        {
            offset -= juce::roundToInt ((std::abs (d.deltaX) > std::abs (d.deltaY) ? d.deltaX : d.deltaY) * 300.0f);
            clampOffset();
        }

        void paint (juce::Graphics& g) override
        {
            const int n = owner.getNumFrames(), height = getHeight() - 8;
            for (int i = offset / kStep; i < n && i * kStep - offset < getWidth(); ++i)
            {
                const auto r = juce::Rectangle<int> (i * kStep - offset, 0, kStep - 4, height).toFloat().reduced (1.0f);
                const bool current = i == owner.frame;
                g.setColour (colours::well);
                g.fillRoundedRectangle (r, 4.0f);

                const auto& f = *owner.table.frames[static_cast<size_t> (i)];
                juce::Path p;
                for (int x = 0; x <= 28; ++x)
                {
                    const float v = f[static_cast<size_t> (std::min (kWavetableSize - 1, x * kWavetableSize / 28))];
                    const juce::Point<float> at { r.getX() + 5.0f + static_cast<float> (x) * (r.getWidth() - 10.0f) / 28.0f, r.getY() + 26.0f - v * 17.0f };
                    x == 0 ? p.startNewSubPath (at) : p.lineTo (at);
                }
                g.setColour (colours::engineB.withMultipliedAlpha (current ? 1.0f : 0.7f));
                g.strokePath (p, juce::PathStrokeType (current ? 1.8f : 1.2f));
                g.setColour (current ? colours::text : colours::dim);
                g.setFont (font (12.0f, current));
                g.drawText (juce::String (i + 1), r.withTop (r.getBottom() - 17.0f), juce::Justification::centred);
                if (current)
                {
                    g.setColour (colours::engineB);
                    g.drawRoundedRectangle (r, 4.0f, 1.5f);
                }
            }
            if (moving)
            {
                g.setColour (colours::text);
                g.fillRect (gap * kStep - offset - 3, 0, 2, height);
            }
            if (const int total = n * kStep; total > getWidth())
            {
                const float scale = static_cast<float> (getWidth()) / static_cast<float> (total);
                g.setColour (colours::line);
                g.fillRoundedRectangle (static_cast<float> (offset) * scale, static_cast<float> (getHeight()) - 4.0f, static_cast<float> (getWidth()) * scale, 4.0f, 2.0f);
            }
        }

    private:
        WavetableEditor& owner;
        int offset = 0, pressed = -1, gap = 0;
        bool moving = false;
    };

    //==============================================================================
    WavetableEditor::WavetableEditor (CortexiaAudioProcessor& p)
        : processor (p), power (p, params::engB_enable, "Wavetable", colours::engineB), wave (std::make_unique<WaveCanvas> (*this)), harmonics (std::make_unique<HarmonicCanvas> (*this)), strip (std::make_unique<FrameStrip> (*this))
    {
        setTitle ("Wavetable editor");
        setVisible (false);
        setWantsKeyboardFocus (true);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &name, &shape, &processing, &load, &save, &done, &add, &remove, &morph, wave.get(), harmonics.get(), strip.get() })
            addAndMakeVisible (c);

        name.setTitle ("Wavetable name");
        name.setTooltip ("Click to rename");
        name.setEditable (true, true, false);
        name.setFont (font (15.0f, true));
        tint (name, juce::Label::backgroundColourId, colours::well);
        name.onTextChange = [this]
        {
            if (name.getText().trim() != table.name)
                change ("Rename wavetable", table.frames, frame);
        };
        shape.setTooltip ("Replace this frame with a starting shape");
        processing.setTooltip ("Change this frame, or all of them");
        load.setTooltip ("A wavetable, a single cycle or a recorded note. You can also drop a file anywhere here");
        save.setTooltip ("Saved tables appear in Engine B's list");
        add.setTooltip ("Add a copy of this frame after it");
        remove.setTooltip ("Delete this frame");
        morph.setTooltip ("Fill in between your frames, harmonic by harmonic. Needs at least two");
        shape.onClick = [this] { showShapeMenu(); };
        processing.onClick = [this] { showProcessMenu(); };
        load.onClick = [this] { chooseFile(); };
        save.onClick = [this] { saveFile(); };
        done.onClick = [this] { close(); };
        add.onClick = [this] { addFrame(); };
        remove.onClick = [this] { deleteFrame(); };
        morph.onClick = [this] { showMorphMenu(); };
        refresh();
    }

    WavetableEditor::~WavetableEditor() { stopTimer(); }

    void WavetableEditor::open()
    {
        refresh();
        setVisible (true);
        toFront (false);
        if (isShowing())
            grabKeyboardFocus();
        startTimerHz (30);
        if (onToggle)
            onToggle (true);
    }

    void WavetableEditor::close()
    {
        stopTimer();
        setVisible (false);
        if (onToggle)
            onToggle (false);
    }

    // Presets, undo and the Position knob can all change what there is to show.
    void WavetableEditor::refresh()
    {
        const int revision = processor.state.revision.load();
        const bool changed = revision != shownRevision;
        if (changed)
        {
            shownRevision = revision;
            table = processor.state.getWavetable();
            if (! name.isBeingEdited())
                name.setText (table.name, juce::dontSendNotification);
            add.setEnabled (getNumFrames() < kWavetableFrames);
            remove.setEnabled (getNumFrames() > 1);
            morph.setEnabled (getNumFrames() > 1);
        }
        const float position = processor.apvts.getRawParameterValue (params::def (params::engB_wt_pos).id)->load();
        const int now = juce::jlimit (0, getNumFrames() - 1, drawing ? frame : juce::roundToInt (position * static_cast<float> (getNumFrames() - 1)));
        if (! changed && now == frame)
            return;
        const bool moved = std::exchange (frame, now) != now;
        wave->repaint();
        harmonics->show (*table.frames[static_cast<size_t> (frame)]);
        moved ? strip->reveal() : strip->clampOffset();
        repaint();
    }

    // Without a gesture: looking at another frame is not an edit, so it takes no undo step.
    void WavetableEditor::setPosition (int index, int numFrames)
    {
        auto* p = processor.apvts.getParameter (params::def (params::engB_wt_pos).id);
        p->setValueNotifyingHost (p->convertTo0to1 (numFrames > 1 ? static_cast<float> (index) / static_cast<float> (numFrames - 1) : 0.0f));
    }

    void WavetableEditor::selectFrame (int index)
    {
        refresh();
        setPosition (juce::jlimit (0, getNumFrames() - 1, index), getNumFrames());
        refresh();
    }

    void WavetableEditor::replaceFrame (std::vector<float> samples)
    {
        auto frames = table.frames;
        frames[static_cast<size_t> (frame)] = makeFrame (std::move (samples));
        processor.state.setWavetable (table.name, std::move (frames));
        refresh();
    }

    void WavetableEditor::change (const juce::String& step, Frames frames, int frameToShow)
    {
        const auto newName = name.getText();
        processor.history.perform (step, [&]
        {
            const int count = static_cast<int> (frames.size());
            processor.state.setWavetable (newName, std::move (frames));
            setPosition (frameToShow, count);
        });
        refresh();
    }

    // These start from the latest table: an undo may be newer than what the timer last showed.
    void WavetableEditor::addFrame()
    {
        refresh();
        if (getNumFrames() >= kWavetableFrames)
            return;
        auto frames = table.frames;
        frames.insert (frames.begin() + frame + 1, frames[static_cast<size_t> (frame)]);
        change ("Add frame", std::move (frames), frame + 1);
    }

    void WavetableEditor::deleteFrame()
    {
        refresh();
        if (getNumFrames() < 2)
            return;
        auto frames = table.frames;
        frames.erase (frames.begin() + frame);
        const int next = std::min (frame, static_cast<int> (frames.size()) - 1);
        change ("Delete frame", std::move (frames), next);
    }

    void WavetableEditor::moveFrame (int from, int to)
    {
        refresh();
        if (from == to || ! juce::isPositiveAndBelow (from, getNumFrames()) || ! juce::isPositiveAndBelow (to, getNumFrames()))
            return;
        auto frames = table.frames;
        const auto f = frames[static_cast<size_t> (from)];
        frames.erase (frames.begin() + from);
        frames.insert (frames.begin() + to, f);
        change ("Move frame", std::move (frames), to);
    }

    void WavetableEditor::morphTo (int count)
    {
        refresh();
        if (getNumFrames() < 2)
            return;
        const int next = juce::roundToInt (static_cast<float> (frame) * static_cast<float> (count - 1) / static_cast<float> (getNumFrames() - 1));
        change ("Morph frames", spread (table.frames, count), next);
    }

    void WavetableEditor::setShape (std::vector<float> samples, const juce::String& shapeName)
    {
        refresh();
        auto frames = table.frames;
        frames[static_cast<size_t> (frame)] = makeFrame (std::move (samples));
        change ("Shape: " + shapeName, std::move (frames), frame);
    }

    void WavetableEditor::process (const juce::String& step, const std::function<std::vector<float> (const std::vector<float>&)>& fn, bool allFrames)
    {
        refresh();
        auto frames = table.frames;
        for (int i = 0; i < getNumFrames(); ++i)
            if (allFrames || i == frame)
                frames[static_cast<size_t> (i)] = makeFrame (fn (*frames[static_cast<size_t> (i)]));
        change (step, std::move (frames), frame);
    }

    //==============================================================================
    void WavetableEditor::showShapeMenu()
    {
        static const char* const names[] { "Sine", "Triangle", "Saw", "Square", "Pulse" };
        static_assert (std::size (names) == static_cast<size_t> (Shape::Count));
        juce::PopupMenu m;
        for (int i = 0; i < static_cast<int> (Shape::Count); ++i)
            m.addItem (names[i], [this, i] { setShape (makeShape (static_cast<Shape> (i)), names[i]); });
        m.addSeparator();
        m.addItem ("Engine A's partials", [this]
        {
            Harmonics h;
            for (size_t k = 0; k < static_cast<size_t> (kMaxPartials); ++k)
                h.amps[k] = processor.state.partialAmps[k].load();
            setShape (normalise (synthesise (h)), "Engine A");
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (shape).withDeletionCheck (*this));
    }

    void WavetableEditor::showProcessMenu()
    {
        juce::PopupMenu m;
        for (const bool all : { false, true })
        {
            m.addSectionHeader (all ? "All frames" : "This frame");
            m.addItem ("Normalize", [this, all] { process ("Normalize", normalise, all); });
            m.addItem ("Soften", [this, all] { process ("Soften", soften, all); });
            m.addItem ("Invert", [this, all] { process ("Invert", invert, all); });
            m.addItem ("Line up with the fundamental", [this, all] { process ("Line up phases", alignToFundamental, all); });
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (processing).withDeletionCheck (*this));
    }

    void WavetableEditor::showMorphMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Morph through all frames in");
        for (int count = 4; count <= kWavetableFrames; count *= 2)
            m.addItem (juce::String (count) + " steps", count != getNumFrames(), false, [this, count] { morphTo (count); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (morph).withDeletionCheck (*this));
    }

    void WavetableEditor::loadFile (const juce::File& file)
    {
        auto result = juce::Result::ok();
        processor.history.perform ("Load wavetable", [&]
        {
            result = processor.state.loadWavetableFile (file);
            if (result.wasOk())
                setPosition (0, 1);
        });
        if (result.failed())
            showError (this, "Wavetable not loaded", result.getErrorMessage());
        refresh();
    }

    void WavetableEditor::chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a wavetable, a single cycle or a recorded note", processor.presets.getWavetableFolder(), kAudioFiles);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<WavetableEditor> (this)] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile())
                    safe->loadFile (fc.getResult());
            });
    }

    void WavetableEditor::saveFile()
    {
        const auto folder = processor.presets.getWavetableFolder();
        if (const auto r = folder.createDirectory(); r.failed())
        {
            showError (this, "Wavetable not saved", r.getErrorMessage());
            return;
        }
        chooser = std::make_unique<juce::FileChooser> ("Save the wavetable", folder.getChildFile (juce::File::createLegalFileName (table.name) + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe = juce::Component::SafePointer<WavetableEditor> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File())
                    return;
                if (const auto r = safe->processor.state.saveWavetableFile (fc.getResult().withFileExtension ("wav")); r.failed())
                    showError (safe, "Wavetable not saved", r.getErrorMessage());
                else if (safe->onSaved)
                    safe->onSaved();
            });
    }

    bool WavetableEditor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg");
    }

    void WavetableEditor::filesDropped (const juce::StringArray& files, int, int) { loadFile (juce::File (files[0])); }

    //==============================================================================
    bool WavetableEditor::keyPressed (const juce::KeyPress& k)
    {
        if (k == juce::KeyPress::escapeKey)
            close();
        else if (k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey)
            selectFrame (frame + (k == juce::KeyPress::rightKey ? 1 : -1));
        else if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
            deleteFrame();
        else
            return false;       // letters go on to the editor, which plays them as notes
        return true;
    }

    void WavetableEditor::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
        g.setColour (colours::dim);
        g.setFont (font (13.0f));
        g.drawText ("Frame " + juce::String (frame + 1) + " of " + juce::String (getNumFrames()), 392, 12, 120, 26, juce::Justification::centredLeft);
    }

    void WavetableEditor::resized()
    {
        auto r = getLocalBounds().reduced (14, 12);
        auto top = r.removeFromTop (26);
        power.setBounds (top.removeFromLeft (130));
        name.setBounds (top.removeFromLeft (234));
        for (auto [button, width] : { std::pair (&done, 66), std::pair (&save, 96), std::pair (&load, 76), std::pair (&processing, 76), std::pair (&shape, 66) })
        {
            button->setBounds (top.removeFromRight (width));
            top.removeFromRight (button == &done || button == &load ? 18 : 6);
        }
        r.removeFromTop (10);
        auto bottom = r.removeFromBottom (78);
        r.removeFromBottom (10);
        auto buttons = bottom.removeFromRight (74);
        for (auto* b : { &add, &remove, &morph })
        {
            b->setBounds (buttons.removeFromTop (22));
            buttons.removeFromTop (2);
        }
        bottom.removeFromRight (10);
        strip->setBounds (bottom);
        harmonics->setBounds (r.removeFromRight (496));
        r.removeFromRight (10);
        wave->setBounds (r);
        refresh();
        strip->reveal();
    }
}
