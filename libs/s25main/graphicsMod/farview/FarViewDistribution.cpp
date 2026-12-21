// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewDistribution.h"
#include "AddonHelperFunctions.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "LeatherLoader.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::distribution {

namespace {
    namespace tok = uiTokens;

    /// A field of a group: its picture as large as in the window of the goods and a little air around it
    constexpr int GROUP_BOX_SIZE = 30;
    constexpr int PICTURE_SIZE = 26;
    constexpr int HEADING_HEIGHT = 22;
    /// Space between the fields of the groups and the name of the chosen one, and under that name
    constexpr int GAP = 4;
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

    /// The chosen group and the bar dragged now with its value: shown state of the interface, nothing of the game
    unsigned chosenGroup_ = 0;
    std::optional<unsigned> dragEntry_;
    uint8_t dragValue_ = 0;

    std::vector<Group> getGroupsFor(const GamePlayer& player)
    {
        return getGroups(makeIsUnusedBuilding(player.getGameWorld().getGGS()));
    }

    unsigned getChosenGroup(const std::vector<Group>& groups)
    {
        return groups.empty() ? 0 : std::min(chosenGroup_, static_cast<unsigned>(groups.size() - 1));
    }

    unsigned getNumEntries(const std::vector<Group>& groups)
    {
        return groups.empty() ? 0 : static_cast<unsigned>(groups[getChosenGroup(groups)].entries.size());
    }

    Layout getLayoutFor(const std::vector<Group>& groups, const Rect& content)
    {
        return getLayout(content, static_cast<unsigned>(groups.size()), getNumEntries(groups));
    }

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

