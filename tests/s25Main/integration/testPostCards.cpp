// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "Settings.h"
#include "WindowManager.h"
#include "buildings/nobMilitary.h"
#include "desktops/dskGameInterface.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/course/CourseSession.h"
#include "graphicsMod/postcards/PostCards.h"
#include "graphicsMod/postcards/PostWindow.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/IngameWindow.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "postSystem/DiplomacyPostQuestion.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "postSystem/PostMsgWithBuilding.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "nodeObjs/noSign.h"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <utility>

namespace postCards = graphicsMod::postCards;
namespace reg = graphicsMod::reg;
using postCards::PictureKind;

namespace {
struct PostDesktop : dskGameInterface
{
    explicit PostDesktop(std::shared_ptr<Game> game)
        : dskGameInterface(std::move(game), std::shared_ptr<NWFInfo>(), VIEWER, false)
    {}
    void msgPaintBefore() override {}
    void msgPaintAfter() override {}
    using dskGameInterface::getPostBox;
    using dskGameInterface::gwv;
    using dskGameInterface::isScrolling;
    using dskGameInterface::msgKeyDown;
    using dskGameInterface::msgLeftDown;
    using dskGameInterface::msgRightDown;

    static constexpr unsigned VIEWER = 0;
};

/// The map of a game with the new interface, every other switch of the register on its default: the cards are shown
struct PostCardsFixture : uiHelper::Fixture
{
    /// Longer than a card takes to slide in
    static constexpr unsigned SLIDE_MS = 1000;

    WorldFixture<CreateEmptyWorld, 2, 40, 40> game;
    PostDesktop* desktop;
    /// The middle of the card in the first slot
    Position onCard;

    PostCardsFixture()
    {
        reg::resetToDefaults();
        reg::set(reg::Key::ui_theme, 1);
        graphicsMod::uiTheme::setShown(true);
        // A window left open by another test would be opened again with the desktop
        SETTINGS.windows.persistentSettings[CGI_POSTOFFICE].isOpen = false;
        desktop = static_cast<PostDesktop*>(WINDOWMANAGER.switchTo(std::make_unique<PostDesktop>(game.game)));
        WINDOWMANAGER.draw();
        const Rect card = postCards::getCardRect(postCards::STACK_POS, 0);
        onCard = card.getOrigin() + Position(card.getSize() / 2u);
    }
    ~PostCardsFixture()
    {
        postCards::clear();
        reg::resetToDefaults();
    }

