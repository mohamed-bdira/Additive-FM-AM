#include "PresetBrowser.h"
#include "CortexiaLookAndFeel.h"

namespace cortexia::ui
{
    static constexpr int kStarWidth = 44, kSidebar = 190;

    static void showError (juce::Component* c, const juce::String& title, const juce::Result& r)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (title).withMessage (r.getErrorMessage())
                                          .withButton ("OK").withAssociatedComponent (c), nullptr);
    }

    PresetBrowser::PresetBrowser (CortexiaAudioProcessor& p) : processor (p)
    {
        setTitle ("Preset browser");
        setVisible (false);

        searchBox.setFont (font (16.0f));
        searchBox.setIndents (10, 7);
        searchBox.setTitle ("Search presets");
        searchBox.onTextChange = [this] { refresh(); };
        searchBox.onEscapeKey = [this] { searchBox.isEmpty() ? close() : setSearch ({}); };
        searchBox.onReturnKey = [this] { if (! shown.empty()) { list.selectRow (0); list.grabKeyboardFocus(); } };
        done.onClick = [this] { close(); };
        addAndMakeVisible (searchBox);
        addAndMakeVisible (done);

        sectionNames = { "All presets", "Favourites" };
        for (const auto& i : processor.presets.getLibrary())
            if (i.category.isNotEmpty() && i.category != PresetManager::kUserCategory)
                sectionNames.addIfNotAlreadyThere (i.category);
        sectionNames.add (PresetManager::kUserCategory);
        for (int s = 0; s < sectionNames.size(); ++s)
        {
            auto* b = sections.add (new juce::TextButton (sectionNames[s]));
            b->setRadioGroupId (5);
            b->setClickingTogglesState (true);
            b->onClick = [this, s] { setSection (s); };
            addAndMakeVisible (b);
        }
        sections[0]->setToggleState (true, juce::dontSendNotification);

        for (const char* t : { "arp", "sub", "airy", "bright", "dark", "wide", "moving", "slow", "short", "mono", "gritty", "FM", "metallic", "inharmonic", "chord color", "echo", "spacious" })
        {
            auto* b = tags.add (new juce::TextButton (t));
            b->setTooltip (juce::String ("Add or remove \"") + t + "\" in the search");
            b->onClick = [this, t] { toggleTag (t); };
            addAndMakeVisible (b);
        }

        list.setModel (this);
        list.setRowHeight (31);
        list.setTitle ("Presets");
        tint (list, juce::ListBox::backgroundColourId, colours::well);
        addAndMakeVisible (list);
        lookAndFeelChanged();
    }

    // The search box keeps its own copies of these two colours.
    void PresetBrowser::lookAndFeelChanged()
    {
        searchBox.setTextToShowWhenEmpty ("Search names, categories and tags", colours::dim);
        searchBox.applyColourToAllText (colours::text);
    }

    PresetBrowser::~PresetBrowser()
    {
        stopTimer();
        list.setModel (nullptr);
    }

    void PresetBrowser::open()
    {
        processor.presets.refreshUserPresets();
        refresh();
        setVisible (true);
        toFront (false);
        if (searchBox.isShowing())
            searchBox.grabKeyboardFocus();
        startTimerHz (10);
    }

    void PresetBrowser::close()
    {
        stopTimer();
        setVisible (false);
        if (onClose)
            onClose();
    }

    void PresetBrowser::setSearch (const juce::String& text) { searchBox.setText (text, false); refresh(); }

    void PresetBrowser::setSection (int s)
    {
        section = s;
        sections[s]->setToggleState (true, juce::dontSendNotification);
        refresh();
    }

    // Tags are ordinary search words, so a chip is a shortcut for typing one.
    void PresetBrowser::toggleTag (const juce::String& tag)
    {
        const auto padded = " " + searchBox.getText().trim() + " ";
        const auto text = padded.containsIgnoreCase (" " + tag + " ") ? padded.replace (" " + tag + " ", " ", true) : padded + tag;
        setSearch (text.trim());
    }

    const PresetManager::Info& PresetBrowser::info (int row) const
    {
        return processor.presets.getLibrary()[static_cast<size_t> (shown[static_cast<size_t> (row)])];
    }

    void PresetBrowser::refresh()
    {
        const auto text = searchBox.getText();
        shown = processor.presets.search (text, section >= 2 ? sectionNames[section] : juce::String(), section == 1);
        for (auto* b : tags)
            b->setToggleState ((" " + text + " ").containsIgnoreCase (" " + b->getButtonText() + " "), juce::dontSendNotification);

        list.updateContent();
        list.deselectAllRows();
        const int current = processor.presets.getCurrentIndex();
        for (int r = 0; r < getNumShown(); ++r)
            if (shown[static_cast<size_t> (r)] == current)
                list.selectRow (r);
        list.repaint();
        repaint();
    }

    // Undo, A/B and the header's arrows can change the patch while the browser is open.
    void PresetBrowser::timerCallback()
    {
        if (const auto n = processor.presets.getCurrentName(); n != playing)
        {
            playing = n;
            refresh();
        }
    }

    void PresetBrowser::selectedRowsChanged (int row)
    {
        if (! juce::isPositiveAndBelow (row, getNumShown()))
            return;
        const int index = shown[static_cast<size_t> (row)];
        if (index == processor.presets.getCurrentIndex())
            return;
        justLoaded = row;
        bool loaded = true;
        processor.history.perform ("Load preset", [&] { loaded = processor.presets.loadPreset (index); });
        playing = processor.presets.getCurrentName();
        if (! loaded)
            showError (this, "Preset not loaded", juce::Result::fail ("The file is damaged or was made by a newer version of Cortexia."));
    }

    juce::String PresetBrowser::getNameForRow (int row)
    {
        return juce::isPositiveAndBelow (row, getNumShown()) ? info (row).name + (info (row).favourite ? ", favourite" : "") : juce::String();
    }

    void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            showRowMenu (row);
        else if (e.x < kStarWidth)
        {
            if (const auto r = processor.presets.setFavourite (shown[static_cast<size_t> (row)], ! info (row).favourite); r.failed())
                showError (this, "Favourite not saved", r);
            section == 1 ? refresh() : list.repaintRow (row);
        }
        else if (std::exchange (justLoaded, -1) != row && e.getNumberOfClicks() == 1)
        {
            // Clicking the current preset puts it back to how it was saved
            processor.history.perform ("Reload preset", [&] { processor.presets.loadPreset (shown[static_cast<size_t> (row)]); });
        }
    }

    void PresetBrowser::showRowMenu (int row)
    {
        const auto item = info (row);
        const int index = shown[static_cast<size_t> (row)];
        const bool user = item.file != juce::File();
        juce::PopupMenu menu;
        menu.addSectionHeader (item.name);
        menu.addItem (1, item.favourite ? "Remove from favourites" : "Add to favourites");
        menu.addItem (2, "Show file", user);
        menu.addItem (3, "Delete...", user);
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<PresetBrowser> (this), item, index] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& presets = safe->processor.presets;
            if (r == 1)
                if (const auto result = presets.setFavourite (index, ! item.favourite); result.failed())
                    showError (safe, "Favourite not saved", result);
            if (r == 2)
                item.file.revealToUser();
            if (r == 3)
                juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Delete \"" + item.name + "\"?").withMessage ("The preset file moves to the bin.")
                    .withButton ("Delete").withButton ("Cancel").withAssociatedComponent (safe.getComponent()), [safe, item] (int answer)
                {
                    if (answer != 1 || safe == nullptr)
                        return;
                    // Look the file up again: the list may have changed while the question was open.
                    const auto& all = safe->processor.presets.getLibrary();
                    for (size_t i = 0; i < all.size(); ++i)
                        if (all[i].file == item.file)
                        {
                            if (const auto result = safe->processor.presets.deleteUserPreset (static_cast<int> (i)); result.failed())
                                showError (safe, "Preset not deleted", result);
                            break;
                        }
                    safe->refresh();
                });
            safe->refresh();
        });
    }

    void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, getNumShown()))
            return;
        const auto& i = info (row);
        const auto r = juce::Rectangle<int> (w, h);
        if (selected)
        {
            g.setColour (colours::line);
            g.fillRoundedRectangle (r.toFloat().reduced (3.0f, 1.0f), 4.0f);
        }

        juce::Path star;
        star.addStar ({ kStarWidth * 0.5f, static_cast<float> (h) * 0.5f }, 5, 3.4f, 7.2f);
        g.setColour (i.favourite ? colours::envelope : colours::dim.withAlpha (0.45f));
        i.favourite ? g.fillPath (star) : g.strokePath (star, juce::PathStrokeType (1.1f));

        g.setFont (font (15.5f, selected));
        g.setColour (colours::text);
        g.drawText (i.name, kStarWidth, 0, 230, h, juce::Justification::centredLeft);
        g.setFont (font (13.5f));
        g.setColour (selected ? colours::text : colours::filter);
        g.drawText (i.category, kStarWidth + 240, 0, 80, h, juce::Justification::centredLeft);
        g.setColour (colours::dim);
        g.drawText (i.tags.joinIntoString (", "), kStarWidth + 330, 0, w - kStarWidth - 345, h, juce::Justification::centredLeft);
    }

    void PresetBrowser::paint (juce::Graphics& g)
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
    }

    bool PresetBrowser::keyPressed (const juce::KeyPress& k)
    {
        if (k == juce::KeyPress::escapeKey)
        {
            close();
            return true;
        }
        return false;       // letters go on to the editor, which plays them as notes
    }

    void PresetBrowser::resized()
    {
        auto r = getLocalBounds().reduced (16, 14);
        auto side = r.removeFromLeft (kSidebar);
        r.removeFromLeft (16);
        for (int s = 0; s < sections.size(); ++s)
        {
            if (s == 2 || s == sections.size() - 1)
                side.removeFromTop (12);
            sections[s]->setBounds (side.removeFromTop (32));
            side.removeFromTop (4);
        }

        auto top = r.removeFromTop (34);
        done.setBounds (top.removeFromRight (74));
        top.removeFromRight (10);
        searchBox.setBounds (top);
        r.removeFromTop (10);
        auto chips = r.removeFromTop (24);
        const float w = static_cast<float> (chips.getWidth()) / static_cast<float> (tags.size());
        for (int t = 0; t < tags.size(); ++t)
            tags[t]->setBounds (juce::Rectangle<float> (static_cast<float> (chips.getX()) + w * static_cast<float> (t), static_cast<float> (chips.getY()), w - 4.0f, 24.0f).toNearestInt());
        r.removeFromTop (10);
        list.setBounds (r);
    }
}
