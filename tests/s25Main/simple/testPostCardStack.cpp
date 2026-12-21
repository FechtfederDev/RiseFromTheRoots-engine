// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "graphicsMod/postcards/PostCardStack.h"
#include <boost/test/unit_test.hpp>
#include <optional>
#include <string>

using namespace graphicsMod::postCards;

namespace {
constexpr Durations DURATIONS{8., 20.};
/// After a card took its place and before its time is over
constexpr double SOON_S = 1.;

Message makeMessage(const std::string& text, const MapPoint pos = MapPoint::invalid())
{
    Message message;
    message.text = text;
    message.pos = pos;
    return message;
}

Message makeAttack(const std::string& text, const MapPoint pos)
{
    Message message = makeMessage(text, pos);
    message.isAttack = true;
    return message;
}

struct StackFixture
{
    CardStack stack;

    void add(const Message& message, const double nowS = 0.) { stack.add(message, nowS, DURATIONS); }
    std::optional<Click> click(const unsigned slot, const double nowS = SOON_S)
    {
        return stack.click(slot, nowS, DURATIONS);
    }
    unsigned getNumCards() const
    {
        unsigned numCards = 0;
        for(unsigned slot = 0; slot < MAX_CARDS; slot++)
            numCards += stack.getCard(slot).has_value() ? 1u : 0u;
        return numCards;
    }
    std::string getText(const unsigned slot) const
    {
        return stack.getCard(slot) ? stack.getCard(slot)->text : std::string();
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(PostCardStackSuite, StackFixture)

BOOST_AUTO_TEST_CASE(MessagesAlikeJoinAndEveryClickShowsAnotherPlace)
{
    add(makeMessage("Found coal", MapPoint(1, 1)));
    add(makeMessage("Found coal", MapPoint(2, 2)), 1.);
    add(makeMessage("Found iron ore", MapPoint(3, 3)), 1.);
    // The same place again counts once and is the latest
    add(makeMessage("Found coal", MapPoint(1, 1)), 2.);
    BOOST_TEST(getNumCards() == 2u);
    BOOST_TEST_REQUIRE(getText(0) == "Found coal");
    BOOST_TEST(stack.getCard(0)->places.size() == 2u);

    auto shown = click(0);
    BOOST_TEST_REQUIRE(shown.has_value());
    BOOST_TEST(shown->pos == MapPoint(1, 1));
    BOOST_TEST(!shown->opensPostOffice());
    shown = click(0);
    BOOST_TEST_REQUIRE(shown.has_value());
    BOOST_TEST(shown->pos == MapPoint(2, 2));
    // All places are seen: the card is gone, the other one stays in its slot
    BOOST_TEST(!stack.getCard(0).has_value());
    BOOST_TEST(!click(0).has_value());
    BOOST_TEST(getText(1) == "Found iron ore");
}

BOOST_AUTO_TEST_CASE(ACardWithoutPlaceOrWithAQuestionOpensThePostOffice)
{
    add(makeMessage("Completed the ordered amount of tools."));
    Message question = makeMessage("An alliance?", MapPoint(4, 4));
    question.isQuestion = true;
    add(question);
    // Every question waits for its own answer
    add(question);
    BOOST_TEST(getNumCards() == 3u);
    for(const unsigned slot : {0u, 1u, 2u})
    {
        const auto shown = click(slot);
        BOOST_TEST_REQUIRE(shown.has_value());
        BOOST_TEST(shown->opensPostOffice());
    }
    BOOST_TEST(stack.isEmpty());
}

BOOST_AUTO_TEST_CASE(AMessageDeletedLeavesItsCard)
{
    add(makeMessage("Found coal", MapPoint(1, 1)));
    add(makeMessage("Found coal", MapPoint(2, 2)));
    add(makeMessage("Completed the ordered amount of tools."));
    stack.remove(makeMessage("Found coal", MapPoint(2, 2)));
    BOOST_TEST_REQUIRE(stack.getCard(0).has_value());
    BOOST_TEST_REQUIRE(stack.getCard(0)->places.size() == 1u);
    BOOST_TEST(stack.getCard(0)->places.front().pos == MapPoint(1, 1));
    stack.remove(makeMessage("Found coal", MapPoint(1, 1)));
    BOOST_TEST(!stack.getCard(0).has_value());
    stack.remove(makeMessage("Completed the ordered amount of tools."));
    BOOST_TEST(stack.isEmpty());
}

BOOST_AUTO_TEST_CASE(ACardGoesAfterItsTimeAndAnAttackStaysLonger)
{
    add(makeMessage("Found coal", MapPoint(1, 1)));
    add(makeAttack("We are under attack!", MapPoint(2, 2)));
    stack.update(DURATIONS.normalS, std::nullopt);
    BOOST_TEST(getNumCards() == 2u);
    stack.update(DURATIONS.normalS + SLIDE_S, std::nullopt);
    BOOST_TEST(!stack.getCard(0).has_value());
    BOOST_TEST(getText(1) == "We are under attack!");
    stack.update(DURATIONS.attackS + SLIDE_S, std::nullopt);
    BOOST_TEST(stack.isEmpty());

    // Another message alike lets the card stay on from there
    add(makeMessage("Found coal", MapPoint(1, 1)));
    add(makeMessage("Found coal", MapPoint(2, 2)), 5.);
    stack.update(DURATIONS.normalS + SLIDE_S, std::nullopt);
    BOOST_TEST(getNumCards() == 1u);
    stack.update(5. + DURATIONS.normalS + SLIDE_S, std::nullopt);
    BOOST_TEST(stack.isEmpty());
}

BOOST_AUTO_TEST_CASE(ACardStaysUnderTheMouse)
{
    add(makeMessage("Found coal", MapPoint(1, 1)));
    const double endS = DURATIONS.normalS;
    stack.update(endS, 0u);
    stack.update(endS + HOVER_S, 0u);
    BOOST_TEST(!stack.isEmpty());
    stack.update(endS + 2. * HOVER_S + SLIDE_S, std::nullopt);
    BOOST_TEST(stack.isEmpty());
}

BOOST_AUTO_TEST_CASE(OnlyAFewCardsShowAndAttacksKeepTheirs)
{
    add(makeAttack("We are under attack!", MapPoint(1, 1)));
    for(unsigned i = 1; i < MAX_CARDS; i++)
        add(makeMessage("Message " + std::to_string(i)), i);
    // The oldest that is no attack makes room, in its slot
    add(makeMessage("New"), MAX_CARDS);
    BOOST_TEST(getNumCards() == MAX_CARDS);
    BOOST_TEST(getText(0) == "We are under attack!");
    BOOST_TEST(getText(1) == "New");

    stack.clear();
    for(unsigned i = 0; i < MAX_CARDS; i++)
        add(makeAttack("Attack " + std::to_string(i), MapPoint(i, 0)), i);
    add(makeMessage("Found coal", MapPoint(9, 9)), MAX_CARDS);
    BOOST_TEST(getText(0) == "Attack 0");
    add(makeAttack("Military building lost", MapPoint(9, 9)), MAX_CARDS);
    BOOST_TEST(getText(0) == "Military building lost");
}

BOOST_AUTO_TEST_CASE(ACardSlidesInAndOut)
{
    add(makeMessage("Found coal", MapPoint(1, 1)), 10.);
    const Card& card = *stack.getCard(0);
    const double endS = 10. + DURATIONS.normalS;
    BOOST_TEST(getSlideShare(card, 10.) == 0.f);
    BOOST_TEST(getSlideShare(card, 10. + SLIDE_S / 2.) > 0.5f);
    BOOST_TEST(getSlideShare(card, 10. + SLIDE_S * 1.01) == 1.f);
    BOOST_TEST(getSlideShare(card, endS) == 1.f);
    BOOST_TEST(getSlideShare(card, endS + SLIDE_S / 2.) < 1.f);
    BOOST_TEST(getSlideShare(card, endS + SLIDE_S * 1.01) == 0.f);
}

BOOST_AUTO_TEST_CASE(OnlyAPartOfTheGameThePlayerSkipsIsPast)
{
    BOOST_TEST(!isSkipped(1000, 1000));
    BOOST_TEST(!isSkipped(1000, 1000 + MAX_GF_BETWEEN_FRAMES));
    BOOST_TEST(isSkipped(1000, 1001 + MAX_GF_BETWEEN_FRAMES));
    BOOST_TEST(isSkipped(1000, 10));
}

BOOST_AUTO_TEST_CASE(TheCardsStandAtTheLeftEdge)
{
    for(const Extent screen : {Extent(800, 600), Extent(1280, 800), Extent(2560, 1440)})
    {
        BOOST_TEST_CONTEXT(screen)
        {
            BOOST_TEST(getStackPos(screen, {}) == STACK_POS);
            BOOST_TEST(getStackPos(screen, {Rect(Position(static_cast<int>(screen.x) - 300, 80), Extent(260, 400))})
                       == STACK_POS);
        }
    }
    const Rect first = getCardRect(STACK_POS, 0);
    BOOST_TEST(first.getOrigin() == STACK_POS);
    BOOST_TEST(first.bottom < getCardRect(STACK_POS, 1).top);
}

BOOST_AUTO_TEST_CASE(TheCardsKeepClearOfTheWindowsAndTheChat)
{
    const Extent small(800, 600);
    const Rect chat(Position(20, 100), Extent(400, 30));
    const Rect window(Position(28, 60), Extent(300, 480));
    const Rect second(Position(336, 80), Extent(260, 440));

    // Under the chat, as there is room
    const Position underChat = getStackPos(small, {chat});
    BOOST_TEST(underChat.x == STACK_POS.x);
    BOOST_TEST(underChat.y >= chat.bottom);
    // Beside a window as high as the screen, beside both windows if there is room for that
    const Position beside = getStackPos(small, {window});
    BOOST_TEST(beside.x >= window.right);
    BOOST_TEST(beside.y == STACK_POS.y);
    BOOST_TEST(getStackPos(Extent(1280, 800), {window, second}).x >= second.right);
    // Without a free place the cards are at the right, on the screen
    const Rect last = getCardRect(getStackPos(small, {window, second}), MAX_CARDS - 1);
    BOOST_TEST(last.right <= static_cast<int>(small.x));
    BOOST_TEST(last.bottom <= static_cast<int>(small.y));
}

BOOST_AUTO_TEST_SUITE_END()
