// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostCardStack.h"
#include "RTTR_Assert.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "postSystem/DiplomacyPostQuestion.h"
#include "postSystem/PostMsg.h"
#include "postSystem/PostMsgWithBuilding.h"
#include "postSystem/ShipPostMsg.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noSign.h"
#include <algorithm>

namespace graphicsMod::postCards {

namespace {
    /// The game marks no message as an attack: these are its texts for the owner of the building attacked or lost
    constexpr std::array ATTACK_TEXTS = {
      gettext_noop("We are under attack!"),
      gettext_noop("A catapult is firing upon us!"),
      gettext_noop("Military building lost"),
      gettext_noop("Our headquarters was destroyed!"),
      gettext_noop("This harbor building was destroyed"),
    };

    /// Free space under the stack, over the corners of the frame of the screen
    constexpr int BOTTOM_MARGIN = 44;

    bool isAttackText(const std::string& text)
    {
        return helpers::containsIf(ATTACK_TEXTS, [&text](const char* attackText) { return text == _(attackText); });
    }

    Picture getPicture(const PostMsg& msg, const GameWorldBase& world)
    {
        Picture picture;
        picture.category = msg.getCategory();
        if(const auto* buildingMsg = dynamic_cast<const PostMsgWithBuilding*>(&msg))
        {
            picture.kind = PictureKind::Building;
            picture.building = buildingMsg->getBuildingType();
            picture.nation = buildingMsg->getNation();
        } else if(dynamic_cast<const ShipPostMsg*>(&msg))
            picture.kind = PictureKind::Ship;
        else if(msg.getCategory() == PostCategory::Geologist && msg.getPos().isValid())
        {
            if(const auto* sign = world.getSpecObj<noSign>(msg.getPos()))
            {
                picture.kind = PictureKind::Sign;
                picture.resource = sign->getResource();
            }
        }
        return picture;
    }

    double getDuration(const Card& card, const Durations& durations)
    {
        return card.isAttack ? durations.attackS : durations.normalS;
    }

    /// The area of all slots of a stack at pos
    Rect getStackRect(const Position& pos)
    {
        return Rect(pos, Extent(CARD_SIZE.x, static_cast<unsigned>(CARD_STEP) * (MAX_CARDS - 1) + CARD_SIZE.y));
    }

