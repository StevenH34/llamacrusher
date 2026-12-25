#include "PluginProcessor.h"

#include <juce_events/juce_events.h>

int main()
{
    // Some tests construct the processor, which uses message-thread facilities.
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Keep tests away from the user's real settings and preset folders.
    const juce::TemporaryFile settings ("LlamaCrusherTestSettings");
    settings.getFile().createDirectory();
    LlamaCrusherProcessor::setSettingsFolderForTesting (settings.getFile());

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("LlamaCrusher");

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    settings.getFile().deleteRecursively();

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
