#include "PartialEditor.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    static constexpr float kWarp = 8.0f;

    // Cube root: a 1/k series stays readable to the last partial (-54 dB is still an eighth high).
    static float ampToHeight (float a) noexcept { return std::cbrt (a); }
    static float heightToAmp (float h) noexcept { return h * h * h; }

    float PartialEditor::partialToX (float k) noexcept
    {
        return std::log2 ((k + kWarp) / (1.0f + kWarp)) / std::log2 ((kMaxPartials + 1.0f + kWarp) / (1.0f + kWarp));
    }

    float PartialEditor::xToPartial (float x) noexcept
    {
        return (1.0f + kWarp) * std::pow ((kMaxPartials + 1.0f + kWarp) / (1.0f + kWarp), x) - kWarp;
    }

    PartialEditor::PartialEditor (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("Partial editor");
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
        startTimerHz (20);
    }

    void PartialEditor::setAmp (int index, float amp) noexcept
    {
        view == View::MorphTarget ? processor.state.setMorphPartial (index, amp) : processor.state.setPartial (index, amp);
    }

    void PartialEditor::setShape (const std::function<float (int)>& fn)
    {
        for (int k = 1; k <= kMaxPartials; ++k)
            setAmp (k - 1, fn (k));
        message.clear();
        repaint();
    }

    void PartialEditor::setView (View v)
    {
        message.clear();
        view = v;
        hovered = -1;
        repaint();
    }

    // Presets, capture and automation change the data behind our back, so compare what is shown.
    void PartialEditor::timerCallback()
    {
        size_t hash = std::bit_cast<std::uint32_t> (processor.apvts.getRawParameterValue ("engA_partials")->load() + processor.apvts.getRawParameterValue ("engA_morph")->load());
        const auto mix = [&hash] (const auto& values)
        {
            for (const auto& v : values)
                hash = hash * 31 + std::bit_cast<std::uint32_t> (v.load (std::memory_order_relaxed));
        };
        mix (processor.state.partialAmps);
        mix (processor.state.morphAmps);
        mix (processor.state.spectralCurve);
        if (hash != shownHash)
        {
            shownHash = hash;
            repaint();
        }
    }

    static const char* const kAudioFiles = "*.wav;*.aif;*.aiff;*.flac;*.ogg";

    bool PartialEditor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg");
    }

    void PartialEditor::filesDropped (const juce::StringArray& files, int, int)
    {
        fileOver = false;
        importAudio (juce::File (files[0]));
    }

    void PartialEditor::importAudio (const juce::File& file)
    {
        const auto result = processor.importSpectrum (file, view == View::MorphTarget, message);
        if (result.failed())
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Audio not loaded").withMessage (result.getErrorMessage())
                                              .withButton ("OK").withAssociatedComponent (this), nullptr);
        repaint();
    }

    void PartialEditor::chooseAudio()
    {
        chooser = std::make_unique<juce::FileChooser> ("Read the partials of a recorded note", juce::File(), kAudioFiles);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<PartialEditor> (this)] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile())
                    safe->importAudio (fc.getResult());
            });
    }

    void PartialEditor::mouseDown (const juce::MouseEvent& e)
    {
        message.clear();
        last = e.position;
        drawTo (last, last, e.mods.isPopupMenu());
    }

    void PartialEditor::mouseDrag (const juce::MouseEvent& e)
    {
        drawTo (last, e.position, e.mods.isPopupMenu());
        last = e.position;
        mouseMove (e);
    }

    void PartialEditor::mouseMove (const juce::MouseEvent& e)
    {
        hovered = std::clamp (static_cast<int> (xToPartial (e.position.x / static_cast<float> (getWidth()))), 1, kMaxPartials) - 1;
        repaint();
    }

    void PartialEditor::mouseExit (const juce::MouseEvent&)
    {
        hovered = -1;
        repaint();
    }

    void PartialEditor::drawTo (juce::Point<float> a, juce::Point<float> b, bool restore)
    {
        if (a.x > b.x)
            std::swap (a, b);
        const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
        const auto heightAt = [&] (float x)
        {
            const float t = b.x - a.x > 0.5f ? std::clamp ((x - a.x) / (b.x - a.x), 0.0f, 1.0f) : 1.0f;
            return std::clamp (1.0f - (a.y + (b.y - a.y) * t) / h, 0.0f, 1.0f);
        };

        if (view != View::FilterCurve)
        {
            const int from = std::clamp (static_cast<int> (xToPartial (a.x / w)), 1, kMaxPartials);
            const int to = std::clamp (static_cast<int> (xToPartial (b.x / w)), 1, kMaxPartials);
            for (int k = from; k <= to; ++k)
            {
                const float x = partialToX (static_cast<float> (k) + 0.5f) * w;
                setAmp (k - 1, restore ? 1.0f / static_cast<float> (k) : heightToAmp (heightAt (x)));
            }
        }
        else
        {
            const float last_ = kSpectralCurveSize - 1.0f;
            const int from = std::clamp (juce::roundToInt (a.x / w * last_), 0, kSpectralCurveSize - 1);
            const int to = std::clamp (juce::roundToInt (b.x / w * last_), 0, kSpectralCurveSize - 1);
            for (int i = from; i <= to; ++i)
                processor.state.setCurvePoint (i, restore ? 1.0f : 2.0f * heightAt (static_cast<float> (i) / last_ * w));
        }
        repaint();
    }

    void PartialEditor::paint (juce::Graphics& g)
    {
        g.setColour (colours::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        view == View::FilterCurve ? paintCurve (g) : paintHarmonics (g);
        if (fileOver)
        {
            g.setColour (colours::well.withAlpha (0.85f));
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            g.setColour (colours::engineA);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f, 2.0f);
            g.setFont (font (17.0f, true));
            g.drawText ("Drop to read this sound's partials", getLocalBounds(), juce::Justification::centred);
        }
    }

    void PartialEditor::paintHarmonics (juce::Graphics& g)
    {
        const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
        const int active = juce::roundToInt (processor.apvts.getRawParameterValue ("engA_partials")->load());

        const bool morph = view == View::MorphTarget;
        const auto& amps = shape (morph);
        juce::Path on, off, ghost;
        for (int k = 1; k <= kMaxPartials; ++k)
        {
            const float x0 = partialToX (static_cast<float> (k)) * w, x1 = partialToX (static_cast<float> (k + 1)) * w;
            const float top = ampToHeight (amps[static_cast<size_t> (k - 1)].load()) * (h - 4.0f);
            if (top > 0.5f)
                (k <= active ? on : off).addRectangle (x0, h - top, std::max (0.8f, x1 - x0 - (x1 - x0 > 2.5f ? 1.0f : 0.0f)), top);
        }
        const auto body = morph ? colours::engineA.interpolatedWith (colours::filter, 0.65f) : colours::engineA;
        g.setGradientFill ({ body, 0.0f, 0.0f, body.interpolatedWith (colours::well, 0.55f), 0.0f, h, false });
        g.fillPath (on);
        g.setColour (colours::line);
        g.fillPath (off);

        // Where the morph knob puts the sound between the two shapes
        if (const float amount = processor.apvts.getRawParameterValue ("engA_morph")->load(); amount > 0.0f)
        {
            for (int k = 1; k <= active; ++k)
            {
                const auto i = static_cast<size_t> (k - 1);
                const float a = math::lerp (processor.state.partialAmps[i].load(), processor.state.morphAmps[i].load(), amount);
                if (a < 1.0e-4f)
                    continue;
                const float y = h - ampToHeight (a) * (h - 4.0f);
                ghost.startNewSubPath (partialToX (static_cast<float> (k)) * w, y);
                ghost.lineTo (partialToX (static_cast<float> (k + 1)) * w, y);
            }
            g.setColour (colours::text.withAlpha (0.75f));
            g.strokePath (ghost, juce::PathStrokeType (2.0f));
        }

        auto text = message.isNotEmpty() ? message : juce::String (morph ? "The shape the Morph knob blends towards. Drag, or drop in a sample" : "Drag to draw partials, right-drag for 1/k, or drop in a sample");
        if (hovered >= 0)
        {
            const float amp = amps[static_cast<size_t> (hovered)].load();
            text = "Partial " + juce::String (hovered + 1) + "   " + (amp > 1.0e-5f ? juce::String (juce::Decibels::gainToDecibels (amp), 1) + " dB" : juce::String ("silent"));
            const float x0 = partialToX (static_cast<float> (hovered + 1)) * w, x1 = partialToX (static_cast<float> (hovered + 2)) * w;
            g.setColour (colours::bright.withAlpha (0.16f));
            g.fillRect (x0, 0.0f, std::max (1.0f, x1 - x0), h);
        }
        g.setColour (colours::dim);
        g.setFont (font (12.0f));
        g.drawText (text, getLocalBounds().reduced (8, 5), juce::Justification::topRight);
    }

    void PartialEditor::paintCurve (juce::Graphics& g)
    {
        const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
        g.setFont (font (11.0f));
        for (float hz : { 100.0f, 1000.0f, 10000.0f })
        {
            const float x = std::log10 (hz / 20.0f) / 3.0f * w;
            g.setColour (colours::line.withAlpha (0.6f));
            g.drawVerticalLine (juce::roundToInt (x), 0.0f, h);
            g.setColour (colours::dim);
            g.drawText (hz >= 1000.0f ? juce::String (juce::roundToInt (hz / 1000.0f)) + " kHz" : "100 Hz",
                        juce::Rectangle<float> (x + 4.0f, h - 16.0f, 50.0f, 14.0f), juce::Justification::centredLeft);
        }
        g.setColour (colours::line);
        g.drawHorizontalLine (juce::roundToInt (h * 0.5f), 0.0f, w);

        juce::Path curve;
        for (int i = 0; i < kSpectralCurveSize; ++i)
        {
            const float x = static_cast<float> (i) / (kSpectralCurveSize - 1) * w;
            const float y = h * (1.0f - 0.5f * processor.state.spectralCurve[static_cast<size_t> (i)].load());
            i == 0 ? curve.startNewSubPath (x, y) : curve.lineTo (x, y);
        }
        auto fill = curve;
        fill.lineTo (w, h);
        fill.lineTo (0.0f, h);
        fill.closeSubPath();
        g.setColour (colours::engineA.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (colours::engineA);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
        g.setColour (colours::dim);
        g.setFont (font (12.0f));
        g.drawText ("Drag to shape partial levels, right-drag to flatten", getLocalBounds().reduced (8, 5), juce::Justification::topRight);
    }
}
