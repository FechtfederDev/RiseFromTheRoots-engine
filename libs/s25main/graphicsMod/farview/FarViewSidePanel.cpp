// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewSidePanel.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "LeatherLoader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewTransportOrder.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "world/GameWorld.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::sidePanel {

namespace {
    /// Width of the window: the longest name of a group of the transport order in German fits
    constexpr int WIDTH = 260;
    constexpr int PAD = 10;
    constexpr int TAB_HEIGHT = 22;
    /// Space under the names of the tabs, so the content stands free of their line
    constexpr int TAB_GAP = 4;
    /// The button of the standard values: space above it and its size
    constexpr int BUTTON_GAP = 8;
    constexpr Extent BUTTON_SIZE(120, 24);
    /// The cross that closes the window: as high as the names of the tabs, before them in the top left corner as the
    /// windows of the game have it
    constexpr int CLOSE_SIZE = TAB_HEIGHT;
    /// Half the length of a stroke of the cross, from its centre
    constexpr float CROSS_HALF = 5.f;
    constexpr float CROSS_WIDTH = 2.f;

    Tab tab_ = Tab::Transport;
    bool isOpen_ = false;

    std::string getTabName(const Tab tab)
    {
        switch(tab)
        {
            case Tab::Transport: return _("Transport");
            case Tab::Distribution: return _("Distribution");
        }
        return {};
    }

    unsigned getContentHeight(const GamePlayer& player)
    {
        // (as high as the highest tab, so the window keeps its place when the tab changes)
        return std::max(transportOrder::getHeight(transportOrder::getNumEntries(player)),
                        distribution::getHeight(player));
    }

    Layout getLayoutFor(const GamePlayer& player)
    {
        return getLayout(VIDEODRIVER.getRenderSize(), getContentHeight(player));
    }

    /// The button of the standard values, lighter under the mouse; quiet where the settings cannot change
    void drawStandardButton(const Rect& button, const bool isEnabled)
    {
        namespace tok = uiTokens;
        const uiPainter::RectF r = uiPainter::toRectF(button);
        const bool isHovered = isEnabled && isPointInRect(VIDEODRIVER.getMousePos(), button);
        uiPainter::fillRoundRect(r, tok::RADIUS, isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isHovered ? tok::ORNAMENT : tok::LINE);
        const DrawPoint centre(button.left + static_cast<int>(button.getSize().x) / 2,
                               button.top + static_cast<int>(button.getSize().y) / 2);
        goodsPanel::drawText(uiFont::Face::Text, goodsPanel::BUTTON_TEXT_SIZE, centre, _("Default"),
                             FontStyle::CENTER | FontStyle::VCENTER, isEnabled ? tok::TEXT : tok::TEXT_QUIET);
    }

    /// The cross, lighter under the mouse
    void drawCloseButton(const Rect& button)
    {
        namespace tok = uiTokens;
        const uiPainter::RectF r = uiPainter::toRectF(button);
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        if(isHovered)
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_HOVER);
        const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
        const tok::Rgba color = isHovered ? tok::TEXT : tok::ORNAMENT;
        uiPainter::line(cx - CROSS_HALF, cy - CROSS_HALF, cx + CROSS_HALF, cy + CROSS_HALF, CROSS_WIDTH, color);
        uiPainter::line(cx - CROSS_HALF, cy + CROSS_HALF, cx + CROSS_HALF, cy - CROSS_HALF, CROSS_WIDTH, color);
    }

    /// Sends the standard values of the chosen tab, as the button "Default" of its window of the game does
    void setStandard(const GamePlayer& player)
    {
        switch(tab_)
        {
            case Tab::Transport:
                transportOrder::cancelDrag();
                transportOrder::setStandard(GAMECLIENT, GAMECLIENT.visual_settings.transport_order,
                                            GAMECLIENT.default_settings.transport_order,
                                            leatheraddon::isAddonActive(player.getGameWorld()));
                break;
            case Tab::Distribution:
                distribution::cancelDrag();
                distribution::setStandard(GAMECLIENT, GAMECLIENT.visual_settings.distribution,
                                          GAMECLIENT.default_settings.distribution);
                break;
        }
    }
} // namespace

