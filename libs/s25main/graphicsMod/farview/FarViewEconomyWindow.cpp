// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomyWindow.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwBuildingProductivities.h"
#include "mygettext/mygettext.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::economyWindow {

namespace {
    using switcher::SideWindow;
    /// Free space inside the frame
    constexpr int PAD = 10;
    constexpr int HEADING_HEIGHT = 22;
    /// Space between the parts of the window
    constexpr int SECTION_GAP = 4;
    constexpr int BUTTON_HEIGHT = 24;
    constexpr int BUTTON_GAP = 4;
    /// The button of the distribution, with the shorter name, is narrower than the one of the transport order
    constexpr int DISTRIBUTION_BUTTON_WIDTH = 96;
    /// The buttons of the foot on a low screen, where all three share one row
    constexpr int COMPACT_DISTRIBUTION_WIDTH = 66;
    constexpr int COMPACT_STATISTICS_WIDTH = 88;

    WindowPlace place_;
    panels::OpenTop openTop_;
    /// Where the heading in the title bar was pressed, until the window moves or the button is let go
    std::optional<Position> headingPress_;

    /// The parts of the window from its top left corner at origin
    Layout layOut(const Position& origin, const int roomHeight, const chain::Tab tab,
                  const std::vector<BuildingType>& types, const std::vector<goods::ChainPlace>& chainTypes)
    {
        Layout layout;
        layout.tab = tab;
        const int innerWidth = WIDTH - 2 * PAD;
        const int left = origin.x + PAD;
        int y = origin.y + PAD;
        layout.heading = Rect(Position(left, y), Extent(innerWidth, HEADING_HEIGHT));
        // (the line of the heading and the triangles of the depth need room between them)
        y += HEADING_HEIGHT + 2 * SECTION_GAP;
        layout.depth = chainDepth::getLayout(Rect(Position(left, y), Extent(innerWidth, chainDepth::HEIGHT)));
        y += chainDepth::HEIGHT + SECTION_GAP;
        // (the tabs as in the window of the military view)
        const int tabWidth = innerWidth / 2;
        layout.tabs[0] = Rect(Position(left, y), Extent(tabWidth, panels::TAB_HEIGHT));
        layout.tabs[1] = Rect(Position(left + tabWidth, y), Extent(innerWidth - tabWidth, panels::TAB_HEIGHT));
        y += panels::TAB_HEIGHT + 2 * SECTION_GAP;
        const int statisticsHeight = static_cast<int>(panels::STATISTICS_BUTTON_SIZE.y);
        const int footHeight = SECTION_GAP + BUTTON_HEIGHT + SECTION_GAP + statisticsHeight + PAD;
        const auto layOutBody = [&](const int bodyRoom) {
            if(tab == chain::Tab::Goods)
            {
                layout.goods = goodsPanel::getLayout(Position(left, y), innerWidth, bodyRoom, chainTypes);
                return layout.goods.height;
            }
            layout.workshops = economyPanel::getLayout(Position(left, y), innerWidth, bodyRoom, types);
            return layout.workshops.height;
        };
        const int bodyRoom = origin.y + roomHeight - y - footHeight;
        int bodyHeight = layOutBody(bodyRoom);
        // (on a low screen the statistics button joins the row of the other two, which leaves its row to the body)
        const bool isCompact = bodyHeight > bodyRoom;
        if(isCompact)
            bodyHeight = layOutBody(bodyRoom + SECTION_GAP + statisticsHeight);
        y += bodyHeight + SECTION_GAP;
        const int distributionWidth = isCompact ? COMPACT_DISTRIBUTION_WIDTH : DISTRIBUTION_BUTTON_WIDTH;
        const int statisticsWidth = isCompact ? COMPACT_STATISTICS_WIDTH + BUTTON_GAP : 0;
        layout.distributionButton = Rect(Position(left, y), Extent(distributionWidth, BUTTON_HEIGHT));
        layout.transportButton =
          Rect(Position(left + distributionWidth + BUTTON_GAP, y),
               Extent(innerWidth - distributionWidth - BUTTON_GAP - statisticsWidth, BUTTON_HEIGHT));
        if(isCompact)
        {
            layout.statisticsButton = Rect(Position(left + innerWidth - COMPACT_STATISTICS_WIDTH, y),
                                           Extent(COMPACT_STATISTICS_WIDTH, BUTTON_HEIGHT));
            y += BUTTON_HEIGHT + PAD;
        } else
        {
            y += BUTTON_HEIGHT + SECTION_GAP;
            layout.statisticsButton = panels::getStatisticsButton(left, innerWidth, y);
            y += statisticsHeight + PAD;
        }
        layout.frame = Rect(origin, Extent(WIDTH, y - origin.y));
        return layout;
    }

