// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowManager.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "desktops/dskSelectMap.h"
#include "driver/MouseCoords.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiFooter.h"
#include "graphicsMod/ui/UiMapGallery.h"
#include "graphicsMod/ui/UiMapPage.h"
#include "graphicsMod/ui/UiSettingsPage.h"
#include "graphicsMod/ui/UiTable.h"
#include "graphicsMod/ui/UiTheme.h"
#include "helpers/EnumRange.h"
#include "network/CreateServerInfo.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace reg = graphicsMod::reg;
namespace mapPage = graphicsMod::uiMapPage;
using graphicsMod::uiPainter::RectF;
using Button = mapPage::Button;

namespace {
/// Height of a line of NormalFont of RttR in units
constexpr float LINE_HEIGHT = 14.f;
constexpr unsigned NUM_CATEGORIES = 9;

/// The theme shown and chosen, the new menus off; all back on their defaults after the test
struct MapPageFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    MapPageFixture()
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~MapPageFixture()
    {
        set("ui_map_gallery", -1);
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

bool isInside(const RectF& inner, const RectF& outer)
{
    return inner.left >= outer.left && inner.right <= outer.right && inner.top >= outer.top
           && inner.bottom <= outer.bottom;
}

bool isApart(const RectF& a, const RectF& b)
{
    return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
}

/// Top of the footer of the menus with the tree: the page must end above it
float getFooterTop(const RectF& screen)
{
    const Extent size(static_cast<unsigned>(screen.getWidth()), static_cast<unsigned>(screen.getHeight()));
    const auto lineHeight = static_cast<int>(LINE_HEIGHT);
    return screen.top
           + static_cast<float>(graphicsMod::uiFooter::getTreeFooterPlacement(size, lineHeight).bottom[0] - lineHeight);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiMapPage, MapPageFixture)

BOOST_AUTO_TEST_CASE(EveryPartFitsAboveTheFooterOnEveryScreen)
{
    // Visible parts in units: 1080p and 4K at 150 % and 250 %, the Steam Deck at 100 % and 150 %, 1080p at 100 %
    const std::vector<RectF> screens{RectF(0, 0, 1280, 720), RectF(0, 0, 1536, 864), RectF(0, 0, 1280, 800),
                                     RectF(0, 0, 853, 533), RectF(0, 0, 1920, 1080)};
    for(const RectF& screen : screens)
    {
        const mapPage::Geometry geometry(screen, LINE_HEIGHT);
        BOOST_TEST_CONTEXT("screen " << screen.getWidth() << "x" << screen.getHeight())
        {
            BOOST_TEST(geometry.getBottom() <= getFooterTop(screen));
            // The roots end on a line between the buttons and the footer
            const float rootsLine =
              screen.top
              + graphicsMod::uiSettingsPage::getLineAboveTreeFooter(
                Extent(static_cast<unsigned>(screen.getWidth()), static_cast<unsigned>(screen.getHeight())),
                static_cast<int>(LINE_HEIGHT));
            BOOST_TEST(geometry.getBottom() < rootsLine);
            BOOST_TEST(rootsLine < getFooterTop(screen));
            BOOST_TEST(geometry.getContentLeft() >= screen.left);
            BOOST_TEST(geometry.getContentRight() <= screen.right);
            // The categories, the table and the preview stand side by side, each entry has room for its text
            const RectF lastCategory = geometry.getCategory(NUM_CATEGORIES - 1u);
            BOOST_TEST(lastCategory.getHeight() >= LINE_HEIGHT);
            BOOST_TEST(lastCategory.bottom <= geometry.getButton(Button::RandomMap).top);
            const RectF table = geometry.getTable();
            BOOST_TEST(lastCategory.right < table.left);
            BOOST_TEST(table.right < geometry.getPreviewLeft());
            BOOST_TEST(table.getHeight() >= 6.f * LINE_HEIGHT);
            BOOST_TEST(geometry.getCountMiddle() + LINE_HEIGHT / 2.f <= geometry.getButton(Button::RandomMap).top);
            BOOST_TEST(
              isInside(geometry.getViewSymbols(), RectF(table.left, geometry.getSectionTop(), table.right, table.top)));
            // Five facts of the map and one more line for a long path end above the buttons
            BOOST_TEST(geometry.getFactTop(6) <= geometry.getButton(Button::Back).top);
            for(const auto a : helpers::enumRange<Button>())
            {
                BOOST_TEST(geometry.getButton(a).getHeight() >= LINE_HEIGHT);
                BOOST_TEST(geometry.getButton(a).right <= geometry.getContentRight() + 0.01f);
                for(const auto b : helpers::enumRange<Button>())
                {
                    if(a != b)
                        BOOST_TEST(isApart(geometry.getButton(a), geometry.getButton(b)));
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheSelectionKeepsTheLayoutOfRttR)
{
    auto desktop = std::make_unique<dskSelectMap>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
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

BOOST_AUTO_TEST_CASE(StartPositionsAreSquaresOnlyWithoutTheNewMenus)
{
    auto desktop = std::make_unique<dskSelectMap>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    const auto previews = desktop->getCtrls<ctrlPreviewMinimap>();
    BOOST_TEST_REQUIRE(previews.size() == 1u);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(previews[0]->hasStartPositionsShown());
    // The page draws a symbol for each in their place
    set("ui_menu_tree", 1);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(!previews[0]->hasStartPositionsShown());
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(previews[0]->hasStartPositionsShown());
}

BOOST_AUTO_TEST_CASE(PathsAreShownFromTheFolderOfTheGameOrOfTheUser)
{
    const std::string game = "/usr/share/s25rttr";
    const std::string user = "/srv/player/.s25rttr";
    BOOST_TEST(mapPage::getShownPath(game + "/RTTR/MAPS/NEW/A.swd", game, user) == "RTTR/MAPS/NEW/A.swd");
    BOOST_TEST(mapPage::getShownPath(user + "/WORLDS/B.wld", game, user) == ".s25rttr/WORLDS/B.wld");
    BOOST_TEST(mapPage::getShownPath("/mnt/maps/C.swd", game, user) == "/mnt/maps/C.swd");
}

BOOST_AUTO_TEST_CASE(TilesFitBesideEachOtherAndStayLegible)
{
    for(const float width : {300.f, 435.f, 587.f, 704.f})
    {
        const RectF area(100.f, 50.f, 100.f + width, 450.f);
        const graphicsMod::uiMapGallery::Layout layout(area, LINE_HEIGHT);
        BOOST_TEST_CONTEXT("width " << width)
        {
            BOOST_TEST(layout.getNumColumns() >= 2u);
            const unsigned numTiles = layout.getNumColumns() * layout.getNumVisibleRows();
            for(unsigned i = 0; i < numTiles; ++i)
            {
                const RectF tile = layout.getTile(i);
                BOOST_TEST(isInside(tile, area));
                BOOST_TEST(tile.getWidth() >= 8.f * LINE_HEIGHT);
                BOOST_TEST(isInside(layout.getPicture(tile), tile));
                BOOST_TEST(layout.getFactsMiddle(tile) + LINE_HEIGHT / 2.f <= tile.bottom);
                if(i + 1u < numTiles)
                    BOOST_TEST(isApart(tile, layout.getTile(i + 1u)));
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(PicturesOfFewMapsAreKept)
{
    graphicsMod::uiMapGallery::PictureCache cache(2);
    // A file that cannot be read has no picture, which is kept as well
    BOOST_TEST(!cache.make("missing-1.swd"));
    BOOST_TEST(!cache.make("missing-2.swd"));
    BOOST_TEST(!cache.make("missing-3.swd"));
    BOOST_TEST(cache.size() == 2u);
}

// The file of the random map is written again for each new one
BOOST_AUTO_TEST_CASE(AMapWrittenAnewGetsANewPicture)
{
    const rttr::test::TmpFolder folder;
    const boost::filesystem::path path = folder / "Random.swd";
    const auto writeMap = [&path](const uint16_t width) {
        auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
        header->setWidth(width);
        header->setHeight(32);
        auto map = std::make_unique<libsiedler2::ArchivItem_Map>();
        map->init(std::move(header));
        libsiedler2::Archiv archive;
        archive.push(std::move(map));
        BOOST_TEST_REQUIRE(libsiedler2::write(path, archive) == 0);
    };
    graphicsMod::uiMapGallery::PictureCache cache(2);
    BOOST_TEST(!cache.make(path.string()));
    for(const uint16_t width : {uint16_t(32), uint16_t(64)})
    {
        writeMap(width);
        BOOST_TEST(!cache.find(path.string()));
        const auto* picture = cache.make(path.string());
        BOOST_TEST_REQUIRE(picture);
        BOOST_TEST(picture->original.getMapSize().x == width);
        BOOST_TEST(cache.find(path.string()) == picture);
    }
    // Another map of the same size, written later
    boost::filesystem::last_write_time(path, boost::filesystem::last_write_time(path) + 10);
    BOOST_TEST(!cache.find(path.string()));
    BOOST_TEST(cache.size() == 0u);
}

BOOST_AUTO_TEST_CASE(AClickOnATileChoosesTheMapAndTheChoiceOfTheViewIsKept)
{
    // The table comes first, its symbols choose the pictures
    BOOST_TEST(reg::entry(reg::Key::ui_map_gallery).defaultValue == 0);
    set("ui_menu_tree", 1);
    graphicsMod::uiMapGallery::choose(true);
    auto desktop = std::make_unique<dskSelectMap>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
    auto* table = desktop->getCtrls<ctrlTable>().front();
    auto* gallery = desktop->getCtrls<graphicsMod::uiMapGallery::Gallery>().front();
    BOOST_TEST_REQUIRE(table);
    BOOST_TEST_REQUIRE(gallery);
    BOOST_TEST(!table->isVisible());
    BOOST_TEST(gallery->isVisible());
    if(table->getNumRows() > 0u)
    {
        // The first tile is at the top left of the place of the table
        const Rect area = table->getDrawRect();
        const MouseCoords mc(area.left + 3, area.top + 3);
        static_cast<Window&>(*desktop).relayMouseMessage(&Window::msgLeftDown, mc);
        BOOST_TEST((table->getSelection() == 0u));
    }

    // The symbol of the table switches back
    const auto symbols = gallery->getSymbols();
    const MouseCoords onTable(static_cast<int>((symbols.first.left + symbols.first.right) / 2.f),
                              static_cast<int>((symbols.first.top + symbols.first.bottom) / 2.f));
    static_cast<Window&>(*desktop).relayMouseMessage(&Window::msgLeftDown, onTable);
    BOOST_TEST(!graphicsMod::uiMapGallery::isChosen());
    BOOST_TEST(table->isVisible());

    // Without the new menus the table is shown whatever was chosen
    graphicsMod::uiMapGallery::choose(true);
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(table->isVisible());
    BOOST_TEST(!gallery->isVisible());
}

BOOST_AUTO_TEST_CASE(TheBarAtTheRightScrollsThePicturesWithoutAWheel)
{
    set("ui_menu_tree", 1);
    graphicsMod::uiMapGallery::choose(true);
    auto desktop = std::make_unique<dskSelectMap>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
    auto* table = desktop->getCtrls<ctrlTable>().front();
    auto* gallery = desktop->getCtrls<graphicsMod::uiMapGallery::Gallery>().front();
    BOOST_TEST_REQUIRE(table);
    BOOST_TEST_REQUIRE(gallery);
    for(unsigned i = 0; i < 60u; ++i)
        table->addRow({"Map " + std::to_string(i), "", "2", "", "64x64", "missing-" + std::to_string(i) + ".swd"});
    const auto relay = [&desktop](auto msg, const int x, const int y) {
        static_cast<Window&>(*desktop).relayMouseMessage(msg, MouseCoords(x, y));
    };

    // The bar stands at the right of the tiles, its handle at the top
    const RectF strip = gallery->getScrollStrip();
    const std::optional<RectF> handle = gallery->getScrollHandle();
    BOOST_TEST_REQUIRE(handle.has_value());
    BOOST_TEST(isInside(*handle, strip));
    BOOST_TEST(handle->top == strip.top);
    const Rect area = table->getDrawRect();
    BOOST_TEST(strip.right <= static_cast<float>(area.right));
    const auto x = static_cast<int>((strip.left + strip.right) / 2.f);

    // The handle follows the wheel
    relay(&Window::msgWheelDown, area.left + 3, area.top + 3);
    BOOST_TEST(gallery->getFirstRow() > 0u);
    BOOST_TEST(gallery->getScrollHandle()->top > handle->top);
    relay(&Window::msgWheelUp, area.left + 3, area.top + 3);
    BOOST_TEST(gallery->getFirstRow() == 0u);

    // The arrows at both ends scroll one row of tiles, held ones again and again
    const RectF bar = gallery->getScrollBar();
    const auto gap = static_cast<float>(graphicsMod::uiTable::SCROLL_ARROW_GAP);
    BOOST_TEST(bar.top + gallery->getButtonHeight() + gap == strip.top);
    BOOST_TEST(bar.bottom - gallery->getButtonHeight() - gap == strip.bottom);
    // The tiles end a gap short of the bar
    BOOST_TEST(gallery->getTilesRight() + static_cast<float>(graphicsMod::uiTable::SCROLL_TABLE_GAP) <= bar.left);
    relay(&Window::msgLeftDown, x, static_cast<int>(bar.bottom) - 2);
    relay(&Window::msgLeftUp, x, static_cast<int>(bar.bottom) - 2);
    BOOST_TEST(gallery->getFirstRow() > 0u);
    relay(&Window::msgLeftDown, x, static_cast<int>(bar.top) + 2);
    relay(&Window::msgLeftUp, x, static_cast<int>(bar.top) + 2);
    BOOST_TEST(gallery->getFirstRow() == 0u);

    // A click below the handle scrolls down without choosing a map
    const auto selection = table->getSelection();
    relay(&Window::msgLeftDown, x, static_cast<int>(strip.bottom) - 1);
    relay(&Window::msgLeftUp, x, static_cast<int>(strip.bottom) - 1);
    const unsigned afterClick = gallery->getFirstRow();
    BOOST_TEST(afterClick > 0u);
    BOOST_TEST((table->getSelection() == selection));

    // Dragging the handle to the bottom shows the last tiles, after letting go the mouse moves nothing
    const std::optional<RectF> caught = gallery->getScrollHandle();
    const auto middle = static_cast<int>((caught->top + caught->bottom) / 2.f);
    relay(&Window::msgLeftDown, x, middle);
    relay(&Window::msgMouseMove, x, static_cast<int>(strip.bottom) + 100);
    const unsigned last = gallery->getFirstRow();
    BOOST_TEST(last > afterClick);
    BOOST_TEST(gallery->getScrollHandle()->bottom >= strip.bottom - 0.5f);
    relay(&Window::msgLeftUp, x, static_cast<int>(strip.bottom) + 100);
    relay(&Window::msgMouseMove, x, static_cast<int>(strip.top));
    BOOST_TEST(gallery->getFirstRow() == last);

    // Without the new menus the table scrolls with its own scroll bar of RttR
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(!gallery->isVisible());
    BOOST_TEST(table->isVisible());
    BOOST_TEST(table->getCtrl<ctrlScrollBar>(0)->isVisible());
}

// Scrolled far down, a category with fewer maps shows its last full page and not only the row of its last tile
BOOST_AUTO_TEST_CASE(FewerMapsKeepThePageOfThePicturesFull)
{
    set("ui_menu_tree", 1);
    graphicsMod::uiMapGallery::choose(true);
    auto desktop = std::make_unique<dskSelectMap>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
    auto* table = desktop->getCtrls<ctrlTable>().front();
    auto* gallery = desktop->getCtrls<graphicsMod::uiMapGallery::Gallery>().front();
    BOOST_TEST_REQUIRE(table);
    BOOST_TEST_REQUIRE(gallery);
    const auto setMaps = [table](const unsigned numMaps) {
        table->deleteAllItems();
        for(unsigned i = 0; i < numMaps; ++i)
            table->addRow({"Map " + std::to_string(i), "", "2", "", "64x64", "missing-" + std::to_string(i) + ".swd"});
    };
    const auto scrollToEnd = [&] {
        const Rect area = table->getDrawRect();
        for(unsigned i = 0; i < 100u; ++i)
            static_cast<Window&>(*desktop).relayMouseMessage(&Window::msgWheelDown,
                                                             MouseCoords(area.left + 3, area.top + 3));
        return gallery->getFirstRow();
    };
    setMaps(40);
    const unsigned lastOfFewer = scrollToEnd();
    setMaps(60);
    BOOST_TEST_REQUIRE(scrollToEnd() > lastOfFewer);

    setMaps(40);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(gallery->getFirstRow() == lastOfFewer);
    setMaps(1);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(gallery->getFirstRow() == 0u);
}

BOOST_AUTO_TEST_SUITE_END()
