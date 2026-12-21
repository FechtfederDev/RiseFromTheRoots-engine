// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostSelection.h"
#include <boost/test/unit_test.hpp>
#include <string>

using namespace graphicsMod::postCards;

namespace {
/// From the latest: coal, occupied, coal, iron
struct SelectionFixture
{
    PostArchive archive;
    unsigned iron, oldCoal, occupied, newCoal;

    unsigned add(const std::string& text, const PostCategory category, const unsigned gf,
                 const std::optional<Question>& question = std::nullopt)
    {
        Message message;
        message.text = text;
        message.picture.category = category;
        return archive.add(message, gf, question);
    }
    SelectionFixture()
        : iron(add("Found iron ore", PostCategory::Geologist, 10)),
          oldCoal(add("Found coal", PostCategory::Geologist, 20)),
          occupied(add("Military building occupied", PostCategory::Military, 30)),
          newCoal(add("Found coal", PostCategory::Geologist, 40))
    {}
};
unsigned getShownId(const PostSelection& selection)
{
    BOOST_TEST_REQUIRE(selection.getShown());
    return selection.getShown()->id;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(PostSelectionSuite, SelectionFixture)

BOOST_AUTO_TEST_CASE(TheLatestMessageIsShownAndStaysWhileOthersCome)
{
    const PostSelection selection(archive);
    BOOST_TEST(getShownId(selection) == newCoal);
    add("Found coal", PostCategory::Geologist, 50);
    BOOST_TEST(getShownId(selection) == newCoal);
    const auto place = selection.getPlace(selection.getGroups());
    BOOST_TEST_REQUIRE(place.has_value());
    BOOST_TEST(place->row == 0u);
    BOOST_TEST(place->index == 1u);
}

BOOST_AUTO_TEST_CASE(AQuestionNotReadYetIsShownFirst)
{
    const unsigned question = add("A treaty?", PostCategory::Diplomacy, 25, Question());
    BOOST_TEST(getShownId(PostSelection(archive)) == question);
    archive.setRead({question});
    BOOST_TEST(getShownId(PostSelection(archive)) == newCoal);
}

BOOST_AUTO_TEST_CASE(TheStepsGoThroughTheMessagesAlikeThenTheNextRow)
{
    PostSelection selection(archive);
    for(const unsigned id : {oldCoal, occupied, iron, iron})
    {
        selection.showOlder();
        BOOST_TEST(getShownId(selection) == id);
    }
    for(const unsigned id : {occupied, oldCoal, newCoal, newCoal})
    {
        selection.showNewer();
        BOOST_TEST(getShownId(selection) == id);
    }
}

BOOST_AUTO_TEST_CASE(TheFirstAndTheLastOfTheMessagesAlike)
{
    add("Found coal", PostCategory::Geologist, 50);
    PostSelection selection(archive);
    const unsigned newest = getShownId(selection);
    selection.showOldestAlike();
    BOOST_TEST(getShownId(selection) == oldCoal);
    selection.showNewestAlike();
    BOOST_TEST(getShownId(selection) == newest);
}

BOOST_AUTO_TEST_CASE(AMessageOfAnotherCategoryIsShownInTheListOfAll)
{
    PostSelection selection(archive);
    selection.setFilter(PostCategory::Geologist);
    selection.show(*archive.find(iron));
    BOOST_TEST(getShownId(selection) == iron);
    BOOST_TEST(selection.getFilter().has_value());
    selection.show(*archive.find(occupied));
    BOOST_TEST(getShownId(selection) == occupied);
    BOOST_TEST(!selection.getFilter().has_value());
}

BOOST_AUTO_TEST_CASE(ACategoryShowsItsLatestMessageOrNone)
{
    PostSelection selection(archive);
    selection.setFilter(PostCategory::Military);
    BOOST_TEST(getShownId(selection) == occupied);
    selection.setFilter(PostCategory::Economy);
    BOOST_TEST(!selection.getShown());
    BOOST_TEST(selection.getGroups().empty());
    selection.showOlder();
    BOOST_TEST(!selection.getShown());
}

BOOST_AUTO_TEST_CASE(TheRowShownIsRead)
{
    PostSelection selection(archive);
    selection.setShownRead();
    BOOST_TEST(archive.find(newCoal)->isRead);
    BOOST_TEST(archive.find(oldCoal)->isRead);
    BOOST_TEST(!archive.find(occupied)->isRead);
}

BOOST_AUTO_TEST_CASE(TheNextMessageTakesThePlaceOfARemovedOne)
{
    PostSelection selection(archive);
    // The older one alike, then the row that moves up, then the last one left
    selection.remove({newCoal});
    BOOST_TEST(getShownId(selection) == oldCoal);
    selection.showRow(0);
    BOOST_TEST(getShownId(selection) == occupied);
    selection.remove({occupied});
    BOOST_TEST(getShownId(selection) == oldCoal);
    selection.remove({iron});
    BOOST_TEST(getShownId(selection) == oldCoal);
    selection.remove({oldCoal});
    BOOST_TEST(!selection.getShown());
}

BOOST_AUTO_TEST_CASE(TheNewerOneAlikeIsShownWithoutAnOlderOne)
{
    PostSelection selection(archive);
    selection.showOlder();
    selection.remove({oldCoal});
    BOOST_TEST(getShownId(selection) == newCoal);
}

BOOST_AUTO_TEST_CASE(TheFirstMessageIntoAnEmptyListIsShown)
{
    PostSelection selection(archive);
    selection.remove({iron, oldCoal, occupied, newCoal});
    selection.showAny();
    BOOST_TEST(!selection.getShown());
    // The window is still open when messages come again
    const unsigned first = add("Found gold", PostCategory::Geologist, 50);
    selection.showAny();
    BOOST_TEST(getShownId(selection) == first);
    add("Military building occupied", PostCategory::Military, 60);
    selection.showAny();
    BOOST_TEST(getShownId(selection) == first);
}

BOOST_AUTO_TEST_SUITE_END()
