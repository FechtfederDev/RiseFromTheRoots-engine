// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewDistribution.h"
#include "AddonHelperFunctions.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "LeatherLoader.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include <algorithm>
#include <array>
#include <limits>
#include <numeric>
#include <string>

namespace graphicsMod::farView::distribution {

namespace {
    namespace tok = uiTokens;

    constexpr int PAD = 10;
    /// Space under the name of the window and above the button of the standard distribution
    constexpr int HEADING_GAP = 6;
    constexpr int BUTTON_GAP = 8;
    /// A column of groups: room for the longest name of a building in German, its value in percent and its bar
    constexpr int COLUMN_WIDTH = 240;
    constexpr int COLUMN_GAP = 16;
    /// The picture and the name over a group: the picture as large as in the window of the goods
    constexpr int GROUP_HEADING_HEIGHT = 30;
    constexpr int PICTURE_SIZE = 26;
    /// The name of a group stands right of its picture: the widest picture (the boards, 32 pixels) and a little air
    constexpr int HEADING_INDENT = 36;
    /// Free space under a group, above the next one in its column
    constexpr int GROUP_GAP = 10;
    constexpr int ROW_HEIGHT = 24;
    /// The bar at the right of a row: room for the longest name of a building in German and the value in percent at
    /// its left
    constexpr int BAR_WIDTH = 90;
    constexpr int BAR_HEIGHT = 10;
    /// A bar takes the mouse this far off its ends, so its ends are easy to set
    constexpr int BAR_GRIP = 6;
    /// The value in percent before the bar: wide enough for "100%", and the space between it and the bar
    constexpr int PERCENT_WIDTH = 36;
    constexpr int PERCENT_GAP = 4;

    /// The window is open and the bar dragged now with its value: shown state of the interface, nothing of the game
    bool isOpen_ = false;
    std::optional<unsigned> dragEntry_;
    uint8_t dragValue_ = 0;

    int getGroupHeight(const Group& group)
    {
        return GROUP_HEADING_HEIGHT + static_cast<int>(group.entries.size()) * ROW_HEIGHT;
    }

    /// The right edge of the window of the view shown at the left, if any
    std::optional<int> getLeftWindowRight(const Extent& screenSize)
    {
        // (the widths of these windows do not depend on what they show)
        if(goodsPanel::isShown())
            return goodsPanel::getLayout(screenSize).frame.right;
        if(militaryPanel::isShown())
        {
            std::array<bool, militaryPanel::NUM_SETTINGS> isSettingShown{};
            isSettingShown.fill(true);
            return militaryPanel::getLayout(screenSize, isSettingShown).frame.right;
        }
        if(economyPanel::isShown())
            return economyPanel::getLayout(screenSize, {}).frame.right;
        return std::nullopt;
    }

    std::vector<Group> getGroupsFor(const GamePlayer& player)
    {
        return getGroups(makeIsUnusedBuilding(player.getGameWorld().getGGS()));
    }

