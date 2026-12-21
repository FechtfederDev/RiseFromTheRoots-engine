// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/ui/UiTokens.h"
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::farView::goods {
class Threads;
}

/// The flow of the chain of the economy view as a plan: soft lights gliding slowly along its gold roads the way the
/// goods go (blueprint::getGoldWays), only where those roads are lit and as bright as their light, telling the ways to
/// the middle of the chain from those away from it by their colour. Display only.
namespace graphicsMod::farView::chainFlow {

/// The values of the settings in their units
struct Params
{
    /// Opacity of the lights on a road with the full light ("far_view_workshop_chain_percent" and
    /// "far_view_workshop_chain_pulse_percent"), 0 no flow
    float opacity;
    float period;  ///< "far_view_workshop_chain_period_s": seconds from one light to the next
    float speedPx; ///< "far_view_workshop_chain_speed_px": pixels of the interface per second the lights glide at
};
Params getParams();

/// The colour of the lights on a way to the middle of the chain (a supply), else on one away from it
uiTokens::Rgba getColor(bool isSupply);

/// Where the lights on a way of the length are at the time in seconds, from its start: they glide at the speed one
/// spacing apart, phase seconds later than those of a way starting at 0, the first of them at the start of the way when
/// the time is the phase
std::vector<float> getLightPositions(float length, float speed, float spacing, float phase, double seconds);
/// The opacity of a light at a position on a way of the length: it fades in over fade after the start and out over fade
/// before the end, so it never pops up at a building
float getFade(float position, float length, float fade);

/// The opacity of the lights at the nodes of a way from the light of the road of each of its pieces: between two nodes
/// it runs evenly, so it is nowhere above the light of the road there and fades out towards a piece without light
std::vector<float> getNodeOpacities(const std::vector<float>& lights);

/// The lights over the map of the far view, in the matrices of the objects, placed from the flags drawn
/// (goods::Threads::placeWay) along the light of the roads with its bends rounded: one every period seconds on each
/// way, those away from the middle of the chain half a period after those to it
void draw(const frame::FrameContext& context, const goods::Threads& threads);

} // namespace graphicsMod::farView::chainFlow
