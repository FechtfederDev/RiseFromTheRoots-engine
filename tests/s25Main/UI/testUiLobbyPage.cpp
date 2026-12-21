// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameLobby.h"
#include "ILobbyClient.hpp"
#include "JoinPlayerInfo.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlColorButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskGameLobby.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiLobbyChoices.h"
#include "graphicsMod/ui/UiLobbyPage.h"
#include "graphicsMod/ui/UiLookPicker.h"
#include "graphicsMod/ui/UiTheme.h"
#include "helpers/EnumRange.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameData/PortraitConsts.h"
#include "rttr/test/LogAccessor.hpp"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;
namespace lobbyPage = graphicsMod::uiLobbyPage;
namespace offers = graphicsMod::uiLobbyChoices;
namespace picker = graphicsMod::uiLookPicker;
using graphicsMod::uiPainter::RectF;
using Column = lobbyPage::Column;

namespace {
/// Height of a line of NormalFont of RttR in units
constexpr float LINE_HEIGHT = 14.f;
constexpr unsigned MAX_ROWS = 8;

/// Widths of the German texts at a line of 14 units: the headings of the portrait, ready, ping and past player, the
/// longest name of a computer player and of a nation, the longest texts and choices of the settings (goods at start,
/// conquering 3/4 of the map with the button of its list; addons, changing the settings; random start positions)
lobbyPage::TextWidths makeGermanTexts()
{
    lobbyPage::TextWidths texts;
    texts.headers[Column::Portrait] = 56.f;
    texts.headers[Column::Ready] = 55.f;
    texts.headers[Column::Ping] = 35.f;
    texts.headers[Column::PastPlayer] = 120.f;
    texts.fields[Column::Name] = 140.f;
    texts.fields[Column::Nation] = 64.f;
    texts.settingLabels = {102.f, 87.f};
    texts.settingTexts = {123.f + 21.f, 135.f};
    texts.switchLabels = {0.f, 167.f};
    return texts;
}

/// The theme shown and chosen, the new menus as given; all back on their defaults after the test
struct LobbyPageFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    LobbyPageFixture()
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~LobbyPageFixture()
    {
        set("ui_menu_tree", -1);
        set("ui_theme", -1);
        WINDOWMANAGER.cleanUp();
    }
    /// Sets a switch, -1 for its default
    static void set(const char* name, int value)
    {
        const reg::Entry* entry = reg::find(name);
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), value < 0 ? entry->defaultValue : value);
    }
};

/// A host with the given number of players: the host in the first row, AIs in the others
std::shared_ptr<GameLobby> makeLobby(const unsigned numPlayers, const bool isSavegame = false)
{
    auto lobby = std::make_shared<GameLobby>(isSavegame, true, numPlayers);
    for(unsigned i = 0; i < numPlayers; ++i)
    {
        JoinPlayerInfo& player = lobby->getPlayer(i);
        player.isHost = i == 0;
        player.ps = i == 0 ? PlayerState::Occupied : PlayerState::AI;
        player.name = i == 0 ? "Host" : JoinPlayerInfo::makeAIName(AI::Info(AI::Type::Default), i);
        player.color = PLAYER_COLORS[i];
        player.portraitIndex = 0;
    }
    return lobby;
}

struct Place
{
    DrawPoint pos;
    Extent size;
    bool isVisible;
    bool operator==(const Place& other) const
    {
        return pos == other.pos && size == other.size && isVisible == other.isVisible;
    }
};

void collect(const Window& wnd, std::map<const Window*, Place>& places)
{
    for(const Window* ctrl : wnd.getCtrls<Window>())
    {
        places[ctrl] = Place{ctrl->getDrawPos(), ctrl->getSize(), ctrl->isVisible()};
        collect(*ctrl, places);
    }
}

std::map<const Window*, Place> getPlaces(const Window& wnd)
{
    std::map<const Window*, Place> places;
    collect(wnd, places);
    return places;
}

