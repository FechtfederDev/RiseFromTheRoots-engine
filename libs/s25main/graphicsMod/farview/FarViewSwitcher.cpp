// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewSwitcher.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "graphicsMod/zoom/ZoomLens.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "world/GameWorldViewer.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace graphicsMod::farView::switcher {

namespace {
    namespace tok = uiTokens;
    constexpr int ARROW_SIZE = 32;
    constexpr float TEXT_SIZE = 24.f;
    /// Free space between the longest name and each arrow
    constexpr float TEXT_PAD = 10.f;

    /// Name of a view for the player (translated)
    std::string getViewName(const View view)
    {
        switch(view)
        {
            case View::Off: return _("Building sites");
            case View::Military: return _("Military");
            case View::Economy: return _("Economy");
        }
        return {};
    }

    /// The name in capitals, as the titles of the menus show it
    std::string getCaption(const View view)
    {
        return uiFont::encode(uiFont::toUpper(uiFont::decode(getViewName(view))));
    }

    /// Width of a caption in units, estimated where the theme font is not there
    float getTitleWidth(const std::string& caption, const float textSize)
    {
        if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Title, textSize, caption))
            return *width;
        return static_cast<float>(uiFont::decode(caption).size()) * textSize * 0.75f;
    }

    float getCaptionWidth(const View view) { return getTitleWidth(getCaption(view), TEXT_SIZE); }

    /// The longest caption of all views, so the arrows do not move when the view changes
    float getWidestCaption()
    {
        float widest = 0.f;
        for(const View view : ALL_VIEWS)
            widest = std::max(widest, getCaptionWidth(view));
        return widest;
    }

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    /// A window is shown unless it is at the left and a window beside covers those
    bool isUncovered(const Window& window)
    {
        return !window.getLeftFrame || std::none_of(WINDOWS.begin(), WINDOWS.end(), [](const Window& other) {
            return other.coversLeftWindows && other.coversLeftWindows();
        });
    }

    /// Gives the mouse to the windows shown the topmost first, until one uses it
    template<typename T_Pass>
    bool passToWindows(const T_Pass& pass)
    {
        return std::any_of(WINDOWS.rbegin(), WINDOWS.rend(),
                           [&pass](const Window& window) { return isUncovered(window) && pass(window); });
    }

    /// A chevron pointing left (direction -1) or right (1) in the rectangle, free on the map: a dark stroke under the
    /// bronze one lifts it from light ground
    void drawArrow(const Rect& rect, const int direction)
    {
        const uiPainter::RectF r = toRect(rect);
        const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
        const float tip = cx + 5.f * static_cast<float>(direction), back = cx - 5.f * static_cast<float>(direction);
        uiPainter::glow(PointF(cx, cy), 17.f, tok::withAlpha(tok::INK, 0.4f));
        uiPainter::line(back, cy - 9.f, tip, cy, 5.f, tok::withAlpha(tok::INK, 0.75f));
        uiPainter::line(tip, cy, back, cy + 9.f, 5.f, tok::withAlpha(tok::INK, 0.75f));
        uiPainter::line(back, cy - 9.f, tip, cy, 2.5f, tok::ORNAMENT);
        uiPainter::line(tip, cy, back, cy + 9.f, 2.5f, tok::ORNAMENT);
    }

    /// The caption centred in the rectangle, on a soft dark halo and a hard shadow, no box
    void drawCaption(const Rect& rect, const std::string& caption, const float textSize, const float width)
    {
        const uiPainter::RectF r = toRect(rect);
        const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
        const float half = width / 2.f;
        for(float x = cx - half + 6.f; x < cx + half - 4.f; x += 14.f)
            uiPainter::glow(PointF(x, cy), 24.f, tok::withAlpha(tok::INK, 0.5f));
        const DrawPoint centre(static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(cy)));
        const FontStyle style = FontStyle::CENTER | FontStyle::VCENTER;
        if(uiTheme::hasFonts())
        {
            // A ring of dark copies round the letters keeps them readable on light ground
            const unsigned ink = tok::toArgb(tok::withAlpha(tok::INK, 0.55f));
            for(const DrawPoint& offset : {DrawPoint(-1, 0), DrawPoint(1, 0), DrawPoint(0, -1), DrawPoint(0, 2)})
                uiTheme::drawLabel(uiFont::Face::Title, textSize, centre + offset, caption, style, ink);
            uiTheme::drawLabel(uiFont::Face::Title, textSize, centre, caption, style, tok::toArgb(tok::TEXT));
        } else
            NormalFont->draw(centre, caption, style, tok::toArgb(tok::TEXT));
    }

    std::vector<Rect>& drawnFrames()
    {
        static std::vector<Rect> frames;
        return frames;
    }
} // namespace

