#include "PluginEditor.h"
#include "SettingsFolder.h"
#include "gui/Theme.h"

using namespace llama::gui;

namespace
{
    const juce::String presetPattern { "*.fxp;*.fxb" };

    juce::RangedAudioParameter& parameter (juce::AudioProcessorValueTreeState& state, const char* id)
    {
        auto* p = state.getParameter (id);
        jassert (p != nullptr);
        return *p;
    }
}

//==============================================================================
void LlamaCrusherEditor::Content::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient bg (theme::backgroundHi, 0.0f, 0.0f, theme::background, 0.0f, bounds.getBottom(), false);
    g.setGradientFill (bg);
    g.fillAll();

    // Plain black bar along the top edge.
    g.setColour (juce::Colours::black);
    g.fillRect (juce::Rectangle<float> (0.0f, 0.0f, bounds.getWidth(), 9.0f));

    // Wordmark.
    const auto light = theme::labelFont (27.0f, false);
    const auto heavy = theme::labelFont (27.0f, true);
    const auto lightWidth = juce::GlyphArrangement::getStringWidth (light, "Llama");
    const juce::Rectangle<float> line { 16.0f, 20.0f, 300.0f, 34.0f };

    g.setColour (theme::cream);
    g.setFont (light);
    g.drawText ("Llama", line, juce::Justification::centredLeft, false);
    g.setColour (theme::terracotta);
    g.setFont (heavy);
    g.drawText ("Crusher", line.withTrimmedLeft (lightWidth + 1.0f), juce::Justification::centredLeft, false);

    g.setColour (theme::creamDim);
    g.setFont (theme::labelFont (10.0f));
    g.drawText ("v" + juce::String (LLAMA_VERSION_STRING), juce::Rectangle<float> (bounds.getWidth() - 76.0f, 26.0f, 60.0f, 20.0f),
                juce::Justification::centredRight, false);
    g.setColour (theme::cream);
    g.setFont (theme::labelFont (10.0f, true));
    g.drawText ("PRESET", juce::Rectangle<float> (17.0f, 73.0f, 100.0f, 12.0f), juce::Justification::centredLeft, false);
}

//==============================================================================
LlamaCrusherEditor::Module::Module (juce::String title, juce::AudioProcessorValueTreeState& state, const char* powerId)
    : panel (title),
      power (title + " on"),
      powerAttachment (parameter (state, powerId), power)
{
}

