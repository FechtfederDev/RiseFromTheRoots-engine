// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "s25util/MyTime.h"
#include <array>
#include <optional>
#include <string>

class glFont;

/// Footer of the menus in the interface theme: below the version texts of RttR a line of the graphics mod with its
/// name and build, its project page and its copyright, in the same three columns. Both lines sit on the bottom edge of
/// the part of the desktop on the screen at every size, the line of RttR above the one of the mod. With the main menu
/// as a tree the mod comes first and both lines look alike. Without the theme the menus keep the footer of RttR
/// unchanged.
namespace graphicsMod::uiFooter {

/// Name of the graphics mod
constexpr const char* MOD_NAME = "Rise from the Roots";
/// Version of the mod, the same in every language
constexpr const char* MOD_VERSION = "Alpha v0.1";
/// Author, the holder of the copyright: the only place that names him
constexpr const char* AUTHOR = "FechtfederDev";
/// Year of the first version, the start of the years of the copyright
constexpr int FIRST_YEAR = 2026;
/// Project page, also the only place that names it; empty as long as there is none, the footer then shows no page
constexpr const char* PROJECT_URL = "https://github.com/FechtfederDev/RiseFromTheRoots";

/// Title of the window: the name of the mod if the saved settings choose the theme of the interface (the window is
/// made before the switches are applied), otherwise that of RttR
std::string getWindowTitle();

/// Number of the build of the mod, set when building (CMake option RTTR_GRAPHICS_MOD_BUILD)
unsigned getBuildNumber();
/// Time of the build of the mod in seconds since 1970: the last build in which a source of the game changed
s25util::time64_t getBuildTime();
/// The time of the build to the minute in the local time of the player: "2026-11-28 14:05"
std::string getBuildTimeText();

/// The three texts of a footer line: left, centred, right
struct Line
{
    std::string left, center, right;
};
/// The line of the mod: name, number and time of the build and version, project page, copyright from FIRST_YEAR to the
/// year of the build
Line getModLine();
/// Years of the copyright: the first year alone, or the first and the last as RttR writes them ("2026 - 2027")
std::string getCopyrightYears(int firstYear, int lastYear);

/// Middle of the centred text of a line between the edges left and right, for the widths of its three texts: the middle
/// of the line, where the text would touch one of the others the middle of the room between them, nothing where it does
/// not fit there either or is empty. The other two texts always stay.
std::optional<int> getCenterMiddle(int left, int right, const std::array<unsigned, 3>& widths);
/// The same for the texts of a line in the font
std::optional<int> getCenterMiddle(int left, int right, const Line& line, const glFont& font);

/// The footer has the line of the mod: the interface theme is active
bool isShown();
/// The footer is in the style of the main menu as a tree (uiMenuTree): both lines are narrow and have the same colour
bool isTreeFooter();
/// The lines of the footer in the style of the tree, above the other: the mod, then RttR with its version, the page
/// of RttR and its copyright; the parts are joined with an en dash
std::array<Line, 2> getTreeLines();
/// Number of lines of the footer: the line of RttR, with the theme the line of the mod below it
unsigned getLineCount();
/// Part of a desktop on the screen. A desktop is at least 800 x 600 (WindowManager), with a large GUI scale the screen
/// may be smaller (a window on a 4K screen at 250 %, the Steam Deck), its right and bottom part are then not visible.
Extent getVisibleSize(const Extent& desktopSize);
/// Bottom edges of the two lines on a desktop of the given height, in units of the desktop: the line of the mod on the
/// bottom edge, the line of RttR right above it
struct Placement
{
    int rttrBottom, modBottom;
};
Placement getPlacement(int desktopHeight, int lineHeight);

/// Space below the lower line of the tree footer on a visible desktop of the given height, in units of the desktop
int getTreeFooterBottomGap(int visibleHeight);

/// Place and colour of the lines in the style of the tree on the visible part of a desktop, in units of the desktop:
/// the left texts start at left, the right texts end at right, each line ends at its bottom, the second right below the
/// first
struct TreeFooterPlacement
{
    int left, right;
    std::array<int, 2> bottom;
    unsigned color;
};
TreeFooterPlacement getTreeFooterPlacement(const Extent& visibleSize, int lineHeight);

} // namespace graphicsMod::uiFooter
