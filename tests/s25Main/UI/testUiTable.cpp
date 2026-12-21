// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "driver/MouseCoords.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiTable.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ogl/glFont.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <string>

namespace reg = graphicsMod::reg;

namespace {
/// The theme shown and chosen, the new menus off; all back on their defaults after the test
struct TableFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    TableFixture()
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~TableFixture()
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

constexpr unsigned NUM_ROWS = 40;
/// RttR puts the rows below a heading 10 units higher than a line
constexpr int HEADER_GAP = 10;
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiTable, TableFixture)

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheRowsAreALineHighAsInRttR)
{
    BOOST_TEST_REQUIRE(NormalFont);
    BOOST_TEST(!graphicsMod::uiTable::isShown());
    BOOST_TEST(graphicsMod::uiTable::getRowHeight(*NormalFont) == NormalFont->getHeight());
    set("ui_menu_tree", 1);
    BOOST_TEST(graphicsMod::uiTable::isShown());
    BOOST_TEST(graphicsMod::uiTable::getRowHeight(*NormalFont) > NormalFont->getHeight());
    set("ui_theme", 0);
    BOOST_TEST(!graphicsMod::uiTable::isShown());
}

BOOST_AUTO_TEST_CASE(AClickChoosesTheRowUnderTheMouseInTheLedger)
{
    BOOST_TEST_REQUIRE(NormalFont);
    ctrlTable table(nullptr, 0, DrawPoint(0, 0), Extent(400, 300), TextureColor::Grey, NormalFont,
                    ctrlTable::Columns{{"Name", 1, TableSortType::String}});
    for(unsigned i = 0; i < NUM_ROWS; ++i)
        table.addRow({std::to_string(i)});
    const int lineHeight = NormalFont->getHeight();
    // The middle of the fifth row of RttR
    const MouseCoords mc(10, lineHeight + HEADER_GAP + 4 * lineHeight + lineHeight / 2);
    table.msgLeftDown(mc);
    BOOST_TEST((table.getSelection() == 4u));

    set("ui_menu_tree", 1);
    const auto rowHeight = static_cast<int>(graphicsMod::uiTable::getRowHeight(*NormalFont));
    table.msgLeftDown(mc);
    const auto expected = static_cast<unsigned>((4 * lineHeight + lineHeight / 2) / rowHeight);
    BOOST_TEST_REQUIRE(expected < 4u);
    BOOST_TEST((table.getSelection() == expected));
}

BOOST_AUTO_TEST_CASE(AHeldArrowScrollsOnceAtThePressThenAgainAndAgain)
{
    graphicsMod::uiTable::ScrollHold hold;
    BOOST_TEST(hold.poll(1000, true) == 0);
    hold.press(1, 1000);
    BOOST_TEST(hold.getDirection() == 1);
    // Not before the delay, then in steps; letting go of the mouse ends it
    BOOST_TEST(hold.poll(1100, true) == 0);
    BOOST_TEST(hold.poll(1450, true) == 1);
    BOOST_TEST(hold.poll(1460, true) == 0);
    BOOST_TEST(hold.poll(1540, true) == 1);
    BOOST_TEST(hold.poll(1700, false) == 0);
    BOOST_TEST(hold.getDirection() == 0);
    BOOST_TEST(hold.poll(2000, true) == 0);
}

BOOST_AUTO_TEST_CASE(TheArrowsOfTheScrollBarScrollOneLineAtATimeInTheLedger)
{
    BOOST_TEST_REQUIRE(NormalFont);
    ctrlTable table(nullptr, 0, DrawPoint(0, 0), Extent(400, 300), TextureColor::Grey, NormalFont,
                    ctrlTable::Columns{{"Name", 1, TableSortType::String}});
    for(unsigned i = 0; i < NUM_ROWS; ++i)
        table.addRow({std::to_string(i)});
    set("ui_menu_tree", 1);
    table.setActive(true);
    auto* scroll = table.getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(scroll->isVisible());
    scroll->setModLook(true);
    const Rect bar = scroll->getDrawRect();
    const int x = bar.left + bar.getSize().x / 2;
    const int buttonHeight = scroll->GetButtonHeight();
    BOOST_TEST(buttonHeight >= 20);
    // The lower arrow scrolls down one line, the upper one back, and a press holds the arrow
    table.msgLeftDown(MouseCoords(x, bar.bottom - buttonHeight / 2));
    BOOST_TEST(scroll->getScrollPos() == 1u);
    BOOST_TEST(scroll->getHeldArrow() == 1);
    table.msgLeftUp(MouseCoords(x, bar.bottom - buttonHeight / 2));
    BOOST_TEST(scroll->getHeldArrow() == 0);
    table.msgLeftDown(MouseCoords(x, bar.top + buttonHeight / 2));
    table.msgLeftUp(MouseCoords(x, bar.top + buttonHeight / 2));
    BOOST_TEST(scroll->getScrollPos() == 0u);
    // At the top the upper arrow moves nothing
    table.msgLeftDown(MouseCoords(x, bar.top + buttonHeight / 2));
    table.msgLeftUp(MouseCoords(x, bar.top + buttonHeight / 2));
    BOOST_TEST(scroll->getScrollPos() == 0u);
}