    void drawGroupBox(const Rect& box, const GoodType good, const bool isChosen)
    {
        const uiPainter::RectF r = uiPainter::toRectF(box).grown(-1.f);
        if(isChosen)
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        if(ITexture* texture = getPicture(good))
        {
            const Position centre(box.left + GROUP_BOX_SIZE / 2, getCentreY(box));
            goodsPanel::drawPicture(*texture, Rect(centre - Position(PICTURE_SIZE / 2, PICTURE_SIZE / 2),
                                                   Extent(PICTURE_SIZE, PICTURE_SIZE)));
        }
    }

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

unsigned getHeight(const unsigned mostEntries)
{
    return GROUP_BOX_SIZE + GAP + HEADING_HEIGHT + GAP + mostEntries * ROW_HEIGHT;
}

Layout getLayout(const Rect& content, const unsigned numGroups, const unsigned numEntries)
{
    Layout layout;
    const int width = static_cast<int>(content.getSize().x);
    const int boxWidth =
      numGroups == 0 ? GROUP_BOX_SIZE : std::min(GROUP_BOX_SIZE, width / static_cast<int>(numGroups));
    for(unsigned i = 0; i < numGroups; ++i)
    {
        layout.groupBoxes.push_back(
          Rect(Position(content.left + static_cast<int>(i) * boxWidth, content.top), Extent(boxWidth, GROUP_BOX_SIZE)));
    }
    int y = content.top + GROUP_BOX_SIZE + GAP;
    layout.heading = Rect(Position(content.left, y), Extent(width, HEADING_HEIGHT));
    y += HEADING_HEIGHT + GAP;
    for(unsigned i = 0; i < numEntries; ++i, y += ROW_HEIGHT)
    {
        layout.rows.push_back(Rect(Position(content.left, y), Extent(width, ROW_HEIGHT)));
        const Rect& bar =
          layout.bars.emplace_back(Position(content.right - BAR_GRIP - BAR_WIDTH, y + (ROW_HEIGHT - BAR_HEIGHT) / 2),
                                   Extent(BAR_WIDTH, BAR_HEIGHT));
        layout.percents.push_back(
          Rect(Position(bar.left - PERCENT_GAP - PERCENT_WIDTH, y), Extent(PERCENT_WIDTH, ROW_HEIGHT)));
    }
    return layout;
}

std::optional<unsigned> getGroupAt(const Layout& layout, const Position& pos)
{
    for(unsigned i = 0; i < layout.groupBoxes.size(); ++i)
    {
        if(isPointInRect(pos, layout.groupBoxes[i]))
            return i;
    }
    return std::nullopt;
}

std::optional<unsigned> getBarAt(const Layout& layout, const Position& pos)
{
    for(unsigned i = 0; i < layout.rows.size(); ++i)
    {
        const Rect& bar = layout.bars[i];
        if(isPointInRect(pos, layout.rows[i]) && pos.x >= bar.left - BAR_GRIP && pos.x < bar.right + BAR_GRIP)
            return i;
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

unsigned getHeight(const GamePlayer& player)
{
    unsigned mostEntries = 0;
    for(const Group& group : getGroupsFor(player))
        mostEntries = std::max(mostEntries, static_cast<unsigned>(group.entries.size()));
    return getHeight(mostEntries);
}

void cancelDrag()
{
    dragEntry_.reset();
}

void draw(const GamePlayer& player, const Rect& content)
{
    // The release may have gone to another window
    if(dragEntry_ && !VIDEODRIVER.isLeftDown())
        cancelDrag();
    const std::vector<Group> groups = getGroupsFor(player);
    if(groups.empty())
        return;
    const unsigned chosen = getChosenGroup(groups);
    const Layout layout = getLayoutFor(groups, content);
    for(unsigned i = 0; i < groups.size(); ++i)
        drawGroupBox(layout.groupBoxes[i], groups[i].good, i == chosen);
    goodsPanel::drawHeadingLine(layout.heading, getGroupName(groups[chosen].good), false);
    const std::optional<unsigned> hovered =
      sidePanel::canChange(player) ? getBarAt(layout, VIDEODRIVER.getMousePos()) : std::nullopt;
    const Distributions& current = GAMECLIENT.visual_settings.distribution;
    for(unsigned i = 0; i < layout.rows.size(); ++i)
    {
        const unsigned index = groups[chosen].entries[i];
        const bool isDragged = dragEntry_ == index;
        const Rect& row = layout.rows[i];
        goodsPanel::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(row.left, getCentreY(row)),
                             getEntryName(index), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
        const uint8_t value = isDragged ? dragValue_ : current[index];
        const bool isActive = isDragged || (!dragEntry_ && hovered == i);
        const Rect& percent = layout.percents[i];
        goodsPanel::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(percent.right, getCentreY(percent)),
                             std::to_string(getPercent(value)) + "%", FontStyle::RIGHT | FontStyle::VCENTER,
                             isActive ? tok::TEXT_SELECTED : tok::TEXT_QUIET);
        drawBar(layout.bars[i], value, isActive);
    }
}

bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& content)
{
    const std::vector<Group> groups = getGroupsFor(player);
    const Layout layout = getLayoutFor(groups, content);
    if(const std::optional<unsigned> group = getGroupAt(layout, pos))
    {
        chosenGroup_ = *group;
        cancelDrag();
        return true;
    }
    const std::optional<unsigned> bar = getBarAt(layout, pos);
    if(!bar || !sidePanel::canChange(player))
        return false;
    dragEntry_ = groups[getChosenGroup(groups)].entries[*bar];
    dragValue_ = getValueAt(layout.bars[*bar], pos.x);
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& content)
{
    if(!dragEntry_)
        return false;
    const std::vector<Group> groups = getGroupsFor(player);
    const Layout layout = getLayoutFor(groups, content);
    const std::vector<unsigned>& entries = groups[getChosenGroup(groups)].entries;
    const auto it = std::find(entries.begin(), entries.end(), *dragEntry_);
    if(it != entries.end())
        dragValue_ = getValueAt(layout.bars[static_cast<size_t>(it - entries.begin())], pos.x);
    return true;
}

bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& content)
{
    if(!dragEntry_)
        return false;
    onMouseMove(pos, player, content);
    const unsigned index = *dragEntry_;
    cancelDrag();
    if(sidePanel::canChange(player))
        change(GAMECLIENT, GAMECLIENT.visual_settings.distribution, index, dragValue_);
    return true;
}

} // namespace graphicsMod::farView::distribution