    Layout getLayoutFor(const std::vector<Group>& groups)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, groups, getLeftWindowRight(screenSize));
    }

    void cancelDrag() { dragEntry_.reset(); }

    /// The picture of a group, as the distribution window shows it
    ITexture* getPicture(const GoodType good)
    {
        switch(good)
        {
            case GoodType::Fish: return LOADER.getTextureN("io", 80);
            case GoodType::Grain: return LOADER.getTextureN("io", 90);
            case GoodType::Iron: return LOADER.getTextureN("io", 81);
            case GoodType::Coal: return LOADER.getTextureN("io", 91);
            case GoodType::Wood: return LOADER.getTextureN("io", 89);
            case GoodType::Boards: return LOADER.getTextureN("io", 82);
            case GoodType::Water: return LOADER.getTextureN("io", 92);
            case GoodType::Ham:
                return LOADER.getTextureN("leather_bobs",
                                          leatheraddon::bobIndex[leatheraddon::BobType::DistributionOfPigsIcon]);
            default: return nullptr;
        }
    }

    /// The names of the distribution window: the fish stand for all food, the headquarters for the construction sites
    std::string getGroupName(const GoodType good)
    {
        return good == GoodType::Fish ? _("Foodstuff") : _(WARE_NAMES[good]);
    }
    std::string getEntryName(const unsigned index)
    {
        const BuildingType type = std::get<1>(distributionMap[index]);
        return type == BuildingType::Headquarters ? _("Construction") : _(BUILDING_NAMES[type]);
    }

    using goodsPanel::getCentreY;
    using goodsPanel::ROW_TEXT_SIZE;

    /// A bar filled up to the value, in the colour of the choice while it is dragged or under the mouse
    void drawBar(const Rect& bar, const uint8_t value, const bool isActive)
    {
        const uiPainter::RectF r = uiPainter::toRectF(bar);
        uiPainter::fillRoundRect(r, tok::RADIUS_SMALL, tok::SURFACE_RAISED);
        if(value > 0)
        {
            uiPainter::RectF filled = r;
            filled.right = r.left + (r.right - r.left) * static_cast<float>(value) / MAX_VALUE;
            uiPainter::fillRoundRect(filled, tok::RADIUS_SMALL, isActive ? tok::ACCENT : tok::ORNAMENT);
        }
        uiPainter::strokeRoundRect(r, tok::RADIUS_SMALL, tok::LINE_WIDTH, isActive ? tok::ACCENT : tok::LINE);
    }

    void drawBlock(const Block& block, const Distributions& current, const std::optional<BarHit>& hovered)
    {
        if(ITexture* texture = getPicture(block.good))
            goodsPanel::drawPicture(*texture, block.picture);
        goodsPanel::drawHeadingLine(block.heading, getGroupName(block.good), false);
        for(unsigned i = 0; i < block.rows.size(); ++i)
        {
            const unsigned index = block.entries[i];
            const bool isDragged = dragEntry_ == index;
            const Rect& row = block.rows[i];
            goodsPanel::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(row.left, getCentreY(row)),
                                 getEntryName(index), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
            // (held to the full bar as the bars of the distribution window, ctrlProgress)
            const uint8_t value = std::min(isDragged ? dragValue_ : current[index], MAX_VALUE);
            const bool isActive = isDragged || (!dragEntry_ && hovered && hovered->entry == index);
            const Rect& percent = block.percents[i];
            goodsPanel::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(percent.right, getCentreY(percent)),
                                 std::to_string(getPercent(value)) + "%", FontStyle::RIGHT | FontStyle::VCENTER,
                                 isActive ? tok::TEXT_SELECTED : tok::TEXT_QUIET);
            drawBar(block.bars[i], value, isActive);
        }
    }

    /// The bar of the building dragged now, if the window still shows it
    std::optional<Rect> getDraggedBar(const Layout& layout)
    {
        if(!dragEntry_)
            return std::nullopt;
        for(const Block& block : layout.blocks)
        {
            const auto it = std::ranges::find(block.entries, *dragEntry_);
            if(it != block.entries.end())
                return block.bars[static_cast<size_t>(it - block.entries.begin())];
        }
        return std::nullopt;
    }
} // namespace

std::vector<Group> getGroups(const std::function<bool(BuildingType)>& isUnused)
{
    std::vector<Group> groups;
    for(unsigned index = 0; index < distributionMap.size(); ++index)
    {
        const GoodType good = std::get<0>(distributionMap[index]);
        if(groups.empty() || groups.back().good != good)
            groups.push_back(Group{good, {}});
        if(!isUnused(std::get<1>(distributionMap[index])))
            groups.back().entries.push_back(index);
    }
    std::erase_if(groups, [](const Group& group) { return group.entries.size() <= 1u; });
    return groups;
}

std::vector<unsigned> getColumnStarts(const std::vector<int>& heights, const unsigned numColumns)
{
    const auto numGroups = static_cast<unsigned>(heights.size());
    const unsigned columns = std::min(numColumns, numGroups);
    if(columns == 0)
        return {};
    // (lowest highest column of the first i groups in c columns, and where its last column starts)
    constexpr int NONE = std::numeric_limits<int>::max();
    std::vector<std::vector<int>> best(columns + 1, std::vector<int>(numGroups + 1, NONE));
    std::vector<std::vector<unsigned>> start(columns + 1, std::vector<unsigned>(numGroups + 1, 0));
    std::vector<int> sums(numGroups + 1, 0);
    std::partial_sum(heights.begin(), heights.end(), sums.begin() + 1);
    best[0][0] = 0;
    for(unsigned c = 1; c <= columns; ++c)
    {
        for(unsigned i = c; i <= numGroups; ++i)
        {
            for(unsigned first = c - 1; first < i; ++first)
            {
                if(best[c - 1][first] == NONE)
                    continue;
                const int highest = std::max(best[c - 1][first], sums[i] - sums[first]);
                if(highest < best[c][i])
                {
                    best[c][i] = highest;
                    start[c][i] = first;
                }
            }
        }
    }
    std::vector<unsigned> starts(columns);
    unsigned end = numGroups;
    for(unsigned c = columns; c > 0; --c)
    {
        starts[c - 1] = start[c][end];
        end = starts[c - 1];
    }
    return starts;
}

