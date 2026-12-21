// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiFooter.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsModBuild.h"
#include "helpers/format.hpp"
#include <mygettext/mygettext.h>
#include <string>

namespace graphicsMod::uiFooter {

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