/// A click on the desktop at the point, relayed to its controls
void click(Window& desktop, const Position& pos)
{
    const MouseCoords mc(pos);
    desktop.relayMouseMessage(&Window::msgLeftDown, mc);
    desktop.relayMouseMessage(&Window::msgLeftUp, mc);
}

void click(Window& wnd)
{
    const MouseCoords mc(wnd.getDrawPos() + DrawPoint(wnd.getSize() / 2u));
    wnd.msgLeftDown(mc);
    wnd.msgLeftUp(mc);
}

/// The control of the type in the row of the players (the groups of the rows in their order)
template<class T>
T* getRowControl(Window& desktop, const unsigned row)
{
    std::vector<ctrlGroup*> rows;
    for(ctrlGroup* group : desktop.getCtrls<ctrlGroup>())
    {
        if(!group->getCtrls<T>().empty())
            rows.push_back(group);
    }
    return row < rows.size() ? rows[row]->getCtrls<T>().front() : nullptr;
}

/// The button of the state of a player: the one in the rows with the name of the player
ctrlTextButton* getStateButton(Window& desktop, const std::string& name)
{
    for(ctrlGroup* group : desktop.getCtrls<ctrlGroup>())
    {
        for(ctrlTextButton* button : group->getCtrls<ctrlTextButton>())
        {
            if(button->getText() == name)
                return button;
        }
    }
    return nullptr;
}

/// The lobby as an active desktop. It is not drawn: the tests have no pictures for the portraits of the rows.
std::unique_ptr<dskGameLobby> showLobby(std::shared_ptr<GameLobby> lobby)
{
    auto desktop = std::make_unique<dskGameLobby>(ServerType::LAN, std::move(lobby), 0, nullptr);
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
    return desktop;
}

Position getCentre(const RectF& rect)
{
    return Position(static_cast<int>((rect.left + rect.right) / 2.f), static_cast<int>((rect.top + rect.bottom) / 2.f));
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiLobbyPage, LobbyPageFixture)

