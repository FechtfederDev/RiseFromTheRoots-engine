// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostArchive.h"
#include "postSystem/PostMsg.h"
#include "rttr/test/LocaleResetter.hpp"
#include <boost/test/unit_test.hpp>
#include <string>

using namespace graphicsMod::postCards;

namespace {
struct ArchiveFixture
{
    PostArchive archive;

    unsigned add(const std::string& text, const PostCategory category, const unsigned gf,
                 const std::optional<Question>& question = std::nullopt)
    {
        Message message;
        message.text = text;
        message.picture.category = category;
        return archive.add(message, gf, question);
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(PostArchiveSuite, ArchiveFixture)

BOOST_AUTO_TEST_CASE(MessagesAlikeStandInOneRowWithTheLatestFirst)
{
    const unsigned oldCoal = add("Found coal", PostCategory::Geologist, 10);
    add("Military building occupied", PostCategory::Military, 20);
    const unsigned newCoal = add("Found coal", PostCategory::Geologist, 30);

    const auto groups = archive.getGroups(std::nullopt);
    BOOST_TEST_REQUIRE(groups.size() == 2u);
    BOOST_TEST_REQUIRE(groups[0].entries.size() == 2u);
    BOOST_TEST(groups[0].entries[0]->id == newCoal);
    BOOST_TEST(groups[0].entries[1]->id == oldCoal);
    BOOST_TEST(groups[1].getLatest().message.text == "Military building occupied");

    BOOST_TEST(archive.getGroups(PostCategory::Military).size() == 1u);
    BOOST_TEST(archive.getGroups(PostCategory::Economy).empty());
    BOOST_TEST(archive.getNumMessages(PostCategory::Geologist) == 2u);
    BOOST_TEST(archive.getNumMessages(std::nullopt) == 3u);
}

BOOST_AUTO_TEST_CASE(ARowIsUnreadUntilAllItsMessagesAreRead)
{
    const unsigned first = add("Found coal", PostCategory::Geologist, 10);
    const unsigned second = add("Found coal", PostCategory::Geologist, 20);
    BOOST_TEST(archive.getNumUnread(std::nullopt) == 2u);
    archive.setRead({second});
    BOOST_TEST(archive.getGroups(std::nullopt)[0].hasUnread());
    archive.setRead({first});
    BOOST_TEST(!archive.getGroups(std::nullopt)[0].hasUnread());
    BOOST_TEST(archive.getNumUnread(PostCategory::Geologist) == 0u);
}

BOOST_AUTO_TEST_CASE(RemovingAllLeavesTheQuestionsAndTheOtherCategories)
{
    add("Found coal", PostCategory::Geologist, 10);
    add("A treaty?", PostCategory::Diplomacy, 20, Question());
    add("A treaty?", PostCategory::Diplomacy, 30, Question());
    add("The treaty has been concluded.", PostCategory::Diplomacy, 40);
    // Every question is a row of its own
    BOOST_TEST(archive.getGroups(PostCategory::Diplomacy).size() == 3u);

    archive.remove(archive.getRemovable(PostCategory::Diplomacy));
    BOOST_TEST(archive.getNumMessages(PostCategory::Diplomacy) == 2u);
    BOOST_TEST(archive.getNumMessages(PostCategory::Geologist) == 1u);
    archive.remove(archive.getRemovable(std::nullopt));
    BOOST_TEST(archive.getNumMessages(std::nullopt) == 2u);

    const unsigned id = archive.getGroups(std::nullopt)[0].getLatest().id;
    archive.remove({id});
    BOOST_TEST(!archive.find(id));
    BOOST_TEST(archive.getNumMessages(std::nullopt) == 1u);
}

BOOST_AUTO_TEST_CASE(AMessageTakenOverLaterStandsAtItsTime)
{
    add("Later", PostCategory::General, 20);
    const PostMsg earlier(10, "Earlier", PostCategory::General);
    BOOST_TEST(!archive.hasMessage(earlier));
    add(earlier.getText(), earlier.getCategory(), earlier.getSendFrame());
    BOOST_TEST(archive.hasMessage(earlier));
    BOOST_TEST(!archive.hasMessage(PostMsg(11, "Earlier", PostCategory::General)));
    BOOST_TEST(archive.getGroups(std::nullopt)[0].getLatest().message.text == "Later");
}

BOOST_AUTO_TEST_CASE(TheOldestMessageGoesButNoQuestion)
{
    const unsigned question = add("A treaty?", PostCategory::Diplomacy, 0, Question());
    const unsigned oldest = add("Oldest", PostCategory::General, 1);
    for(unsigned i = 2; i <= PostArchive::MAX_ENTRIES; i++)
        add("Later", PostCategory::General, i);
    BOOST_TEST(archive.getNumMessages(std::nullopt) == PostArchive::MAX_ENTRIES);
    BOOST_TEST(archive.find(question));
    BOOST_TEST(!archive.find(oldest));
}

BOOST_AUTO_TEST_CASE(TheAgeOfAMessage)
{
    const rttr::test::LocaleResetter resetter("C");
    BOOST_TEST(getAgeText(59) == "just now");
    BOOST_TEST(getAgeText(60) == "1 min ago");
    BOOST_TEST(getAgeText(59 * 60 + 59) == "59 min ago");
    BOOST_TEST(getAgeText(65 * 60) == "1 h 5 min ago");
}

BOOST_AUTO_TEST_SUITE_END()
