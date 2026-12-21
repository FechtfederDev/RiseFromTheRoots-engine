// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

/// The sheets of the statistics of the views (FarViewStatistics): which graphs the window offers depends on the view
/// and, in the economy view, on its tab. Display only.

#pragma once

#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewMode.h"
#include <cstdint>
#include <optional>

namespace graphicsMod::farView::statistics {

/// The sheets of graphs: one of the military view and one of each tab of the economy view
enum class Sheet : uint8_t
{
    Military,
    Goods,
    Workshops
};
constexpr unsigned NUM_SHEETS = 3;
/// The sheet of a view and the tab of the economy view shown in it, none for the building sites (no window at the left)
std::optional<Sheet> getSheet(View view, chain::Tab tab);

} // namespace graphicsMod::farView::statistics