Layout getLayout(const Extent& screenSize, const unsigned contentHeight)
{
    Layout layout;
    const int height =
      PAD + TAB_HEIGHT + TAB_GAP + static_cast<int>(contentHeight) + BUTTON_GAP + static_cast<int>(BUTTON_SIZE.y) + PAD;
    layout.frame = panels::getFrameBeside(screenSize, goodsPanel::getLayout(screenSize).frame, Extent(WIDTH, height));
    const int left = layout.frame.left;
    const int top = layout.frame.top;
    const int innerWidth = WIDTH - 2 * PAD;
    // (the tabs leave the corner at the left to the cross)
    layout.closeButton = Rect(Position(left + PAD, top + PAD), Extent(CLOSE_SIZE, CLOSE_SIZE));
    const int tabsLeft = layout.closeButton.right;
    const int tabWidth = (innerWidth - CLOSE_SIZE) / static_cast<int>(NUM_TABS);
    for(unsigned i = 0; i < NUM_TABS; ++i)
    {
        layout.tabs.push_back(
          TabBox{Rect(Position(tabsLeft + static_cast<int>(i) * tabWidth, top + PAD), Extent(tabWidth, TAB_HEIGHT)),
                 static_cast<Tab>(i)});
    }
    layout.content = Rect(Position(left + PAD, top + PAD + TAB_HEIGHT + TAB_GAP), Extent(innerWidth, contentHeight));
    layout.standardButton = Rect(
      Position(left + (WIDTH - static_cast<int>(BUTTON_SIZE.x)) / 2, layout.content.bottom + BUTTON_GAP), BUTTON_SIZE);
    return layout;
}

std::optional<Tab> getTabAt(const Layout& layout, const Position& pos)
{
    for(const TabBox& box : layout.tabs)
    {
        if(isPointInRect(pos, box.rect))
            return box.tab;
    }
    return std::nullopt;
}

Tab getTab()
{
    return tab_;
}

void setTab(const Tab tab)
{
    tab_ = tab;
    transportOrder::cancelDrag();
    distribution::cancelDrag();
}

bool isOpen()
{
    return isOpen_;
}

void setOpen(const bool open)
{
    isOpen_ = open;
    transportOrder::cancelDrag();
    distribution::cancelDrag();
}

bool isShown()
{
    return isOpen_ && goodsPanel::isShown();
}

bool canChange(const GamePlayer& player)
{
    return !GAMECLIENT.isReplayModeOn() && player.getPlayerId() == GAMECLIENT.getPlayerId();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Layout layout = getLayoutFor(player);
    goodsPanel::drawFrame(layout.frame);
    for(const TabBox& box : layout.tabs)
        goodsPanel::drawHeadingLine(box.rect, getTabName(box.tab), box.tab == tab_);
    drawCloseButton(layout.closeButton);
    drawStandardButton(layout.standardButton, canChange(player));
    switch(tab_)
    {
        case Tab::Transport: transportOrder::draw(player, layout.content); break;
        case Tab::Distribution: distribution::draw(player, layout.content); break;
    }
}

bool onLeftDown(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayoutFor(player);
    if(!isPointInRect(pos, layout.frame))
        return false;
    if(isPointInRect(pos, layout.closeButton))
    {
        setOpen(false);
        return true;
    }
    if(const std::optional<Tab> tab = getTabAt(layout, pos))
    {
        setTab(*tab);
        return true;
    }
    if(isPointInRect(pos, layout.standardButton))
    {
        if(canChange(player))
            setStandard(player);
        return true;
    }
    switch(tab_)
    {
        case Tab::Transport: transportOrder::onLeftDown(pos, player, layout.content); break;
        case Tab::Distribution: distribution::onLeftDown(pos, player, layout.content); break;
    }
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayoutFor(player);
    switch(tab_)
    {
        case Tab::Transport: return transportOrder::onMouseMove(pos, player, layout.content);
        case Tab::Distribution: return distribution::onMouseMove(pos, player, layout.content);
    }
    return false;
}

bool onLeftUp(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayoutFor(player);
    switch(tab_)
    {
        case Tab::Transport: return transportOrder::onLeftUp(pos, player, layout.content);
        case Tab::Distribution: return distribution::onLeftUp(pos, player, layout.content);
    }
    return false;
}

} // namespace graphicsMod::farView::sidePanel