Layout getLayout(const Extent& screenSize, const std::vector<Group>& groups, const std::optional<int> leftWindowRight)
{
    std::vector<int> heights;
    for(const Group& group : groups)
        heights.push_back(getGroupHeight(group) + GROUP_GAP);
    const std::vector<unsigned> starts = getColumnStarts(heights, MAX_COLUMNS);
    const auto numColumns = static_cast<int>(std::max<size_t>(starts.size(), 1u));
    int columnsHeight = 0;
    for(size_t c = 0; c < starts.size(); ++c)
    {
        const unsigned end = c + 1 < starts.size() ? starts[c + 1] : static_cast<unsigned>(groups.size());
        int height = -GROUP_GAP;
        for(unsigned i = starts[c]; i < end; ++i)
            height += heights[i];
        columnsHeight = std::max(columnsHeight, height);
    }
    const int width = 2 * PAD + numColumns * COLUMN_WIDTH + (numColumns - 1) * COLUMN_GAP;
    const int height = PAD + panels::CLOSE_SIZE + HEADING_GAP + columnsHeight + BUTTON_GAP
                       + static_cast<int>(panels::STANDARD_BUTTON_SIZE.y) + PAD;
    const Extent size(width, height);
    Layout layout;
    layout.frame = panels::getFrame(screenSize, size);
    if(leftWindowRight)
    {
        // (a frame of no size at the right edge of the window at the left, in the height of this one)
        layout.frame =
          panels::getFrameBeside(screenSize, Rect(Position(*leftWindowRight, layout.frame.top), Extent(0, 0)), size);
    }
    // (where the screen is narrow it covers the window at the left rather than leave the screen)
    const int rightmost = static_cast<int>(screenSize.x) - panels::SCREEN_MARGIN;
    if(layout.frame.right > rightmost)
        layout.frame.move(Position(std::max(panels::SCREEN_MARGIN, rightmost - width) - layout.frame.left, 0));

    const int left = layout.frame.left;
    const int top = layout.frame.top;
    layout.closeButton = Rect(Position(left + PAD, top + PAD), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.heading = Rect(Position(layout.closeButton.right, top + PAD),
                          Extent(width - 2 * PAD - panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    const int columnsTop = top + PAD + panels::CLOSE_SIZE + HEADING_GAP;
    for(size_t c = 0; c < starts.size(); ++c)
    {
        const unsigned end = c + 1 < starts.size() ? starts[c + 1] : static_cast<unsigned>(groups.size());
        const int columnLeft = left + PAD + static_cast<int>(c) * (COLUMN_WIDTH + COLUMN_GAP);
        const int columnRight = columnLeft + COLUMN_WIDTH;
        int y = columnsTop;
        for(unsigned i = starts[c]; i < end; ++i)
        {
            Block& block = layout.blocks.emplace_back();
            block.good = groups[i].good;
            block.entries = groups[i].entries;
            const int headingCentre = y + GROUP_HEADING_HEIGHT / 2;
            block.picture =
              Rect(Position(columnLeft, headingCentre - PICTURE_SIZE / 2), Extent(PICTURE_SIZE, PICTURE_SIZE));
            block.heading = Rect(Position(columnLeft + HEADING_INDENT, y),
                                 Extent(COLUMN_WIDTH - HEADING_INDENT, GROUP_HEADING_HEIGHT));
            y += GROUP_HEADING_HEIGHT;
            for(size_t e = 0; e < block.entries.size(); ++e, y += ROW_HEIGHT)
            {
                block.rows.push_back(Rect(Position(columnLeft, y), Extent(COLUMN_WIDTH, ROW_HEIGHT)));
                const Rect bar(Position(columnRight - BAR_GRIP - BAR_WIDTH, y + (ROW_HEIGHT - BAR_HEIGHT) / 2),
                               Extent(BAR_WIDTH, BAR_HEIGHT));
                block.bars.push_back(bar);
                block.percents.push_back(
                  Rect(Position(bar.left - PERCENT_GAP - PERCENT_WIDTH, y), Extent(PERCENT_WIDTH, ROW_HEIGHT)));
            }
            y += GROUP_GAP;
        }
    }
    layout.standardButton = Rect(Position(left + (width - static_cast<int>(panels::STANDARD_BUTTON_SIZE.x)) / 2,
                                          columnsTop + columnsHeight + BUTTON_GAP),
                                 panels::STANDARD_BUTTON_SIZE);
    return layout;
}

std::optional<BarHit> getBarAt(const Layout& layout, const Position& pos)
{
    for(const Block& block : layout.blocks)
    {
        for(size_t i = 0; i < block.rows.size(); ++i)
        {
            const Rect& bar = block.bars[i];
            if(isPointInRect(pos, block.rows[i]) && pos.x >= bar.left - BAR_GRIP && pos.x < bar.right + BAR_GRIP)
                return BarHit{block.entries[i], bar};
        }
    }
    return std::nullopt;
}

uint8_t getValueAt(const Rect& bar, const int x)
{
    const int width = std::max(1, static_cast<int>(bar.getSize().x));
    const int value = ((x - bar.left) * MAX_VALUE + width / 2) / width;
    return static_cast<uint8_t>(std::clamp(value, 0, static_cast<int>(MAX_VALUE)));
}

unsigned getPercent(const uint8_t value)
{
    // (as the bars of the distribution window, ctrlProgress: position * 100 / maximum)
    return value * 100u / MAX_VALUE;
}

bool change(GameCommandFactory& factory, Distributions& current, const unsigned index, const uint8_t value)
{
    RTTR_Assert(index < current.size());
    if(current[index] == value)
        return false;
    Distributions changed = current;
    changed[index] = value;
    if(!factory.ChangeDistribution(changed))
        return false;
    current = changed;
    return true;
}

bool setStandard(GameCommandFactory& factory, Distributions& current, const Distributions& standard)
{
    if(standard == current || !factory.ChangeDistribution(standard))
        return false;
    current = standard;
    return true;
}

bool isOpen()
{
    return isOpen_;
}

void setOpen(const bool open)
{
    isOpen_ = open;
    cancelDrag();
    if(open)
        sidePanel::setOpen(false);
}

bool isShown()
{
    return isOpen_ && switcher::isShown();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    // The release may have gone to another window
    if(dragEntry_ && !VIDEODRIVER.isLeftDown())
        cancelDrag();
    // In a replay the settings are those of the player watched, as the distribution window reads them
    if(GAMECLIENT.isReplayModeOn())
        player.fillVisualSettings(GAMECLIENT.visual_settings);
    const Layout layout = getLayoutFor(getGroupsFor(player));
    const bool canChange = panels::canChangeSettings(player);
    goodsPanel::drawFrame(layout.frame);
    goodsPanel::drawHeadingLine(layout.heading, _("Distribution of goods"), true);
    panels::drawCloseButton(layout.closeButton);
    const std::optional<BarHit> hovered = canChange ? getBarAt(layout, VIDEODRIVER.getMousePos()) : std::nullopt;
    for(const Block& block : layout.blocks)
        drawBlock(block, GAMECLIENT.visual_settings.distribution, hovered);
    panels::drawStandardButton(layout.standardButton, canChange);
}

bool onLeftDown(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayoutFor(getGroupsFor(player));
    if(!isPointInRect(pos, layout.frame))
        return false;
    if(isPointInRect(pos, layout.closeButton))
    {
        setOpen(false);
        return true;
    }
    if(!panels::canChangeSettings(player))
        return true;
    if(isPointInRect(pos, layout.standardButton))
    {
        cancelDrag();
        setStandard(GAMECLIENT, GAMECLIENT.visual_settings.distribution, GAMECLIENT.default_settings.distribution);
    } else if(const std::optional<BarHit> hit = getBarAt(layout, pos))
    {
        dragEntry_ = hit->entry;
        dragValue_ = getValueAt(hit->bar, pos.x);
    }
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    if(!isShown() || !dragEntry_)
        return false;
    if(const std::optional<Rect> bar = getDraggedBar(getLayoutFor(getGroupsFor(player))))
        dragValue_ = getValueAt(*bar, pos.x);
    return true;
}

bool onLeftUp(const Position& pos, const GamePlayer& player)
{
    if(!isShown() || !dragEntry_)
        return false;
    onMouseMove(pos, player);
    const unsigned index = *dragEntry_;
    cancelDrag();
    if(panels::canChangeSettings(player))
        change(GAMECLIENT, GAMECLIENT.visual_settings.distribution, index, dragValue_);
    return true;
}

} // namespace graphicsMod::farView::distribution