    std::vector<BuildingType> getAllTypes()
    {
        const auto& all = iwBuildingProductivities::allIcons;
        return std::vector<BuildingType>(all.begin(), all.end());
    }

    Layout getCurrentLayout(const GamePlayer& player)
    {
        return getLayout(VIDEODRIVER.getRenderSize(), chain::getTab(), economyPanel::getTypes(player),
                         goodsPanel::getBuiltChainTypes(player), place_, openTop_);
    }

    /// The heading of the chain: the good or the type chosen in the tab shown, or how many are chosen
    std::string getChainHeading()
    {
        std::string chainName = _("Chain");
        if(chain::getTab() == chain::Tab::Goods)
        {
            const std::vector<GoodType> chosen = goods::getGoods();
            if(chosen.empty())
                return chainName;
            if(chosen.size() == 1)
                return chainName + ": " + _(WARE_NAMES[chosen.front()]);
            return chainName + ": " + helpers::format(_("%1% goods"), chosen.size());
        }
        const std::vector<BuildingType>& chosen = getChosenWorkshops();
        if(chosen.empty())
            return chainName;
        if(chosen.size() == 1)
            return chainName + ": " + _(BUILDING_NAMES[chosen.front()]);
        return chainName + ": " + helpers::format(_("%1% types"), chosen.size());
    }

    /// The building of the engraving in the middle of the depth: the one that leads the chain of the goods, or the type
    /// chosen last; without a choice the headquarters, where all chains meet
    BuildingType getBaseBuilding(const GamePlayer& player)
    {
        const auto hasPicture = [&player](const BuildingType type) {
            return chainDepth::hasPicture(player.nation, type);
        };
        if(chain::getTab() == chain::Tab::Goods)
            return chainDepth::getBaseBuilding(goods::getGoods(), hasPicture);
        const std::vector<BuildingType>& chosen = getChosenWorkshops();
        return !chosen.empty() && hasPicture(chosen.back()) ? chosen.back() : BuildingType::Headquarters;
    }

    void clearChoice()
    {
        if(chain::getTab() == chain::Tab::Goods)
            goods::resetChoice();
        else
            clearChosenWorkshops();
    }
} // namespace

Layout getLayout(const Extent& screenSize, const chain::Tab tab, const std::vector<BuildingType>& types,
                 const std::vector<goods::ChainPlace>& chainTypes, const WindowPlace& place,
                 const panels::OpenTop& openTop)
{
    const int room = static_cast<int>(screenSize.y) - 2 * panels::SCREEN_MARGIN;
    const Extent size = layOut(Position(0, 0), room, tab, types, chainTypes).frame.getSize();
    const Rect frame = place.getFrame(screenSize, openTop.getFrame(screenSize, size));
    return layOut(frame.getOrigin(), room, tab, types, chainTypes);
}

