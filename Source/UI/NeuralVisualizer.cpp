#include "NeuralVisualizer.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    NeuralVisualizer::NeuralVisualizer (CortexiaAudioProcessor& p)
        : processor (p), vblank (this, [this] { update(); })
    {
        setOpaque (true);
        setTitle ("Output visualizer");
    }

    void NeuralVisualizer::update()
    {
        if (! processor.popVisuals (latest))
        {
            // Host stopped calling us: let the picture settle, then stop repainting.
            if (idleFrames > 120)
                return;
            ++idleFrames;
        }
        else
        {
            float peak = 0.0f;
            for (float v : latest.timeWaveform)
                peak = std::max (peak, std::abs (v));
            idleFrames = peak > 1.0e-4f || latest.activeVoices > 0 ? 0 : idleFrames + 1;
            if (idleFrames > 120)
                return;

            const float wanted = peak > 1.0e-3f ? std::min (0.9f / peak, 6.0f) : autoGain;
            autoGain += (wanted - autoGain) * 0.08f;

            head = (head + kTraces - 1) % kTraces;
            auto& trace = history[static_cast<size_t> (head)];
            for (size_t i = 0; i < kPoints; ++i)
                trace[i] = latest.timeWaveform[i * 2];
        }

        // Log-spaced partial groups; each bar shows the strongest partial it covers.
        for (int b = 0; b < kBars; ++b)
        {
            const auto edge = [] (int i) { return std::pow (512.0f, static_cast<float> (i) / kBars); };
            const int from = static_cast<int> (edge (b)) - 1, to = std::max (from + 1, static_cast<int> (edge (b + 1)) - 1);
            float m = 0.0f;
            for (int k = from; k < to && k < kMaxPartials; ++k)
                m = std::max (m, latest.partialMags[static_cast<size_t> (k)]);
            const float shown = std::cbrt (m);
            auto& bar = bars[static_cast<size_t> (b)];
            bar = idleFrames > 0 ? bar * 0.92f : std::max (shown, bar * 0.86f);
        }
        repaint();
    }

    void NeuralVisualizer::paint (juce::Graphics& g)
    {
        const auto area = getLocalBounds().toFloat();
        g.fillAll (colours::well);

        const float w = area.getWidth(), h = area.getHeight();
        const float horizon = h * 0.40f;

        // Back wall: the additive spectrum
        const float barWidth = w / kBars;
        juce::Path wall;
        for (int b = 0; b < kBars; ++b)
            if (const float v = bars[static_cast<size_t> (b)]; v > 0.004f)
                wall.addRectangle (static_cast<float> (b) * barWidth + 0.5f, horizon - v * horizon * 0.88f, barWidth - 1.0f, v * horizon * 0.88f);
        g.setGradientFill ({ colours::engineB, 0.0f, 0.0f, colours::engineA, 0.0f, horizon, false });
        g.fillPath (wall);
        g.setGradientFill ({ colours::engineA.withAlpha (0.28f), 0.0f, horizon, colours::engineA.withAlpha (0.0f), 0.0f, horizon + h * 0.16f, false });
        g.fillPath (wall, juce::AffineTransform::scale (1.0f, -0.45f, 0.0f, horizon));

        // Oscilloscope traces, oldest first, walking from the horizon towards the viewer
        for (int t = kTraces - 1; t >= 0; --t)
        {
            const auto& trace = history[static_cast<size_t> ((head + t) % kTraces)];
            const float depth = static_cast<float> (t) / (kTraces - 1);       // 0 = now
            const float scale = 1.0f / (1.0f + 1.5f * depth);
            const float y0 = horizon + (h * 0.70f - horizon) * (scale - 0.4f) / 0.6f + h * 0.06f;
            const float width = w * (0.94f * scale + 0.06f);
            const float height = h * 0.26f * scale * autoGain;

            juce::Path path;
            for (int i = 0; i < kPoints; ++i)
            {
                const float x = (w - width) * 0.5f + width * static_cast<float> (i) / (kPoints - 1);
                const float y = y0 - trace[static_cast<size_t> (i)] * height;
                i == 0 ? path.startNewSubPath (x, y) : path.lineTo (x, y);
            }

            const auto colour = colours::engineA.interpolatedWith (colours::engineB, std::min (1.0f, depth * 1.6f));
            if (t == 0)
            {
                g.setColour (colour.withAlpha (0.18f));
                g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved));
                g.setColour (colour.brighter (0.6f));
                g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
            }
            else
            {
                g.setColour (colour.withAlpha (0.62f * (1.0f - depth) + 0.05f));
                g.strokePath (path, juce::PathStrokeType (1.0f));
            }
        }
    }
}
