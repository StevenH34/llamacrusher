#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "SettingsFolder.h"
#include "gui/Menus.h"
#include "presets/FactoryPresets.h"

#include <juce_audio_processors/juce_audio_processors.h>

using llama::params::Slot;

class EditorTests final : public juce::UnitTest
{
public:
    EditorTests() : UnitTest ("Editor", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Builds at the base size with every control inside the panel");
        {
            LlamaCrusherProcessor proc;
            proc.setUiScale (1.0f);
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& editor = dynamic_cast<LlamaCrusherEditor&> (*base);

            expectEquals (editor.getWidth(), LlamaCrusherEditor::baseWidth);
            expectEquals (editor.getHeight(), LlamaCrusherEditor::baseHeight);

            const juce::Rectangle<int> frame (0, 0, LlamaCrusherEditor::baseWidth, LlamaCrusherEditor::baseHeight);

            for (auto* knob : editor.getKnobs())
            {
                expect (knob != nullptr);
                expect (frame.contains (knob->getBounds()), knob->getTitle());
            }
        }

        beginTest ("Knobs drive their parameters and show the value");
        {
            LlamaCrusherProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& editor = dynamic_cast<LlamaCrusherEditor&> (*base);

            llama::gui::Knob* cutoffKnob = nullptr;
            for (auto* k : editor.getKnobs())
                if (k->getParameter().getParameterID() == "cutoff")
                    cutoffKnob = k;

            expect (cutoffKnob != nullptr);

            // Accessibility handlers exist only for components on screen.
            editor.addToDesktop (0);
            auto* handler = cutoffKnob->getAccessibilityHandler();
            expect (handler != nullptr && handler->getValueInterface() != nullptr);

            if (handler == nullptr || handler->getValueInterface() == nullptr)
                return;

            handler->getValueInterface()->setValue (0.5);
            expectWithinAbsoluteError (proc.getSlotValues()[(size_t) llama::params::index (Slot::cutoff)], 0.5f, 1.0e-6f);
            expectEquals (editor.getDisplay().getShownText(), juce::String ("Cutoff: 1278 Hz"));
            expectEquals (handler->getValueInterface()->getCurrentValueAsString(), juce::String ("1278 Hz"));

            // Host-side changes reach the knob.
            proc.getState().getParameter ("cutoff")->setValueNotifyingHost (0.25f);
            expectWithinAbsoluteError (cutoffKnob->getNormalisedValue(), 0.25f, 1.0e-6f);
        }

        beginTest ("Program changes update the readout");
        {
            LlamaCrusherProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& editor = dynamic_cast<LlamaCrusherEditor&> (*base);

            proc.setCurrentProgram (4);
            editor.getDisplay().refresh();
            expectEquals (editor.getDisplay().getShownText(), juce::String (llama::presets::factoryPresets()[4].name));
        }

        beginTest ("Resizing scales the content and is remembered");
        {
            LlamaCrusherProcessor proc;
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
                editor->setSize (LlamaCrusherEditor::baseWidth * 2, LlamaCrusherEditor::baseHeight * 2);
            }
            expectWithinAbsoluteError (proc.getUiScale(), 2.0f, 1.0e-6f);

            juce::MemoryBlock blob;
            proc.getStateInformation (blob);
            LlamaCrusherProcessor restored;
            restored.setStateInformation (blob.getData(), (int) blob.getSize());
            expectWithinAbsoluteError (restored.getUiScale(), 2.0f, 1.0e-6f);

            std::unique_ptr<juce::AudioProcessorEditor> reopened (restored.createEditor());
            expectEquals (reopened->getWidth(), LlamaCrusherEditor::baseWidth * 2);
        }

