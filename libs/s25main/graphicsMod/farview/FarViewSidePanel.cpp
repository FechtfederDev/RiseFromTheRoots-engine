// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewSidePanel.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewTransportOrder.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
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
    /// At least between the window and each edge of the screen, as for the window of the goods
    constexpr int SCREEN_MARGIN = 28;

    Tab tab_ = Tab::Transport;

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
} // namespace

Layout getLayout(const Extent& screenSize, const unsigned contentHeight)
{
    Layout layout;
    const int height = PAD + TAB_HEIGHT + TAB_GAP + static_cast<int>(contentHeight) + PAD;
    const int left = static_cast<int>(screenSize.x) - SCREEN_MARGIN - WIDTH;
    const int top = std::max(SCREEN_MARGIN, (static_cast<int>(screenSize.y) - height) / 2);
    layout.frame = Rect(Position(left, top), Extent(WIDTH, height));
    const int innerWidth = WIDTH - 2 * PAD;
    const int tabWidth = innerWidth / static_cast<int>(NUM_TABS);
    for(unsigned i = 0; i < NUM_TABS; ++i)
    {
        layout.tabs.push_back(
          TabBox{Rect(Position(left + PAD + static_cast<int>(i) * tabWidth, top + PAD), Extent(tabWidth, TAB_HEIGHT)),
                 static_cast<Tab>(i)});
    }
    layout.content = Rect(Position(left + PAD, top + PAD + TAB_HEIGHT + TAB_GAP), Extent(innerWidth, contentHeight));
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

bool isShown()
{
    return goodsPanel::isShown();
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
    if(const std::optional<Tab> tab = getTabAt(layout, pos))
    {
        setTab(*tab);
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