BOOST_AUTO_TEST_CASE(EightPlayersFitAboveTheFooterOnEveryScreen)
{
    // Visible parts in units: 1080p and 4K at 150 % and 250 %, the Steam Deck at 100 % and 150 %, 1080p at 100 %
    const std::vector<RectF> screens{RectF(0, 0, 1280, 720), RectF(0, 0, 1536, 864), RectF(0, 0, 1280, 800),
                                     RectF(0, 0, 853, 533), RectF(0, 0, 1920, 1080)};
    const std::vector<lobbyPage::Shape> shapes{
      {MAX_ROWS, true, false, false, true, false, false}, // single player
      {MAX_ROWS, true, true, false, true, true, true},    // internet lobby with both chats
      {MAX_ROWS, false, true, true, false, true, false},  // saved game over the network
    };
    for(const RectF& screen : screens)
    {
        for(const lobbyPage::Shape& shape : shapes)
        {
            for(const lobbyPage::TextWidths& texts : {lobbyPage::TextWidths{}, makeGermanTexts()})
            {
                const lobbyPage::Geometry geometry(screen, LINE_HEIGHT, shape, texts);
                BOOST_TEST_CONTEXT("screen " << screen.getWidth() << "x" << screen.getHeight() << ", ready "
                                             << shape.hasReadyAndPing << ", past " << shape.hasPastPlayer << ", texts "
                                             << texts.settingTexts[0])
                {
                    BOOST_TEST(geometry.getBottom() <= geometry.getFooterTop());
                    BOOST_TEST(geometry.getLeftBottom() <= geometry.getFooterTop());
                    BOOST_TEST(geometry.getTableRight() < geometry.getRightLeft());
                    BOOST_TEST(geometry.getRightRight() <= screen.right);
                    BOOST_TEST(geometry.getTableLeft() >= screen.left);
                    // The last row ends above the settings, every field has room for its text
                    const RectF last = geometry.getCell(MAX_ROWS - 1u, Column::Name);
                    BOOST_TEST(last.bottom <= geometry.getSettingsTop());
                    BOOST_TEST(last.getHeight() >= LINE_HEIGHT);
                    BOOST_TEST(geometry.getColumnRight(Column::Name) - geometry.getColumnLeft(Column::Name)
                               >= 4.f * LINE_HEIGHT);
                    for(const auto column : helpers::enumRange<Column>())
                    {
                        if(!geometry.isShown(column))
                            continue;
                        const RectF cell = geometry.getCell(MAX_ROWS - 1u, column);
                        BOOST_TEST(cell.left >= geometry.getTableLeft());
                        BOOST_TEST(cell.right <= geometry.getTableRight());
                    }
                    if(shape.hasChat)
                    {
                        BOOST_TEST(geometry.getChat().getHeight() >= 3.f * LINE_HEIGHT);
                        BOOST_TEST(geometry.getChat().bottom <= geometry.getChatEdit().top);
                        BOOST_TEST(geometry.getChatEdit().bottom <= geometry.getButton(0).top);
                    }
                    if(shape.hasMap)
                        BOOST_TEST(geometry.getMap().getHeight() > 0.f);
                    BOOST_TEST(geometry.getSettingsRight(0) < geometry.getSettingsLeft(1));
                    BOOST_TEST(geometry.getSettingsRight(1) == geometry.getTableRight());
                    // The buttons below the right side keep room for a symbol and a word
                    BOOST_TEST(geometry.getButton(0).getWidth() >= 7.f * LINE_HEIGHT);
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(ColumnsGrowForTheirTextsOnSmallScreens)
{
    // 1080p at 150 % and the Steam Deck at 150 %
    const std::vector<RectF> screens{RectF(0, 0, 1280, 720), RectF(0, 0, 853, 533)};
    const std::vector<lobbyPage::Shape> shapes{
      {MAX_ROWS, true, false, false, true, false, false}, // single player
      {MAX_ROWS, true, true, false, true, true, true},    // internet lobby with both chats
    };
    const lobbyPage::TextWidths texts = makeGermanTexts();
    for(const RectF& screen : screens)
    {
        for(const lobbyPage::Shape& shape : shapes)
        {
            const lobbyPage::Geometry geometry(screen, LINE_HEIGHT, shape, texts);
            BOOST_TEST_CONTEXT("screen " << screen.getWidth() << "x" << screen.getHeight() << ", ready "
                                         << shape.hasReadyAndPing)
            {
                // Each heading fits its column without getting smaller
                for(const auto column : helpers::enumRange<Column>())
                {
                    if(geometry.isShown(column))
                        BOOST_TEST(geometry.getColumnRight(column) - geometry.getColumnLeft(column)
                                   >= texts.headers[column]);
                }
                // The symbol of the nation stands in its field left of the centred name
                const RectF nation = geometry.getCell(0, Column::Nation);
                const float symbolLeft = geometry.getNationSymbolMiddle() - geometry.getNationSymbolSize() / 2.f;
                const float symbolRight = geometry.getNationSymbolMiddle() + geometry.getNationSymbolSize() / 2.f;
                BOOST_TEST(symbolLeft >= nation.left);
                BOOST_TEST(symbolRight <= (nation.left + nation.right - texts.fields[Column::Nation]) / 2.f);
                BOOST_TEST(geometry.getNationSymbolSize() >= LINE_HEIGHT);
                // The start of a player on the map is a symbol about as high as a line, far larger than the squares
                BOOST_TEST(geometry.getStartSymbolSize() >= LINE_HEIGHT);
                // The choices of the settings show their longest text beside the button of the list
                for(unsigned column = 0; column < 2; ++column)
                {
                    const RectF control = geometry.getSettingControl(column, 0, texts.settingLabels[column]);
                    BOOST_TEST(control.getWidth() >= texts.settingTexts[column]);
                    BOOST_TEST(control.left - geometry.getSettingsLeft(column) >= texts.settingLabels[column]);
                    const RectF sw = geometry.getSettingSwitch(column, 0);
                    BOOST_TEST(sw.left - geometry.getSettingsLeft(column) >= texts.switchLabels[column]);
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(SwapButtonsAreDarkFieldsOnlyWithTheNewMenus)
{
    auto desktop = showLobby(makeLobby(4));
    std::vector<ctrlTextButton*> swaps;
    for(ctrlTextButton* button : desktop->getCtrls<ctrlTextButton>())
    {
        // The swap buttons of RttR: red with a dash
        if(button->getTexture() == TextureColor::Red1 && button->getText() == "-")
            swaps.push_back(button);
    }
    BOOST_TEST_REQUIRE(!swaps.empty());
    set("ui_menu_tree", 1);
    static_cast<Window&>(*desktop).msgPaintBefore();
    for(const ctrlTextButton* button : swaps)
        BOOST_TEST((button->getTexture() == TextureColor::Grey));
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    for(const ctrlTextButton* button : swaps)
        BOOST_TEST((button->getTexture() == TextureColor::Red1));
}

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheLobbyKeepsTheLayoutOfRttR)
{
    auto desktop = showLobby(makeLobby(MAX_ROWS));
    const auto before = getPlaces(*desktop);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST((getPlaces(*desktop) == before));

    // With the new menus the controls move, without them they are back where RttR put them
    set("ui_menu_tree", 1);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(!(getPlaces(*desktop) == before));
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST((getPlaces(*desktop) == before));
}

BOOST_AUTO_TEST_CASE(ARowMadeAnewIsPlacedAgain)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(4);
    auto desktop = showLobby(lobby);
    const auto* color = getRowControl<ctrlColorButton>(*desktop, 2);
    BOOST_TEST_REQUIRE(color);
    const Rect placed = color->getDrawRect();

    lobby->getPlayer(2).color = PLAYER_COLORS[7];
    static_cast<ClientInterface&>(*desktop).CI_PlayerDataChanged(2);
    static_cast<Window&>(*desktop).msgPaintBefore();
    const auto* newColor = getRowControl<ctrlColorButton>(*desktop, 2);
    BOOST_TEST_REQUIRE(newColor);
    BOOST_TEST((newColor->getDrawRect() == placed));
}

BOOST_AUTO_TEST_CASE(ColorsOfOthersAreTakenPortraitsMayBeShared)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(3);
    auto desktop = showLobby(lobby);
    auto* modPicker = desktop->getCtrls<picker::Picker>().front();
    BOOST_TEST_REQUIRE(modPicker);
    BOOST_TEST(!modPicker->isOpen());

    // Colour: the ones of the other players are taken and cannot be chosen, the own one is chosen
    auto* colorButton = getRowControl<ctrlColorButton>(*desktop, 0);
    BOOST_TEST_REQUIRE(colorButton);
    click(*colorButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    picker::Choices choices = modPicker->getChoices();
    BOOST_TEST((choices.kind == picker::Kind::Swatches));
    BOOST_TEST_REQUIRE(choices.entries.size() == PLAYER_COLORS.size());
    BOOST_TEST((choices.current == 0u));
    BOOST_TEST(picker::isChoosable(choices, 0));
    BOOST_TEST(!picker::isChoosable(choices, 1));
    BOOST_TEST(choices.entries[1].owner == "AI 1");
    BOOST_TEST(!picker::isChoosable(choices, 2));
    BOOST_TEST(picker::isChoosable(choices, 3));

    // A click on a taken colour changes nothing, a click on a free one chooses it and closes
    picker::Layout layout = modPicker->getCurrentLayout(choices);
    click(*desktop, getCentre(layout.cells[1]));
    BOOST_TEST(modPicker->isOpen());
    BOOST_TEST(lobby->getPlayer(0).color == PLAYER_COLORS[0]);
    click(*desktop, getCentre(layout.cells[4]));
    BOOST_TEST(!modPicker->isOpen());
    BOOST_TEST(lobby->getPlayer(0).color == PLAYER_COLORS[4]);

    // Portrait: the one of the AIs is only marked with its name and can be chosen
    static_cast<Window&>(*desktop).msgPaintBefore();
    lobby->getPlayer(0).portraitIndex = 3;
    auto* portraitButton = getRowControl<ctrlImageButton>(*desktop, 0);
    BOOST_TEST_REQUIRE(portraitButton);
    click(*portraitButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    choices = modPicker->getChoices();
    BOOST_TEST((choices.kind == picker::Kind::Pictures));
    BOOST_TEST_REQUIRE(choices.entries.size() == Portraits.size());
    BOOST_TEST(choices.entries[0].owner == "AI 1");
    BOOST_TEST(picker::isChoosable(choices, 0));
    layout = modPicker->getCurrentLayout(choices);
    click(*desktop, getCentre(layout.cells[0]));
    BOOST_TEST(!modPicker->isOpen());
    BOOST_TEST(lobby->getPlayer(0).portraitIndex == 0u);
}

BOOST_AUTO_TEST_CASE(EscapeOrAClickBesideClosesWithoutAChange)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(2);
    auto desktop = showLobby(lobby);
    auto* modPicker = desktop->getCtrls<picker::Picker>().front();
    auto* colorButton = getRowControl<ctrlColorButton>(*desktop, 0);
    BOOST_TEST_REQUIRE(colorButton);

    click(*colorButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    KeyEvent escape{};
    escape.kt = KeyType::Escape;
    desktop->relayKeyboardMessage(&Window::msgKeyDown, escape);
    BOOST_TEST(!modPicker->isOpen());

    click(*colorButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    const picker::Layout layout = modPicker->getCurrentLayout(modPicker->getChoices());
    click(*desktop, Position(static_cast<int>(layout.frame.left) - 2, static_cast<int>(layout.frame.top) - 2));
    BOOST_TEST(!modPicker->isOpen());
    BOOST_TEST(lobby->getPlayer(0).color == PLAYER_COLORS[0]);
}

BOOST_AUTO_TEST_CASE(AListOpensWithThePointerOnItsFirstEntryOtherChoicesLeaveIt)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(3);
    auto desktop = showLobby(lobby);
    auto* modPicker = desktop->getCtrls<picker::Picker>().front();
    BOOST_TEST_REQUIRE(modPicker);
    const Rect anchor(Position(200, 100), Extent(180, 22));
    const auto texts = [](const picker::Kind kind) {
        return [kind]() {
            picker::Choices choices{kind, "Player", {}, {}, std::nullopt, {}};
            for(const char* text : {"Computer 1 (easy)", "Computer 1 (medium)", "Closed"})
                choices.entries.push_back(picker::Entry{text});
            return choices;
        };
    };

    VIDEODRIVER.setMousePos(Position(3, 4));
    modPicker->open(anchor, texts(picker::Kind::Swatches), [](unsigned) {});
    BOOST_TEST((VIDEODRIVER.getMousePos() == Position(3, 4)));
    modPicker->close();
    BOOST_TEST((VIDEODRIVER.getMousePos() == Position(3, 4)));

    VIDEODRIVER.setMousePos(Position(30, 40));
    modPicker->open(anchor, texts(picker::Kind::List), [](unsigned) {});
    const picker::Layout layout = modPicker->getCurrentLayout(modPicker->getChoices());
    BOOST_TEST_REQUIRE(!layout.cells.empty());
    const Position middle = getCentre(layout.cells.front());
    BOOST_TEST((VIDEODRIVER.getMousePos() == middle));
    // Opened again while open, the pointer still goes back to where it was before the first opening
    modPicker->open(anchor, texts(picker::Kind::List), [](unsigned) {});
    modPicker->close();
    BOOST_TEST((VIDEODRIVER.getMousePos() == Position(30, 40)));

    // Whichever way the window is closed: by a choice, by escape, by a click beside it
    for(const int way : {0, 1, 2})
    {
        VIDEODRIVER.setMousePos(Position(30, 40));
        modPicker->open(anchor, texts(picker::Kind::List), [](unsigned) {});
        BOOST_TEST((VIDEODRIVER.getMousePos() == middle));
        if(way == 0)
            click(*desktop, middle);
        else if(way == 1)
        {
            KeyEvent escape{};
            escape.kt = KeyType::Escape;
            desktop->relayKeyboardMessage(&Window::msgKeyDown, escape);
        } else
            click(*desktop, Position(1, 1));
        BOOST_TEST(!modPicker->isOpen());
        BOOST_TEST((VIDEODRIVER.getMousePos() == Position(30, 40)));
    }
}

BOOST_AUTO_TEST_CASE(AChoiceIsMadeOnReleaseAndNothingReachesTheControlsBelow)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(3);
    auto desktop = showLobby(lobby);
    auto* modPicker = desktop->getCtrls<picker::Picker>().front();
    BOOST_TEST_REQUIRE(modPicker);
    const Rect anchor(Position(200, 100), Extent(180, 22));
    std::vector<unsigned> chosen;
    const auto source = []() {
        picker::Choices choices{picker::Kind::List, "Player", {}, {}, std::nullopt, {}};
        for(const char* text : {"Computer 1 (easy)", "Computer 1 (medium)", "Closed"})
            choices.entries.push_back(picker::Entry{text});
        return choices;
    };
    modPicker->open(anchor, source, [&chosen](const unsigned index) { chosen.push_back(index); });
    const picker::Layout layout = modPicker->getCurrentLayout(source());
    BOOST_TEST_REQUIRE(layout.cells.size() == 3u);

    // Pressing alone chooses nothing, releasing elsewhere neither
    MouseCoords first(getCentre(layout.cells[0]));
    MouseCoords last(getCentre(layout.cells[2]));
    desktop->relayMouseMessage(&Window::msgLeftDown, first);
    BOOST_TEST(chosen.empty());
    BOOST_TEST(modPicker->isOpen());
    desktop->relayMouseMessage(&Window::msgLeftUp, last);
    BOOST_TEST(chosen.empty());
    BOOST_TEST(modPicker->isOpen());

    // Pressed and released on the same entry: chosen once, closed
    click(*desktop, getCentre(layout.cells[2]));
    BOOST_TEST((chosen == std::vector<unsigned>{2u}));
    BOOST_TEST(!modPicker->isOpen());
    // The release of a click that closed the window beside it is not a choice either
    modPicker->open(anchor, source, [&chosen](const unsigned index) { chosen.push_back(index); });
    desktop->relayMouseMessage(&Window::msgLeftUp, first);
    BOOST_TEST(chosen.size() == 1u);
    BOOST_TEST(modPicker->isOpen());
}

BOOST_AUTO_TEST_CASE(ClosingASlotLeavesItClosedAndNothingOpensAgain)
{
    set("ui_menu_tree", 1);
    auto lobby = makeLobby(3);
    auto desktop = showLobby(lobby);
    auto* modPicker = desktop->getCtrls<picker::Picker>().front();
    BOOST_TEST_REQUIRE(modPicker);
    auto* stateButton = getStateButton(*desktop, lobby->getPlayer(1).name);
    BOOST_TEST_REQUIRE(stateButton);

    click(*stateButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    picker::Choices choices = modPicker->getChoices();
    BOOST_TEST_REQUIRE(choices.entries.size() >= 2u);
    BOOST_TEST(choices.entries.front().text == "Open");
    BOOST_TEST(choices.entries.back().text == "Closed");
    const picker::Layout layout = modPicker->getCurrentLayout(choices);
    // The pointer stands on the first entry, the click on the last one chooses it alone
    BOOST_TEST((VIDEODRIVER.getMousePos() == getCentre(layout.cells.front())));
    click(*desktop, getCentre(layout.cells.back()));
    BOOST_TEST(!modPicker->isOpen());
    // The further events of the click do not open a list again
    desktop->relayMouseMessage(&Window::msgLeftUp, MouseCoords(getCentre(layout.cells.back())));
    BOOST_TEST(!modPicker->isOpen());

    // The first entry (open) the same way
    click(*stateButton);
    BOOST_TEST_REQUIRE(modPicker->isOpen());
    click(*desktop, getCentre(modPicker->getCurrentLayout(modPicker->getChoices()).cells.front()));
    BOOST_TEST(!modPicker->isOpen());

    // A race of the list is chosen in one click as well
    bool raceChosen = false;
    for(ctrlTextButton* button : desktop->getCtrls<ctrlGroup>().at(1)->getCtrls<ctrlTextButton>())
    {
        click(*button);
        if(!modPicker->isOpen())
            continue;
        const picker::Choices races = modPicker->getChoices();
        if(races.title != "Race")
        {
            modPicker->close();
            continue;
        }
        const picker::Layout racesLayout = modPicker->getCurrentLayout(races);
        click(*desktop, getCentre(racesLayout.cells.back()));
        BOOST_TEST(!modPicker->isOpen());
        raceChosen = true;
        break;
    }
    BOOST_TEST(raceChosen);
}

BOOST_AUTO_TEST_CASE(SavedGamesOfferNoClosedSlotBecausetheServerWouldMakeItAComputerAgain)
{
    set("ui_menu_tree", 1);
    for(const bool isSavegame : {false, true})
    {
        auto lobby = makeLobby(3, isSavegame);
        auto desktop = showLobby(lobby);
        auto* modPicker = desktop->getCtrls<picker::Picker>().front();
        auto* stateButton = getStateButton(*desktop, lobby->getPlayer(1).name);
        BOOST_TEST_REQUIRE(stateButton);
        click(*stateButton);
        BOOST_TEST_REQUIRE(modPicker->isOpen());
        bool hasClosed = false;
        for(const picker::Entry& entry : modPicker->getChoices().entries)
            hasClosed |= entry.text == "Closed";
        BOOST_TEST(hasClosed == !isSavegame);
    }
}

// The states in the order of the button, without the ones the server would change again
BOOST_AUTO_TEST_CASE(TheListOfAPlayerOffersTheStatesOfHisButton)
{
    for(const bool isSinglePlayer : {false, true})
    {
        for(const bool isSavegame : {false, true})
        {
            std::vector<std::pair<PlayerState, AI::Info>> expected = {
              {PlayerState::AI, AI::Info(AI::Type::Default, AI::Level::Easy)},
              {PlayerState::AI, AI::Info(AI::Type::Default, AI::Level::Medium)},
              {PlayerState::AI, AI::Info(AI::Type::Default, AI::Level::Hard)},
              {PlayerState::AI, AI::Info(AI::Type::Dummy)}};
            if(!isSinglePlayer)
                expected.insert(expected.begin(), {PlayerState::Free, AI::Info()});
            if(!isSavegame)
                expected.emplace_back(PlayerState::Locked, AI::Info());
            BOOST_TEST((offers::getPlayerStates(isSinglePlayer, isSavegame) == expected));
        }
    }
}

BOOST_AUTO_TEST_CASE(ComputersAreNamedByTheirNumberAndEachNationHasItsSymbol)
{
    JoinPlayerInfo player;
    player.name = "A long name";
    player.ps = PlayerState::Occupied;
    BOOST_TEST(offers::getOwnerName(player, 3) == "A long name");
    player.ps = PlayerState::AI;
    BOOST_TEST(offers::getOwnerName(player, 3) != "A long name");
    BOOST_TEST(offers::getOwnerName(player, 3).back() == '3');

    BOOST_TEST((offers::getNationSymbol(Nation::Romans) == graphicsMod::uiMenuTree::Symbol::Romans));
    std::set<graphicsMod::uiMenuTree::Symbol> symbols;
    for(const auto nation : helpers::enumRange<Nation>())
        symbols.insert(offers::getNationSymbol(nation));
    BOOST_TEST(symbols.size() == helpers::NumEnumValues_v<Nation>);
}

BOOST_AUTO_TEST_SUITE_END()
