// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SwitchNotice.h"
#include "Loader.h"
#include "Register.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/Fallback.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/IRenderer.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"

namespace graphicsMod { namespace switchNotice {

    namespace {
        constexpr unsigned SHOW_MS = 3000;
        constexpr unsigned FADE_MS = 500;
        constexpr unsigned MAX_REASON = 60;

        struct Notice
        {
            std::string text;
            unsigned start = 0;
        };
        Notice& notice()
        {
            static Notice n;
            return n;
        }

        /// Short reason: up to details in parentheses, the log has all of it
        std::string shortReason(const std::string& error)
        {
            std::string reason = error.substr(0, error.find(" ("));
            if(reason.size() > MAX_REASON)
                reason = reason.substr(0, MAX_REASON - 3) + "...";
            return reason;
        }
    } // namespace

    void show(const std::string& text) { notice() = {text, VIDEODRIVER.getTickCount()}; }

    void clear() { notice().text.clear(); }

    void draw()
    {
        const std::string failed = failureText(fallback::takeUnreported());
        if(!failed.empty())
            show(failed);
        Notice& n = notice();
        if(n.text.empty())
            return;
        const unsigned elapsed = VIDEODRIVER.getTickCount() - n.start;
        if(elapsed >= SHOW_MS + FADE_MS)
        {
            n.text.clear();
            return;
        }
        const unsigned alpha = elapsed <= SHOW_MS ? 0xFF : 0xFF - 0xFF * (elapsed - SHOW_MS) / FADE_MS;
        // Upper third of the screen, on a dark box so it stays readable on bright terrain
        const Extent screen = VIDEODRIVER.getRenderSize();
        const unsigned width = LargeFont->getWidth(n.text), height = LargeFont->getHeight();
        const DrawPoint pos(screen.x / 2, screen.y / 5);
        constexpr unsigned padX = 16, padY = 8;
        const Rect box(DrawPoint(pos.x - static_cast<int>(width / 2 + padX), pos.y - static_cast<int>(padY)),
                       Extent(width + 2 * padX, height + 2 * padY));
        VIDEODRIVER.getRenderer()->drawRect(box, setAlpha(COLOR_BLACK, alpha * 0xB0 / 0xFF));
        LargeFont->draw(pos, n.text, FontStyle::CENTER | FontStyle::TOP, setAlpha(COLOR_YELLOW, alpha));
    }

    std::string hdText(bool shown) { return shown ? _("HD textures on") : _("HD textures off"); }

    std::string lookText(bool shown, const std::string& error)
    {
        if(shown && !error.empty())
            return helpers::format(_("Shaders not available: %1%"), shortReason(error));
        return shown ? _("Shaders on") : _("Shaders off");
    }

    std::string allText(bool shown, const std::string& error)
    {
        const std::string text = switchText(_("All effects"), shown);
        return shown && !error.empty() ? text + ", " + lookText(true, error) : text;
    }

    std::string failureText(const std::vector<std::pair<std::string, std::string>>& failures)
    {
        if(failures.empty())
            return "";
        const std::string& key = failures.front().first;
        const reg::Entry* e = reg::find(key);
        std::string text =
          helpers::format(_("%1% not available: %2%"), e ? _(e->text) : key, shortReason(failures.front().second));
        if(failures.size() > 1)
            text += " (+" + std::to_string(failures.size() - 1) + ")";
        return text;
    }

    std::string switchText(const std::string& name, bool shown)
    {
        return helpers::format(shown ? _("%1% on") : _("%1% off"), name);
    }

}} // namespace graphicsMod::switchNotice
