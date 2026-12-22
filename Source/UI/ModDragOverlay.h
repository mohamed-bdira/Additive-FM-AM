#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "CortexiaLookAndFeel.h"
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // Drag-and-drop payload: "mod:<ModSource index>"
    juce::var makeModPayload (ModSource);
    ModSource parseModPayload (const juce::var&);

    // Adds a connection at a sensible first depth, unless there is one already. Says so if the matrix is full.
    void connectSource (CortexiaAudioProcessor&, ModSource, int paramIndex, juce::Component*);

    // A small coloured tag you drag onto a knob to connect that source to it.
    class ModSourcePill final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ModSourcePill (ModSource, juce::String label = {});
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }

    private:
        ModSource source;
        juce::String text;
    };

    // A labelled rotary bound to one parameter. Shows its modulation as arcs around the dial, takes
    // dropped pills, and lets each connection's depth be dragged by its dot.
    class ModKnob final : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        ModKnob (CortexiaAudioProcessor&, int paramIndex, juce::String label, const juce::Colour& accent);
        ~ModKnob() override;

        void resized() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;

        bool isInterestedInDragSource (const SourceDetails&) override;
        void itemDragEnter (const SourceDetails&) override { hovering = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { hovering = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

        void setLabel (const juce::String&);
        std::function<void()> onRename;    // adds "Rename..." to the menu when set

        bool acceptsModulation() const noexcept { return params::isModulatable (index); }
        juce::Rectangle<int> getDialBounds() const { return slider.getBounds(); }

    private:
        struct Dial final : juce::Slider
        {
            std::function<void()> onContextMenu;
            void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) onContextMenu(); else juce::Slider::mouseDown (e); }
            void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseDrag (e); }
            void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseUp (e); }
        };

        // Sits over the lower part of the dial, one dot per connection.
        struct DepthDots final : juce::Component, juce::SettableTooltipClient
        {
            explicit DepthDots (ModKnob& k) : owner (k) {}
            void paint (juce::Graphics&) override;
            bool hitTest (int x, int y) override { return dotAt (x, y) >= 0; }
            void mouseMove (const juce::MouseEvent&) override;
            void mouseDown (const juce::MouseEvent&) override;
            void mouseDrag (const juce::MouseEvent&) override;
            void mouseUp (const juce::MouseEvent&) override;
            juce::Rectangle<float> dotBounds (int i) const;
            int dotAt (int x, int y) const;
            ModKnob& owner;
            int dragging = -1;
            float startDepth = 0.0f;
        };

        void timerCallback() override;
        void refreshConnections();
        void showMenu();
        bool showingValue() const;

        struct Connection
        {
            int slot;
            ModSlot mod;
            bool operator== (const Connection& o) const noexcept { return slot == o.slot && mod == o.mod; }
        };

        CortexiaAudioProcessor& processor;
        const int index;
        juce::String label;
        Dial slider;
        DepthDots dots { *this };
        std::unique_ptr<juce::SliderParameterAttachment> attachment;
        std::vector<Connection> connections;
        bool hovering = false, wasShowingValue = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModKnob)
    };

    // Sits above everything and, while a pill is being dragged, rings every knob it can land on.
    class ModDragOverlay final : public juce::Component
    {
    public:
        explicit ModDragOverlay (juce::Component& searchRoot);
        void begin (ModSource);
        void end();
        void paint (juce::Graphics&) override;

    private:
        juce::Component& root;
        ModSource active = ModSource::None;
    };
}
