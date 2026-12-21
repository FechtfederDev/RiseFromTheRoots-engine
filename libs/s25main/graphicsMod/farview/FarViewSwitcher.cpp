// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewSwitcher.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"

namespace graphicsMod::farView::switcher {

namespace {
    namespace tok = uiTokens;
    constexpr int ARROW_SIZE = 28;
    constexpr int LABEL_WIDTH = 150;
    constexpr int TOP_GAP = 8;

    /// Name of a view for the player (translated)
    std::string getViewName(const View view)
    {
        switch(view)
        {
            case View::Off: return _("Off");
            case View::Transport: return _("Goods and roads");
            case View::Military: return _("Military");
            case View::Economy: return _("Workshops");
            case View::Blueprint: return _("Blueprint");
        }
        return {};
    }

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    /// A chevron pointing left (direction -1) or right (1) in the rectangle
    void drawArrow(const Rect& rect, const int direction)
    {
        const uiPainter::RectF r = toRect(rect);
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::BAR);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
        const float tip = cx + 4.f * static_cast<float>(direction), back = cx - 4.f * static_cast<float>(direction);
        uiPainter::line(back, cy - 7.f, tip, cy, 2.f, tok::ORNAMENT);
        uiPainter::line(tip, cy, back, cy + 7.f, 2.f, tok::ORNAMENT);
    }
} // namespace

Layout getLayout(const unsigned screenWidth)
{
    const int left = (static_cast<int>(screenWidth) - (2 * ARROW_SIZE + LABEL_WIDTH)) / 2;
    const Extent arrow(ARROW_SIZE, ARROW_SIZE);
    return Layout{Rect(Position(left, TOP_GAP), arrow),
                  Rect(Position(left + ARROW_SIZE, TOP_GAP), Extent(LABEL_WIDTH, ARROW_SIZE)),
                  Rect(Position(left + ARROW_SIZE + LABEL_WIDTH, TOP_GAP), arrow)};
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(isPointInRect(pos, layout.previous))
        return Hit::Previous;
    if(isPointInRect(pos, layout.next))
        return Hit::Next;
    return Hit::None;
}

std::string getLabel()
{
    return getViewName(current());
}

bool isShown()
{
    return isEnabled() && mapLook::isGlowing(frame::current());
}

void draw()
{
    if(!isShown())
        return;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize().x);
    const uiPainter::RectF label = toRect(layout.label);
    uiPainter::fillRoundRect(label, tok::RADIUS, tok::BAR);
    uiPainter::strokeRoundRect(label, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
    drawArrow(layout.previous, -1);
    drawArrow(layout.next, 1);
    NormalFont->draw(layout.label.getOrigin() + DrawPoint(layout.label.getSize() / 2u), getLabel(),
                     FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::TEXT));
}

bool onClick(const Position& pos)
{
    if(!isShown())
        return false;
    switch(getHit(getLayout(VIDEODRIVER.getRenderSize().x), pos))
    {
        case Hit::Previous: previous(); return true;
        case Hit::Next: next(); return true;
        case Hit::None: break;
    }
    return false;
}

bool onKeyDown(const KeyEvent& ke)
{
    if(!isShown() || ke.kt != KeyType::Char || ke.ctrl || ke.alt)
        return false;
    if(ke.c != KEY && ke.c != U'A')
        return false;
    // (Shift gives the capital letter)
    if(ke.shift || ke.c == U'A')
        previous();
    else
        next();
    return true;
}

} // namespace graphicsMod::farView::switcher
