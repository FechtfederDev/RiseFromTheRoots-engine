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
#include "graphicsMod/farview/FarViewPanels.h"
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

    /// An entry: the picture as large as in the window of the goods and a little air around it
    constexpr int ROW_HEIGHT = 28;
    constexpr int PICTURE_SIZE = 26;
    /// Room for the number of the place in front of the picture
    constexpr int NUMBER_WIDTH = 22;
    /// Space between the number and the picture, and between the picture and the name
    constexpr int NUMBER_GAP = 6;
    constexpr int PICTURE_GAP = 8;
    constexpr int NAME_OFFSET = NUMBER_WIDTH + PICTURE_SIZE + PICTURE_GAP;
    /// The dragged entry stands a little to the right of the list, so the free place under it stays in sight
    constexpr int LIFT_SHIFT = 12;
    /// The frame of the free place, as thick as two lines of the frame
    constexpr float FREE_PLACE_LINE_WIDTH = 2.f;
    /// The grip at the right end of an entry that tells it can be dragged: two columns of three dots, as the grips of
    /// lists to sort in other programs; the distance of the dots, their radius and the free space to the end of the row
    constexpr float GRIP_STEP = 5.f;
    constexpr float GRIP_DOT_RADIUS = 1.25f;
    constexpr float GRIP_INSET = 8.f;

    /// The entry dragged now: shown state of the interface, nothing of the game
    Drag drag_;

    bool hasLeather(const GamePlayer& player) { return leatheraddon::isAddonActive(player.getGameWorld()); }

    Order getCurrentShownOrder(const GamePlayer& player)
    {
        return getShownOrder(GAMECLIENT.visual_settings.transport_order, hasLeather(player));
    }

    Layout getLayoutFor(const GamePlayer& player, const Rect& content)
    {
        return getLayout(content, getNumEntries(player));
    }

    ITexture* getPicture(const Group& group)
    {
        if(group.good)
            return LOADER.getWareTex(*group.good);
        return LOADER.getTextureN("io", group.ioPicture);
    }

    std::string getName(const Group& group) { return group.name ? _(group.name) : _(WARE_NAMES[*group.good]); }

    using panels::getCentreY;
    using panels::ROW_TEXT_SIZE;

    /// The number of the place, counted from 1 as in the transport window
    void drawNumber(const Rect& rect, const unsigned place, const tok::Rgba color)
    {
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE,
                         DrawPoint(rect.left + NUMBER_WIDTH - NUMBER_GAP, getCentreY(rect)), std::to_string(place + 1),
                         FontStyle::RIGHT | FontStyle::VCENTER, color);
    }

    /// The grip of an entry, in bronze while the mouse is on the entry or it is dragged
    void drawGrip(const Rect& rect, const bool isActive)
    {
        const tok::Rgba color = isActive ? tok::ORNAMENT : tok::ORNAMENT_FAINT;
        const float right = static_cast<float>(rect.right) - GRIP_INSET;
        const auto centreY = static_cast<float>(getCentreY(rect));
        for(const float x : {right - GRIP_STEP, right})
        {
            for(const float y : {centreY - GRIP_STEP, centreY, centreY + GRIP_STEP})
            {
                const uiPainter::RectF dot(x - GRIP_DOT_RADIUS, y - GRIP_DOT_RADIUS, x + GRIP_DOT_RADIUS,
                                           y + GRIP_DOT_RADIUS);
                uiPainter::fillRoundRect(dot, GRIP_DOT_RADIUS, color);
            }
        }
    }

    /// How an entry is drawn: with a grip where the player may drag it, lit where the mouse is on it or it is dragged
    enum class RowLook
    {
        Fixed,
        Movable,
        Active
    };

    void drawRow(const Rect& rect, const unsigned place, const Group& group, const RowLook look)
    {
        if(look != RowLook::Fixed)
            drawGrip(rect, look == RowLook::Active);
        drawNumber(rect, place, tok::TEXT_QUIET);
        if(ITexture* texture = getPicture(group))
        {
            panels::drawPicture(*texture, Rect(Position(rect.left + NUMBER_WIDTH, getCentreY(rect) - PICTURE_SIZE / 2),
                                               Extent(PICTURE_SIZE, PICTURE_SIZE)));
        }
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(rect.left + NAME_OFFSET, getCentreY(rect)),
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
        drawRow(lifted, place, group, RowLook::Active);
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

unsigned getHeight(const unsigned numEntries)
{
    return numEntries * ROW_HEIGHT;
}

Layout getLayout(const Rect& content, const unsigned numEntries)
{
    Layout layout;
    int y = content.top;
    for(unsigned i = 0; i < numEntries; ++i, y += ROW_HEIGHT)
        layout.rows.push_back(Rect(Position(content.left, y), Extent(content.getSize().x, ROW_HEIGHT)));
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

bool setStandard(GameCommandFactory& factory, TransportOrders& current, const TransportOrders& standard,
                 const bool hasLeather)
{
    const TransportOrders order = toTransmitted(getShownOrder(standard, hasLeather), hasLeather);
    if(order == current || !factory.ChangeTransport(order))
        return false;
    current = order;
    return true;
}

unsigned getNumEntries(const GamePlayer& player)
{
    return static_cast<unsigned>(getCurrentShownOrder(player).size());
}

void cancelDrag()
{
    drag_.cancel();
}

void draw(const GamePlayer& player, const Rect& content)
{
    Drag& drag = drag_;
    // The release may have gone to another window
    if(drag.isActive() && !VIDEODRIVER.isLeftDown())
        drag.cancel();
    const Order order = getCurrentShownOrder(player);
    const Layout layout = getLayout(content, static_cast<unsigned>(order.size()));
    const bool isMovable = panels::canChangeSettings(player);
    if(!drag.isActive())
    {
        const std::optional<unsigned> hovered = isMovable ? getRowAt(layout, VIDEODRIVER.getMousePos()) : std::nullopt;
        for(unsigned i = 0; i < order.size(); ++i)
        {
            RowLook look = isMovable ? RowLook::Movable : RowLook::Fixed;
            if(hovered == i)
            {
                // The entry under the mouse is lifted a little: lighter, framed in bronze, its grip lit
                const uiPainter::RectF r = uiPainter::toRectF(layout.rows[i]).grown(-1.f);
                uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_HOVER);
                uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
                look = RowLook::Active;
            }
            drawRow(layout.rows[i], i, GROUPS[order[i]], look);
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
            drawRow(layout.rows[i], i, GROUPS[preview[i]], RowLook::Movable);
    }
    drawLifted(layout, place, GROUPS[preview[place]], VIDEODRIVER.getMousePos());
}

bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& content)
{
    const Layout layout = getLayoutFor(player, content);
    const std::optional<unsigned> row = getRowAt(layout, pos);
    if(!row || !panels::canChangeSettings(player))
        return false;
    drag_.begin(*row, getSlotAt(layout, pos));
    return true;
}

bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& content)
{
    Drag& drag = drag_;
    if(!drag.isActive())
        return false;
    drag.moveTo(getSlotAt(getLayoutFor(player, content), pos));
    return true;
}

bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& content)
{
    Drag& drag = drag_;
    if(!drag.isActive())
        return false;
    if(!panels::canChangeSettings(player))
    {
        drag.cancel();
        return true;
    }
    drop(drag, getSlotAt(getLayoutFor(player, content), pos), GAMECLIENT, GAMECLIENT.visual_settings.transport_order,
         hasLeather(player));
    return true;
}

} // namespace graphicsMod::farView::transportOrder