Layout getLayout(const unsigned screenWidth)
{
    const int labelWidth = static_cast<int>(std::ceil(getWidestCaption() + 2.f * TEXT_PAD));
    const int left = (static_cast<int>(screenWidth) - (2 * ARROW_SIZE + labelWidth)) / 2;
    const int top = static_cast<int>(zoomLens::BAND_Y) - ARROW_SIZE / 2;
    const Extent arrow(ARROW_SIZE, ARROW_SIZE);
    return Layout{Rect(Position(left, top), arrow),
                  Rect(Position(left + ARROW_SIZE, top), Extent(labelWidth, ARROW_SIZE)),
                  Rect(Position(left + ARROW_SIZE + labelWidth, top), arrow)};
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
    // With the building sites, at every zoom (the views come of the button, not of the zoom)
    return isEnabled() && sitesShown();
}

void draw(const GamePlayer& player)
{
    drawnFrames().clear();
    // (not where the all key hides the views for a moment: the economy view comes back as it was)
    if(current() != View::Economy)
        chain::leave();
    if(!isShown())
    {
        for(const Window& window : WINDOWS)
        {
            if(window.close)
                window.close();
        }
        return;
    }
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize().x);
    drawCaption(layout.label, getCaption(current()), TEXT_SIZE, getCaptionWidth(current()));
    drawArrow(layout.previous, -1);
    drawArrow(layout.next, 1);
    for(const Window& window : WINDOWS)
    {
        if(window.draw && isUncovered(window))
            window.draw(player);
    }
    for(const Window& window : WINDOWS)
    {
        if(window.drawOver)
            window.drawOver();
    }
}

void addWindowFrame(const Rect& frame)
{
    drawnFrames().push_back(frame);
}

bool isOverWindow(const Position& pos)
{
    return helpers::containsIf(drawnFrames(), [&pos](const Rect& frame) { return isPointInRect(pos, frame); });
}

const std::vector<Rect>& getWindowFrames()
{
    return drawnFrames();
}

bool onClick(const Position& pos, GameWorldViewer& viewer)
{
    if(!isShown())
        return false;
    if(passToWindows([&](const Window& window) { return window.onLeftDown && window.onLeftDown(pos, viewer); }))
        return true;
    switch(getHit(getLayout(VIDEODRIVER.getRenderSize().x), pos))
    {
        case Hit::Previous: previous(); return true;
        case Hit::Next: next(); return true;
        case Hit::None: break;
    }
    return false;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    return isShown() && passToWindows([&](const Window& window) {
               return window.onMouseMove && window.onMouseMove(pos, player);
           });
}

bool onLeftUp(const MouseCoords& mc, const GamePlayer& player)
{
    return isShown()
           && passToWindows([&](const Window& window) { return window.onLeftUp && window.onLeftUp(mc, player); });
}

bool onKeyDown(const KeyEvent& ke, const bool isScreenActive)
{
    if(!isShown() || ke.ctrl || ke.alt)
        return false;
    if(ke.kt == KeyType::Tab && isScreenActive)
    {
        if(ke.shift)
            previous();
        else
            next();
        return true;
    }
    if(ke.kt != KeyType::Char)
        return false;
    if(showsEconomyPlan() && (ke.c == GOODS_KEY || ke.c == U'W'))
    {
        goods::choose(ke.shift || ke.c == U'W' ? -1 : 1);
        return true;
    }
    if(ke.c != KEY && ke.c != U'A')
        return false;
    // (Shift gives the capital letter)
    if(ke.shift || ke.c == U'A')
        previous();
    else
        next();
    return true;
}

void startGame(const bool sitesShown)
{
    set(View::Off);
    setSitesShown(sitesShown);
    chain::reset();
}

} // namespace graphicsMod::farView::switcher
