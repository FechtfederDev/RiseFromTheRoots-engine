// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/ui/UiTokens.h"
#include "gameTypes/MapCoordinates.h"
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::farView::goods {
class Threads;
}

/// The flow of the chain of the workshops view as a plan (workshopChain): soft lights gliding slowly along its lit
/// roads the way the goods go, telling the ways to the workshops of the chosen types (from their suppliers) from those
/// away from them (to their consumers) by their colour, the window of the view names the two colours. Display only.
namespace graphicsMod::farView::chainFlow {

/// Pixels of the interface per second the lights glide at (register far_view_workshop_chain_speed_px)
float getSpeedPx();

/// The colour of the lights on a way to a workshop of the chosen types, else on one away from it
uiTokens::Rgba getColor(bool isSupply);

/// A way the goods take between two buildings: its nodes in the way the goods go and the opacity of its lights
struct Flow
{
    const std::vector<MapPoint>& nodes;
    bool isSupply;
    float opacity;
};

/// Where the lights on a way of the length are at the time in seconds, from its start: they glide at the speed one
/// spacing apart, phase seconds later than those of a way starting at 0, the first of them at the start of the way when
/// the time is the phase
std::vector<float> getLightPositions(float length, float speed, float spacing, float phase, double seconds);
/// The opacity of a light at a position on a way of the length: it fades in over fade after the start and out over fade
/// before the end, so it never pops up at a building
float getFade(float position, float length, float fade);

/// The lights of the flows over the map of the far view, in the matrices of the objects, placed from the flags drawn
/// (goods::Threads::placeWay) along the light of the roads with its bends rounded: one every period seconds on each
/// way, those away from the workshops half a period after those to them, only over the own land the viewer sees
void draw(const frame::FrameContext& context, const goods::Threads& threads, const std::vector<Flow>& flows,
          float period);

} // namespace graphicsMod::farView::chainFlow