        beginTest ("Menus ignore the editor zoom and stay in one column");
        {
            LlamaCrusherProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& editor = dynamic_cast<LlamaCrusherEditor&> (*base);
            editor.setSize ((int) (LlamaCrusherEditor::baseWidth * 2.5f), (int) (LlamaCrusherEditor::baseHeight * 2.5f));
            editor.addToDesktop (0);

            auto& display = editor.getDisplay();
            expectWithinAbsoluteError (juce::Component::getApproximateScaleFactorForComponent (&display), 2.5f, 0.01f);

            llama::gui::SharedMenuLook look;
            const auto options = llama::gui::menuOptions (display);
            expect (! look->shouldPopupMenuScaleWithTargetComponent (options));
            expectEquals (options.getMaximumNumColumns(), 1);
            expect (options.getTargetComponent() == &display);

            // The Programs submenu lists the whole bank.
            auto menu = editor.createPresetMenu();
            juce::PopupMenu::MenuItemIterator it (menu);
            expect (it.next() && it.getItem().text == "Programs" && it.getItem().subMenu != nullptr);

            if (it.getItem().subMenu == nullptr)
                return;

            auto programs = *it.getItem().subMenu;
            expectEquals (programs.getNumItems(), proc.getNumPrograms());

            // Opened as a real window it keeps the desktop scale and fits on the screen.
            llama::gui::showMenu (programs, display, *look);

            juce::Component* window = nullptr;
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                if (auto* c = juce::Desktop::getInstance().getComponent (i); c->getName() == "menu")
                    window = c;

            expect (window != nullptr);

            if (window != nullptr)
            {
                expectWithinAbsoluteError (window->getDesktopScaleFactor(), juce::Desktop::getInstance().getGlobalScaleFactor(), 1.0e-6f);

                const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds());
                expect (screen != nullptr && screen->userBounds.contains (window->getScreenBounds().toFloat()));
                expectGreaterThan (window->getHeight(), window->getWidth());   // one tall column
            }

            juce::PopupMenu::dismissAllActiveMenus();
        }

        beginTest ("Settings live in Application Support; old presets move across once");
        {
           #if JUCE_MAC
            const auto library = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
            juce::File saved = llama::settings::folderOverride();
            llama::settings::setFolderForTesting ({});
            expect (llama::settings::folder() == library.getChildFile ("Application Support/LlamaCrusher"));
            llama::settings::setFolderForTesting (saved);
           #endif

            expect (LlamaCrusherProcessor::getSettingsFolder() == llama::settings::folder());
            expect (llama::settings::presetFolder() == llama::settings::folder().getChildFile ("Presets"));

            const auto root = llama::settings::folder().getChildFile ("migration");
            const auto legacy = root.getChildFile ("Library/LlamaCrusher/Presets");
            const auto current = root.getChildFile ("Library/Application Support/LlamaCrusher/Presets");
            const auto other = legacy.getSiblingFile ("MidiMap.txt");

            expect (legacy.createDirectory());
            expect (legacy.getChildFile ("Mine.fxp").replaceWithText ("program") && other.replaceWithText ("tube 1\n"));
            expect (llama::settings::migratePresetFolder (legacy, current));
            expectEquals (current.getChildFile ("Mine.fxp").loadFileAsString(), juce::String ("program"));
            expect (! legacy.exists());
            expect (other.existsAsFile());   // only the presets move

            // Once only: a later legacy folder never merges into an existing one.
            expect (legacy.createDirectory() && legacy.getChildFile ("Later.fxp").replaceWithText ("later"));
            expect (! llama::settings::migratePresetFolder (legacy, current));
            expect (legacy.getChildFile ("Later.fxp").existsAsFile() && ! current.getChildFile ("Later.fxp").exists());

            root.deleteRecursively();
        }

        beginTest ("Every factory program renders without problems");
        {
            LlamaCrusherProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());

            for (int i = 0; i < proc.getNumPrograms(); ++i)
            {
                proc.setCurrentProgram (i);
                const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
                expect (image.isValid());
            }
        }
    }
};

static EditorTests editorTests;
