#include "MsegEditor.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    static constexpr int kGridX = 16, kGridY = 8;

    MsegEditor::MsegEditor (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("LFO shape editor");
        setIndex (0);
        startTimerHz (15);
    }

    void MsegEditor::setIndex (int i)
    {
        index = i;
        node = segment = -1;
        dragging = false;
        shape = processor.state.getMseg (index);
        repaint();
    }

    void MsegEditor::setShape (MsegShape s)
    {
        shape = std::move (s);
        node = segment = -1;
        commit();
    }

    void MsegEditor::commit()
    {
        processor.state.setMseg (index, shape);
        repaint();
    }

    void MsegEditor::timerCallback()
    {
        if (dragging)
            return;
        if (auto now = processor.state.getMseg (index); now.nodes != shape.nodes)
        {
            shape = std::move (now);
            node = segment = -1;
            repaint();
        }
    }

    juce::Rectangle<float> MsegEditor::plot() const { return getLocalBounds().toFloat().reduced (8.0f); }

    juce::Point<float> MsegEditor::toScreen (float time, float value) const
    {
        const auto r = plot();
        return { r.getX() + time * r.getWidth(), r.getBottom() - value * r.getHeight() };
    }

    int MsegEditor::nodeAt (juce::Point<float> p) const
    {
        int best = -1;
        float distance = 10.0f;
        for (int i = 0; i < static_cast<int> (shape.nodes.size()); ++i)
        {
            const auto& n = shape.nodes[static_cast<size_t> (i)];
            if (const float d = toScreen (n.time, n.value).getDistanceFrom (p); d < distance)
            {
                distance = d;
                best = i;
            }
        }
        return best;
    }

    int MsegEditor::segmentAt (juce::Point<float> p) const
    {
        const auto r = plot();
        const float t = (p.x - r.getX()) / r.getWidth();
        if (t < 0.0f || t > 1.0f)
            return -1;
        for (int i = 0; i + 1 < static_cast<int> (shape.nodes.size()); ++i)
            if (t >= shape.nodes[static_cast<size_t> (i)].time && t <= shape.nodes[static_cast<size_t> (i + 1)].time
                && std::abs (toScreen (t, shape.evaluate (t)).y - p.y) < 12.0f)
                return i;
        return -1;
    }

    void MsegEditor::mouseMove (const juce::MouseEvent& e)
    {
        node = nodeAt (e.position);
        segment = node < 0 ? segmentAt (e.position) : -1;
        setMouseCursor (node >= 0 ? juce::MouseCursor::PointingHandCursor
                                  : segment >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }

    void MsegEditor::mouseExit (const juce::MouseEvent&)
    {
        if (! dragging)
            node = segment = -1;
        repaint();
    }

    void MsegEditor::mouseDown (const juce::MouseEvent& e)
    {
        mouseMove (e);
        dragging = node >= 0 || segment >= 0;
        if (segment >= 0)
            dragTension = shape.nodes[static_cast<size_t> (segment)].curveTension;
    }

    void MsegEditor::mouseDrag (const juce::MouseEvent& e)
    {
        if (! dragging)
            return;
        const auto r = plot();

        if (node >= 0)
        {
            const auto i = static_cast<size_t> (node);
            float t = std::clamp ((e.position.x - r.getX()) / r.getWidth(), 0.0f, 1.0f);
            float v = std::clamp ((r.getBottom() - e.position.y) / r.getHeight(), 0.0f, 1.0f);
            if (e.mods.isShiftDown())
            {
                t = std::round (t * kGridX) / kGridX;
                v = std::round (v * kGridY) / kGridY;
            }
            // The outer nodes stay on the edges and no node can pass its neighbour.
            const bool first = i == 0, final_ = i + 1 == shape.nodes.size();
            shape.nodes[i].time = first ? 0.0f : final_ ? 1.0f : std::clamp (t, shape.nodes[i - 1].time, shape.nodes[i + 1].time);
            shape.nodes[i].value = v;
        }
        else
        {
            auto& s = shape.nodes[static_cast<size_t> (segment)];
            const bool rising = shape.nodes[static_cast<size_t> (segment + 1)].value >= s.value;
            const float delta = static_cast<float> (e.getDistanceFromDragStartY()) / 90.0f;
            s.curveTension = std::clamp (dragTension + (rising ? delta : -delta), -1.0f, 1.0f);
        }
        commit();
    }

    void MsegEditor::mouseUp (const juce::MouseEvent&) { dragging = false; }

    void MsegEditor::mouseDoubleClick (const juce::MouseEvent& e)
    {
        dragging = false;
        if (const int hit = nodeAt (e.position); hit >= 0)
        {
            if (hit > 0 && hit + 1 < static_cast<int> (shape.nodes.size()))
                shape.nodes.erase (shape.nodes.begin() + hit);
        }
        else if (shape.nodes.size() < MsegShape::kMaxNodes)
        {
            const auto r = plot();
            const MsegNode added { std::clamp ((e.position.x - r.getX()) / r.getWidth(), 0.0f, 1.0f),
                                   std::clamp ((r.getBottom() - e.position.y) / r.getHeight(), 0.0f, 1.0f), 0.0f };
            auto at = std::upper_bound (shape.nodes.begin() + 1, shape.nodes.end() - 1, added,
                                        [] (const MsegNode& a, const MsegNode& b) { return a.time < b.time; });
            shape.nodes.insert (at, added);
        }
        node = segment = -1;
        commit();
    }

    void MsegEditor::paint (juce::Graphics& g)
    {
        g.setColour (colours::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        const auto r = plot();

        for (int i = 0; i <= kGridX; ++i)
        {
            g.setColour (colours::line.withAlpha (i % 4 == 0 ? 0.6f : 0.25f));
            g.fillRect (r.getX() + r.getWidth() * static_cast<float> (i) / kGridX, r.getY(), 1.0f, r.getHeight());
        }
        for (int i = 0; i <= kGridY; i += 2)
        {
            g.setColour (colours::line.withAlpha (i == kGridY / 2 ? 0.6f : 0.25f));
            g.fillRect (r.getX(), r.getY() + r.getHeight() * static_cast<float> (i) / kGridY, r.getWidth(), 1.0f);
        }

        juce::Path curve;
        for (size_t i = 0; i < shape.nodes.size(); ++i)
        {
            const auto& n = shape.nodes[i];
            if (i == 0)
                curve.startNewSubPath (toScreen (n.time, n.value));
            if (i + 1 == shape.nodes.size())
                break;
            const auto& next = shape.nodes[i + 1];
            for (int s = 1; s <= 24; ++s)
            {
                const float t = static_cast<float> (s) / 24.0f;
                curve.lineTo (toScreen (math::lerp (n.time, next.time, t), math::lerp (n.value, next.value, MsegShape::bend (t, n.curveTension))));
            }
        }
        auto fill = curve;
        fill.lineTo (r.getBottomRight());
        fill.lineTo (r.getBottomLeft());
        fill.closeSubPath();
        g.setColour (colours::lfo.withAlpha (0.13f));
        g.fillPath (fill);
        g.setColour (segment >= 0 ? colours::lfo.brighter (0.5f) : colours::lfo);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));

        for (int i = 0; i < static_cast<int> (shape.nodes.size()); ++i)
        {
            const auto& n = shape.nodes[static_cast<size_t> (i)];
            const float size = i == node ? 12.0f : 9.0f;
            const auto dot = juce::Rectangle<float> (size, size).withCentre (toScreen (n.time, n.value));
            g.setColour (i == node ? juce::Colours::white : colours::well);
            g.fillEllipse (dot);
            g.setColour (colours::lfo);
            g.drawEllipse (dot, 1.8f);
        }
    }
}
