// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/wind/TreePace.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "hd/HdAssets.h"
#include "network/GameClient.h"
#include "ogl/glSmartBitmap.h"
#include "s25util/colors.h"
#include <cmath>

namespace graphicsMod::treePace {

namespace {
    /// Pace of the sway as noTree::Draw gives it: a sway takes (7 - x % 2) / (3 + y % 3) units of the global
    /// animations, the offset of a tree is x * y * 10 * type frames
    constexpr unsigned PACE_NUMERATOR_BASE = 7;
    constexpr unsigned PACE_DENOMINATOR_BASE = 3;
    constexpr unsigned PACE_DENOMINATOR_SPREAD = 3;
    constexpr unsigned OFFSET_FACTOR = 10;
    /// Percent drawn of a sprite (the whole of it)
    constexpr unsigned WHOLE_PERCENT = 100;
    constexpr unsigned MAX_ALPHA = 0xFF;

    /// Node of the tree being drawn (TreeScope)
    std::optional<MapPoint> currentNode;
    /// Share of the frame of a blend drawn now (getDrawnShare)
    std::optional<float> drawnShare;
    /// Its share in the crossfade (getDrawnFadeShare)
    std::optional<float> drawnFadeShare;

    /// Frame of the sway of a grown tree that bmp is
    struct Frame
    {
        unsigned type;
        unsigned frame;
    };
    std::optional<Frame> findFrame(const glSmartBitmap& bmp)
    {
        for(unsigned type = 0; type < LOADER.tree_cache.size(); type++)
        {
            for(unsigned frame = 0; frame < NUM_FRAMES; frame++)
            {
                if(&LOADER.tree_cache[type][frame] == &bmp)
                    return Frame{type, frame};
            }
        }
        return std::nullopt;
    }

    void drawWhole(glSmartBitmap& bmp, const DrawPoint& drawPt, const unsigned color, const unsigned playerColor)
    {
        bmp.drawPercent(drawPt, WHOLE_PERCENT, color, playerColor);
    }
} // namespace

bool isOn()
{
    return reg::value(reg::Key::tree_smooth) != 0 && hdAssets::isActive();
}

unsigned getStep(const unsigned nodeX, const unsigned nodeY, const unsigned type)
{
    const auto numerator = static_cast<unsigned char>(PACE_NUMERATOR_BASE - (nodeX % 2));
    const auto denominator = static_cast<unsigned char>(PACE_DENOMINATOR_BASE + (nodeY % PACE_DENOMINATOR_SPREAD));
    // The offset in whole frames as in the original: the frame of the step is the frame the original shows
    const unsigned offsetFrames = (nodeX * nodeY * OFFSET_FACTOR * type) % NUM_FRAMES;
    return GAMECLIENT.getGlobalAnimation(NUM_STEPS, numerator, denominator, offsetFrames * STEPS_PER_FRAME);
}

unsigned getInBetween(const unsigned step, const unsigned numInBetween)
{
    RTTR_Assert(step < NUM_STEPS && numInBetween >= 1);
    return (step % STEPS_PER_FRAME) * numInBetween / STEPS_PER_FRAME;
}

Blend getBlend(const unsigned step)
{
    RTTR_Assert(step < NUM_STEPS);
    const unsigned frame = step / STEPS_PER_FRAME;
    const unsigned next = (frame + 1) % NUM_FRAMES;
    const float share = static_cast<float>(step % STEPS_PER_FRAME) / static_cast<float>(STEPS_PER_FRAME);
    if(share < 0.5f)
        return Blend{frame, next, share};
    return Blend{next, frame, 1.f - share};
}

float getFadeShare(const Blend& blend, const unsigned frame)
{
    if(frame == blend.below)
        return 1.f - blend.aboveShare;
    return frame == blend.above ? blend.aboveShare : 0.f;
}

TreeScope::TreeScope(const MapPoint pt) : prevNode_(currentNode)
{
    currentNode = pt;
}

TreeScope::~TreeScope()
{
    currentNode = prevNode_;
}

bool draw(glSmartBitmap& bmp, const DrawPoint& drawPt, const unsigned color, const unsigned playerColor)
{
    // A tree growing in fades its frame 0 in with another color
    if(!currentNode || color != COLOR_WHITE || !isOn())
        return false;
    const std::optional<Frame> drawn = findFrame(bmp);
    if(!drawn || !hdAssets::getTexture(bmp))
        return false;
    const unsigned step = getStep(currentNode->x, currentNode->y, drawn->type);
    if(step / STEPS_PER_FRAME != drawn->frame)
        return false;
    if(const unsigned numInBetween = hdAssets::getNumInBetween(bmp); numInBetween > 1)
    {
        const hdAssets::InBetweenScope inBetween(getInBetween(step, numInBetween));
        drawWhole(bmp, drawPt, color, playerColor);
        return true;
    }
    const Blend blend = getBlend(step);
    glSmartBitmap& below = LOADER.tree_cache[drawn->type][blend.below];
    glSmartBitmap& above = LOADER.tree_cache[drawn->type][blend.above];
    // Without an HD image of the other frame the blend would show the original in it
    if(!hdAssets::getTexture(below) || !hdAssets::getTexture(above))
        return false;
    drawnShare = 1.f;
    drawnFadeShare = getFadeShare(blend, blend.below);
    drawWhole(below, drawPt, color, playerColor);
    const auto alpha = static_cast<unsigned>(std::lround(blend.aboveShare * static_cast<float>(MAX_ALPHA)));
    if(alpha > 0)
    {
        drawnShare = static_cast<float>(alpha) / static_cast<float>(MAX_ALPHA);
        drawnFadeShare = getFadeShare(blend, blend.above);
        drawWhole(above, drawPt, setAlpha(color, alpha), playerColor);
    }
    drawnShare.reset();
    drawnFadeShare.reset();
    return true;
}

std::optional<float> getDrawnShare()
{
    return drawnShare;
}

std::optional<float> getDrawnFadeShare()
{
    return drawnFadeShare;
}

bool showsOriginalShadow(const float share)
{
    RTTR_Assert(share > 0.f && share <= 1.f);
    return share >= 1.f;
}

} // namespace graphicsMod::treePace