LlamaCrusherEditor::LlamaCrusherEditor (LlamaCrusherProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      distortion ("Distortion", p.getState(), "distOn"),
      filter     ("Filter",     p.getState(), "filterOn"),
      compressor ("Compressor", p.getState(), "compOn"),
      master     ("Master",     p.getState(), "masterOn"),
      phatAttachment (parameter (p.getState(), "phat"), phat)
{
    setOpaque (true);
    addAndMakeVisible (content);

    content.addAndMakeVisible (display);
    content.addAndMakeVisible (randomize);

    for (auto* m : { &distortion, &filter, &compressor, &master })
    {
        content.addAndMakeVisible (m->panel);
        content.addAndMakeVisible (m->power);
        m->power.onStateChange = [this] { updateModuleStates(); };
    }

    addKnob (tube,      "tube",       "Tube");
    addKnob (mech,      "mech",       "Mech");
    addKnob (cutoff,    "cutoff",     "Cutoff");
    addKnob (resonance, "resonance",  "Res");
    addKnob (amount,    "compAmount", "Amount");
    addKnob (volume,    "volume",     "Volume");
    addKnob (mix,       "mix",        "Mix");
    content.addAndMakeVisible (phat);

    display.getProgramName = [this] { return processorRef.getProgramName (processorRef.getCurrentProgram()); };
    display.onPrevious = [this] { stepProgram (-1); };
    display.onNext     = [this] { stepProgram (1); };
    display.onMenu     = [this] { showPresetMenu(); };
    display.refresh();

    randomize.setTitle ("Randomize");
    randomize.onClick = [this] { processorRef.randomize(); display.showTemporary ("Randomized"); };

    layout();
    updateModuleStates();
    startTimerHz (10);

    // Read the remembered zoom first: setting the resize limits triggers resized().
    const auto initialScale = p.getUiScale();

    setResizable (true, true);
    setResizeLimits (baseWidth, baseHeight, (int) (baseWidth * 2.5f), (int) (baseHeight * 2.5f));
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize ((int) std::round (baseWidth * initialScale), (int) std::round (baseHeight * initialScale));
}

LlamaCrusherEditor::~LlamaCrusherEditor() = default;

void LlamaCrusherEditor::addKnob (std::unique_ptr<Knob>& knob, const char* id, const char* caption)
{
    knob = std::make_unique<Knob> (parameter (processorRef.getState(), id), caption);
    knob->onShowValue = [this] (Knob& k) { display.showTemporary (k.getParameter().getName (32) + ": " + k.getValueText()); };
    knob->onExtendMenu = [this] (juce::PopupMenu& menu, Knob& k) { addMidiItems (menu, k); };
    content.addAndMakeVisible (*knob);
}

namespace
{
    int slotFor (const juce::RangedAudioParameter& p)
    {
        for (int i = 0; i < llama::params::numAutomatable; ++i)
            if (p.getParameterID() == llama::params::specs()[(size_t) i].id)
                return i;

        return llama::midi::MidiMap::none;
    }
}

void LlamaCrusherEditor::addMidiItems (juce::PopupMenu& menu, Knob& knob)
{
    const auto slot = slotFor (knob.getParameter());
    auto& map = processorRef.getMidiMap();

    if (map.getArmed() == slot)
        menu.addItem ("Cancel MIDI Learn", [this] { processorRef.cancelMidiLearn(); display.refresh(); });
    else
        menu.addItem ("MIDI Learn", [this, slot] { processorRef.startMidiLearn (slot); updateMidiLearnStatus(); });

    if (const auto cc = map.getController (slot); cc != llama::midi::MidiMap::none)
        menu.addItem ("Forget MIDI (CC " + juce::String (cc) + ")", [this, slot] { processorRef.forgetMidi (slot); });
}

void LlamaCrusherEditor::updateMidiLearnStatus()
{
    auto& map = processorRef.getMidiMap();
    const auto& specs = llama::params::specs();

    if (const auto learned = map.takeLearned(); learned != llama::midi::MidiMap::none)
    {
        display.showTemporary (juce::String (specs[(size_t) learned].name) + " <- CC " + juce::String (map.getController (learned)));
        return;
    }

    if (const auto armed = map.getArmed(); armed != llama::midi::MidiMap::none)
        display.showTemporary ("Learn " + juce::String (specs[(size_t) armed].name) + ": move a control");
}

std::vector<Knob*> LlamaCrusherEditor::getKnobs()
{
    return { tube.get(), mech.get(), cutoff.get(), resonance.get(), amount.get(), volume.get(), mix.get() };
}

//==============================================================================
void LlamaCrusherEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
}

void LlamaCrusherEditor::resized()
{
    const auto scale = (float) getWidth() / (float) baseWidth;
    content.setBounds (0, 0, baseWidth, baseHeight);
    content.setTransform (juce::AffineTransform::scale (scale));
    processorRef.setUiScale (scale);
}

void LlamaCrusherEditor::layout()
{
    display.setBounds (16, 87, 214, 30);
    randomize.setBounds (238, 85, 92, 34);

    const juce::Rectangle<int> plates[] = { { 14, 128, 152, 116 }, { 179, 128, 152, 116 },
                                            { 14, 252, 152, 114 }, { 179, 252, 152, 114 } };
    Module* modules[] = { &distortion, &filter, &compressor, &master };

    for (int i = 0; i < 4; ++i)
    {
        modules[i]->panel.setBounds (plates[i]);
        modules[i]->power.setBounds (modules[i]->panel.powerArea() + plates[i].getPosition());
    }

    // Two control slots per module, left and right.
    auto slot = [&plates] (int module, int side)
    {
        const auto& plate = plates[module];
        return juce::Rectangle<int> (plate.getX() + (side == 0 ? 14 : 82), plate.getY() + 40, 56, 66);
    };

    tube->setBounds (slot (0, 0));
    mech->setBounds (slot (0, 1));
    cutoff->setBounds (slot (1, 0));
    resonance->setBounds (slot (1, 1));
    amount->setBounds (slot (2, 0));
    phat.setBounds (slot (2, 1).withSizeKeepingCentre (44, 58).translated (0, 2));
    volume->setBounds (slot (3, 0));
    mix->setBounds (slot (3, 1));
}

