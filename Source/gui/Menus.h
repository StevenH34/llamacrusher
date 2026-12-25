#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// Popup menus for the editor and its knobs.
//
// The editor zooms its content with a transform, and by default JUCE scales a popup menu by its
// target component's transform. At 150 % and up the preset menu then outgrows a laptop screen,
// splits into columns, and its Programs submenu opens underneath the parent menu. These menus
// open at the normal desktop size whatever the zoom, in a single column (scrolling only if the
// screen is shorter than the list).
namespace llama::gui
{

class MenuLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    bool shouldPopupMenuScaleWithTargetComponent (const juce::PopupMenu::Options&) override { return false; }
};

// Hold one of these for as long as menus may be open; every holder shares the same look.
using SharedMenuLook = juce::SharedResourcePointer<MenuLookAndFeel>;

inline juce::PopupMenu::Options menuOptions (juce::Component& target)
{
    return juce::PopupMenu::Options().withTargetComponent (target).withMaximumNumColumns (1);
}

inline void showMenu (juce::PopupMenu& menu, juce::Component& target, MenuLookAndFeel& look)
{
    menu.setLookAndFeel (&look);
    menu.showMenuAsync (menuOptions (target));
}

} // namespace llama::gui
