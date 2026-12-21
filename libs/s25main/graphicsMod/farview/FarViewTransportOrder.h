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

/// The transport order as a list in the window at the right (FarViewSidePanel): the groups of goods with their
/// pictures in the order the carriers take them, as the transport window shows them. An entry is dragged with the
/// mouse to its new place, a grip at its right end and its frame under the mouse tell so where the player may change
/// the order; dropping it sends the new order with the same game command as the transport window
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
    /// One per entry, from the first place down
    std::vector<Rect> rows;
};
/// The height of the list of numEntries
unsigned getHeight(unsigned numEntries);
/// The list of numEntries in the room for the content of the window at the right, from its top down
Layout getLayout(const Rect& content, unsigned numEntries);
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

/// Sends the standard order through factory, as the button "Default" of the transport window does (without the
/// leather addon with the leather last), and keeps it in current when the command is taken. True if a command was sent:
/// only if the order changes.
bool setStandard(GameCommandFactory& factory, TransportOrders& current, const TransportOrders& standard,
                 bool hasLeather);

/// The number of entries of the list for player: one less without the leather addon
unsigned getNumEntries(const GamePlayer& player);
/// Lets go of the dragged entry without moving it
void cancelDrag();
/// Draws the list in the room for the content of the window at the right
void draw(const GamePlayer& player, const Rect& content);
/// Begins to drag the entry the press hits; true if it hits one
bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& content);
/// Moves the dragged entry; true while one is dragged
bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& content);
/// Drops the dragged entry and sends the new order for the own player (not in a replay); true if one was dragged
bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& content);

} // namespace graphicsMod::farView::transportOrder