BOOST_AUTO_TEST_CASE(TheLedgerEndsAGapBeforeTheScrollBarAndTheTrackAGapAfterTheArrows)
{
    BOOST_TEST_REQUIRE(NormalFont);
    namespace table = graphicsMod::uiTable;
    ctrlTable ledger(nullptr, 0, DrawPoint(0, 0), Extent(400, 300), TextureColor::Grey, NormalFont,
                     ctrlTable::Columns{{"Name", 1, TableSortType::String}, {"Size", 1, TableSortType::Number}});
    for(unsigned i = 0; i < NUM_ROWS; ++i)
        ledger.addRow({std::to_string(i), std::to_string(i)});
    auto* scroll = ledger.getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(scroll->isVisible());
    const int barLeft = scroll->getDrawRect().left;
    const auto lastRight = [&] { return ledger.getCtrl<ctrlButton>(2)->getDrawRect().right; };
    // As in RttR the columns reach the scroll bar
    BOOST_TEST(lastRight() == barLeft);
    set("ui_menu_tree", 1);
    ledger.resize(Extent(400, 300));
    BOOST_TEST(lastRight() + static_cast<int>(table::SCROLL_TABLE_GAP) == barLeft);
    BOOST_TEST(table::SCROLL_TABLE_GAP >= 4u);
    BOOST_TEST(table::SCROLL_TABLE_GAP <= 6u);

    // The track starts a gap after the arrow and ends a gap before the other one, and the handle runs only in it
    scroll->setModLook(true);
    const Rect bar = scroll->getDrawRect();
    const auto buttonHeight = static_cast<float>(scroll->GetButtonHeight());
    const graphicsMod::uiPainter::RectF barF(static_cast<float>(bar.left), static_cast<float>(bar.top),
                                             static_cast<float>(bar.right), static_cast<float>(bar.bottom));
    const graphicsMod::uiPainter::RectF track = table::getScrollTrack(barF, buttonHeight);
    const auto gap = static_cast<float>(table::SCROLL_ARROW_GAP);
    BOOST_TEST(gap >= 3.f);
    BOOST_TEST(gap <= 4.f);
    BOOST_TEST(track.top == barF.top + buttonHeight + gap);
    BOOST_TEST(track.bottom == barF.bottom - buttonHeight - gap);
    BOOST_TEST(scroll->getTrackInset() == scroll->GetButtonHeight() + table::SCROLL_ARROW_GAP);
    const graphicsMod::uiPainter::RectF first = table::getScrollHandle(track, NUM_ROWS, 5, 0);
    const graphicsMod::uiPainter::RectF last = table::getScrollHandle(track, NUM_ROWS, 5, NUM_ROWS - 5);
    BOOST_TEST(first.top >= barF.top + buttonHeight + gap);
    BOOST_TEST(last.bottom <= barF.bottom - buttonHeight - gap);

    // A click in the gap below the upper arrow does not press the arrow
    const int x = bar.left + bar.getSize().x / 2;
    ledger.msgLeftDown(MouseCoords(x, bar.top + static_cast<int>(buttonHeight) + 1));
    BOOST_TEST(scroll->getHeldArrow() == 0);
    ledger.msgLeftUp(MouseCoords(x, bar.top + static_cast<int>(buttonHeight) + 1));
    // The arrows keep their size
    BOOST_TEST(scroll->GetButtonHeight() >= 20);
}

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheTableDrawsItself)
{
    BOOST_TEST_REQUIRE(NormalFont);
    const std::string empty;
    const std::vector<graphicsMod::uiTable::Column> columns{{"Name", TableSortType::String, Rect(0, 0, 200, 24)}};
    const graphicsMod::uiTable::View view{Rect(0, 0, 400, 300),
                                          Rect(0, 24, 380, 300),
                                          *NormalFont,
                                          columns,
                                          0u,
                                          true,
                                          NUM_ROWS,
                                          NUM_ROWS - 3u,
                                          10u,
                                          NUM_ROWS - 1u,
                                          [&empty](unsigned, unsigned) -> const std::string& { return empty; },
                                          Rect(380, 0, 20, 300),
                                          20u,
                                          0};
    // The ledger draws nothing and lets the table draw itself as in RttR
    BOOST_TEST(!graphicsMod::uiTable::draw(view));
}

BOOST_AUTO_TEST_SUITE_END()
