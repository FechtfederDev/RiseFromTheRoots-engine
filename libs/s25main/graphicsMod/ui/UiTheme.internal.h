// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Internals of the theme (graphicsMod::uiTheme) shared by its files: UiTheme.cpp (the state of the theme) and the
// backgrounds and pictures of the menus in UiMenus.cpp. Private to these files.

#include <chrono>

namespace graphicsMod::uiTheme::detail {

/// When the plan drawing of the main menu was first shown, now on the first call: it is traced once from then on
std::chrono::steady_clock::time_point getPlanStart();

} // namespace graphicsMod::uiTheme::detail
