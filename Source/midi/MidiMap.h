#pragma once

#include "params/ParamSpec.h"

#include <array>
#include <atomic>
#include <sstream>
#include <string>

//==============================================================================
// Which MIDI continuous controller drives which parameter, plus "learn" mode.
//
// Real-time safe: the audio thread calls handleController(); the message thread arms learning,
// edits mappings and reads the learn flag. Each controller drives at most one parameter, and a
// parameter listens to at most one controller.
namespace llama::midi
{

class MidiMap
{
public:
    static constexpr int none = -1;

    MidiMap() { clear(); }

    void clear() noexcept
    {
        for (auto& c : controllerFor)
            c.store (none);
    }

    int getController (int slot) const noexcept
    {
        return valid (slot) ? controllerFor[(size_t) slot].load() : none;
    }

    // Assigns `controller` (0..127, or `none` to forget) to `slot`, taking it away from any
    // other parameter that had it.
    void setController (int slot, int controller) noexcept
    {
        if (! valid (slot))
            return;

        if (controller < 0 || controller > 127)
            controller = none;

        if (controller != none)
            for (auto& c : controllerFor)
                if (c.load() == controller)
                    c.store (none);

        controllerFor[(size_t) slot].store (controller);
    }

    void arm (int slot) noexcept       { armed.store (valid (slot) ? slot : none); }
    void disarm() noexcept             { armed.store (none); }
    int getArmed() const noexcept      { return armed.load(); }

    // Audio thread. Completes a pending learn if one is armed, then returns the slot this
    // controller drives, or `none`.
    int handleController (int controller) noexcept
    {
        if (const auto target = armed.exchange (none); target != none)
        {
            setController (target, controller);
            learned.store (target);
        }

        for (size_t i = 0; i < controllerFor.size(); ++i)
            if (controllerFor[i].load() == controller)
                return (int) i;

        return none;
    }

    // Message thread: the slot that just finished learning, once, or `none`.
    int takeLearned() noexcept         { return learned.exchange (none); }

    //==========================================================================
    // One "parameterId controller" pair per line; unknown ids and bad numbers are ignored.
    std::string toText() const
    {
        std::ostringstream out;

        for (int i = 0; i < params::numAutomatable; ++i)
            out << params::specs()[(size_t) i].id << ' ' << getController (i) << '\n';

        return out.str();
    }

    void fromText (const std::string& text)
    {
        clear();
        std::istringstream in (text);
        std::string line;

        while (std::getline (in, line))
        {
            std::istringstream fields (line);
            std::string id;
            int controller = none;

            if (! (fields >> id >> controller))
                continue;

            for (int i = 0; i < params::numAutomatable; ++i)
                if (id == params::specs()[(size_t) i].id)
                    setController (i, controller);
        }
    }

private:
    static bool valid (int slot) noexcept { return slot >= 0 && slot < params::numAutomatable; }

    std::array<std::atomic<int>, params::numAutomatable> controllerFor;
    std::atomic<int> armed { none };
    std::atomic<int> learned { none };
};

} // namespace llama::midi