Rect getFrame(const Extent& screenSize)
{
    if(const std::optional<Rect> drawn = openTop_.getDrawn(screenSize))
        return place_.getFrame(screenSize, *drawn);
    return getLayout(screenSize, chain::getTab(), getAllTypes(), goodsPanel::getChainTypes(), place_).frame;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    Hit hit;
    if(!isPointInRect(pos, layout.frame))
        return hit;
    hit.isInside = true;
    hit.isHeading = isPointInRect(pos, layout.heading);
    hit.depth = chainDepth::getStopAt(layout.depth, pos);
    for(const chain::Tab tab : {chain::Tab::Goods, chain::Tab::Workshops})
    {
        if(isPointInRect(pos, layout.tabs[static_cast<size_t>(tab)]))
            hit.tab = tab;
    }
    if(layout.tab == chain::Tab::Goods)
        hit.goods = goodsPanel::getHit(layout.goods, pos);
    else
        hit.workshops = economyPanel::getHit(layout.workshops, pos);
    hit.isDistributionButton = isPointInRect(pos, layout.distributionButton);
    hit.isTransportButton = isPointInRect(pos, layout.transportButton);
    hit.isStatisticsButton = isPointInRect(pos, layout.statisticsButton);
    return hit;
}

bool isShown()
{
    return isEnabled() && sitesShown() && showsEconomyPlan();
}

std::optional<BuildingType> getHovered(const GamePlayer& player)
{
    if(!isShown())
        return std::nullopt;
    const Hit hit = getHit(getCurrentLayout(player), VIDEODRIVER.getMousePos());
    return hit.workshops.type ? hit.workshops.type : hit.goods.type;
}

void close()
{
    openTop_.close();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
    {
        close();
        return;
    }
    const Layout layout = getCurrentLayout(player);
    openTop_.open(VIDEODRIVER.getRenderSize(), layout.frame.getSize());
    panels::drawFrame(layout.frame);
    const bool hasChoice = !chain::getChoice().isEmpty();
    panels::drawHeadingLine(layout.heading, getChainHeading(), hasChoice);
    chainDepth::draw(layout.depth, player.nation, getBaseBuilding(player));
    panels::drawTab(layout.tabs[0], _("Goods"), layout.tab == chain::Tab::Goods);
    panels::drawTab(layout.tabs[1], _("Workshops"), layout.tab == chain::Tab::Workshops);
    if(layout.tab == chain::Tab::Goods)
        goodsPanel::draw(layout.goods, player);
    else
        economyPanel::draw(layout.workshops, player);
    panels::drawToggleButton(layout.distributionButton, _("Distribution"), panels::isOpen(SideWindow::Distribution));
    panels::drawToggleButton(layout.transportButton, _("Transport order"), panels::isOpen(SideWindow::Transport));
    panels::drawStatisticsButton(layout.statisticsButton, statistics::isOpen());
    chainDepth::drawTooltip(layout.depth);
}

bool onLeftDown(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getCurrentLayout(player);
    const Hit hit = getHit(layout, pos);
    if(!hit.isInside)
        return false;
    if(!hit.depth && place_.startDrag(layout.frame, getTitleBar(layout.frame, layout.heading), pos))
    {
        if(hit.isHeading)
            headingPress_ = pos;
        return true;
    }
    if(hit.depth)
        chainDepth::choose(*hit.depth);
    else if(hit.tab)
        chain::setTab(*hit.tab);
    else if(hit.goods.good)
        goods::toggleGood(*hit.goods.good);
    else if(hit.goods.category)
        goods::toggleCategory(*hit.goods.category);
    else if(hit.workshops.type)
        chooseWorkshop(*hit.workshops.type);
    else if(hit.workshops.isHeading)
        clearChosenWorkshops();
    else if((hit.goods.isAllButton || hit.workshops.isAllButton) && chain::getChoice().isEmpty())
        setAllProductivity(!showsAllProductivity());
    else if(hit.isDistributionButton)
        panels::setOpen(SideWindow::Distribution, !panels::isOpen(SideWindow::Distribution));
    else if(hit.isTransportButton)
        panels::setOpen(SideWindow::Transport, !panels::isOpen(SideWindow::Transport));
    else if(hit.isStatisticsButton)
        statistics::setOpen(!statistics::isOpen());
    return true;
}

bool onMouseMove(const Position& pos)
{
    if(headingPress_ && pos != *headingPress_)
        headingPress_.reset();
    return followMouse(place_, pos, isShown());
}

bool onLeftUp()
{
    if(headingPress_ && place_.isDragging())
        clearChoice();
    headingPress_.reset();
    return place_.stopDrag();
}

} // namespace graphicsMod::farView::economyWindow
