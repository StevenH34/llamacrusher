#pragma once

#include "gui/Buttons.h"
#include "gui/Theme.h"

//==============================================================================
// The readout strip: shows the current program name, or briefly a value someone just changed
// (for about three seconds). Clicking the readout opens the preset menu; the arrows step
// through programs.
namespace llama::gui
{

class PresetDisplay final : public juce::Component,
                            private juce::Timer
{
public:
    std::function<juce::String()> getProgramName;
    std::function<void()> onPrevious, onNext, onMenu;

    static constexpr int messageMilliseconds = 3000;

    PresetDisplay()
    {
        addAndMakeVisible (previous);
        addAndMakeVisible (readout);
        addAndMakeVisible (next);

        previous.setTitle ("Previous program");
        next.setTitle ("Next program");
        readout.setTitle ("Preset menu");

        previous.onClick = [this] { if (onPrevious) onPrevious(); };
        next.onClick     = [this] { if (onNext) onNext(); };
        readout.onClick  = [this] { if (onMenu) onMenu(); };

        startTimerHz (10);
    }

    void showTemporary (const juce::String& text)
    {
        readout.setText (text);
        messageUntil = juce::Time::getMillisecondCounter() + messageMilliseconds;
    }

    juce::String getShownText() const { return readout.getText(); }

    void resized() override
    {
        auto r = getLocalBounds();
        const auto arrow = r.getHeight();
        previous.setBounds (r.removeFromLeft (arrow));
        next.setBounds (r.removeFromRight (arrow));
        readout.setBounds (r.reduced (3, 0));
    }

    // Shows the program name now, unless a temporary message is still up.
    void refresh() { timerCallback(); }

private:
    void timerCallback() override
    {
        if (juce::Time::getMillisecondCounter() >= messageUntil && getProgramName)
            readout.setText (getProgramName());
    }

    class Readout final : public juce::Button
    {
    public:
        Readout() : juce::Button ("Preset") {}

        void setText (const juce::String& t)
        {
            if (t != text)
            {
                text = t;
                setDescription (text);
                repaint();
            }
        }

        const juce::String& getText() const noexcept { return text; }

        void paintButton (juce::Graphics& g, bool hover, bool) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (theme::recess);
            g.fillRoundedRectangle (r, 4.0f);

            auto glass = r.reduced (1.5f);
            g.setColour (theme::lcd);
            g.fillRoundedRectangle (glass, 3.0f);

            g.setColour (theme::lcdText.withAlpha (0.06f));
            for (auto y = glass.getY() + 2.0f; y < glass.getBottom(); y += 3.0f)
                g.drawHorizontalLine ((int) y, glass.getX() + 2.0f, glass.getRight() - 2.0f);

            auto textArea = glass.reduced (8.0f, 0.0f);
            auto chevron = textArea.removeFromRight (10.0f);

            g.setColour (theme::lcdText);
            g.setFont (theme::displayFont (glass.getHeight() * 0.55f));
            g.drawFittedText (text, textArea.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

            juce::Path v;
            const auto c = chevron.getCentre();
            v.addTriangle (c.x - 3.5f, c.y - 2.0f, c.x + 3.5f, c.y - 2.0f, c.x, c.y + 2.5f);
            g.setColour (theme::lcdText.withAlpha (hover ? 0.9f : 0.45f));
            g.fillPath (v);
        }

    private:
        juce::String text;
    };

    ArrowButton previous { "previous", false }, next { "next", true };
    Readout readout;
    juce::uint32 messageUntil = 0;
};

} // namespace llama::gui
