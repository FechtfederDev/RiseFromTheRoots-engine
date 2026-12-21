// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewSwitcher.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "graphicsMod/zoom/ZoomLens.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "world/GameWorldViewer.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::switcher {

namespace {
    namespace tok = uiTokens;
    constexpr int ARROW_SIZE = 32;
    constexpr float TEXT_SIZE = 24.f;
    /// Free space between the longest name and each arrow
    constexpr float TEXT_PAD = 10.f;
    /// Free space between the arrow at the right and the button of the distribution, and the size of its picture
    constexpr int BUTTON_GAP = 8;
    constexpr int BUTTON_PICTURE_SIZE = 26;

    /// Name of a view for the player (translated)
    std::string getViewName(const View view)
    {
        switch(view)
        {
            case View::Off: return _("Building sites");
            case View::Transport: return _("Goods and roads");
            case View::Military: return _("Military");
            case View::Economy: return _("Workshops");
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
    /// The button of the window of the distribution: the picture of the distribution in the menu of the game in a frame
    /// like the buttons of the windows, marked while the window is open
    void drawDistributionButton(const Rect& button)
    {
        const bool isOpen = distribution::isOpen();
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isOpen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOpen || isHovered ? tok::ORNAMENT : tok::LINE);
        if(ITexture* picture = LOADER.getTextureN("io", 134))
        {
            const Position centre = button.getOrigin() + Position(button.getSize() / 2u);
            goodsPanel::drawPicture(*picture, Rect(centre - Position(BUTTON_PICTURE_SIZE / 2, BUTTON_PICTURE_SIZE / 2),
                                                   Extent(BUTTON_PICTURE_SIZE, BUTTON_PICTURE_SIZE)));
        }
    }
} // namespace

Layout getLayout(const unsigned screenWidth)
{
    const int labelWidth = static_cast<int>(std::ceil(getWidestCaption() + 2.f * TEXT_PAD));
    const int left = (static_cast<int>(screenWidth) - (2 * ARROW_SIZE + labelWidth)) / 2;
    const int top = static_cast<int>(zoomLens::BAND_Y) - ARROW_SIZE / 2;
    const Extent arrow(ARROW_SIZE, ARROW_SIZE);
    const int nextLeft = left + ARROW_SIZE + labelWidth;
    return Layout{Rect(Position(left, top), arrow),
                  Rect(Position(left + ARROW_SIZE, top), Extent(labelWidth, ARROW_SIZE)),
                  Rect(Position(nextLeft, top), arrow), Rect(Position(nextLeft + ARROW_SIZE + BUTTON_GAP, top), arrow)};
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(isPointInRect(pos, layout.previous))
        return Hit::Previous;
    if(isPointInRect(pos, layout.next))
        return Hit::Next;
    if(isPointInRect(pos, layout.distribution))
        return Hit::Distribution;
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
    if(!isShown())
        return;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize().x);
    drawCaption(layout.label, getCaption(current()), TEXT_SIZE, getCaptionWidth(current()));
    drawArrow(layout.previous, -1);
    drawArrow(layout.next, 1);
    drawDistributionButton(layout.distribution);
    goodsPanel::draw(player);
    sidePanel::draw(player);
    militaryPanel::draw(player);
    economyPanel::draw(player);
    distribution::draw(player);
    statistics::draw(player);
    statistics::drawButtonTooltip();
    if(isPointInRect(VIDEODRIVER.getMousePos(), layout.distribution))
        panels::drawTooltip(_("Distribution of goods"));
}

bool onClick(const Position& pos, GameWorldViewer& viewer)
{
    if(!isShown())
        return false;
    // (the windows of the distribution and of the statistics lie over the others)
    if(distribution::onLeftDown(pos, viewer.getPlayer()) || statistics::onLeftDown(pos)
       || sidePanel::onLeftDown(pos, viewer.getPlayer()) || goodsPanel::onClick(pos)
       || militaryPanel::onClick(pos, viewer) || economyPanel::onClick(pos, viewer.getPlayer()))
        return true;
    switch(getHit(getLayout(VIDEODRIVER.getRenderSize().x), pos))
    {
        case Hit::Previous: previous(); return true;
        case Hit::Next: next(); return true;
        case Hit::Distribution: distribution::setOpen(!distribution::isOpen()); return true;
        case Hit::None: break;
    }
    return false;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    return isShown() && (distribution::onMouseMove(pos, player) || sidePanel::onMouseMove(pos, player));
}

bool onLeftUp(const Position& pos, const GamePlayer& player)
{
    return isShown() && (distribution::onLeftUp(pos, player) || sidePanel::onLeftUp(pos, player));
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
    if(showsGoodsPlan() && (ke.c == GOODS_KEY || ke.c == U'W'))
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
    goods::resetPicked();
    clearChosenWorkshops();
}

} // namespace graphicsMod::farView::switcher
