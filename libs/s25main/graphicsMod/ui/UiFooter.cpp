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
#include <cmath>
#include <mygettext/mygettext.h>
#include <string>

namespace graphicsMod::uiFooter {

namespace {
    /// The single line in the design of the main menu as a tree, on its canvas of 2160 pixels height: the texts 60
    /// pixels from the left and right edge, their bottom 20 pixels above the bottom edge, in bronze at 80 %
    constexpr float DESIGN_HEIGHT = 2160.f;
    constexpr float SINGLE_LINE_INSET = 60.f;
    constexpr float SINGLE_LINE_BOTTOM_GAP = 20.f;
    constexpr unsigned SINGLE_LINE_COLOR = 0xCCC4A06A;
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

Line getModLine()
{
    const int buildYear = std::stoi(rttr::version::getYear());
    return {std::string(MOD_NAME) + " - " + helpers::format(_("Build #%1%"), getBuildNumber()), PROJECT_URL,
            "\xC2\xA9 " + getCopyrightYears(FIRST_YEAR, buildYear) + " " + AUTHOR};
}

std::string getCopyrightYears(const int firstYear, const int lastYear)
{
    if(lastYear <= firstYear)
        return std::to_string(firstYear);
    return std::to_string(firstYear) + " - " + std::to_string(lastYear);
}

bool isShown()
{
    return uiTheme::isActive();
}

bool isSingleLine()
{
    return isShown() && uiMenuTree::isShown();
}

Line getSingleLine()
{
    // The design of the main menu as a tree joins the parts with an en dash
    constexpr const char* DASH = " \xE2\x80\x93 ";
    return {std::string(MOD_NAME) + DASH + helpers::format(_("Build #%1%"), getBuildNumber()), "",
            "\xC2\xA9 2005" + std::string(DASH) + rttr::version::getYear() + " Settlers Freaks"};
}

SingleLinePlacement getSingleLinePlacement(const Extent& visibleSize)
{
    const float scale = static_cast<float>(visibleSize.y) / DESIGN_HEIGHT;
    const int inset = static_cast<int>(std::lround(SINGLE_LINE_INSET * scale));
    const int bottomGap = static_cast<int>(std::lround(SINGLE_LINE_BOTTOM_GAP * scale));
    return {inset, static_cast<int>(visibleSize.x) - inset, static_cast<int>(visibleSize.y) - bottomGap,
            SINGLE_LINE_COLOR};
}

unsigned getLineCount()
{
    if(!isShown())
        return 1u;
    return isSingleLine() ? 1u : 2u;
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
