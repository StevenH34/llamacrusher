#pragma once

#include "gui/Theme.h"

//==============================================================================
// Background plate for one module (Distortion, Filter, Compressor, Master). The editor places
// the module's controls on top; the title sits to the right of its power switch.
namespace llama::gui
{

class ModulePanel final : public juce::Component
{
public:
    static constexpr int titleHeight = 30;
    static constexpr int powerWidth  = 30;

    explicit ModulePanel (juce::String panelTitle) : title (std::move (panelTitle))
    {
        setInterceptsMouseClicks (false, false);
    }

    void setActive (bool shouldBeActive)
    {
        if (active != shouldBeActive)
        {
            active = shouldBeActive;
            repaint();
        }
    }

    // Area for the power switch, in the panel's coordinates.
    juce::Rectangle<int> powerArea() const { return { 10, 8, powerWidth, 16 }; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 8.0f);

        juce::ColourGradient plate (theme::panel.brighter (0.06f), r.getX(), r.getY(),
                                    theme::panel.darker (0.12f), r.getX(), r.getBottom(), false);
        g.setGradientFill (plate);
        g.fillRoundedRectangle (r, 8.0f);

        g.setColour (theme::panelEdge);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);

        // Accent stripe under the title: terracotta when the module is on.
        const auto stripeY = (float) titleHeight;
        g.setColour (active ? theme::terracotta.withAlpha (0.8f) : theme::panelEdge);
        g.fillRect (juce::Rectangle<float> (r.getX() + 10.0f, stripeY, r.getWidth() - 20.0f, 1.5f));

        g.setColour (active ? theme::cream : theme::creamDim);
        g.setFont (theme::labelFont (13.0f, true));
        g.drawText (title, juce::Rectangle<float> ((float) (powerArea().getRight() + 8), 4.0f, r.getWidth() - 60.0f, 24.0f),
                    juce::Justification::centredLeft, false);
    }

private:
    juce::String title;
    bool active = true;
};

} // namespace llama::gui
