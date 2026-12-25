#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SettingsFolder.h"

#include "params/Randomizer.h"
#include "presets/FactoryPresets.h"

namespace
{
    using namespace llama;

    constexpr int parameterVersionHint = 1;

    const juce::Identifier stateTag   { "LlamaCrusherState" };
    const juce::Identifier versionTag { "stateVersion" };
    const juce::Identifier spareTag   { "Spare" };
    const juce::Identifier valueTag   { "value" };
    const juce::Identifier bankTag    { "Bank" };
    const juce::Identifier programTag { "Program" };
    const juce::Identifier currentTag { "current" };
    const juce::Identifier nameTag    { "name" };
    const juce::Identifier valuesTag  { "values" };
    const juce::Identifier uiScaleTag { "uiScale" };
    const juce::Identifier midiTag    { "MidiMap" };
    const juce::Identifier mapTag     { "map" };

    juce::String valuesToString (const presets::SlotValues& values)
    {
        juce::StringArray items;
        for (auto v : values)
            items.add (juce::String (v, 9));
        return items.joinIntoString (",");
    }

    presets::SlotValues valuesFromString (const juce::String& text)
    {
        presets::SlotValues values {};
        const auto items = juce::StringArray::fromTokens (text, ",", {});

        for (int i = 0; i < juce::jmin (items.size(), (int) values.size()); ++i)
            values[(size_t) i] = juce::jlimit (0.0f, 1.0f, items[i].getFloatValue());

        return values;
    }

    std::unique_ptr<juce::RangedAudioParameter> makeParameter (const params::Spec& s)
    {
        const juce::ParameterID id { s.id, parameterVersionHint };

        auto toString = [kind = s.kind] (float v, int) { return juce::String (params::toText (kind, v)); };

        if (s.kind == params::Kind::toggle)
        {
            auto attributes = juce::AudioParameterBoolAttributes()
                                  .withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "On" : "Off"); })
                                  .withValueFromStringFunction ([] (const juce::String& t) { return t.trim().equalsIgnoreCase ("on") || t.trim() == "1"; });

            return std::make_unique<juce::AudioParameterBool> (id, s.name, s.defaultValue >= 0.5f, attributes);
        }

        auto attributes = juce::AudioParameterFloatAttributes()
                              .withLabel (params::unitLabel (s.kind))
                              .withStringFromValueFunction (toString)
                              .withValueFromStringFunction ([kind = s.kind] (const juce::String& t)
                                                            {
                                                                return params::fromText (kind, t.trim().toStdString()).value_or (0.0f);
                                                            });

        return std::make_unique<juce::AudioParameterFloat> (id, s.name, juce::NormalisableRange<float> (0.0f, 1.0f),
                                                            s.defaultValue, attributes);
    }
}

//==============================================================================
LlamaCrusherProcessor::LlamaCrusherProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, stateTag, createLayout())
{
    for (int i = 0; i < params::numAutomatable; ++i)
    {
        rawValues[(size_t) i] = state.getRawParameterValue (params::specs()[(size_t) i].id);
        parameterObjects[(size_t) i] = state.getParameter (params::specs()[(size_t) i].id);
    }

    bank = presets::factoryPresets();
    applyProgram (0);
}

juce::File LlamaCrusherProcessor::getSettingsFolder()
{
    return llama::settings::folder();
}

void LlamaCrusherProcessor::setSettingsFolderForTesting (const juce::File& folder)
{
    llama::settings::setFolderForTesting (folder);
}

juce::AudioProcessorValueTreeState::ParameterLayout LlamaCrusherProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& s : params::specs())
        layout.add (makeParameter (s));

    return layout;
}

llama::EngineParams LlamaCrusherProcessor::readParams() const noexcept
{
    EngineParams p;

    for (size_t i = 0; i < p.values.size(); ++i)
        p.values[i] = rawValues[i]->load (std::memory_order_relaxed);

    return p;
}

//==============================================================================
void LlamaCrusherProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    engine.prepare (sampleRate);
    engine.reset (readParams());
}

bool LlamaCrusherProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void LlamaCrusherProcessor::processSegment (float* left, float* right, int start, int end)
{
    if (end > start)
        engine.process (left + start, right != nullptr ? right + start : nullptr, end - start, readParams());
}

void LlamaCrusherProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    if (buffer.getNumChannels() == 0)
        return;

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    // Controller messages split the block, so a mapped parameter changes at the event's sample.
    const auto numSamples = buffer.getNumSamples();
    int position = 0;

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (! message.isController())
            continue;

        const auto at = juce::jlimit (position, numSamples, metadata.samplePosition);
        processSegment (left, right, position, at);
        position = at;

        if (const auto slot = midiMap.handleController (message.getControllerNumber()); slot != midi::MidiMap::none)
            parameterObjects[(size_t) slot]->setValueNotifyingHost ((float) message.getControllerValue() / 127.0f);
    }

    processSegment (left, right, position, numSamples);
}

//==============================================================================
juce::AudioProcessorEditor* LlamaCrusherProcessor::createEditor()
{
    return new LlamaCrusherEditor (*this);
}

//==============================================================================
LlamaCrusherProcessor::SlotValues LlamaCrusherProcessor::getSlotValues() const
{
    SlotValues values {};

    for (int i = 0; i < params::numAutomatable; ++i)
        values[(size_t) i] = rawValues[(size_t) i]->load();

    for (int i = 0; i < params::numSpare; ++i)
        values[(size_t) (params::numAutomatable + i)] = spareValues[(size_t) i];

    return values;
}

void LlamaCrusherProcessor::setSlotValues (const SlotValues& values)
{
    for (int i = 0; i < params::numAutomatable; ++i)
    {
        if (auto* param = state.getParameter (params::specs()[(size_t) i].id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, values[(size_t) i]));
            param->endChangeGesture();
        }
    }

    for (int i = 0; i < params::numSpare; ++i)
        spareValues[(size_t) i] = values[(size_t) (params::numAutomatable + i)];
}

void LlamaCrusherProcessor::randomize()
{
    auto current = getSlotValues();

    EngineParams p;
    std::copy_n (current.begin(), params::numAutomatable, p.values.begin());

    const auto randomised = params::Randomizer<std::mt19937> (randomSource).apply (p);
    std::copy (randomised.values.begin(), randomised.values.end(), current.begin());

    setSlotValues (current);
}

void LlamaCrusherProcessor::resetToDefaults()
{
    setSlotValues (presets::cleanSlate().values);
}

//==============================================================================
void LlamaCrusherProcessor::applyProgram (int index)
{
    currentProgram = juce::jlimit (0, (int) bank.size() - 1, index);
    setSlotValues (bank[(size_t) currentProgram].values);
}

void LlamaCrusherProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= (int) bank.size() || index == currentProgram)
        return;

    bank[(size_t) currentProgram].values = getSlotValues();
    applyProgram (index);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

const juce::String LlamaCrusherProcessor::getProgramName (int index)
{
    if (index < 0 || index >= (int) bank.size())
        return {};

    return juce::String (bank[(size_t) index].name);
}

