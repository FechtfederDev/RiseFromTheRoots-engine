// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "WindowManager.h"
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
                                          [&empty](unsigned, unsigned) -> const std::string& { return empty; }};
    // The ledger draws nothing and lets the table draw itself as in RttR
    BOOST_TEST(!graphicsMod::uiTable::draw(view));
}

BOOST_AUTO_TEST_SUITE_END()
