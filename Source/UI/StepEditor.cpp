#include "StepEditor.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    StepEditor::StepEditor (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("Arpeggiator steps");
        startTimerHz (30);
    }

    void StepEditor::timerCallback()
    {
        size_t hash = static_cast<size_t> (processor.getArpStep() + 2)
                      + 100 * static_cast<size_t> (processor.apvts.getRawParameterValue ("arp_steps")->load());
        for (size_t i = 0; i < kArpSteps; ++i)
            hash = hash * 31 + static_cast<size_t> (processor.state.arpLevels[i].load() * 1000.0f) * 64 + static_cast<size_t> (processor.state.arpTransposes[i].load() + 32);
        if (std::exchange (shownHash, hash) != hash)
            repaint();
    }

    void StepEditor::mouseDown (const juce::MouseEvent& e)
    {
        editingTranspose = e.position.y >= laneTop();
        last = e.position;
        mouseDrag (e);
    }

    void StepEditor::mouseDrag (const juce::MouseEvent& e)
    {
        // Fill in the steps a fast drag jumps over.
        const int a = stepAt (last.x), b = stepAt (e.position.x);
        for (int i = std::min (a, b); i <= std::max (a, b); ++i)
        {
            const float y = a == b ? e.position.y : juce::jmap (static_cast<float> (i), static_cast<float> (a), static_cast<float> (b), last.y, e.position.y);
            if (editingTranspose)
            {
                const float t = (y - laneTop()) / (static_cast<float> (getHeight()) - laneTop());
                processor.state.setArpTranspose (i, juce::roundToInt (juce::jmap (t, 0.08f, 0.92f, 12.0f, -12.0f)));
            }
            else
            {
                const float level = 1.0f - (y - 3.0f) / (laneTop() - 10.0f);
                processor.state.setArpLevel (i, level < 0.06f ? 0.0f : level);
            }
        }
        last = e.position;
        repaint();
    }

    void StepEditor::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (e.position.y >= laneTop())
            processor.state.setArpTranspose (stepAt (e.position.x), 0);
        else
            processor.state.setArpLevel (stepAt (e.position.x), 1.0f);
        repaint();
    }

    void StepEditor::paint (juce::Graphics& g)
    {
        const float w = stepWidth(), h = static_cast<float> (getHeight()), lane = laneTop(), middle = 0.5f * (lane + h);
        const int used = juce::roundToInt (processor.apvts.getRawParameterValue ("arp_steps")->load()), now = processor.getArpStep();
        g.setColour (colours::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);

        for (int i = 0; i < kArpSteps; ++i)
        {
            const float x = static_cast<float> (i) * w;
            const bool active = i < used;
            if (i % 8 < 4)
            {
                g.setColour (colours::raised.withAlpha (0.35f));
                g.fillRect (x, 0.0f, w, h);
            }
            const auto colour = i == now ? colours::text : colours::filter.withMultipliedAlpha (active ? 1.0f : 0.25f);
            const float level = processor.state.arpLevels[static_cast<size_t> (i)].load(), full = lane - 10.0f;
            g.setColour (colour.withMultipliedAlpha (0.14f));
            g.fillRoundedRectangle (x + 3.0f, 3.0f, w - 6.0f, full, 2.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (x + 3.0f, 3.0f + full * (1.0f - level), w - 6.0f, full * level, 2.0f);

            const int t = processor.state.arpTransposes[static_cast<size_t> (i)].load();
            const float y = juce::jmap (static_cast<float> (t), -12.0f, 12.0f, h - 6.0f, lane + 4.0f);
            g.fillRoundedRectangle (x + 3.0f, std::min (y, middle) - 1.0f, w - 6.0f, std::abs (y - middle) + 2.0f, 1.0f);
            if (t != 0)
            {
                g.setFont (font (12.0f, true));
                g.drawText ((t > 0 ? "+" : "") + juce::String (t), juce::Rectangle<float> (x, t > 0 ? middle + 3.0f : middle - 16.0f, w, 13.0f), juce::Justification::centred);
            }
        }
        g.setColour (colours::line);
        g.fillRect (0.0f, lane - 3.0f, static_cast<float> (getWidth()), 1.0f);
    }
}
