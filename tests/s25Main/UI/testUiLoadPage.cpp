// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BasePlayerInfo.h"
#include "RttrConfig.h"
#include "Savegame.h"
#include "WindowManager.h"
#include "controls/ctrlTable.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiLoadPage.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/iwSave.h"
#include "network/CreateServerInfo.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/path.hpp>
#include <boost/test/unit_test.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace reg = graphicsMod::reg;
namespace loadPage = graphicsMod::uiLoadPage;
using graphicsMod::uiPainter::RectF;

namespace {
/// Height of a line of NormalFont of RttR in units
constexpr float LINE_HEIGHT = 14.f;
/// Borders of a window and the margin to the edge of the screen, in units
const Extent WINDOW_BORDERS(32 + 24, 32 + 40);
/// The map in the test data: its name and its number of players
constexpr const char* MAP_NAME = "Hochebene";
constexpr unsigned MAP_PLAYERS = 6;

/// The theme shown and chosen, the new menus off; all back on their defaults after the test
struct LoadPageFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    LoadPageFixture()
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~LoadPageFixture()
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

std::map<const Window*, Place> getPlaces(const Window& wnd)
{
    std::map<const Window*, Place> places;
    places[&wnd] = Place{wnd.getPos(), wnd.getSize(), wnd.isVisible()};
    for(const Window* ctrl : wnd.getCtrls<Window>())
        places[ctrl] = Place{ctrl->getPos(), ctrl->getSize(), ctrl->isVisible()};
    return places;
}

bool isInside(const RectF& inner, const RectF& outer)
{
    return inner.left >= outer.left && inner.right <= outer.right && inner.top >= outer.top
           && inner.bottom <= outer.bottom;
}

/// Writes a saved game with the name of the map and its places, all of them used, without a world
void writeSave(const boost::filesystem::path& path, const std::string& mapName, const unsigned numPlayers)
{
    Savegame save;
    BasePlayerInfo player;
    player.ps = PlayerState::AI;
    for(unsigned i = 0; i < numPlayers; ++i)
        save.addPlayer(player);
    // The world is not read, but it cannot be stored empty
    save.sgd.pushUnsignedInt(0);
    BOOST_TEST_REQUIRE(save.save(path, mapName));
}

std::unique_ptr<iwLoad> makeWindow()
{
    return std::make_unique<iwLoad>(CreateServerInfo(ServerType::Local, 0, "", "", false));
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiLoadPage, LoadPageFixture)

BOOST_AUTO_TEST_CASE(EveryPartFitsIntoTheWindowOnEveryScreen)
{
    // Screens in units: 1080p and 4K at 150 % and 250 %, the Steam Deck at 100 % and 150 %, 1080p at 100 %
    for(const Extent screen :
        {Extent(1280, 720), Extent(1536, 864), Extent(1280, 800), Extent(853, 533), Extent(1920, 1080)})
    {
        const Extent room = screen - WINDOW_BORDERS;
        const loadPage::Geometry geometry(RectF(0.f, 0.f, static_cast<float>(screen.x), static_cast<float>(screen.y)),
                                          room, LINE_HEIGHT);
        BOOST_TEST_CONTEXT("screen " << screen.x << "x" << screen.y)
        {
            const Extent size = geometry.getContentSize();
            BOOST_TEST(size.x <= room.x);
            BOOST_TEST(size.y <= room.y);
            const RectF content(0.f, 0.f, static_cast<float>(size.x), static_cast<float>(size.y));
            // The table with the line of the folder and the file name at the left, the preview at the right
            const RectF table = geometry.getTable();
            BOOST_TEST(isInside(table, content));
            BOOST_TEST(table.getHeight() >= 8.f * LINE_HEIGHT);
            BOOST_TEST(table.getWidth() >= 30.f * LINE_HEIGHT);
            BOOST_TEST(table.bottom <= geometry.getFolderMiddle() - LINE_HEIGHT / 2.f);
            BOOST_TEST(geometry.getFolderMiddle() + LINE_HEIGHT / 2.f <= geometry.getFileName().top);
            BOOST_TEST(isInside(geometry.getFileName(), content));
            BOOST_TEST(table.right < geometry.getPreviewLeft());
            // The picture, its name and five lines of facts end above the button to load
            const RectF preview = geometry.getPreview();
            BOOST_TEST(preview.getHeight() >= 8.f * LINE_HEIGHT);
            BOOST_TEST(preview.left >= geometry.getPreviewLeft());
            BOOST_TEST(preview.right <= geometry.getPreviewRight());
            BOOST_TEST(preview.top >= table.top);
            BOOST_TEST(geometry.getMapNameTop() >= preview.bottom);
            const RectF button = geometry.getLoadButton();
            BOOST_TEST(geometry.getFactTop() + 5.f * geometry.getFactHeight() <= button.top);
            BOOST_TEST(isInside(button, content));
            BOOST_TEST(button.getHeight() >= LINE_HEIGHT);
        }
    }
}

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheWindowKeepsTheLayoutOfRttR)
{
    auto window = makeWindow();
    static_cast<Window&>(*window).msgPaintBefore();
    const auto before = getPlaces(*window);
    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST((getPlaces(*window) == before));

    // With the new menus the window grows for the preview, without them it is back as RttR made it
    set("ui_menu_tree", 1);
    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST(window->getSize().x > before.at(window.get()).size.x);
    BOOST_TEST(!(getPlaces(*window) == before));
    set("ui_menu_tree", 0);
    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST((getPlaces(*window) == before));
}

