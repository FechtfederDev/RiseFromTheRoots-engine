// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "gameTypes/SettingsTypes.h"
#include <cstdint>
#include <optional>
#include <vector>

class GameCommandFactory;
class GamePlayer;

/// The transport order as a list beside the window of the goods (FarViewGoodsPanel): the groups of goods with their
/// pictures in the order the carriers take them, as the transport window shows them. An entry is dragged with the
/// mouse to its new place; dropping it sends the new order with the same game command as the transport window
/// (GameCommandFactory::ChangeTransport), so the game, the network and the replay see nothing else.
namespace graphicsMod::farView::transportOrder {

/// The groups in the order of the list: the entry on place i is the standard priority (STD_TRANSPORT_PRIO) of the
/// group on place i, as in TransportOrders
using Order = std::vector<uint8_t>;

/// The list of an order: without the leather addon it leaves out the leather, which the game keeps last
Order getShownOrder(const TransportOrders& order, bool hasLeather);
/// The order to send for the list: without the leather addon with the leather last, as the transport window sends it
TransportOrders toTransmitted(const Order& shown, bool hasLeather);
/// The list after moving the entry on place `from` into the gap `slot` (0 before the first entry, size() after the
/// last); nothing if it stays where it is
std::optional<Order> getMoved(const Order& order, unsigned from, unsigned slot);
/// The place the entry from place `from` gets when it goes into the gap `slot`
unsigned getDropPlace(unsigned from, unsigned slot);

/// Where the parts of the list stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    Rect heading;
    /// One per entry, from the first place down
    std::vector<Rect> rows;
};
/// The list of numEntries beside the window of the goods with this frame, at its right and as high as its top
Layout getLayout(const Rect& panelFrame, unsigned numEntries);
/// The place of the entry at pos, if pos is on one
std::optional<unsigned> getRowAt(const Layout& layout, const Position& pos);
/// The gap between the entries nearest to pos in the height, 0 before the first, rows.size() after the last
unsigned getSlotAt(const Layout& layout, const Position& pos);

/// An entry dragged with the mouse: from the press of the button on it to the release
class Drag
{
public:
    void begin(unsigned from, unsigned slot);
    void moveTo(unsigned slot);
    void cancel() { from_.reset(); }
    bool isActive() const { return from_.has_value(); }
    /// The place of the dragged entry; only while the drag is active
    unsigned getFrom() const;
    /// The gap the entry would go into; only while the drag is active
    unsigned getSlot() const { return slot_; }

private:
    std::optional<unsigned> from_;
    unsigned slot_ = 0;
};

/// Ends the drag in the gap slot: if the entry moves, sends the new order through factory and keeps it in current
/// when the command is taken. True if a command was sent. Without an active drag nothing is sent.
bool drop(Drag& drag, unsigned slot, GameCommandFactory& factory, TransportOrders& current, bool hasLeather);

/// True while the list is open beside the shown window of the goods
bool isOpen();
/// Opens or closes the list
void toggle();
/// Draws the list beside the window of the goods with this frame, if it is open
void draw(const GamePlayer& player, const Rect& panelFrame);
/// Begins to drag the entry the press hits; true if it is inside the open list (the press is used up)
bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& panelFrame);
/// Moves the dragged entry; true while one is dragged
bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& panelFrame);
/// Drops the dragged entry and sends the new order for the own player (not in a replay); true if one was dragged
bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& panelFrame);

} // namespace graphicsMod::farView::transportOrder
