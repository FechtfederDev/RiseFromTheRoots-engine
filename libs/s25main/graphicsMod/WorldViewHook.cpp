// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WorldViewHook.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "graphicsMod/OverlayFont.h"
#include "graphicsMod/ViewVisibility.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include <algorithm>

namespace graphicsMod::worldViewHook {

namespace {
    /// The lines of the atlas of the overlay font leave room above and below the glyphs: the lines of a name and its
    /// productivity or soldiers stand closer, at this part of the height of a line
    constexpr double OVERLAY_LINE_SPACING = 0.78;
} // namespace

DrawScope::DrawScope(GameWorldView& view)
    : view_(view), profileWorld_(frameProfile::World), profile_(std::in_place, frameProfile::LookBegin), look_(view)
{
    profile_.reset();
}

DrawScope::~DrawScope()
{
    profile_.reset();
}

bool DrawScope::isZoomAdvancing() const
{
    return !worldLook::isMaskPass();
}

void DrawScope::beginTerrain()
{
    objectHook::observeShips(view_.getViewer(), view_.getFirstPt(), view_.getLastPt());
}

bool DrawScope::beginObjects()
{
    RTTR_Assert(!profile_); // once per frame, before endObjects
    profile_.emplace(frameProfile::Objects);
    return objectHook::beginObjects(view_);
}

void DrawScope::endObjects()
{
    RTTR_Assert(profile_); // after beginObjects
    objectHook::endObjects();
    profile_.reset();
    profile_.emplace(frameProfile::Look);
    look_.finish();
    profile_.emplace(frameProfile::Gui);
}

Visibility DrawScope::getVisibility(const MapPoint pt) const
{
    return viewVisibility::get(view_.getViewer(), pt);
}

OverlayScope::OverlayScope(const GameWorldView& view)
{
    const float zoom = view.getEffectiveZoomFactor();
    const Extent size = view.getSize();
    const PointF shift((size.x - size.x / zoom) / 2.f, (size.y - size.y / zoom) / 2.f);
    overlayFont::setWorldZoom(zoom, shift.x, shift.y);
}

OverlayScope::~OverlayScope()
{
    overlayFont::setWorldZoom(1.0);
}

void drawOverlayText(const DrawPoint& pos, const std::string& text, const unsigned color)
{
    if(!overlayFont::draw(pos, text, FontStyle::CENTER | FontStyle::VCENTER, color))
        SmallFont->draw(pos, text, FontStyle::CENTER | FontStyle::VCENTER, color);
}

unsigned getOverlayLineHeight()
{
    const unsigned height = overlayFont::lineHeight();
    if(!height)
        return SmallFont->getHeight();
    return std::max(1u, static_cast<unsigned>(height * OVERLAY_LINE_SPACING));
}

namespace {
    float getStoneAltitude(const GameWorldBase& world, const MapPoint pt, const BorderStonePos bPos)
    {
        const float altitude = static_cast<float>(world.getNode(pt).altitude);
        if(bPos == BorderStonePos::OnPoint)
            return altitude;
        return (altitude + world.getNode(world.getNeighbour(pt, toDirection(bPos))).altitude) / 2.f;
    }
} // namespace

StoneScope::StoneScope(const GameWorldBase& world, const MapPoint pt, const DrawPoint& foot, const BorderStonePos bPos)
    : scope_(world, pt, foot, getStoneAltitude(world, pt, bPos))
{}

} // namespace graphicsMod::worldViewHook
