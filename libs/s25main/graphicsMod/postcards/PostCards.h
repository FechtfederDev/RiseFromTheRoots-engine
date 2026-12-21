// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/postcards/PostCardStack.h"
#include <optional>

class GameWorldBase;
class PostMsg;

/// A new message of the post office as a small card at the edge of the game screen: its picture, its text, gone after
/// some seconds. A click shows the place of the message. The post office keeps all messages as without the cards.
/// Only while the new interface is shown. Display only.
namespace graphicsMod::postCards {

class PostArchive;

/// The cards are switched on and the new interface is shown
bool isShown();

/// dskGameInterface: a game starts or ends without cards and messages kept
void clear();
/// dskGameInterface::newPostMessage: the message gets its card when the next frame is drawn and is kept for the
/// window of the messages
void onMessage(const PostMsg& msg, const GameWorldBase& world);
/// The messages of the running game, forgotten when a game starts or ends
PostArchive& getArchive();
/// The player deleted the message in the window of the messages: its card goes, too
void onMessageDeleted(const Message& message);
/// dskGameInterface::msgPaintAfter: takes in the new messages and places the cards of this frame, after the windows of
/// the views: they keep clear of these and of the lines of the chat. While the review of the game at its end is open
/// there are none, the new messages come when it is closed.
void update(unsigned currentGF, const Rect& chat);
/// dskGameInterface::msgPaintAfter: draws the cards where update placed them
void draw();

struct MouseResult
{
    /// The click is on a card and used up
    bool isUsed = false;
    /// What the card opens, nothing if its cross was clicked
    std::optional<Click> click;
};
/// dskGameInterface::msgLeftDown
MouseResult onLeftDown(const Position& pos);
/// dskGameInterface::msgRightDown: removes the card at pos (true if there is one, the click is used up), its message
/// stays in the post office
bool onRightDown(const Position& pos);

} // namespace graphicsMod::postCards
