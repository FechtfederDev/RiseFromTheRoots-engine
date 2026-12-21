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
    float period;  ///< "far_view_workshop_chain_period_s": seconds from one light to the next, about (see Glide)
    float speedPx; ///< "far_view_workshop_chain_speed_px": pixels of the interface per second the lights glide at
};
Params getParams();

/// The colour of the lights on a way to the middle of the chain (a supply), else on one away from it
uiTokens::Rgba getColor(bool isSupply);

/// A light on a way: where it is from the start of the way and its share of the opacity
struct Light
{
    float position;
    float opacity;
};

/// How far the lights have glided, kept from frame to frame. Speed and spacing are set in pixels of the interface, so
/// in the world they change with the zoom. The way covered is summed up, so a new zoom only changes how fast the
/// lights glide on, and the spacing changes by halves and doubles: every second light fades in or out, the others
/// stay where they are on the road.
class Glide
{
public:
    /// A frame is drawn at the time in seconds with perPixel pixels of the world per pixel of the interface. The
    /// spacing starts as set: in the first frame, after a gap (the view was closed) and with other settings.
    void advance(const Params& params, float perPixel, double seconds);
    /// The lights on a way of the length in the order of their positions. Those of the deliveries lie between those of
    /// the supplies at every spacing.
    std::vector<Light> getLights(float length, bool isSupply) const;

private:
    double lastSeconds_ = 0.;
    /// The way covered at speedSince_, from which the lights glide at speed_
    double covered_ = 0., speedSince_ = 0., speed_ = 0.;
    /// The spacing at level 0, each level doubles it; the level moves to its target over some time
    double spacing_ = 0.;
    float level_ = 0.f;
    int targetLevel_ = 0;
    float speedPx_ = 0.f, period_ = 0.f;
};
/// The opacity of a light at a position on a way of the length: it fades in over fade after the start and out over fade
/// before the end, so it never pops up at a building
float getFade(float position, float length, float fade);

/// The opacity of the lights at the nodes of a way from the light of the road of each of its pieces: between two nodes
/// it runs evenly, so it is nowhere above the light of the road there and fades out towards a piece without light
std::vector<float> getNodeOpacities(const std::vector<float>& lights);

/// The lights over the map of the far view, in the matrices of the objects, placed from the flags drawn
/// (goods::Threads::placeWay) along the light of the roads with its bends rounded: about one every period seconds
/// on each way
void draw(const frame::FrameContext& context, const goods::Threads& threads, Glide& glide);

} // namespace graphicsMod::farView::chainFlow
