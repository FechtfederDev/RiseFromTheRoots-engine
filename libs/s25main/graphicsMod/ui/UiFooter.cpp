// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiFooter.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "UiMenuTree.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsModBuild.h"
#include "helpers/format.hpp"
#include "ogl/glFont.h"
#include <cmath>
#include <mygettext/mygettext.h>
#include <string>

namespace graphicsMod::uiFooter {

namespace {
    /// The lines in the design of the main menu as a tree, on its canvas of 2160 pixels height: the texts 60 pixels
    /// from the left and right edge, the lower line 20 pixels above the bottom edge, in bronze at 80 %
    constexpr float DESIGN_HEIGHT = 2160.f;
    constexpr float TREE_FOOTER_INSET = 60.f;
    constexpr float TREE_FOOTER_BOTTOM_GAP = 20.f;
    constexpr unsigned TREE_FOOTER_COLOR = 0xCCC4A06A;
    /// The design joins the parts of a text with an en dash
    constexpr const char* DASH = " \xE2\x80\x93 ";
    constexpr const char* COPYRIGHT_SIGN = "\xC2\xA9 ";
    constexpr int RTTR_FIRST_YEAR = 2005;
    /// Least space between two texts of a line
    constexpr int TEXT_GAP = 8;
    /// The time of the build to the minute as in ISO 8601 (s25util::Time::formatTime), the same in every language
    constexpr const char* BUILD_TIME_FORMAT = "%Y-%m-%d %H:%i";

    std::string getYears(const int firstYear, const int lastYear, const std::string& dash)
    {
        if(lastYear <= firstYear)
            return std::to_string(firstYear);
        return std::to_string(firstYear) + dash + std::to_string(lastYear);
    }

    /// Name, build and version of the mod
    std::string getModText(const std::string& dash)
    {
        return MOD_NAME + dash + helpers::format(_("Build #%1% of %2%"), getBuildNumber(), getBuildTimeText()) + dash
               + MOD_VERSION;
    }
} // namespace

std::string getWindowTitle()
{
    if(SETTINGS.getGraphicsMod().get(reg::Key::ui_theme) != 0)
        return MOD_NAME;
    return rttr::version::getTitle();
}

unsigned getBuildNumber()
{
    return build::NUMBER;
}

std::string getBuildTimeText()
{
    return s25util::Time::formatTime(BUILD_TIME_FORMAT, getBuildTime());
}

Line getModLine()
{
    const int buildYear = std::stoi(rttr::version::getYear());
    return {getModText(" - "), PROJECT_URL, "\xC2\xA9 " + getCopyrightYears(FIRST_YEAR, buildYear) + " " + AUTHOR};
}

std::string getCopyrightYears(const int firstYear, const int lastYear)
{
    return getYears(firstYear, lastYear, " - ");
}

std::optional<int> getCenterMiddle(const int left, const int right, const std::array<unsigned, 3>& widths)
{
    const int roomLeft = left + static_cast<int>(widths[0]) + TEXT_GAP;
    const int roomRight = right - static_cast<int>(widths[2]) - TEXT_GAP;
    const auto width = static_cast<int>(widths[1]);
    if(width == 0 || roomRight - roomLeft < width)
        return std::nullopt;
    const int middle = (left + right) / 2;
    const bool isFree = middle - ((width + 1) / 2) >= roomLeft && middle + ((width + 1) / 2) <= roomRight;
    return isFree ? middle : (roomLeft + roomRight) / 2;
}

std::optional<int> getCenterMiddle(const int left, const int right, const Line& line, const glFont& font)
{
    return getCenterMiddle(left, right,
                           {font.getWidth(line.left), font.getWidth(line.center), font.getWidth(line.right)});
}

bool isShown()
{
    return uiTheme::isActive();
}

bool isTreeFooter()
{
    return isShown() && uiMenuTree::isShown();
}

std::array<Line, 2> getTreeLines()
{
    const int buildYear = std::stoi(rttr::version::getYear());
    const Line modLine{getModText(DASH), PROJECT_URL,
                       COPYRIGHT_SIGN + getYears(FIRST_YEAR, buildYear, DASH) + " " + AUTHOR};
    const Line rttrLine{"Return to the Roots" + std::string(DASH) + rttr::version::getReadableVersion(),
                        "http://www.siedler25.org",
                        COPYRIGHT_SIGN + getYears(RTTR_FIRST_YEAR, buildYear, DASH) + " Settlers Freaks"};
    return {modLine, rttrLine};
}

int getTreeFooterBottomGap(const int visibleHeight)
{
    return static_cast<int>(std::lround(TREE_FOOTER_BOTTOM_GAP * static_cast<float>(visibleHeight) / DESIGN_HEIGHT));
}

TreeFooterPlacement getTreeFooterPlacement(const Extent& visibleSize, const int lineHeight)
{
    const float scale = static_cast<float>(visibleSize.y) / DESIGN_HEIGHT;
    const int inset = static_cast<int>(std::lround(TREE_FOOTER_INSET * scale));
    const int bottom = static_cast<int>(visibleSize.y) - getTreeFooterBottomGap(static_cast<int>(visibleSize.y));
    return {inset, static_cast<int>(visibleSize.x) - inset, {bottom - lineHeight, bottom}, TREE_FOOTER_COLOR};
}

unsigned getLineCount()
{
    return isShown() ? 2u : 1u;
}

Extent getVisibleSize(const Extent& desktopSize)
{
    return elMin(desktopSize, VIDEODRIVER.getRenderSize());
}

Placement getPlacement(const int desktopHeight, const int lineHeight)
{
    return {desktopHeight - lineHeight, desktopHeight};
}

} // namespace graphicsMod::uiFooter