void LlamaCrusherProcessor::changeProgramName (int index, const juce::String& newName)
{
    if (index < 0 || index >= (int) bank.size())
        return;

    bank[(size_t) index].name = newName.substring (0, (int) presets::maxNameLength).toStdString();
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void LlamaCrusherProcessor::restoreFactoryBank()
{
    bank = presets::factoryPresets();
    applyProgram (0);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

std::vector<presets::Program> LlamaCrusherProcessor::bankWithLiveValues() const
{
    auto programs = bank;
    programs[(size_t) currentProgram].values = getSlotValues();
    return programs;
}

juce::String LlamaCrusherProcessor::loadPresetData (const void* data, size_t size)
{
    std::string error;
    const auto result = presets::readFile (static_cast<const uint8_t*> (data), size, &error);

    if (! result.has_value())
        return juce::String (error);

    if (result->isBank)
    {
        // Keep the bank size fixed: extra programs are dropped, missing ones are cleared.
        for (size_t i = 0; i < bank.size(); ++i)
        {
            if (i < result->programs.size())
            {
                bank[i] = result->programs[i];
            }
            else
            {
                bank[i] = presets::cleanSlate();
                bank[i].name = "Empty";
            }
        }

        applyProgram (juce::jmin (result->currentProgram, (int) bank.size() - 1));
    }
    else
    {
        bank[(size_t) currentProgram] = result->programs.front();
        applyProgram (currentProgram);
    }

    updateHostDisplay (ChangeDetails().withProgramChanged (true));
    return {};
}

juce::MemoryBlock LlamaCrusherProcessor::savePresetData (bool wholeBank) const
{
    const auto programs = bankWithLiveValues();
    const auto bytes = wholeBank ? presets::writeBankFile (programs, currentProgram)
                                 : presets::writeProgramFile (programs[(size_t) currentProgram]);
    return { bytes.data(), bytes.size() };
}

//==============================================================================
void LlamaCrusherProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty (versionTag, stateVersion, nullptr);
    tree.setProperty (uiScaleTag, uiScale, nullptr);

    tree.removeChild (tree.getChildWithName (spareTag), nullptr);
    juce::ValueTree spare (spareTag);

    for (auto v : spareValues)
    {
        juce::ValueTree item ("Slot");
        item.setProperty (valueTag, v, nullptr);
        spare.appendChild (item, nullptr);
    }

    tree.appendChild (spare, nullptr);

    tree.removeChild (tree.getChildWithName (bankTag), nullptr);
    juce::ValueTree bankTree (bankTag);
    bankTree.setProperty (currentTag, currentProgram, nullptr);

    for (const auto& program : bankWithLiveValues())
    {
        juce::ValueTree item (programTag);
        item.setProperty (nameTag, juce::String (program.name), nullptr);
        item.setProperty (valuesTag, valuesToString (program.values), nullptr);
        bankTree.appendChild (item, nullptr);
    }

    tree.appendChild (bankTree, nullptr);

    tree.removeChild (tree.getChildWithName (midiTag), nullptr);
    juce::ValueTree midiTree (midiTag);
    midiTree.setProperty (mapTag, juce::String (midiMap.toText()), nullptr);
    tree.appendChild (midiTree, nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void LlamaCrusherProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (stateTag))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    if ((int) tree.getProperty (versionTag, 0) > stateVersion)
        return;   // written by a newer build; leave the current state untouched

    setUiScale ((float) tree.getProperty (uiScaleTag, uiScale));
    tree.removeProperty (uiScaleTag, nullptr);

    if (auto spare = tree.getChildWithName (spareTag); spare.isValid())
    {
        for (int i = 0; i < juce::jmin (spare.getNumChildren(), params::numSpare); ++i)
            spareValues[(size_t) i] = (float) spare.getChild (i).getProperty (valueTag, 0.0f);

        tree.removeChild (spare, nullptr);
    }

    // Version 1 states have no bank: keep the factory bank in that case.
    if (auto bankTree = tree.getChildWithName (bankTag); bankTree.isValid())
    {
        for (int i = 0; i < juce::jmin (bankTree.getNumChildren(), (int) bank.size()); ++i)
        {
            const auto item = bankTree.getChild (i);
            bank[(size_t) i].name = item.getProperty (nameTag).toString().substring (0, (int) presets::maxNameLength).toStdString();
            bank[(size_t) i].values = valuesFromString (item.getProperty (valuesTag).toString());
        }

        currentProgram = juce::jlimit (0, (int) bank.size() - 1, (int) bankTree.getProperty (currentTag, 0));
        tree.removeChild (bankTree, nullptr);
    }

    if (auto midiTree = tree.getChildWithName (midiTag); midiTree.isValid())
    {
        midiMap.fromText (midiTree.getProperty (mapTag).toString().toStdString());
        tree.removeChild (midiTree, nullptr);
    }

    state.replaceState (tree);

    // A switch keeps whatever raw value a host last sent (say 0.8, read as "on"), and the restore
    // above skips it when its rounded value already matches. Snap every parameter to a legal
    // value so hosts that read raw values back (VST3 does) see exactly what was saved.
    for (auto* parameter : getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
        {
            const auto raw = ranged->getValue();
            const auto legal = ranged->convertTo0to1 (ranged->convertFrom0to1 (raw));

            if (legal < raw || raw < legal)
                ranged->setValueNotifyingHost (legal);
        }
    }

    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LlamaCrusherProcessor();
}
