// Renders the LlamaCrusher editor to a PNG, for reviewing the GUI without a host.
//
// Usage: LlamaCrusherSnapshot <out.png> [scale = 2] [program = 0]

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: LlamaCrusherSnapshot <out.png> [scale] [program]" << std::endl;
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto scale = argc > 2 ? (float) std::atof (argv[2]) : 2.0f;
    const auto program = argc > 3 ? std::atoi (argv[3]) : 0;

    LlamaCrusherProcessor processor;
    processor.setCurrentProgram (program);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setSize (LlamaCrusherEditor::baseWidth, LlamaCrusherEditor::baseHeight);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.deleteFile();

    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;

    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
    {
        std::cerr << "could not write " << out.getFullPathName() << std::endl;
        return 1;
    }

    std::cout << out.getFullPathName() << std::endl;
    return 0;
}
