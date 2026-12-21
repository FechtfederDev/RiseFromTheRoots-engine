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
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/farview/FarViewTransportOrder.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "world/GameWorld.h"

namespace graphicsMod::farView::sidePanel {

namespace {
    /// Width of the window: the longest name of a group of the transport order in German fits
    constexpr int WIDTH = 260;
    constexpr int PAD = 10;
    /// Space under the heading, so the content stands free of its line
    constexpr int HEADING_GAP = 4;
    /// Space above the button of the standard values
    constexpr int BUTTON_GAP = 8;

    bool isOpen_ = false;
    WindowPlace place_;

    Layout getLayoutFor(const GamePlayer& player)
    {
        return getLayout(VIDEODRIVER.getRenderSize(), transportOrder::getHeight(transportOrder::getNumEntries(player)),
                         place_);
    }
} // namespace

Layout getLayout(const Extent& screenSize, const unsigned contentHeight, const WindowPlace& place)
{
    Layout layout;
    const int height = PAD + panels::CLOSE_SIZE + HEADING_GAP + static_cast<int>(contentHeight) + BUTTON_GAP
                       + static_cast<int>(panels::STANDARD_BUTTON_SIZE.y) + PAD;
    layout.frame = place.getFrame(
      screenSize, panels::getFrameBeside(screenSize, goodsPanel::getLayout(screenSize).frame, Extent(WIDTH, height)));
    const int left = layout.frame.left;
    const int top = layout.frame.top;
    const int innerWidth = WIDTH - 2 * PAD;
    layout.closeButton = Rect(Position(left + PAD, top + PAD), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.heading =
      Rect(Position(layout.closeButton.right, top + PAD), Extent(innerWidth - panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.content =
      Rect(Position(left + PAD, top + PAD + panels::CLOSE_SIZE + HEADING_GAP), Extent(innerWidth, contentHeight));
    layout.standardButton = Rect(Position(left + (WIDTH - static_cast<int>(panels::STANDARD_BUTTON_SIZE.x)) / 2,
                                          layout.content.bottom + BUTTON_GAP),
                                 panels::STANDARD_BUTTON_SIZE);
    return layout;
}

bool isOpen()
{
    return isOpen_;
}

void setOpen(const bool open)
{
    isOpen_ = open;
    transportOrder::cancelDrag();
    place_.stopDrag();
    if(open)
    {
        distribution::setOpen(false);
        statistics::setOpen(false);
    }
}

bool isShown()
{
    return isOpen_ && goodsPanel::isShown();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Layout layout = getLayoutFor(player);
    goodsPanel::drawFrame(layout.frame);
    goodsPanel::drawHeadingLine(layout.heading, _("Transport order"), true);
    panels::drawCloseButton(layout.closeButton);
    panels::drawStandardButton(layout.standardButton, panels::canChangeSettings(player));
    transportOrder::draw(player, layout.content);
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
    if(place_.startDrag(layout.frame, getTitleBar(layout.frame, layout.heading), pos))
        return true;
    if(isPointInRect(pos, layout.standardButton))
    {
        if(panels::canChangeSettings(player))
        {
            // (as the button "Default" of the window of the game)
            transportOrder::cancelDrag();
            transportOrder::setStandard(GAMECLIENT, GAMECLIENT.visual_settings.transport_order,
                                        GAMECLIENT.default_settings.transport_order,
                                        leatheraddon::isAddonActive(player.getGameWorld()));
        }
        return true;
    }
    transportOrder::onLeftDown(pos, player, layout.content);
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    if(followMouse(place_, pos, isShown()))
        return true;
    return isShown() && transportOrder::onMouseMove(pos, player, getLayoutFor(player).content);
}

bool onLeftUp(const Position& pos, const GamePlayer& player)
{
    if(place_.stopDrag())
        return true;
    return isShown() && transportOrder::onLeftUp(pos, player, getLayoutFor(player).content);
}

} // namespace graphicsMod::farView::sidePanel
