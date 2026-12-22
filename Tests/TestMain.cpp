#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include "UI/Theme.h"

// Usage: CortexiaTests [category]. Benchmarks only run when asked for: CortexiaTests bench
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::TemporaryFile themeChoice (".txt");      // never the one in use on this computer
    cortexia::ui::theme::setFile (themeChoice.getFile());

    struct Runner final : juce::UnitTestRunner
    {
        void logMessage (const juce::String& m) override { std::cout << m << std::endl; }
    } runner;
    runner.setAssertOnFailure (false);

    if (argc > 1)
        runner.runTestsInCategory (argv[1]);
    else
    {
        juce::Array<juce::UnitTest*> tests;
        for (auto* t : juce::UnitTest::getAllTests())
            if (t->getCategory() != "bench")
                tests.add (t);
        runner.runTests (tests);
    }

    int failures = 0, passes = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        failures += runner.getResult (i)->failures;
        passes += runner.getResult (i)->passes;
    }
    std::cout << passes << " checks passed, " << failures << " failed" << std::endl;
    return failures == 0 && passes > 0 ? 0 : 1;
}
