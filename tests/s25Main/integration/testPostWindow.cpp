// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "Settings.h"
#include "WindowManager.h"
#include "desktops/Desktop.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/postcards/PostCards.h"
#include "graphicsMod/postcards/PostParchment.h"
#include "graphicsMod/postcards/PostWindow.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/iwPostWindow.h"
#include "postSystem/DiplomacyPostQuestion.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>

namespace postCards = graphicsMod::postCards;
namespace reg = graphicsMod::reg;
using Action = postCards::PostWindow::Action;

namespace {
/// A game with a post box and the new window of the messages switched on
struct PostWindowFixture : uiHelper::Fixture
{
    WorldFixture<CreateEmptyWorld, 2, 40, 40> game;
    GameWorldViewer viewer;
    GameWorldView view;
    PostBox& postBox;

    PostWindowFixture()
        : viewer(0, game.world), view(viewer, Position(0, 0), VIDEODRIVER.getRenderSize()),
          postBox(game.world.getPostMgr().addPostBox(0))
    {
        reg::resetToDefaults();
        reg::set(reg::Key::ui_theme, 1);
        reg::set(reg::Key::ui_post_window, 1);
        graphicsMod::uiTheme::setShown(true);
        postCards::clear();
    }
    ~PostWindowFixture()
    {
        postCards::clear();
        reg::resetToDefaults();
    }

    void send(const unsigned gf, const std::string& text, const PostCategory category,
              const MapPoint pos = MapPoint::invalid())
    {
        postBox.addMsg(std::make_unique<PostMsg>(gf, text, category, pos));
        postCards::onMessage(*postBox.getMsg(postBox.getNumMsgs() - 1), game.world);
    }
    static unsigned countButtons(const postCards::PostWindow& window, const Action action)
    {
        const auto buttons = window.getButtons();
        return static_cast<unsigned>(std::count_if(buttons.begin(), buttons.end(),
                                                   [action](const auto& button) { return button.action == action; }));
    }
    static void click(postCards::PostWindow& window, const Action action, const unsigned index = 0)
    {
        for(const auto& button : window.getButtons())
        {
            if(button.action == action && button.index == index)
            {
                BOOST_TEST(window.msgLeftDown(MouseCoords(button.rect.getOrigin() + Position(1, 1))));
                return;
            }
        }
        BOOST_TEST_FAIL("The button is not shown");
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(PostWindowSuite, PostWindowFixture)

BOOST_AUTO_TEST_CASE(TheOriginalWindowWithoutTheSwitchOrTheNewInterface)
{
    const auto findWindow = [] { return WINDOWMANAGER.findNonModalWindow(CGI_POSTOFFICE); };
    WINDOWMANAGER.show(std::make_unique<iwPostWindow>(view, postBox));
    postCards::syncWindow(view, postBox);
    BOOST_TEST(dynamic_cast<postCards::PostWindow*>(findWindow()));
    // Switched while it is open, the window changes at once and stays where it is
    findWindow()->setPos(DrawPoint(11, 12));
    for(const reg::Key key : {reg::Key::ui_post_window, reg::Key::ui_theme})
    {
        reg::set(key, 0);
        postCards::syncWindow(view, postBox);
        BOOST_TEST(dynamic_cast<iwPostWindow*>(findWindow()));
        reg::set(key, 1);
        postCards::syncWindow(view, postBox);
        BOOST_TEST(dynamic_cast<postCards::PostWindow*>(findWindow()));
        BOOST_TEST((findWindow()->getPos() == DrawPoint(11, 12)));
        BOOST_TEST(SETTINGS.windows.persistentSettings.at(CGI_POSTOFFICE).isOpen);
    }
    findWindow()->close();
}

BOOST_AUTO_TEST_CASE(MoreMessagesAreKeptThanInThePostOffice)
{
    const unsigned numMsgs = PostBox::getMaxMsgs() + 5;
    for(unsigned gf = 0; gf < numMsgs; gf++)
        send(gf, "Found coal", PostCategory::Geologist);
    const postCards::PostWindow window(view, postBox);
    BOOST_TEST(postBox.getNumMsgs() == PostBox::getMaxMsgs());
    BOOST_TEST(postCards::getArchive().getNumMessages(std::nullopt) == numMsgs);
}

BOOST_AUTO_TEST_CASE(MessagesFromBeforeTheSwitchAreTakenOver)
{
    reg::set(reg::Key::ui_post_window, 0);
    send(10, "Found coal", PostCategory::Geologist);
    reg::set(reg::Key::ui_post_window, 1);
    send(20, "Found iron ore", PostCategory::Geologist);
    BOOST_TEST(postCards::getArchive().getNumMessages(std::nullopt) == 1u);
    for(int i = 0; i < 2; i++)
    {
        const postCards::PostWindow window(view, postBox);
        BOOST_TEST(postCards::getArchive().getNumMessages(std::nullopt) == 2u);
        BOOST_TEST_REQUIRE(window.getSelection().getShown());
        BOOST_TEST(window.getSelection().getShown()->message.text == "Found iron ore");
    }
}

BOOST_AUTO_TEST_CASE(DeletingRemovesTheMessageFromThePostOfficeToo)
{
    send(10, "Found coal", PostCategory::Geologist);
    send(20, "Found coal", PostCategory::Geologist);
    send(30, "Military building occupied", PostCategory::Military);
    postCards::PostWindow window(view, postBox);

    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Delete)));
    BOOST_TEST(postBox.getNumMsgs() == 2u);
    BOOST_TEST(window.getSelection().getShown()->message.text == "Found coal");
    click(window, Action::RemoveAlike);
    BOOST_TEST(postBox.getNumMsgs() == 0u);
    BOOST_TEST(!window.getSelection().getShown());
    BOOST_TEST(countButtons(window, Action::ShowRow) == 0u);
}