    bool doOverlap(const Rect& a, const Rect& b)
    {
        return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    }
} // namespace

Message read(const PostMsg& msg, const GameWorldBase& world)
{
    Message message;
    message.text = msg.getText();
    message.picture = getPicture(msg, world);
    message.pos = msg.getPos();
    message.isAttack = msg.getCategory() == PostCategory::Military && isAttackText(msg.getText());
    message.isQuestion = dynamic_cast<const DiplomacyPostQuestion*>(&msg) != nullptr;
    return message;
}

void CardStack::add(const Message& message, const double nowS, const Durations& durations)
{
    const auto isSame = [&message](const std::optional<Card>& card) {
        return card && !message.isQuestion && !card->isQuestion && card->text == message.text;
    };
    // (an iterator, a pointer only in some standard libraries)
    // NOLINTNEXTLINE(readability-qualified-auto)
    auto slot = std::find_if(slots_.begin(), slots_.end(), isSame);
    if(slot == slots_.end())
    {
        slot = std::find(slots_.begin(), slots_.end(), std::nullopt);
        if(slot == slots_.end())
        {
            // (all slots are taken: attacks stay the longest)
            slot = std::min_element(slots_.begin(), slots_.end(), [](const auto& a, const auto& b) {
                return a->isAttack != b->isAttack ? b->isAttack : a->shownAtS < b->shownAtS;
            });
            if((*slot)->isAttack && !message.isAttack)
                return;
        }
        Card card;
        card.text = message.text;
        card.isAttack = message.isAttack;
        card.isQuestion = message.isQuestion;
        card.shownAtS = nowS;
        *slot = card;
    }
    Card& card = **slot;
    card.picture = message.picture;
    card.untilS = std::max(card.untilS, nowS + getDuration(card, durations));
    if(message.pos.isValid())
    {
        // (the same place again is the latest, but no further one)
        helpers::eraseIf(card.places, [&message](const Place& place) { return place.pos == message.pos; });
        card.places.push_back(Place{message.pos, message.picture});
    }
}

void CardStack::update(const double nowS, const std::optional<unsigned> hoveredSlot)
{
    if(hoveredSlot)
    {
        if(std::optional<Card>& hovered = slots_.at(*hoveredSlot))
            hovered->untilS = std::max(hovered->untilS, nowS + HOVER_S);
    }
    for(std::optional<Card>& card : slots_)
    {
        if(card && nowS >= card->untilS + SLIDE_S)
            card.reset();
    }
}

std::optional<Click> CardStack::click(const unsigned slot, const double nowS, const Durations& durations)
{
    std::optional<Card>& card = slots_.at(slot);
    if(!card)
        return std::nullopt;
    Click click;
    click.text = card->text;
    if(!card->isQuestion && !card->places.empty())
    {
        click.pos = card->places.back().pos;
        card->places.pop_back();
    }
    if(card->isQuestion || card->places.empty())
        card.reset();
    else
    {
        card->picture = card->places.back().picture;
        card->untilS = nowS + getDuration(*card, durations);
    }
    return click;
}

void CardStack::dismiss(const unsigned slot)
{
    slots_.at(slot).reset();
}

void CardStack::remove(const Message& message)
{
    for(std::optional<Card>& card : slots_)
    {
        if(!card || card->text != message.text)
            continue;
        helpers::eraseIf(card->places, [&message](const Place& place) { return place.pos == message.pos; });
        if(card->places.empty())
            card.reset();
        else
            card->picture = card->places.back().picture;
    }
}

void CardStack::clear()
{
    slots_.fill(std::nullopt);
}

const std::optional<Card>& CardStack::getCard(const unsigned slot) const
{
    return slots_.at(slot);
}

bool CardStack::isEmpty() const
{
    return std::none_of(slots_.begin(), slots_.end(), [](const auto& card) { return card.has_value(); });
}

float getSlideShare(const Card& card, const double nowS)
{
    const double in = (nowS - card.shownAtS) / SLIDE_S;
    const double out = 1. - (nowS - card.untilS) / SLIDE_S;
    const double share = std::clamp(std::min(in, out), 0., 1.);
    // (fast at first, soft at its place)
    return static_cast<float>(1. - (1. - share) * (1. - share));
}

bool isSkipped(const unsigned lastFrameGF, const unsigned currentGF)
{
    return currentGF < lastFrameGF || currentGF - lastFrameGF > MAX_GF_BETWEEN_FRAMES;
}

Position getStackPos(const Extent& screenSize, const std::vector<Rect>& covered)
{
    const Position end = Position(screenSize) - Position(STACK_POS.x, BOTTOM_MARGIN);
    const auto isFree = [&](const Position& pos) {
        const Rect stack = getStackRect(pos);
        return stack.right <= end.x && stack.bottom <= end.y
               && !helpers::containsIf(covered, [&stack](const Rect& rect) { return doOverlap(stack, rect); });
    };
    if(isFree(STACK_POS))
        return STACK_POS;
    // The highest free place at the edge, then the one next to it
    std::optional<int> top, left;
    for(const Rect& rect : covered)
    {
        const int under = std::max(STACK_POS.y, rect.bottom + STACK_GAP);
        if(isFree(Position(STACK_POS.x, under)) && under < top.value_or(end.y))
            top = under;
        const int beside = std::max(STACK_POS.x, rect.right + STACK_GAP);
        if(isFree(Position(beside, STACK_POS.y)) && beside < left.value_or(end.x))
            left = beside;
    }
    if(top)
        return Position(STACK_POS.x, *top);
    return Position(left.value_or(end.x - static_cast<int>(CARD_SIZE.x)), STACK_POS.y);
}

Rect getCardRect(const Position& stackPos, const unsigned slot)
{
    RTTR_Assert(slot < MAX_CARDS);
    return Rect(stackPos + Position(0, CARD_STEP * static_cast<int>(slot)), CARD_SIZE);
}

} // namespace graphicsMod::postCards
