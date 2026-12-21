// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewChainFlow.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshops.h"

/// What the views of the far view keep from frame to frame. Part of the adapter: it holds the state and hands each
/// view its part when the world view and its objects call them, so the views keep no state of their own.
namespace graphicsMod::farViewHooks {

struct ViewsState
{
    /// The own flags drawn in the frame, from which the threads and the lights of the chain are placed
    farView::goods::Threads threads;
    /// The clock of the pulses and the work areas of the workshops view
    farView::workshops::ViewState workshops;
    /// How far the lights along the chain of the economy view have glided
    farView::chainFlow::Glide chainGlide;
    /// The building under the mouse and the line of its reach
    farView::reachHover::Hover reachHover;
    /// The ground of the map table under the grid and the zones
    farView::mapTable::GroundTexture ground;
};

/// The state of the views for the world view drawn
ViewsState& getViewsState();

} // namespace graphicsMod::farViewHooks
