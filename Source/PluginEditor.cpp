#include "PluginEditor.h"

using namespace cortexia::ui;

static const char kTypingKeys[] = "awsedftgyhujkolp;";   // C to E, an octave and a third up

CortexiaAudioProcessorEditor::CortexiaAudioProcessorEditor (CortexiaAudioProcessor& p)
    : AudioProcessorEditor (p), processor (p), header (p), engineA (p), hub (p), engineB (p), sources (p), filters (p), macros (p), deck (p), wavetableEditor (p), browser (p)
{
    typedNotes.fill (-1);
    header.onTheme = [this] (int i)
    {
        theme::select (i);
        followTheme();
        if (const auto r = theme::save(); r.failed())
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Theme not remembered").withMessage (r.getErrorMessage())
                                              .withButton ("OK").withAssociatedComponent (this), nullptr);
    };
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (content);
    for (auto* c : std::initializer_list<juce::Component*> { &header, &engineA, &hub, &engineB, &sources, &filters, &macros, &deck })
        content.addAndMakeVisible (c);
    content.addChildComponent (wavetableEditor);
    content.addChildComponent (browser);
    content.addChildComponent (overlay);
    header.onBrowse = [this] { browser.isVisible() ? browser.close() : browser.open(); };
    engineB.onEdit = [this] { wavetableEditor.open(); };
    wavetableEditor.onSaved = [this] { engineB.refreshTables(); };
    wavetableEditor.onToggle = [this] (bool isOpen)
    {
        // It covers these. Hidden, they also stop being targets for dragged modulation.
        for (auto* c : std::initializer_list<juce::Component*> { &engineA, &hub, &engineB, &sources, &filters })
            c->setVisible (! isOpen);
        if (! isOpen)
            grabKeyboardFocus();
    };
    browser.onClose = [this] { grabKeyboardFocus(); };

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (kWidth * 3 / 4, kHeight * 3 / 4, kWidth * 2, kHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);
    setSize (kWidth, kHeight);

    // Everything, the visualizer included, is composited on the GPU. Falls back to software
    // painting by itself where no context can be created.
    openGl.setContinuousRepainting (false);
    openGl.attachTo (*this);
    startTimerHz (15);
}

CortexiaAudioProcessorEditor::~CortexiaAudioProcessorEditor()
{
    stopTimer();
    openGl.detach();
    releaseTypedNotes();
    setLookAndFeel (nullptr);
}

void CortexiaAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (colours::background); }

void CortexiaAudioProcessorEditor::resized()
{
    content.setBounds (0, 0, kWidth, kHeight);
    content.setTransform (juce::AffineTransform::scale (static_cast<float> (getWidth()) / kWidth, static_cast<float> (getHeight()) / kHeight));
    header.setBounds (0, 0, 1280, 56);
    engineA.setBounds (0, 56, 460, 340);
    hub.setBounds (460, 56, 360, 340);
    engineB.setBounds (820, 56, 460, 340);
    sources.setBounds (0, 396, 320, 134);
    filters.setBounds (320, 396, 960, 134);
    macros.setBounds (0, 530, 320, 270);
    deck.setBounds (320, 530, 960, 270);
    wavetableEditor.setBounds (0, 56, kWidth, 474);
    browser.setBounds (0, 56, kWidth, kHeight - 56);
    overlay.setBounds (0, 0, kWidth, kHeight);
}

void CortexiaAudioProcessorEditor::followTheme()
{
    if (shownTheme == theme::current())
        return;
    shownTheme = theme::current();
    lookAndFeel.applyPalette();
    theme::refresh (*this);
}

void CortexiaAudioProcessorEditor::timerCallback()
{
    followTheme();      // another Cortexia window may have changed it
    const auto& s = hub.visualizer.getSnapshot();
    header.setReadout (s.activeVoices, s.cpuLoadPercent);
}

void CortexiaAudioProcessorEditor::dragOperationStarted (const juce::DragAndDropTarget::SourceDetails& d) { overlay.begin (parseModPayload (d.description)); }
void CortexiaAudioProcessorEditor::dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&) { overlay.end(); }

//==============================================================================
bool CortexiaAudioProcessorEditor::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.isKeyCode ('Z') || k.isKeyCode ('Y')))
    {
        if (k.isKeyCode ('Y') || k.getModifiers().isShiftDown())
            processor.history.redo();
        else
            processor.history.undo();
        return true;
    }
    if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown() || k.getModifiers().isAltDown())
        return false;
    const auto c = juce::CharacterFunctions::toLowerCase (static_cast<juce::juce_wchar> (k.getKeyCode()));
    if (c == 'z' || c == 'x')
    {
        releaseTypedNotes();
        typingOctave = juce::jlimit (0, 8, typingOctave + (c == 'z' ? -1 : 1));
        return true;
    }
    return juce::String (kTypingKeys).containsChar (c);    // notes themselves come from keyStateChanged
}

bool CortexiaAudioProcessorEditor::keyStateChanged (bool)
{
    if (juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown())
        return false;
    bool used = false;
    for (size_t i = 0; i < typedNotes.size(); ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (kTypingKeys[i]);
        if (down == (typedNotes[i] >= 0))
            continue;
        if (down)
        {
            typedNotes[i] = std::min (127, 12 * (typingOctave + 1) + static_cast<int> (i));
            processor.playFromUi (juce::MidiMessage::noteOn (1, typedNotes[i], 0.8f));
        }
        else
        {
            processor.playFromUi (juce::MidiMessage::noteOff (1, typedNotes[i]));
            typedNotes[i] = -1;
        }
        used = true;
    }
    return used;
}

void CortexiaAudioProcessorEditor::focusLost (FocusChangeType) { releaseTypedNotes(); }

void CortexiaAudioProcessorEditor::releaseTypedNotes()
{
    for (auto& n : typedNotes)
        if (n >= 0)
        {
            processor.playFromUi (juce::MidiMessage::noteOff (1, n));
            n = -1;
        }
}
