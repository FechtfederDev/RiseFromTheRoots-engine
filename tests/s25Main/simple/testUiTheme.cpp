// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiOrnament.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "gameTypes/TextureColor.h"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <string>
#include <test/testConfig.h>

namespace uiFont = graphicsMod::uiFont;
namespace uiTheme = graphicsMod::uiTheme;
namespace tok = graphicsMod::uiTokens;

namespace {
/// Font folder of the sources (installed as RTTR/fonts)
std::string getFontFolder()
{
    return (rttr::test::rttrBaseDir / "data" / "RTTR" / "fonts").string();
}

/// Contrast ratio of two colours after WCAG 2 (1 to 21)
float getContrast(unsigned colorA, unsigned colorB)
{
    const auto luminance = [](unsigned color) {
        const auto channel = [](unsigned value) {
            const float c = static_cast<float>(value) / 255.f;
            return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        };
        return 0.2126f * channel(getRed(color)) + 0.7152f * channel(getGreen(color))
               + 0.0722f * channel(getBlue(color));
    };
    const float a = luminance(colorA), b = luminance(colorB);
    return (std::max(a, b) + 0.05f) / (std::min(a, b) + 0.05f);
}

unsigned toColor(tok::Rgba c)
{
    return makeColor(c.a, c.r, c.g, c.b);
}

/// The theme switch at its default and the theme shown, the fonts unloaded after the test
struct ThemeFixture
{
    ThemeFixture() { uiTheme::setShown(true); }
    ~ThemeFixture()
    {
        if(const auto* entry = graphicsMod::reg::find("ui_theme"))
            graphicsMod::reg::set(graphicsMod::reg::keyOf(*entry), entry->defaultValue);
        uiTheme::setShown(true);
        uiFont::unload();
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiTheme, ThemeFixture)

BOOST_AUTO_TEST_CASE(OffByDefaultDrawsNothing)
{
    // Without the switch the interface is the original: every hook leaves the drawing to RttR
    BOOST_TEST(!uiTheme::isEnabled());
    BOOST_TEST(!uiTheme::isActive());
    const uiTheme::Box box{Rect(0, 0, 40, 20), TextureColor::Green2, uiTheme::BoxPart::Full, true, false, false,
                           COLOR_WHITE};
    BOOST_TEST(!uiTheme::drawBox(box));
    BOOST_TEST(!uiTheme::drawWindowBackground(Rect(0, 0, 40, 20)));
    BOOST_TEST(!uiTheme::drawWindowShadow(Rect(0, 0, 40, 20)));
    BOOST_TEST(!uiTheme::drawTabBackground(Rect(0, 0, 40, 20)));
    uiTheme::BuildingButton button;
    button.rect = Rect(0, 0, 36, 36);
    button.isHighlighted = true;
    BOOST_TEST(!uiTheme::drawBuildingButton(button));
    BOOST_TEST(!uiTheme::drawChartFrame(uiTheme::ChartFrame(Rect(0, 0, 180, 80), {60, 120})));
    BOOST_TEST(!uiTheme::drawChartCurve({DrawPoint(0, 80), DrawPoint(6, 40)}, COLOR_RED));
}

BOOST_AUTO_TEST_CASE(LabelsOfTheChartsTakeTheQuietText)
{
    // Brown ink of the labels on the paper scroll of the statistics: on the sheet of the theme the quiet text
    constexpr unsigned chartLabel = 0xFF886034;
    BOOST_TEST(uiTheme::mapTextColor(chartLabel) == toColor(tok::TEXT_QUIET));
}

BOOST_AUTO_TEST_CASE(TextOnPlayerColoursStaysReadable)
{
    // Dark ink on light players, the light text on dark ones
    BOOST_TEST(uiTheme::getTextColorOn(0xFFCBCB00) == toColor(tok::INK));
    BOOST_TEST(uiTheme::getTextColorOn(0xFF0079DB) == toColor(tok::TEXT));
    // Every player colour of RttR keeps its text readable (3:1, WCAG for large or bold text)
    for(const unsigned playerColor : PLAYER_COLORS)
        BOOST_TEST(getContrast(uiTheme::getTextColorOn(playerColor), playerColor) >= 3.f);
}

BOOST_AUTO_TEST_CASE(CurvesKeepTheirWidthAlongTheLine)
{
    namespace uiPainter = graphicsMod::uiPainter;
    constexpr float halfWidth = 2.f;
    // Too few points for a line
    BOOST_TEST(uiPainter::getPolylineOffsets({DrawPoint(3, 4)}, halfWidth).size() == 1u);
    BOOST_TEST(uiPainter::getPolylineOffsets({DrawPoint(3, 4)}, halfWidth)[0].x == 0.f);
    // A straight line: half the width across it at every point
    const auto straight =
      uiPainter::getPolylineOffsets({DrawPoint(0, 0), DrawPoint(6, 0), DrawPoint(12, 0)}, halfWidth);
    BOOST_TEST_REQUIRE(straight.size() == 3u);
    for(const PointF& offset : straight)
    {
        BOOST_TEST(offset.x == 0.f);
        BOOST_TEST(std::abs(offset.y) == halfWidth);
    }
    // A right angle: the mitre reaches the corner of both edges, half the width times the root of 2
    const auto corner = uiPainter::getPolylineOffsets({DrawPoint(0, 0), DrawPoint(6, 0), DrawPoint(6, 6)}, halfWidth);
    BOOST_TEST(std::hypot(corner[1].x, corner[1].y) == halfWidth * std::sqrt(2.f), boost::test_tools::tolerance(1e-4f));
    // A spike stays bounded, a reversal falls back to the normal of the segment after
    const auto spike = uiPainter::getPolylineOffsets({DrawPoint(0, 0), DrawPoint(6, 40), DrawPoint(12, 0)}, halfWidth);
    BOOST_TEST(std::hypot(spike[1].x, spike[1].y) <= 4.f * halfWidth + 1e-4f);
    const auto back = uiPainter::getPolylineOffsets({DrawPoint(0, 0), DrawPoint(6, 0), DrawPoint(0, 0)}, halfWidth);
    BOOST_TEST(std::hypot(back[1].x, back[1].y) == halfWidth, boost::test_tools::tolerance(1e-4f));
    // Equal values in a row (flat curve, repeated points): the width stays
    const auto repeated =
      uiPainter::getPolylineOffsets({DrawPoint(0, 5), DrawPoint(0, 5), DrawPoint(6, 5), DrawPoint(6, 5)}, halfWidth);
    for(const PointF& offset : repeated)
        BOOST_TEST(std::hypot(offset.x, offset.y) == halfWidth, boost::test_tools::tolerance(1e-4f));
}

BOOST_AUTO_TEST_CASE(ChosenThemeFollowsTheNewLook)
{
    const auto* entry = graphicsMod::reg::find("ui_theme");
    if(!entry)
        return; // Register without the switch
    graphicsMod::reg::set(graphicsMod::reg::keyOf(*entry), 1);
    BOOST_TEST(uiTheme::isEnabled());
    BOOST_TEST(uiTheme::isActive());
    // The theme alone makes the new look available, the all key hides and shows it without changing the choice
    namespace nl = graphicsMod::newLook;
    BOOST_TEST(nl::isAvailable());
    BOOST_TEST(nl::isOn());
    nl::setOn(false);
    BOOST_TEST(!uiTheme::isActive());
    BOOST_TEST(uiTheme::isEnabled());
    BOOST_TEST(!nl::isOn());
    nl::setOn(true);
    BOOST_TEST(uiTheme::isActive());
}

BOOST_AUTO_TEST_CASE(OriginalLookScopeLeavesTheDrawingToTheOriginal)
{
    const auto* entry = graphicsMod::reg::find("ui_theme");
    if(!entry)
        return; // Register without the switch
    graphicsMod::reg::set(graphicsMod::reg::keyOf(*entry), 1);
    const uiTheme::Box box{Rect(0, 0, 40, 20), TextureColor::Green1, uiTheme::BoxPart::Content, true, true, false,
                           COLOR_WHITE};
    BOOST_TEST_REQUIRE(uiTheme::isActive());
    {
        // In the scope, nested too, every hook leaves the drawing to RttR; the choice and the all key stay
        const uiTheme::OriginalLookScope outer;
        {
            const uiTheme::OriginalLookScope inner;
            BOOST_TEST(!uiTheme::isActive());
        }
        BOOST_TEST(!uiTheme::isActive());
        BOOST_TEST(!uiTheme::drawBox(box));
        BOOST_TEST(!uiTheme::drawTabBackground(Rect(0, 0, 40, 20)));
        BOOST_TEST(uiTheme::isEnabled());
        BOOST_TEST(uiTheme::isShown());
    }
    BOOST_TEST(uiTheme::isActive());
}

BOOST_AUTO_TEST_CASE(AllKeyCountsTheChosenTheme)
{
    namespace nl = graphicsMod::newLook;
    // Shown and chosen: the all key switches everything off
    BOOST_TEST(!nl::getAllTarget(false, false, false, false, false, false, true, true));
    // Hidden: on again
    BOOST_TEST(nl::getAllTarget(false, false, false, false, false, false, true, false));
    // Not chosen: the theme does not count
    BOOST_TEST(nl::getAllTarget(false, false, false, false, false, false, false, true));
    // Together with the HD graphics
    BOOST_TEST(!nl::getAllTarget(true, true, false, false, false, false, true, false));
}

BOOST_AUTO_TEST_CASE(TextColorsOfTheOriginalBecomeTokens)
{
    BOOST_TEST(uiTheme::mapTextColor(COLOR_YELLOW) == toColor(tok::TEXT));
    BOOST_TEST(uiTheme::mapTextColor(COLOR_GREEN) == toColor(tok::GOOD));
    BOOST_TEST(uiTheme::mapTextColor(COLOR_RED) == toColor(tok::BAD));
    // The alpha of a fading text stays
    BOOST_TEST(getAlpha(uiTheme::mapTextColor(setAlpha(COLOR_YELLOW, 0x80))) == 0x80u);
    // Other colours (players, statistics) stay
    BOOST_TEST(uiTheme::mapTextColor(COLOR_BLUE) == COLOR_BLUE);
    BOOST_TEST(uiTheme::mapTextColor(COLOR_PURPLE) == COLOR_PURPLE);
}

BOOST_AUTO_TEST_CASE(ChosenOptionsHaveTheirOwnTextColor)
{
    // Text of a pressed or checked button and of a focused edit in RttR (ctrlTextButton, ctrlEdit)
    constexpr unsigned pressedButtonText = 0xFFFFAA00;
    constexpr unsigned focusedEditText = 0xFFFFA000;
    BOOST_TEST(uiTheme::mapTextColor(pressedButtonText) == toColor(tok::TEXT_SELECTED));
    BOOST_TEST(uiTheme::mapTextColor(pressedButtonText) != uiTheme::mapTextColor(COLOR_YELLOW));
    BOOST_TEST(uiTheme::mapTextColor(focusedEditText) == toColor(tok::TEXT));
}

BOOST_AUTO_TEST_CASE(TextSizeFollowsTheBitmapFont)
{
    BOOST_TEST(uiTheme::getTextSize(12, false) < uiTheme::getTextSize(12, true));
    BOOST_TEST(uiTheme::getTextSize(24, false) == 2.f * uiTheme::getTextSize(12, false));
}

BOOST_AUTO_TEST_CASE(PicturesKeepTheirAspectInTheButton)
{
    using graphicsMod::uiPainter::RectF;
    const RectF bounds(10.f, 20.f, 42.f, 52.f);
    // A wide building fills the width and is centred in the height
    const RectF wide = uiTheme::fitPicture(Extent(80, 40), bounds);
    BOOST_TEST(wide.getWidth() == 32.f);
    BOOST_TEST(wide.getHeight() == 16.f);
    BOOST_TEST(wide.top - bounds.top == bounds.bottom - wide.bottom);
    // A small high one is enlarged to the height
    const RectF high = uiTheme::fitPicture(Extent(10, 20), bounds);
    BOOST_TEST(high.getHeight() == 32.f);
    BOOST_TEST(high.getWidth() == 16.f);
    BOOST_TEST(high.left - bounds.left == bounds.right - high.right);
    // Nothing to fit
    BOOST_TEST(uiTheme::fitPicture(Extent(0, 20), bounds).getWidth() == 0.f);
}

BOOST_AUTO_TEST_CASE(MeanderStaysSharpInsideItsBand)
{
    using graphicsMod::uiPainter::RectF;
    namespace uiOrnament = graphicsMod::uiOrnament;
    for(const float height : {6.f, 9.f, 15.f})
    {
        const RectF band(3.f, 100.f, 203.f, 100.f + height);
        const auto strokes = uiOrnament::getMeanderStrokes(band);
        BOOST_TEST_REQUIRE(!strokes.empty());
        float left = band.right, right = band.left;
        for(const RectF& stroke : strokes)
        {
            // Whole screen pixels inside the band
            BOOST_TEST(stroke.left == std::round(stroke.left));
            BOOST_TEST(stroke.top == std::round(stroke.top));
            BOOST_TEST(stroke.right == std::round(stroke.right));
            BOOST_TEST(stroke.bottom == std::round(stroke.bottom));
            BOOST_TEST(stroke.getWidth() >= 1.f);
            BOOST_TEST(stroke.getHeight() >= 1.f);
            BOOST_TEST(stroke.top >= band.top);
            BOOST_TEST(stroke.bottom <= band.bottom);
            left = std::min(left, stroke.left);
            right = std::max(right, stroke.right);
        }
        BOOST_TEST(left >= band.left);
        BOOST_TEST(right <= band.right);
        // Centred: the space left and right differs by a pixel at most
        BOOST_TEST(std::abs((left - band.left) - (band.right - right)) <= 1.f);
        // No pixel is covered twice, so a faint colour stays even
        for(size_t i = 0; i < strokes.size(); ++i)
        {
            for(size_t j = i + 1; j < strokes.size(); ++j)
            {
                const bool overlaps = strokes[i].left < strokes[j].right && strokes[j].left < strokes[i].right
                                      && strokes[i].top < strokes[j].bottom && strokes[j].top < strokes[i].bottom;
                BOOST_TEST(!overlaps);
            }
        }
    }
    // A band too short for one cell stays empty
    BOOST_TEST(uiOrnament::getMeanderStrokes(RectF(0.f, 0.f, 10.f, 8.f)).empty());
}

BOOST_AUTO_TEST_CASE(CapitalsOfTitles)
{
    BOOST_TEST((uiFont::toUpper(U"Return to the Roots") == U"RETURN TO THE ROOTS"));
    // Umlauts, the sharp s stays, Latin Extended-A, Cyrillic, Greek with final sigma
    BOOST_TEST((uiFont::toUpper(U"\u00e4\u00f6\u00fc\u00df") == U"\u00c4\u00d6\u00dc\u00df"));
    BOOST_TEST((uiFont::toUpper(U"\u0142\u0107\u017c") == U"\u0141\u0106\u017b"));
    BOOST_TEST((uiFont::toUpper(U"\u043c\u0451\u0434") == U"\u041c\u0401\u0414"));
    BOOST_TEST((uiFont::toUpper(U"\u03bb\u03bf\u03c2") == U"\u039b\u039f\u03a3"));
    // Digits and signs stay
    BOOST_TEST((uiFont::toUpper(U"1:2 (x)") == U"1:2 (X)"));
}

BOOST_AUTO_TEST_CASE(Utf8RoundTrip)
{
    const std::string text = "Stra\xC3\x9F"
                             "e \xD0\x9C\xD0\xB8\xD1\x80 \xE2\x82\xAC";
    const std::u32string decoded = uiFont::decode(text);
    BOOST_TEST(decoded.size() == 12u);
    BOOST_TEST(uiFont::encode(decoded) == text);
}

BOOST_AUTO_TEST_CASE(FontsMeasureTexts)
{
    BOOST_TEST(!uiFont::load(getFontFolder() + "/missing"));
    BOOST_TEST(!uiFont::isLoaded());
    BOOST_TEST(!uiFont::getWidth(uiFont::Face::Text, 16, U"Text"));

    BOOST_TEST_REQUIRE(uiFont::load(getFontFolder()));
    for(const uiFont::Face face : {uiFont::Face::Text, uiFont::Face::Title})
    {
        const auto small = uiFont::getWidth(face, 16, U"Return to the Roots");
        const auto large = uiFont::getWidth(face, 32, U"Return to the Roots");
        BOOST_TEST_REQUIRE(small.has_value());
        BOOST_TEST_REQUIRE(large.has_value());
        BOOST_TEST(*small > 0.f);
        // Twice the size is about twice as wide (whole pixels per glyph)
        BOOST_TEST(*large > 1.8f * *small);
        BOOST_TEST(*large < 2.2f * *small);
        // Letter spacing widens the text by the spacing between the letters
        const auto spaced = uiFont::getWidth(face, 16, U"ROMA", 0.1f);
        const auto plain = uiFont::getWidth(face, 16, U"ROMA");
        BOOST_TEST_REQUIRE((spaced && plain));
        BOOST_TEST(*spaced - *plain == 3 * 1.6f, boost::test_tools::tolerance(0.01f));
        // Capitals about two thirds of the size
        BOOST_TEST(uiFont::getCapHeight(face, 30) > 15.f);
        BOOST_TEST(uiFont::getCapHeight(face, 30) < 25.f);
        // German and Russian texts have their glyphs
        const std::u32string germanAndRussian = uiFont::decode("Gr\xC3\xBC\xC3\x9F"
                                                               "e \xD0\x9C\xD0\xB8\xD1\x80");
        BOOST_TEST(uiFont::getWidth(face, 16, germanAndRussian).has_value());
    }
    // A text with a glyph the atlas lacks (CJK) is left to the bitmap font
    BOOST_TEST(!uiFont::getWidth(uiFont::Face::Text, 16, U"Text \u4e2d"));
}

BOOST_AUTO_TEST_SUITE_END()
