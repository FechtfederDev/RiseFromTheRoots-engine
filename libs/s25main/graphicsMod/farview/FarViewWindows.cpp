// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/MouseCoords.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "world/GameWorldViewer.h"
#include <array>
#include <optional>

/// The table of the windows of the views (switcher::WINDOWS). Only this file knows them all, so a window reaches the
/// others through the table and a new window is one more line here.
namespace graphicsMod::farView::switcher {

namespace {
    /// The windows at the left edge of the screen, the window of the view shown
    constexpr Window makeLeftWindow(void (*draw)(const GamePlayer&),
                                    bool (*onLeftDown)(const Position&, GameWorldViewer&),
                                    std::optional<Rect> (*getLeftFrame)(const Extent&))
    {
        Window window;
        window.draw = draw;
        window.onLeftDown = onLeftDown;
        window.getLeftFrame = getLeftFrame;
        return window;
    }

    /// The windows beside the window at the left, one of them open at a time
    constexpr Window makeSideWindow(const SideWindow side, void (*draw)(const GamePlayer&),
                                    bool (*onLeftDown)(const Position&, GameWorldViewer&),
                                    bool (*onMouseMove)(const Position&, const GamePlayer&),
                                    bool (*onLeftUp)(const MouseCoords&, const GamePlayer&), bool (*isOpen)(),
                                    void (*setOpen)(bool), void (*drawOver)() = nullptr,
                                    bool (*coversLeftWindows)() = nullptr)
    {
        Window window;
        window.draw = draw;
        window.onLeftDown = onLeftDown;
        window.onMouseMove = onMouseMove;
        window.onLeftUp = onLeftUp;
        window.drawOver = drawOver;
        window.side = side;
        window.isOpen = isOpen;
        window.setOpen = setOpen;
        window.coversLeftWindows = coversLeftWindows;
        return window;
    }

    // (the widths of the windows at the left do not depend on what they show)
    std::optional<Rect> getGoodsFrame(const Extent& screenSize)
    {
        if(!goodsPanel::isShown())
            return std::nullopt;
        return goodsPanel::getLayout(screenSize).frame;
    }

    std::optional<Rect> getMilitaryFrame(const Extent& screenSize)
    {
        if(!militaryPanel::isShown())
            return std::nullopt;
        std::array<bool, militaryPanel::NUM_SETTINGS> isSettingShown{};
        isSettingShown.fill(true);
        return militaryPanel::getLayout(screenSize, isSettingShown).frame;
    }

    std::optional<Rect> getEconomyFrame(const Extent& screenSize)
    {
        if(!economyPanel::isShown())
            return std::nullopt;
        return economyPanel::getLayout(screenSize, {}).frame;
    }
} // namespace

constexpr std::array<Window, NUM_WINDOWS> WINDOWS = {
  makeLeftWindow(
    goodsPanel::draw, [](const Position& pos, GameWorldViewer&) { return goodsPanel::onClick(pos); }, getGoodsFrame),
  makeSideWindow(
    SideWindow::Transport, sidePanel::draw,
    [](const Position& pos, GameWorldViewer& viewer) { return sidePanel::onLeftDown(pos, viewer.getPlayer()); },
    sidePanel::onMouseMove,
    [](const MouseCoords& mc, const GamePlayer& player) { return sidePanel::onLeftUp(mc.pos, player); },
    sidePanel::isOpen, sidePanel::setOpen),
  makeLeftWindow(militaryPanel::draw, militaryPanel::onClick, getMilitaryFrame),
  makeLeftWindow(
    economyPanel::draw,
    [](const Position& pos, GameWorldViewer& viewer) { return economyPanel::onClick(pos, viewer.getPlayer()); },
    getEconomyFrame),
  makeSideWindow(
    SideWindow::Distribution, distribution::draw,
    [](const Position& pos, GameWorldViewer& viewer) { return distribution::onLeftDown(pos, viewer.getPlayer()); },
    distribution::onMouseMove,
    [](const MouseCoords& mc, const GamePlayer& player) { return distribution::onLeftUp(mc.pos, player); },
    distribution::isOpen, distribution::setOpen),
  makeSideWindow(
    SideWindow::Statistics, statistics::draw,
    [](const Position& pos, GameWorldViewer& viewer) { return statistics::onLeftDown(pos, viewer.getPlayer()); },
    [](const Position& pos, const GamePlayer&) { return statistics::onMouseMove(pos); },
    [](const MouseCoords& mc, const GamePlayer& player) { return statistics::onLeftUp(mc.pos, mc.dbl_click, player); },
    statistics::isOpen, statistics::setOpen, statistics::drawButtonTooltip, statistics::coversLeftWindows),
};

} // namespace graphicsMod::farView::switcher
