#include "gui/Knob.h"
#include "gui/Theme.h"

namespace llama::gui
{

namespace
{
    constexpr float coarsePerPixel = 1.0f / 150.0f;
    constexpr float finePerPixel   = 1.0f / 750.0f;
    constexpr float captionHeight  = 14.0f;
}

//==============================================================================
// Ranged value whose text is the parameter's own display string (e.g. "1278 Hz").
class Knob::ValueInterface final : public juce::AccessibilityValueInterface
{
public:
    explicit ValueInterface (Knob& k) : knob (k) {}

    bool isReadOnly() const override                         { return false; }
    double getCurrentValue() const override                  { return knob.value; }
    juce::String getCurrentValueAsString() const override    { return knob.getValueText(); }
    void setValue (double v) override                        { knob.setFromUser ((float) v, false); }
    void setValueAsString (const juce::String& text) override
    {
        knob.setFromUser (knob.parameter.getValueForText (text), false);
    }
    AccessibleValueRange getRange() const override           { return { { 0.0, 1.0 }, 0.01 }; }

private:
    Knob& knob;
};

//==============================================================================
Knob::Knob (juce::RangedAudioParameter& p, juce::String text)
    : parameter (p),
      caption (std::move (text)),
      attachment (p, [this] (float denormalised)
                  {
                      value = parameter.convertTo0to1 (denormalised);
                      repaint();
                  })
{
    setTitle (parameter.getName (64));
    setRepaintsOnMouseActivity (true);
    knobMode = settings->getKnobMode();
    settings->addChangeListener (this);
    attachment.sendInitialUpdate();
}

Knob::~Knob()
{
    settings->removeChangeListener (this);
}

juce::String Knob::getValueText() const
{
    auto text = parameter.getCurrentValueAsText();
    const auto label = parameter.getLabel();

    if (label.isNotEmpty() && text != "-inf")
        text << " " << label;
    else if (text == "-inf")
        text << " dB";

    return text;
}

void Knob::setFromUser (float newValue, bool partOfGesture)
{
    value = juce::jlimit (0.0f, 1.0f, newValue);
    const auto denormalised = parameter.convertFrom0to1 (value);

    if (partOfGesture)
        attachment.setValueAsPartOfGesture (denormalised);
    else
        attachment.setValueAsCompleteGesture (denormalised);

    repaint();

    if (onShowValue)
        onShowValue (*this);
}

juce::Rectangle<float> Knob::knobArea() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromBottom (captionHeight);
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    return area.withSizeKeepingCentre (size, size);
}

float Knob::angleTo (juce::Point<float> p) const
{
    const auto centre = knobArea().getCentre();
    return std::atan2 (p.x - centre.x, centre.y - p.y);   // 0 at 12 o'clock, clockwise positive
}

//==============================================================================
void Knob::paint (juce::Graphics& g)
{
    const auto area = knobArea().reduced (2.0f);
    const auto centre = area.getCentre();
    const auto radius = area.getWidth() * 0.5f;
    const auto angle = startAngle + value * (endAngle - startAngle);
    const auto hover = isMouseOverOrDragging();
    const auto enabled = isEnabled();

    // Value ring.
    const auto ringRadius = radius - 2.5f;
    juce::Path track, fill;
    track.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, startAngle, endAngle, true);
    fill.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, startAngle, angle, true);

    const juce::PathStrokeType ringStroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (theme::recess);
    g.strokePath (track, ringStroke);
    if (value > 0.005f)   // a zero-length arc would still draw a round cap
    {
        g.setColour (enabled ? theme::turquoise : theme::turquoiseLo);
        g.strokePath (fill, ringStroke);
    }

    // Cap.
    const auto capRadius = radius - 7.0f;
    const auto cap = juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (cap.translated (0.0f, 1.5f));

    juce::ColourGradient body (theme::panelEdge.brighter (hover ? 0.35f : 0.2f), cap.getX(), cap.getY(),
                               theme::recess, cap.getRight(), cap.getBottom(), false);
    g.setGradientFill (body);
    g.fillEllipse (cap);

    g.setColour (theme::panelEdge.brighter (0.4f).withAlpha (0.6f));
    g.drawEllipse (cap.reduced (0.5f), 1.0f);

    // Pointer.
    juce::Path pointer;
    const auto pointerWidth = 3.0f;
    pointer.addRoundedRectangle (-pointerWidth * 0.5f, -capRadius + 2.5f, pointerWidth, capRadius * 0.55f, 1.5f);
    g.setColour (enabled ? theme::terracotta : theme::terracottaLo);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));

    // Caption.
    g.setColour (enabled ? theme::cream : theme::creamDim);
    g.setFont (theme::labelFont (10.5f, true));
    g.drawText (caption.toUpperCase(), getLocalBounds().toFloat().removeFromBottom (captionHeight),
                juce::Justification::centred, false);
}

//==============================================================================
void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }

    dragging = true;
    lastY = e.position.y;
    lastAngle = angleTo (e.position);
    attachment.beginGesture();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    const auto fine = e.mods.isShiftDown();
    float delta = 0.0f;

    if (knobMode == KnobMode::linear)
    {
        delta = (lastY - e.position.y) * (fine ? finePerPixel : coarsePerPixel);
        lastY = e.position.y;
    }
    else
    {
        const auto angleNow = angleTo (e.position);
        auto turn = angleNow - lastAngle;

        // Unwrap across the 6 o'clock seam.
        if (turn > juce::MathConstants<float>::pi)   turn -= juce::MathConstants<float>::twoPi;
        if (turn < -juce::MathConstants<float>::pi)  turn += juce::MathConstants<float>::twoPi;

        delta = turn / (endAngle - startAngle) * (fine ? 0.2f : 1.0f);
        lastAngle = angleNow;
    }

    if (std::abs (delta) > 0.0f)
        setFromUser (value + delta, true);
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
        attachment.endGesture();

    dragging = false;
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        setFromUser (parameter.getDefaultValue(), false);
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto amount = (wheel.isReversed ? -wheel.deltaY : wheel.deltaY) * (e.mods.isShiftDown() ? 0.05f : 0.25f);
    setFromUser (value + amount, false);
}

void Knob::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Display Value", [this] { if (onShowValue) onShowValue (*this); });

    if (onExtendMenu)
        onExtendMenu (menu, *this);

    menu.addSeparator();
    menu.addItem ("Linear", true, knobMode == KnobMode::linear,     [this] { settings->setKnobMode (KnobMode::linear); });
    menu.addItem ("Circular", true, knobMode == KnobMode::circular, [this] { settings->setKnobMode (KnobMode::circular); });

    llama::gui::showMenu (menu, *this, *menuLook);
}

std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this,
                                                         juce::AccessibilityRole::slider,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::showMenu,
                                                                                                 [this] { showMenu(); }),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<ValueInterface> (*this) });
}

} // namespace llama::gui
