#include "PluginEditor.h"
#include "TestHelpers.h"

using namespace testing;

struct ThemeTests final : juce::UnitTest
{
    ThemeTests() : UnitTest ("Themes", "theme") {}

    using Vec = std::array<double, 3>;
    static Vec linear (juce::Colour c)
    {
        const auto f = [] (float v) { return v <= 0.04045f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
        return { f (c.getFloatRed()), f (c.getFloatGreen()), f (c.getFloatBlue()) };
    }

    // WCAG contrast ratio, 1 to 21
    static double contrast (juce::Colour a, juce::Colour b)
    {
        const auto lum = [] (juce::Colour c) { const auto v = linear (c); return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]; };
        const double x = lum (a), y = lum (b);
        return (std::max (x, y) + 0.05) / (std::min (x, y) + 0.05);
    }

    // Distance in OKLab times 100. Around 2 is just visible side by side.
    static double distance (juce::Colour a, juce::Colour b, bool redGreenBlind)
    {
        const auto lab = [redGreenBlind] (juce::Colour c)
        {
            auto v = linear (c);
            if (redGreenBlind)      // deuteranopia, after Machado et al. 2009
                v = { 0.367 * v[0] + 0.861 * v[1] - 0.228 * v[2], 0.280 * v[0] + 0.673 * v[1] + 0.047 * v[2], -0.012 * v[0] + 0.043 * v[1] + 0.969 * v[2] };
            const auto root = [] (double x) { return std::cbrt (std::max (0.0, x)); };
            const double l = root (0.4122 * v[0] + 0.5363 * v[1] + 0.0515 * v[2]), m = root (0.2119 * v[0] + 0.6807 * v[1] + 0.1074 * v[2]), s = root (0.0883 * v[0] + 0.2817 * v[1] + 0.6300 * v[2]);
            return Vec { 0.2105 * l + 0.7936 * m - 0.0041 * s, 1.9780 * l - 2.4286 * m + 0.4506 * s, 0.0259 * l + 0.7828 * m - 0.8087 * s };
        };
        const auto p = lab (a), q = lab (b);
        return 100.0 * std::sqrt ((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
    }

    static juce::Image picture (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); }

    static int differingPixels (const juce::Image& a, const juce::Image& b)
    {
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
        int n = 0;
        for (int j = 0; j < x.height; ++j)
            for (int i = 0; i < x.width; ++i)
                n += x.getPixelColour (i, j) != y.getPixelColour (i, j) ? 1 : 0;
        return n;
    }

    static void save (const juce::Image& image, const juce::String& name)
    {
        const auto folder = juce::SystemStats::getEnvironmentVariable ("CORTEXIA_SHOTS", {});
        if (folder.isEmpty())
            return;
        juce::FileOutputStream out (juce::File (folder).getChildFile (name + ".png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    static std::unique_ptr<CortexiaAudioProcessorEditor> open (CortexiaAudioProcessor& p)
    {
        return std::unique_ptr<CortexiaAudioProcessorEditor> (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
    }

    void runTest() override
    {
        using ui::Role;
        const juce::TemporaryFile temporary (".txt");
        const auto file = temporary.getFile();
        ui::theme::setFile (file);
        const auto& all = ui::theme::all();

        beginTest ("Every theme is readable and keeps the seven sources apart");
        for (const auto& t : all)
        {
            const auto needs = [&] (Role a, Role b, double least, const char* what)
            {
                const double c = contrast (t.get (a), t.get (b));
                expect (c >= least, juce::String (t.name) + ", " + what + ": " + juce::String (c, 2));
            };
            for (const auto ground : { Role::Panel, Role::Raised, Role::Well, Role::Background })
                needs (Role::Text, ground, 7.0, "text");
            for (const auto ground : { Role::Panel, Role::Well, Role::Background })
                needs (Role::Dim, ground, 4.5, "quiet text");
            needs (Role::Raised, Role::Background, 1.2, "header buttons");
            needs (Role::Dim, Role::Line, 3.8, "quiet text on a selected row");

            const Role sources[] { Role::EngineA, Role::EngineB, Role::Filter, Role::Envelope, Role::Lfo, Role::Macro, Role::Midi };
            for (const auto s : sources)
            {
                needs (s, Role::Panel, 3.0, "accent");
                needs (Role::Well, s, 4.4, "text on a lit button");
                for (const auto o : sources)
                    if (s < o)
                        expectGreaterThan (distance (t.get (s), t.get (o), false), 7.5, juce::String (t.name) + " " + juce::String ((int) s) + "/" + juce::String ((int) o));
            }
            expectGreaterThan (distance (t.get (Role::EngineA), t.get (Role::EngineB), true), 10.0, juce::String (t.name) + ": engines, red-green blind");
        }

        beginTest ("Switching while open looks the same as opening in that theme");
        {
            CortexiaAudioProcessor p;
            p.presets.loadPreset (2);
            setParam (p, params::engA_morph, 0.4f);
            p.state.matrix.setSlot (20, { ModSource::Env2, false, params::flt1_cutoff, 0.35f });
            ui::theme::select (0);
            const auto live = open (p);
            for (int i = (int) all.size(); --i >= 0;)
            {
                live->getHeader().onTheme (i);
                const auto fresh = open (p);        // reads the choice back from the file
                expectEquals (ui::theme::current(), i);
                for (int page = 0; page < 5; ++page)
                {
                    live->getDeck().showPage (page);
                    fresh->getDeck().showPage (page);
                    const auto a = picture (*live);
                    expectEquals (differingPixels (a, picture (*fresh)), 0, juce::String (all[(size_t) i].name) + " page " + juce::String (page));
                }
                for (auto* e : { live.get(), fresh.get() })
                    e->getBrowser().open();
                expectEquals (differingPixels (picture (*live), picture (*fresh)), 0, juce::String (all[(size_t) i].name) + " browser");
                save (picture (*live), "browser-" + juce::String (all[(size_t) i].name));
                live->getBrowser().close();
                fresh->getBrowser().close();
                for (auto* e : { live.get(), fresh.get() })
                    e->getWavetableEditor().open();
                expectEquals (differingPixels (picture (*live), picture (*fresh)), 0, juce::String (all[(size_t) i].name) + " wavetable editor");
                save (live->createComponentSnapshot (live->getLocalBounds(), true, 1.5f), "wavetable-" + juce::String (all[(size_t) i].name));
                live->getWavetableEditor().close();

            }
        }

        beginTest ("Every theme paints a playing patch");
        for (int i = 0; i < (int) all.size(); ++i)
        {
            CortexiaAudioProcessor p;
            p.presets.loadPreset (2);
            setParam (p, params::engB_unison_v, 3.0f);
            ui::theme::select (i);
            expect (ui::theme::save().wasOk());
            const auto editor = open (p);
            render (p, 24000, { on (0, 40), on (0, 47), on (0, 52) }, 48000.0, 800, [&] (int) { editor->getVisualizer().update(); });
            editor->getDeck().showPage (i % 5);
            save (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.5f), "theme-" + juce::String (all[(size_t) i].name));
        }

        beginTest ("The theme panel: a slide per theme, arrow keys try the next one");
        {
            ui::theme::select (0);
            ui::CortexiaLookAndFeel look;
            std::vector<int> picked;
            ui::ThemePanel panel ([&] (int i) { picked.push_back (i); ui::theme::select (i); });
            panel.setLookAndFeel (&look);
            expectEquals (panel.getNumChildComponents(), (int) all.size());
            save (panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f), "theme-panel");
            expect (! panel.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
            panel.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            panel.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            panel.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expect (picked == std::vector<int> { 1, 2, 1 });
            panel.setLookAndFeel (nullptr);
        }

        beginTest ("A missing or unknown choice keeps the current theme, a failed save says so");
        {
            ui::theme::select (3);
            file.replaceWithText ("Not a theme");
            ui::theme::load();
            expectEquals (ui::theme::current(), 3);
            file.deleteFile();
            ui::theme::load();
            expectEquals (ui::theme::current(), 3);
            ui::theme::setFile (juce::File::getSpecialLocation (juce::File::tempDirectory));    // a folder, so it cannot be written
            expect (ui::theme::save().failed());
        }
        ui::theme::setFile (juce::File::createTempFile (".txt"));
        ui::theme::select (0);
    }
};

static ThemeTests themeTests;
