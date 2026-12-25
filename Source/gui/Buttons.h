#pragma once

#include "gui/Theme.h"

//==============================================================================
// Drawn buttons. They derive from JUCE buttons, so parameter attachments, keyboard focus
// and accessibility work as usual.
namespace llama::gui
{

// Module power switch: a small pill with an "ON" legend that lights turquoise.
class PowerButton final : public juce::ToggleButton
{
public:
    explicit PowerButton (const juce::String& accessibleName)
    {
        setTitle (accessibleName);
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        const auto on = getToggleState();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const auto corner = r.getHeight() * 0.5f;

        g.setColour (theme::recess);
        g.fillRoundedRectangle (r, corner);

        if (on)
        {
            g.setColour (theme::turquoise.withAlpha (0.25f));
            g.fillRoundedRectangle (r.expanded (1.0f), corner + 1.0f);
        }

        auto inner = r.reduced (1.5f);
        juce::ColourGradient fill (on ? theme::turquoise.brighter (0.25f) : theme::panelEdge,
                                   inner.getX(), inner.getY(),
                                   on ? theme::turquoise.darker (0.35f) : theme::panel,
                                   inner.getX(), inner.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (inner.translated (0.0f, down ? 0.5f : 0.0f), inner.getHeight() * 0.5f);

        g.setColour (on ? theme::recess : (hover ? theme::cream : theme::creamDim));
        g.setFont (theme::labelFont (9.5f, true));
        g.drawText ("ON", inner, juce::Justification::centred, false);
    }
};

// Phat mode: a round key with a "P" that glows terracotta.
class PhatButton final : public juce::ToggleButton
{
public:
    PhatButton()
    {
        setTitle ("Phat Mode");
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        const auto on = getToggleState();
        auto area = getLocalBounds().toFloat();
        auto key = area.removeFromTop (area.getWidth()).reduced (5.0f);

        if (on)
        {
            g.setColour (theme::terracotta.withAlpha (0.3f));
            g.fillEllipse (key.expanded (3.0f));
        }

        g.setColour (theme::recess);
        g.fillEllipse (key.expanded (1.0f));

        juce::ColourGradient fill (on ? theme::terracotta.brighter (0.3f) : theme::panelEdge.brighter (hover ? 0.2f : 0.0f),
                                   key.getX(), key.getY(),
                                   on ? theme::terracottaLo : theme::panel, key.getRight(), key.getBottom(), false);
        g.setGradientFill (fill);
        g.fillEllipse (key.translated (0.0f, down ? 0.5f : 0.0f));

        g.setColour (on ? theme::cream : theme::creamDim);
        g.setFont (theme::labelFont (key.getHeight() * 0.55f, true));
        g.drawText ("P", key, juce::Justification::centred, false);

        g.setColour (theme::cream);
        g.setFont (theme::labelFont (10.5f, true));
        g.drawText ("PHAT", area, juce::Justification::centredTop, false);
    }
};

// Wide action button with a terracotta face, used for Randomize.
class AccentButton final : public juce::Button
{
public:
    explicit AccentButton (const juce::String& text) : juce::Button (text) {}

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        g.setColour (theme::recess);
        g.fillRoundedRectangle (r, 5.0f);

        auto face = r.reduced (2.0f).translated (0.0f, down ? 1.0f : 0.0f);
        juce::ColourGradient fill (theme::terracotta.brighter (hover ? 0.25f : 0.1f), face.getX(), face.getY(),
                                   theme::terracottaLo, face.getX(), face.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (face, 4.0f);

        g.setColour (theme::cream.withAlpha (0.25f));
        g.drawHorizontalLine ((int) face.getY() + 1, face.getX() + 4.0f, face.getRight() - 4.0f);

        g.setColour (theme::cream);
        g.setFont (theme::labelFont (11.5f, true));
        g.drawText (getButtonText().toUpperCase(), face, juce::Justification::centred, false);
    }
};

// Small triangular arrow used beside the preset display.
class ArrowButton final : public juce::Button
{
public:
    ArrowButton (const juce::String& name, bool pointsRight) : juce::Button (name), right (pointsRight) {}

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (down ? theme::recess : theme::panelEdge.brighter (hover ? 0.25f : 0.0f));
        g.fillRoundedRectangle (r, 3.0f);

        const auto c = r.getCentre().translated (0.0f, down ? 0.5f : 0.0f);
        const auto s = r.getHeight() * 0.22f;
        juce::Path tri;

        if (right)
            tri.addTriangle (c.x - s * 0.8f, c.y - s, c.x - s * 0.8f, c.y + s, c.x + s, c.y);
        else
            tri.addTriangle (c.x + s * 0.8f, c.y - s, c.x + s * 0.8f, c.y + s, c.x - s, c.y);

        g.setColour (theme::terracotta);
        g.fillPath (tri);
    }

private:
    bool right;
};

} // namespace llama::gui
