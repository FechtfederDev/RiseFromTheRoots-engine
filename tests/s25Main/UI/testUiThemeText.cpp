// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ogl/glFont.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <string>

namespace uiTheme = graphicsMod::uiTheme;

namespace {
/// The theme of the interface chosen and shown for one test
struct ThemeFixture : uiHelper::Fixture
{
    const graphicsMod::reg::Entry* entry = graphicsMod::reg::find("ui_theme");
    ThemeFixture() { uiTheme::setShown(true); }
    ~ThemeFixture()
    {
        if(entry)
            graphicsMod::reg::set(graphicsMod::reg::keyOf(*entry), entry->defaultValue);
        uiTheme::setShown(true);
    }
    bool choose() const
    {
        if(!entry)
            return false;
        graphicsMod::reg::set(graphicsMod::reg::keyOf(*entry), 1);
        return uiTheme::isActive();
    }
};
const std::string TEXT = "Return to the Roots";
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiThemeText, ThemeFixture)

BOOST_AUTO_TEST_CASE(WithoutTheThemeTheBitmapFontMeasures)
{
    BOOST_TEST(!uiTheme::getTextWidth(*NormalFont, TEXT));
    BOOST_TEST(!uiTheme::fitText(*NormalFont, TEXT, 10));
    BOOST_TEST(!uiTheme::getCharWidth(*NormalFont, U'R'));
}

BOOST_AUTO_TEST_CASE(TheThemeMeasuresWithTheFontThatDrawsTheText)
{
    const unsigned bitmapWidth = NormalFont->getWidth(TEXT);
    const unsigned bitmapCharWidth = NormalFont->charWidth(U'W');
    if(!choose())
        return; // Register without the theme
    const auto themeWidth = uiTheme::getTextWidth(*NormalFont, TEXT);
    BOOST_TEST_REQUIRE(themeWidth.has_value());
    BOOST_TEST(NormalFont->getWidth(TEXT) == *themeWidth);
    BOOST_TEST(*themeWidth != bitmapWidth);
    // A narrow and a wide letter of the TrueType font
    BOOST_TEST(NormalFont->charWidth(U'W') == *uiTheme::getCharWidth(*NormalFont, U'W'));
    BOOST_TEST(NormalFont->charWidth(U'i') < NormalFont->charWidth(U'W'));

    // Hidden by the all key: the bitmap font again
    uiTheme::setShown(false);
    BOOST_TEST(NormalFont->getWidth(TEXT) == bitmapWidth);
    BOOST_TEST(NormalFont->charWidth(U'W') == bitmapCharWidth);
}

BOOST_AUTO_TEST_CASE(FittingTextKeepsTheRulesOfTheBitmapFont)
{
    if(!choose())
        return;
    const unsigned width = NormalFont->getWidth(TEXT);
    unsigned numChars = 0;
    // The whole text fits into its width
    BOOST_TEST(NormalFont->getWidth(TEXT, width, &numChars) == width);
    BOOST_TEST(numChars == TEXT.size());
    // Into half of it only a start, not wider than the limit
    const unsigned halfWidth = NormalFont->getWidth(TEXT, width / 2, &numChars);
    BOOST_TEST(numChars > 0u);
    BOOST_TEST(numChars < TEXT.size());
    BOOST_TEST(halfWidth <= width / 2);
    BOOST_TEST(NormalFont->getWidth(TEXT.substr(0, numChars)) == halfWidth);
    // The first letter always counts
    NormalFont->getWidth(TEXT, 0, &numChars);
    BOOST_TEST(numChars == 1u);
    // Bytes, not letters: a two byte letter at the start
    const std::string umlaut = "\xC3\x9C"
                               "ber";
    NormalFont->getWidth(umlaut, 0, &numChars);
    BOOST_TEST(numChars == 2u);
    NormalFont->getWidth("", 10, &numChars);
    BOOST_TEST(numChars == 0u);
}

BOOST_AUTO_TEST_CASE(OnlyTheLogoIsDrawnByTheTheme)
{
    const Rect rect(0, 0, 100, 50);
    BOOST_TEST(!uiTheme::drawMenuImage(LOADER.getImageN("logo", 0), rect));
    BOOST_TEST(!uiTheme::drawMenuImage(nullptr, rect));
    if(!choose())
        return;
    BOOST_TEST(!uiTheme::drawMenuImage(nullptr, rect));
}

BOOST_AUTO_TEST_CASE(EntranceWithoutTheThemeChangesNothing)
{
    uiTheme::restartEntrance();
    BOOST_TEST(uiTheme::getEntranceAlpha() == 1.f);
    const uiTheme::EntranceScope scope;
    BOOST_TEST(uiTheme::getEntranceAlpha() == 1.f);
    const uiTheme::SteadyScope steady;
    BOOST_TEST(uiTheme::getEntranceAlpha() == 1.f);
}

BOOST_AUTO_TEST_SUITE_END()
