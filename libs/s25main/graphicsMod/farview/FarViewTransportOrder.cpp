// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewTransportOrder.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "LeatherLoader.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/ITexture.h"
#include "world/GameWorld.h"
#include "gameData/GoodConsts.h"
#include "gameData/SettingTypeConv.h"
#include <algorithm>
#include <array>
#include <string>

namespace graphicsMod::farView::transportOrder {

namespace {
    namespace tok = uiTokens;

    /// The picture and the name of a group, by its standard priority, as the transport window shows them
    struct Group
    {
        std::optional<GoodType> good;
        /// The picture in "io" for the groups of more goods than one
        unsigned ioPicture;
        const char* name;
    };
    /// Index: the standard priority of the group (STD_TRANSPORT_PRIO); a good of the group lends its name unless the
    /// group has its own
    constexpr std::array<Group, std::tuple_size_v<TransportOrders>> GROUPS = {
      {{GoodType::Coins, 0, nullptr},
       {std::nullopt, 111, gettext_noop("Weapons")},
       {GoodType::Beer, 0, nullptr},
       {GoodType::Iron, 0, nullptr},
       {GoodType::Gold, 0, nullptr},
       {GoodType::IronOre, 0, nullptr},
       {GoodType::Coal, 0, nullptr},
       {GoodType::Leather, 0, gettext_noop("Leatherworking")},
       {GoodType::Boards, 0, nullptr},
       {GoodType::Stones, 0, nullptr},
       {GoodType::Wood, 0, nullptr},
       {GoodType::Water, 0, nullptr},
       {std::nullopt, 80, gettext_noop("Food")},
       {GoodType::Hammer, 0, gettext_noop("Tools")},
       {GoodType::Boat, 0, nullptr}}};

    /// Width of the list beside the window of the goods: the longest name of a group in German fits
    constexpr int WIDTH = 220;
    /// Space between the window of the goods and the list
    constexpr int GAP = 8;
    constexpr int PAD = 10;
    constexpr int HEADING_HEIGHT = 22;
    /// Space under the heading, so the marker of the first gap stands free of its line
    constexpr int HEADING_GAP = 4;
    /// An entry: the picture as large as in the window of the goods and a little air around it
    constexpr int ROW_HEIGHT = 28;
    constexpr int PICTURE_SIZE = 26;
    /// Room for the number of the place in front of the picture
    constexpr int NUMBER_WIDTH = 22;
    /// Space between the number and the picture, and between the picture and the name
    constexpr int NUMBER_GAP = 6;
    constexpr int PICTURE_GAP = 8;
    constexpr int NAME_OFFSET = NUMBER_WIDTH + PICTURE_SIZE + PICTURE_GAP;
    constexpr float TEXT_SIZE = 13.f;
    /// The dragged entry stands a little to the right of the list, so the free place under it stays in sight
    constexpr int LIFT_SHIFT = 12;
    /// The frame of the free place, as thick as two lines of the frame
    constexpr float FREE_PLACE_LINE_WIDTH = 2.f;

    /// The entry dragged now and whether the list is open: shown state of the interface, nothing of the game
    Drag drag_;
    bool isOpen_ = false;

    bool hasLeather(const GamePlayer& player) { return leatheraddon::isAddonActive(player.getGameWorld()); }

    /// The order can change for the own player outside a replay, as in the transport window
    bool canChange(const GamePlayer& player)
    {
        return !GAMECLIENT.isReplayModeOn() && player.getPlayerId() == GAMECLIENT.getPlayerId();
    }

    Order getCurrentShownOrder(const GamePlayer& player)
    {
        return getShownOrder(GAMECLIENT.visual_settings.transport_order, hasLeather(player));
    }

    Layout getLayoutFor(const GamePlayer& player, const Rect& panelFrame)
    {
        return getLayout(panelFrame, static_cast<unsigned>(getCurrentShownOrder(player).size()));
    }

    ITexture* getPicture(const Group& group)
    {
        if(group.good)
            return LOADER.getWareTex(*group.good);
        return LOADER.getTextureN("io", group.ioPicture);
    }

    std::string getName(const Group& group) { return group.name ? _(group.name) : _(WARE_NAMES[*group.good]); }

    int getCentreY(const Rect& rect) { return rect.top + static_cast<int>(rect.getSize().y) / 2; }

