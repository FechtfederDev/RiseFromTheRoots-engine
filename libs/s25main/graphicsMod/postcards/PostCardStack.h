// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "postSystem/PostCategory.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Nation.h"
#include "gameTypes/Resource.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;
class PostMsg;

/// The messages of the post office as cards: what a message shows, how messages alike join in one card, how long a
/// card stays and what a click on it does. Knows nothing of how a card is drawn (PostCards). Display only.
namespace graphicsMod::postCards {

enum class PictureKind
{
    Building,
    Ship,
    /// The sign a geologist put up
    Sign,
    /// The symbol of the category of the message
    Category
};

/// The picture of a card by what it shows, as the graphics may be loaded anew while the card is shown
struct Picture
{
    PictureKind kind = PictureKind::Category;
    BuildingType building = BuildingType::Headquarters;
    Nation nation = Nation::Romans;
    Resource resource;
    PostCategory category = PostCategory::General;
};

struct Message
{
    std::string text;
    Picture picture;
    /// Invalid if the message belongs to no place
    MapPoint pos = MapPoint::invalid();
    /// An attack on the player or what he lost by one
    bool isAttack = false;
    /// The player has to answer it in the post office
    bool isQuestion = false;
};
/// What the message shows in the world, as it stands when the message arrives
Message read(const PostMsg& msg, const GameWorldBase& world);

struct Durations
{
    double normalS;
    double attackS;
};

/// What a click on a card does: it shows the place, or the post office where there is none
struct Click
{
    MapPoint pos = MapPoint::invalid();
    /// The message clicked, for the window of the messages
    std::string text;
    bool opensPostOffice() const { return !pos.isValid(); }
};

struct Place
{
    MapPoint pos;
    Picture picture;
};

struct Card
{
    std::string text;
    bool isAttack = false;
    bool isQuestion = false;
    /// The picture of the latest message
    Picture picture;
    /// The different places of the messages joined, the latest last
    std::vector<Place> places;
    double shownAtS = 0.;
    double untilS = 0.;
};

/// The most cards shown at once
constexpr unsigned MAX_CARDS = 4;
/// The time a card takes to slide in, and out again after its time
constexpr double SLIDE_S = 0.2;
/// A card stays at least this long after the mouse left it
constexpr double HOVER_S = 2.;

/// The cards in their slots from the top. A card keeps its slot until it goes, so none moves under the mouse.
class CardStack
{
public:
    /// Joins the message with the card of the same text, or shows it in the first free slot. Without one it takes the
    /// slot of the oldest card that is no attack; while there are only attacks, only another attack takes one.
    void add(const Message& message, double nowS, const Durations& durations);
    /// Removes the cards whose time is over; the one under the mouse stays
    void update(double nowS, std::optional<unsigned> hoveredSlot);
    /// Shows the latest place of the card and forgets it: the next click shows the one before, the last one removes
    /// the card
    std::optional<Click> click(unsigned slot, double nowS, const Durations& durations);
    void dismiss(unsigned slot);
    /// The message is deleted: its place goes from its card, the card with its last place
    void remove(const Message& message);
    void clear();

    const std::optional<Card>& getCard(unsigned slot) const;
    bool isEmpty() const;

private:
    std::array<std::optional<Card>, MAX_CARDS> slots_;
};

/// How far a card is in its slot: 0 out of the screen, 1 at its place
float getSlideShare(const Card& card, double nowS);

/// The game ran on this far between two frames only where the player skips a part of it: what happened there is past
constexpr unsigned MAX_GF_BETWEEN_FRAMES = 100;
bool isSkipped(unsigned lastFrameGF, unsigned currentGF);

constexpr Extent CARD_SIZE(300, 64);
/// From the top of one card to the top of the next
constexpr int CARD_STEP = 72;

/// The stack at the left edge of the screen, under the corner of its frame
constexpr Position STACK_POS(28, 72);
/// Free space between the stack and what it keeps clear of
constexpr int STACK_GAP = 8;

/// Where the stack stands, all its slots clear of the rectangles covered: at STACK_POS, else under what covers it at
/// the edge, else right beside a window there. Where no place is free it stands at the right edge.
Position getStackPos(const Extent& screenSize, const std::vector<Rect>& covered);
/// The card at its place in the stack; the slots count from the top
Rect getCardRect(const Position& stackPos, unsigned slot);

} // namespace graphicsMod::postCards
