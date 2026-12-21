// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ColourWorld.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "graphicsMod/frame/FrameContext.h"
#include <mygettext/mygettext.h>

namespace graphicsMod { namespace colourWorld {

    namespace {
        /// Moods of the contract: the package itself is European, mood1 Autumn, mood2 Original
        constexpr unsigned MOOD_EUROPEAN = 0;
        constexpr unsigned MOOD_AUTUMN = 1;
        constexpr unsigned MOOD_ORIGINAL = 2;
    } // namespace

    unsigned getMood(Value value)
    {
        switch(value)
        {
            case Value::Original: return MOOD_ORIGINAL;
            case Value::European: return MOOD_EUROPEAN;
            case Value::Autumn: break;
        }
        return MOOD_AUTUMN;
    }

    std::optional<Value> fromMood(unsigned mood)
    {
        switch(mood)
        {
            case MOOD_ORIGINAL: return Value::Original;
            case MOOD_EUROPEAN: return Value::European;
            case MOOD_AUTUMN: return Value::Autumn;
            default: return std::nullopt;
        }
    }

    bool isAvailable() { return frame::current().numMoods >= MOOD_ORIGINAL; }

    std::optional<Value> getCurrent()
    {
        if(!isAvailable())
            return std::nullopt;
        return fromMood(frame::current().mood);
    }

    void set(Value value, GraphicsModSettings& settings)
    {
        settings.set(graphicsMod::reg::Key::look_mood, static_cast<int>(getMood(value)));
        // Shown at once by the function of the switch (the adapter sets the mood of the world look)
        switches::applyToGame(*switches::find("look_mood"),
                              static_cast<unsigned>(settings.get(graphicsMod::reg::Key::look_mood)));
    }

    std::string getTitle(bool colon)
    {
        std::string title = _("Colour world");
        return colon ? title + ":" : title;
    }

    std::string getName(Value value)
    {
        switch(value)
        {
            case Value::Original: return _("Original");
            case Value::European: return _("European");
            case Value::Autumn: break;
        }
        return _("Autumnal");
    }

    std::string getTooltip(bool available)
    {
        if(!available)
            return _("Needs the HD package with colour worlds");
        return _("Colours and light of the new look: as in the original game, cool European or warm autumnal");
    }

}} // namespace graphicsMod::colourWorld