    /// The number of the place, counted from 1 as in the transport window
    void drawNumber(const Rect& rect, const unsigned place, const tok::Rgba color)
    {
        goodsPanel::drawText(uiFont::Face::Text, TEXT_SIZE,
                             DrawPoint(rect.left + NUMBER_WIDTH - NUMBER_GAP, getCentreY(rect)),
                             std::to_string(place + 1), FontStyle::RIGHT | FontStyle::VCENTER, color);
    }

    void drawRow(const Rect& rect, const unsigned place, const Group& group)
    {
        drawNumber(rect, place, tok::TEXT_QUIET);
        if(ITexture* texture = getPicture(group))
        {
            goodsPanel::drawPicture(*texture,
                                    Rect(Position(rect.left + NUMBER_WIDTH, getCentreY(rect) - PICTURE_SIZE / 2),
                                         Extent(PICTURE_SIZE, PICTURE_SIZE)));
        }
        goodsPanel::drawText(uiFont::Face::Text, TEXT_SIZE, DrawPoint(rect.left + NAME_OFFSET, getCentreY(rect)),
                             getName(group), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
    }

    /// The place the dragged entry goes to: free, framed in the colour of the choice, with its number
    void drawFreePlace(const Rect& rect, const unsigned place)
    {
        const uiPainter::RectF r = uiPainter::toRectF(rect).grown(-1.f);
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
        uiPainter::strokeRoundRect(r, tok::RADIUS, FREE_PLACE_LINE_WIDTH, tok::ACCENT);
        drawNumber(rect, place, tok::TEXT_SELECTED);
    }

    /// The dragged entry lifted off the list under the mouse, kept inside the list in the height, with the number of
    /// the place it goes to
    void drawLifted(const Layout& layout, const unsigned place, const Group& group, const Position& mousePos)
    {
        const Rect& source = layout.rows[place];
        const int top = std::clamp(mousePos.y - ROW_HEIGHT / 2, layout.rows.front().top - ROW_HEIGHT / 2,
                                   layout.rows.back().top + ROW_HEIGHT / 2);
        const Rect lifted(Position(source.left + LIFT_SHIFT, top), source.getSize());
        const uiPainter::RectF r = uiPainter::toRectF(lifted);
        uiPainter::dropShadow(r, tok::RADIUS, tok::SHADOW_OFFSET / 2.f, tok::SHADOW_BLUR / 2.f, tok::SHADOW);
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        drawRow(lifted, place, group);
    }
} // namespace

Order getShownOrder(const TransportOrders& order, const bool hasLeather)
{
    Order shown(order.begin(), order.end());
    if(!hasLeather)
        helpers::erase(shown, STD_TRANSPORT_PRIO[GoodType::Leather]);
    return shown;
}

TransportOrders toTransmitted(const Order& shown, const bool hasLeather)
{
    TransportOrders result;
    RTTR_Assert(shown.size() == result.size() - (hasLeather ? 0 : 1));
    std::copy(shown.begin(), shown.end(), result.begin());
    if(!hasLeather)
        result.back() = STD_TRANSPORT_PRIO[GoodType::Leather];
    return result;
}

std::optional<Order> getMoved(const Order& order, const unsigned from, const unsigned slot)
{
    RTTR_Assert(from < order.size() && slot <= order.size());
    if(slot == from || slot == from + 1)
        return std::nullopt;
    Order result = order;
    const auto itFrom = result.begin() + from;
    if(slot < from)
        std::rotate(result.begin() + slot, itFrom, itFrom + 1);
    else
        std::rotate(itFrom, itFrom + 1, result.begin() + slot);
    return result;
}

unsigned getDropPlace(const unsigned from, const unsigned slot)
{
    return slot > from ? slot - 1 : slot;
}

Layout getLayout(const Rect& panelFrame, const unsigned numEntries)
{
    Layout layout;
    const int left = panelFrame.right + GAP;
    const int top = panelFrame.top;
    layout.heading = Rect(Position(left + PAD, top + PAD), Extent(WIDTH - 2 * PAD, HEADING_HEIGHT));
    int y = layout.heading.bottom + HEADING_GAP;
    for(unsigned i = 0; i < numEntries; ++i, y += ROW_HEIGHT)
        layout.rows.emplace_back(Position(left + PAD, y), Extent(WIDTH - 2 * PAD, ROW_HEIGHT));
    layout.frame = Rect(Position(left, top), Extent(WIDTH, y + PAD - top));
    return layout;
}

std::optional<unsigned> getRowAt(const Layout& layout, const Position& pos)
{
    for(unsigned i = 0; i < layout.rows.size(); ++i)
    {
        if(isPointInRect(pos, layout.rows[i]))
            return i;
    }
    return std::nullopt;
}

unsigned getSlotAt(const Layout& layout, const Position& pos)
{
    if(layout.rows.empty())
        return 0;
    const int offset = pos.y - layout.rows.front().top + ROW_HEIGHT / 2;
    return static_cast<unsigned>(std::clamp(offset / ROW_HEIGHT, 0, static_cast<int>(layout.rows.size())));
}

void Drag::begin(const unsigned from, const unsigned slot)
{
    from_ = from;
    slot_ = slot;
}

void Drag::moveTo(const unsigned slot)
{
    RTTR_Assert(isActive());
    slot_ = slot;
}

unsigned Drag::getFrom() const
{
    RTTR_Assert(isActive());
    return *from_;
}

bool drop(Drag& drag, const unsigned slot, GameCommandFactory& factory, TransportOrders& current, const bool hasLeather)
{
    if(!drag.isActive())
        return false;
    const unsigned from = drag.getFrom();
    drag.cancel();
    const std::optional<Order> moved = getMoved(getShownOrder(current, hasLeather), from, slot);
    if(!moved)
        return false;
    const TransportOrders order = toTransmitted(*moved, hasLeather);
    if(!factory.ChangeTransport(order))
        return false;
    current = order;
    return true;
}

bool isOpen()
{
    return isOpen_;
}

void toggle()
{
    isOpen_ = !isOpen_;
    drag_.cancel();
}

void draw(const GamePlayer& player, const Rect& panelFrame)
{
    if(!isOpen())
        return;
    Drag& drag = drag_;
    // The release may have gone to another window
    if(drag.isActive() && !VIDEODRIVER.isLeftDown())
        drag.cancel();
    const Order order = getCurrentShownOrder(player);
    const Layout layout = getLayout(panelFrame, static_cast<unsigned>(order.size()));
    goodsPanel::drawFrame(layout.frame);
    goodsPanel::drawHeadingLine(layout.heading, _("Transport order"), drag.isActive());
    if(!drag.isActive())
    {
        const std::optional<unsigned> hovered =
          canChange(player) ? getRowAt(layout, VIDEODRIVER.getMousePos()) : std::nullopt;
        for(unsigned i = 0; i < order.size(); ++i)
        {
            if(hovered == i)
                uiPainter::fillRoundRect(uiPainter::toRectF(layout.rows[i]).grown(-1.f), tok::RADIUS,
                                         tok::SURFACE_HOVER);
            drawRow(layout.rows[i], i, GROUPS[order[i]]);
        }
        return;
    }
    // While an entry is dragged the list shows the order it would get, with the place of the entry free
    const Order preview = getMoved(order, drag.getFrom(), drag.getSlot()).value_or(order);
    const unsigned place = getDropPlace(drag.getFrom(), drag.getSlot());
    for(unsigned i = 0; i < preview.size(); ++i)
    {
        if(i == place)
            drawFreePlace(layout.rows[i], i);
        else
            drawRow(layout.rows[i], i, GROUPS[preview[i]]);
    }
    drawLifted(layout, place, GROUPS[preview[place]], VIDEODRIVER.getMousePos());
}

bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& panelFrame)
{
    if(!isOpen())
        return false;
    const Layout layout = getLayoutFor(player, panelFrame);
    if(!isPointInRect(pos, layout.frame))
        return false;
    const std::optional<unsigned> row = getRowAt(layout, pos);
    if(row && canChange(player))
        drag_.begin(*row, getSlotAt(layout, pos));
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& panelFrame)
{
    Drag& drag = drag_;
    if(!isOpen() || !drag.isActive())
        return false;
    drag.moveTo(getSlotAt(getLayoutFor(player, panelFrame), pos));
    return true;
}

bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& panelFrame)
{
    Drag& drag = drag_;
    if(!isOpen() || !drag.isActive())
        return false;
    if(!canChange(player))
    {
        drag.cancel();
        return true;
    }
    drop(drag, getSlotAt(getLayoutFor(player, panelFrame), pos), GAMECLIENT, GAMECLIENT.visual_settings.transport_order,
         hasLeather(player));
    return true;
}

} // namespace graphicsMod::farView::transportOrder
