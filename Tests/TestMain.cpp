#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

// Usage: CortexiaTests [category]
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    struct Runner final : juce::UnitTestRunner
    {
        void logMessage (const juce::String& m) override { std::cout << m << std::endl; }
    } runner;
    runner.setAssertOnFailure (false);

    if (argc > 1)
        runner.runTestsInCategory (argv[1]);
    else
        runner.runAllTests();

    int failures = 0, passes = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        failures += runner.getResult (i)->failures;
        passes += runner.getResult (i)->passes;
    }
    std::cout << passes << " checks passed, " << failures << " failed" << std::endl;
    return failures == 0 && passes > 0 ? 0 : 1;
}
