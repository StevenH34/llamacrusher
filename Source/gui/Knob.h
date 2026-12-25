#pragma once

#include "gui/Menus.h"
#include "gui/UiSettings.h"

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// A rotary control bound to one parameter, with its caption drawn underneath.
//
//  - Linear mode: drag up/down. Circular mode: turn around the centre. The mode is global.
//  - Shift while dragging or scrolling: fine adjustment.
//  - Double-click: back to the default value.
//  - Right-click (or Ctrl-click): Display Value, and the Linear/Circular switch.
namespace llama::gui
{

class Knob final : public juce::Component,
                   private juce::ChangeListener
{
public:
    Knob (juce::RangedAudioParameter& parameter, juce::String caption);
    ~Knob() override;

    // Called whenever the user changes the value, or picks "Display Value".
    std::function<void (Knob&)> onShowValue;

    // Extra items for the right-click menu (MIDI learn plugs in here).
    std::function<void (juce::PopupMenu&, Knob&)> onExtendMenu;

    juce::String getValueText() const;
    juce::RangedAudioParameter& getParameter() const noexcept { return parameter; }
    float getNormalisedValue() const noexcept { return value; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
    static constexpr float endAngle   = juce::MathConstants<float>::pi * 2.75f;

private:
    class ValueInterface;

    void changeListenerCallback (juce::ChangeBroadcaster*) override { knobMode = settings->getKnobMode(); }
    void showMenu();
    void setFromUser (float newValue, bool partOfGesture);
    juce::Rectangle<float> knobArea() const;
    float angleTo (juce::Point<float> p) const;

    juce::RangedAudioParameter& parameter;
    juce::String caption;
    juce::ParameterAttachment attachment;

    juce::SharedResourcePointer<UiSettings> settings;
    SharedMenuLook menuLook;
    KnobMode knobMode = KnobMode::linear;

    float value = 0.0f;
    float lastY = 0.0f, lastAngle = 0.0f;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};

} // namespace llama::gui