BOOST_AUTO_TEST_CASE(TheMapOfASavedGameIsTheFileWithItsNameAndPlayers)
{
    const std::vector<loadPage::MapFile> maps{
      {"OLD/A.wld", "Island", 2}, {"NEW/B.swd", "Island", 4}, {"OWN/C.swd", "Island", 4}, {"NEW/D.swd", "Lake", 3}};
    BOOST_TEST(loadPage::findMapFile(maps, "Island", 4).value_or("") == "NEW/B.swd");
    BOOST_TEST(loadPage::findMapFile(maps, "Island", 2).value_or("") == "OLD/A.wld");
    // The number of players only ranks: without a map of that number the first map of the name is shown
    BOOST_TEST(loadPage::findMapFile(maps, "Lake", 4).value_or("") == "NEW/D.swd");
    BOOST_TEST(loadPage::findMapFile(maps, "Island", 3).value_or("") == "OLD/A.wld");
    // A generated map has no file
    BOOST_TEST(!loadPage::findMapFile(maps, "AI Battle", 2));
    BOOST_TEST(!loadPage::findMapFile(maps, "", 2));
}

BOOST_AUTO_TEST_CASE(TheNameOfAMapIsComparedWithoutCaseAndWhiteSpace)
{
    BOOST_TEST(loadPage::normalizeMapName("  Lost\tWorld \n") == "lost world");
    // The zero byte of a short string is dropped
    BOOST_TEST(loadPage::normalizeMapName(std::string("Lost World\0", 11)) == "lost world");
    BOOST_TEST(loadPage::normalizeMapName("Der  Eichenwald") == "der eichenwald");
    // Umlauts stay as they are (both names are UTF-8)
    BOOST_TEST(loadPage::normalizeMapName("\xC3\x96"
                                          "dland")
               == "\xC3\x96"
                  "dland");
    const std::vector<loadPage::MapFile> maps{{"OWN/L.swd", "LOST world ", 7}, {"NEW/X.swd", "Lost Worlds", 7}};
    BOOST_TEST(loadPage::findMapFile(maps, "Lost World", 7).value_or("") == "OWN/L.swd");
    BOOST_TEST(loadPage::findMapFile(maps, "lost world", 5).value_or("") == "OWN/L.swd");
    BOOST_TEST(!loadPage::findMapFile(maps, "Lost", 7));
}

BOOST_AUTO_TEST_CASE(TheHeadersOfMapFilesAreRead)
{
    const boost::filesystem::path folder = RTTRCONFIG.expandPath(s25::folders::mapsRttr);
    const auto maps = loadPage::readMapFiles({folder / "Hochebene.swd", folder / "missing.swd"});
    BOOST_TEST_REQUIRE(maps.size() == 1u);
    BOOST_TEST(maps.front().name == MAP_NAME);
    BOOST_TEST(maps.front().numPlayers == MAP_PLAYERS);
}

BOOST_AUTO_TEST_CASE(TheMapFilesAreListedOnceForTheWindowAndTheLobby)
{
    const boost::filesystem::path folder = RTTRCONFIG.expandPath(s25::folders::mapsRttr);
    unsigned calls = 0;
    const auto list = [&]() {
        ++calls;
        return std::vector<boost::filesystem::path>{folder / "Hochebene.swd"};
    };
    const auto& first = loadPage::getMapFiles(list);
    const auto& second = loadPage::getMapFiles(list);
    BOOST_TEST(calls <= 1u);
    BOOST_TEST(&first == &second);
}

BOOST_AUTO_TEST_CASE(AChosenSavedGameShowsTheMapFileOfItsName)
{
    const rttr::test::TmpFolder folder;
    writeSave(folder / "known.sav", MAP_NAME, MAP_PLAYERS);
    writeSave(folder / "generated.sav", "AI Battle", 2);
    set("ui_menu_tree", 1);
    auto window = makeWindow();
    auto* table = window->getCtrls<ctrlTable>().front();
    auto* page = window->getCtrls<loadPage::Page>().front();
    BOOST_TEST_REQUIRE(table);
    BOOST_TEST_REQUIRE(page);
    table->deleteAllItems();
    table->addRow({"known", MAP_NAME, "16.11.2026 - 20:00", "1:00:00", (folder / "known.sav").string()});
    table->addRow({"generated", "AI Battle", "16.11.2026 - 20:00", "1:00:00", (folder / "generated.sav").string()});

    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST(!page->getMapFile());
    table->setSelection(0u);
    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST_REQUIRE(page->getMapFile().has_value());
    BOOST_TEST(boost::filesystem::path(*page->getMapFile()).filename() == "Hochebene.swd");
    // Without a map file of its name the place holder is shown
    table->setSelection(1u);
    static_cast<Window&>(*window).msgPaintBefore();
    BOOST_TEST(!page->getMapFile());
}

BOOST_AUTO_TEST_SUITE_END()