    MapPoint getFarPos() const
    {
        const MapPoint hq = game.world.getPlayer(PostDesktop::VIEWER).getHQPos();
        return game.world.makeMapPoint(Position(hq.x + 5, hq.y + 10));
    }
    void send(std::unique_ptr<PostMsg> msg) const { desktop->getPostBox().addMsg(std::move(msg)); }
    void sendWithPlace() const
    {
        send(std::make_unique<PostMsg>(0, "Found coal", PostCategory::Geologist, getFarPos()));
    }
    /// A frame in which the new cards come, and one in which they are at their place
    static void runFrames()
    {
        postCards::update(0, Rect());
        uiHelper::getVideoDriver()->tickCount_ += SLIDE_MS;
        postCards::update(0, Rect());
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(PostCardsSuite, PostCardsFixture)

BOOST_AUTO_TEST_CASE(TheMessageOfAGeologistShowsHisSign)
{
    const MapPoint pos = getFarPos();
    const PostMsg msg(0, "Found coal", PostCategory::Geologist, pos);
    // Without the sign the symbol of the geologist
    BOOST_TEST((postCards::read(msg, game.world).picture.kind == PictureKind::Category));
    BOOST_TEST((postCards::read(msg, game.world).picture.category == PostCategory::Geologist));
    game.world.setNO(pos, new noSign(pos, Resource(ResourceType::Coal, 5)));
    const postCards::Message message = postCards::read(msg, game.world);
    BOOST_TEST((message.picture.kind == PictureKind::Sign));
    BOOST_TEST((message.picture.resource.getType() == ResourceType::Coal));
    BOOST_TEST(message.picture.resource.getAmount() == 5u);
    BOOST_TEST((message.pos == pos));
    BOOST_TEST(!message.isAttack);
}

BOOST_AUTO_TEST_CASE(TheMessageOfABuildingShowsItAndAnAttackIsMarked)
{
    auto* building = dynamic_cast<nobMilitary*>(BuildingFactory::createBuilding(
      game.world, BuildingType::Guardhouse, getFarPos(), PostDesktop::VIEWER, Nation::Vikings));
    BOOST_TEST_REQUIRE(building);
    building->hitOfCatapultStone();
    const PostBox& box = desktop->getPostBox();
    BOOST_TEST_REQUIRE(box.getNumMsgs() > 0u);
    const postCards::Message message = postCards::read(*box.getMsg(box.getNumMsgs() - 1), game.world);
    BOOST_TEST(message.isAttack);
    BOOST_TEST((message.picture.kind == PictureKind::Building));
    BOOST_TEST((message.picture.building == BuildingType::Guardhouse));
    BOOST_TEST((message.picture.nation == building->getNation()));

    const PostMsgWithBuilding occupied(0, "Military building occupied", PostCategory::Military, *building);
    BOOST_TEST(!postCards::read(occupied, game.world).isAttack);
}

BOOST_AUTO_TEST_CASE(AClickShowsThePlaceAndLeavesTheMessage)
{
    sendWithPlace();
    runFrames();
    const DrawPoint before = desktop->getView().getOffset();
    BOOST_TEST(desktop->msgLeftDown(MouseCoords(onCard)));
    BOOST_TEST((desktop->getView().getOffset() != before));
    BOOST_TEST(desktop->getPostBox().getNumMsgs() == 1u);
    BOOST_TEST(!WINDOWMANAGER.getTopMostWindow());
    runFrames();
    BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);
}

BOOST_AUTO_TEST_CASE(ARightClickRemovesTheCardOnly)
{
    sendWithPlace();
    runFrames();
    const DrawPoint before = desktop->getView().getOffset();
    BOOST_TEST(desktop->msgRightDown(MouseCoords(onCard)));
    BOOST_TEST(!desktop->isScrolling);
    BOOST_TEST((desktop->getView().getOffset() == before));
    BOOST_TEST(desktop->getPostBox().getNumMsgs() == 1u);
    runFrames();
    // The card is gone: the next right click scrolls the map
    BOOST_TEST(desktop->msgRightDown(MouseCoords(onCard)));
    BOOST_TEST(desktop->isScrolling);
}

BOOST_AUTO_TEST_CASE(AQuestionOpensThePostOffice)
{
    send(std::make_unique<DiplomacyPostQuestion>(0, PactType::TreatyOfAlliance, 0, game.world.getPlayer(1), 0));
    runFrames();
    BOOST_TEST(desktop->msgLeftDown(MouseCoords(onCard)));
    const IngameWindow* window = WINDOWMANAGER.getTopMostWindow();
    BOOST_TEST_REQUIRE(window);
    BOOST_TEST(window->getID() == static_cast<unsigned>(CGI_POSTOFFICE));
}

BOOST_AUTO_TEST_CASE(TheWindowShowsTheMessageOfTheCardClicked)
{
    reg::set(reg::Key::ui_post_window, 1);
    // (a question opens the window, the other one that came later is not shown)
    send(std::make_unique<DiplomacyPostQuestion>(0, PactType::TreatyOfAlliance, 0, game.world.getPlayer(1), 0));
    runFrames();
    send(std::make_unique<DiplomacyPostQuestion>(1, PactType::NonAgressionPact, 0, game.world.getPlayer(1), 0));
    BOOST_TEST(desktop->msgLeftDown(MouseCoords(onCard)));
    auto* window = dynamic_cast<postCards::PostWindow*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(window);
    BOOST_TEST_REQUIRE(window->getSelection().getShown());
    BOOST_TEST_REQUIRE(window->getSelection().getShown()->question.has_value());
    BOOST_TEST((window->getSelection().getShown()->question->pact == PactType::TreatyOfAlliance));

    // A card with a place moves the map and shows its message in the open window
    postCards::clear();
    sendWithPlace();
    runFrames();
    const DrawPoint before = desktop->getView().getOffset();
    BOOST_TEST(desktop->msgLeftDown(MouseCoords(onCard)));
    BOOST_TEST((desktop->getView().getOffset() != before));
    BOOST_TEST(WINDOWMANAGER.getTopMostWindow() == window);
    BOOST_TEST_REQUIRE(window->getSelection().getShown());
    BOOST_TEST(window->getSelection().getShown()->message.text == "Found coal");
}

BOOST_AUTO_TEST_CASE(AMessageDeletedInTheWindowLosesItsCard)
{
    reg::set(reg::Key::ui_post_window, 1);
    sendWithPlace();
    runFrames();
    BOOST_TEST(desktop->msgKeyDown(KeyEvent(U'n')));
    postCards::syncWindow(desktop->gwv, desktop->getPostBox());
    auto* window = dynamic_cast<postCards::PostWindow*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(window);
    BOOST_TEST(window->msgKeyDown(KeyEvent(KeyType::Delete)));
    BOOST_TEST(desktop->getPostBox().getNumMsgs() == 0u);
    runFrames();
    BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);
}

BOOST_AUTO_TEST_CASE(NoCardOfAPartOfTheGameThePlayerSkips)
{
    sendWithPlace();
    runFrames();
    sendWithPlace();
    postCards::update(postCards::MAX_GF_BETWEEN_FRAMES + 1, Rect());
    BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);
}

BOOST_AUTO_TEST_CASE(TheCardsWaitWhileTheReviewIsOpen)
{
    namespace gameCourse = graphicsMod::gameCourse;
    BOOST_TEST_REQUIRE(gameCourse::showVictory({PostDesktop::VIEWER}));
    IngameWindow* const review = WINDOWMANAGER.findNonModalWindow(CGI_VICTORY);
    BOOST_TEST_REQUIRE(review);
    sendWithPlace();
    runFrames();
    BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);

    // Minimized it covers nothing
    review->setMinimized(true);
    BOOST_TEST(!gameCourse::isReviewOpen());
    review->setMinimized(false);
    BOOST_TEST(gameCourse::isReviewOpen());

    WINDOWMANAGER.closeNow(review);
    runFrames();
    BOOST_TEST(postCards::onLeftDown(onCard).isUsed);
}

BOOST_AUTO_TEST_CASE(NoCardWithoutTheSwitchOrTheNewInterface)
{
    for(const reg::Key key : {reg::Key::ui_post_cards, reg::Key::ui_theme})
    {
        BOOST_TEST_CONTEXT(reg::entry(key).key)
        {
            reg::set(key, 0);
            sendWithPlace();
            runFrames();
            BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);
            // Nor later, when they are switched on again
            reg::set(key, 1);
            runFrames();
            BOOST_TEST(!postCards::onLeftDown(onCard).isUsed);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