BOOST_AUTO_TEST_CASE(DeletingAllKeepsTheOtherCategoriesAndTheQuestions)
{
    send(10, "Found coal", PostCategory::Geologist);
    send(20, "Military building occupied", PostCategory::Military);
    postBox.addMsg(
      std::make_unique<DiplomacyPostQuestion>(30, PactType::TreatyOfAlliance, 0, game.world.getPlayer(1), 0));
    postCards::PostWindow window(view, postBox);
    // The question waits for an answer
    BOOST_TEST(countButtons(window, Action::Accept) == 1u);
    BOOST_TEST(countButtons(window, Action::Decline) == 1u);
    click(window, Action::ShowFilter, 2);
    BOOST_TEST(countButtons(window, Action::ShowRow) == 1u);
    click(window, Action::RemoveAll);
    click(window, Action::ShowFilter, 0);
    BOOST_TEST(countButtons(window, Action::ShowRow) == 2u);
    click(window, Action::RemoveAll);
    BOOST_TEST(countButtons(window, Action::ShowRow) == 1u);
    BOOST_TEST(postBox.getNumMsgs() == 1u);
    BOOST_TEST(window.getSelection().getShown()->question.has_value());
}

BOOST_AUTO_TEST_CASE(TheListShowsFullPagesWhenItGetsShorter)
{
    constexpr unsigned NUM_MSGS = 15;
    for(unsigned gf = 0; gf < NUM_MSGS; gf++)
        send(gf, "Message " + std::to_string(gf), PostCategory::General);
    postCards::PostWindow window(view, postBox);
    const unsigned pageSize = countButtons(window, Action::ShowRow);
    BOOST_TEST_REQUIRE(pageSize + 2u < NUM_MSGS);
    // Down to the oldest message, then delete from there: the page stays full
    for(unsigned i = 1; i < NUM_MSGS; i++)
        window.msgKeyDown(KeyEvent(U'-'));
    BOOST_TEST(window.getSelection().getShown()->message.text == "Message 0");
    for(unsigned i = 0; i < 2; i++)
        window.msgKeyDown(KeyEvent(KeyType::Delete));
    BOOST_TEST(countButtons(window, Action::ShowRow) == pageSize);
    BOOST_TEST(window.getSelection().getShown()->message.text == "Message 2");
}

BOOST_AUTO_TEST_CASE(TheMapMovesToThePlaceOfTheMessage)
{
    const MapPoint hq = game.world.getPlayer(0).getHQPos();
    send(10, "Found coal", PostCategory::Geologist, game.world.makeMapPoint(Position(hq.x + 5, hq.y + 10)));
    postCards::PostWindow window(view, postBox);
    const DrawPoint before = view.getOffset();
    click(window, Action::GoToPlace);
    BOOST_TEST((view.getOffset() != before));
    send(20, "We have won", PostCategory::General);
    click(window, Action::ShowRow, 0);
    BOOST_TEST(countButtons(window, Action::GoToPlace) == 0u);
}

BOOST_AUTO_TEST_CASE(AClickOnACardGivesTheKeysToTheOpenWindow)
{
    const MapPoint place = game.world.getPlayer(0).getHQPos();
    send(10, "Found coal", PostCategory::Geologist, place);
    send(20, "Found iron ore", PostCategory::Geologist, place);
    auto& window = WINDOWMANAGER.show(std::make_unique<postCards::PostWindow>(view, postBox));
    // The click on the card, which lies on the map, makes the desktop active
    WINDOWMANAGER.setActiveWindow(*WINDOWMANAGER.getCurrentDesktop());
    BOOST_TEST(!window.isActive());

    postCards::showInOpenWindow(postCards::Click{place, "Found coal"});
    BOOST_TEST(window.isActive());
    BOOST_TEST(!WINDOWMANAGER.isDesktopActive());
    WINDOWMANAGER.msgKeyDown(KeyEvent(KeyType::Delete));
    BOOST_TEST(postBox.getNumMsgs() == 1u);
    BOOST_TEST(window.getSelection().getShown()->message.text == "Found iron ore");
}

BOOST_AUTO_TEST_CASE(TheGoalIsShownOnlyWhereThereIsOne)
{
    postCards::PostWindow window(view, postBox);
    BOOST_TEST(countButtons(window, Action::ShowGoal) == 0u);
    postBox.setCurrentMissionGoal("Conquer the island");
    BOOST_TEST(countButtons(window, Action::ShowGoal) == 1u);
}

BOOST_AUTO_TEST_CASE(TheParchmentIsWarmAndLightWithAClearEdge)
{
    const Extent size(60, 80);
    const std::vector<uint8_t> pixels = postCards::parchment::bake(size, 1.f);
    BOOST_TEST_REQUIRE(pixels.size() == 60u * 80u * 4u);
    const auto* middle = &pixels[(40u * 60u + 30u) * 4u];
    BOOST_TEST(middle[0] > middle[1]);
    BOOST_TEST(middle[1] > middle[2]);
    BOOST_TEST(middle[2] > 0x80);
    BOOST_TEST(middle[3] == 0xff);
    BOOST_TEST(pixels[3] < 0xff);
}

BOOST_AUTO_TEST_SUITE_END()