void LlamaCrusherEditor::updateModuleStates()
{
    auto apply = [] (Module& m, std::initializer_list<juce::Component*> controls)
    {
        const auto on = m.power.getToggleState();
        m.panel.setActive (on);

        for (auto* c : controls)
            c->setAlpha (on ? 1.0f : 0.45f);
    };

    apply (distortion, { tube.get(), mech.get() });
    apply (filter,     { cutoff.get(), resonance.get() });
    apply (compressor, { amount.get(), &phat });
    apply (master,     { volume.get(), mix.get() });
}

//==============================================================================
void LlamaCrusherEditor::stepProgram (int delta)
{
    const auto count = processorRef.getNumPrograms();
    processorRef.setCurrentProgram ((processorRef.getCurrentProgram() + delta + count) % count);
    display.refresh();
}

juce::PopupMenu LlamaCrusherEditor::createPresetMenu()
{
    juce::PopupMenu programs;

    for (int i = 0; i < processorRef.getNumPrograms(); ++i)
        programs.addItem (juce::String (i + 1).paddedLeft ('0', 2) + "  " + processorRef.getProgramName (i), true,
                          i == processorRef.getCurrentProgram(),
                          [this, i] { processorRef.setCurrentProgram (i); display.refresh(); });

    juce::PopupMenu menu;
    menu.addSubMenu ("Programs", programs);
    menu.addItem ("Rename Program...", [this] { renameProgram(); });
    menu.addSeparator();
    menu.addItem ("Load Preset or Bank...", [this] { loadFromFile(); });
    menu.addItem ("Save Preset...",         [this] { saveToFile (false); });
    menu.addItem ("Save Bank...",           [this] { saveToFile (true); });
    menu.addSeparator();
    menu.addItem ("Restore Factory Bank",   [this] { processorRef.restoreFactoryBank(); display.refresh(); });
    menu.addItem ("Clear Preset",           [this] { processorRef.resetToDefaults(); display.showTemporary ("Cleared"); });

    return menu;
}

void LlamaCrusherEditor::showPresetMenu()
{
    auto menu = createPresetMenu();
    llama::gui::showMenu (menu, display, *menuLook);
}

void LlamaCrusherEditor::renameProgram()
{
    const auto index = processorRef.getCurrentProgram();
    renameWindow = std::make_unique<juce::AlertWindow> ("Rename Program", juce::String(), juce::MessageBoxIconType::NoIcon, this);
    renameWindow->addTextEditor ("name", processorRef.getProgramName (index));
    renameWindow->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this, index] (int result)
    {
        if (result == 1 && renameWindow != nullptr)
        {
            const auto name = renameWindow->getTextEditorContents ("name").trim();

            if (name.isNotEmpty())
                processorRef.changeProgramName (index, name);
        }

        renameWindow.reset();
        display.refresh();
    }), false);
}

void LlamaCrusherEditor::loadFromFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a preset or bank", llama::settings::presetFolder(), presetPattern);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              juce::MemoryBlock data;

                              if (! file.loadFileAsData (data))
                              {
                                  display.showTemporary ("Couldn't read file");
                                  return;
                              }

                              const auto error = processorRef.loadPresetData (data.getData(), data.getSize());

                              if (error.isNotEmpty())
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "LlamaCrusher",
                                                                          file.getFileName() + ": " + error, {}, this);
                              else
                                  display.refresh();
                          });
}

void LlamaCrusherEditor::saveToFile (bool wholeBank)
{
    auto folder = llama::settings::presetFolder();
    folder.createDirectory();

    const auto suggested = wholeBank ? juce::String ("LlamaCrusher Bank.fxb")
                                     : juce::File::createLegalFileName (processorRef.getProgramName (processorRef.getCurrentProgram())) + ".fxp";

    chooser = std::make_unique<juce::FileChooser> (wholeBank ? "Save bank" : "Save preset",
                                                   folder.getChildFile (suggested),
                                                   wholeBank ? "*.fxb" : "*.fxp");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, wholeBank] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              file = file.withFileExtension (wholeBank ? "fxb" : "fxp");
                              const auto data = processorRef.savePresetData (wholeBank);

                              display.showTemporary (file.replaceWithData (data.getData(), data.getSize()) ? "Saved" : "Couldn't save");
                          });
}
