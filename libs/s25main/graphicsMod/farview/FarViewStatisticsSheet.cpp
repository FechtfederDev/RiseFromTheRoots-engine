// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewStatisticsSheet.h"

namespace graphicsMod::farView::statistics {

std::optional<Sheet> getSheet(const View view, const chain::Tab tab)
{
    switch(view)
    {
        case View::Off: return std::nullopt;
        case View::Military: return Sheet::Military;
        case View::Economy: return tab == chain::Tab::Goods ? Sheet::Goods : Sheet::Workshops;
    }
    return std::nullopt;
}

} // namespace graphicsMod::farView::statistics
