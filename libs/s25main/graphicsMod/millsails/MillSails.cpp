// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/millsails/MillSails.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "hd/HdAssets.h"
#include "ogl/glArchivItem_Bitmap.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace graphicsMod::millSails {
namespace {
    /// Images of the turning sails in the nation archives (nofMiller::drawWorking): FIRST_SAIL_IMAGE + SAIL_IMAGE_STEP
    /// * frame, each followed by its shadow. The last one is also that of the sails standing still.
    constexpr unsigned FIRST_SAIL_IMAGE = 250 + (5 * 42);
    constexpr unsigned SAIL_IMAGE_STEP = 5;
    /// The original turns the sails from this step of the work animation to LAST_TURNING_STEP (one image per step),
    /// starting with frame 0 and ending with the last one (standing still), 14 quarter turns in all
    constexpr float FIRST_TURNING_STEP = 4.f;
    constexpr float LAST_TURNING_STEP = 115.f;
    /// Quarter turns of the sails during the work per stage (whole turns, so they stop at the image they started from):
    /// as in the original, about 70 % and half its speed
    constexpr std::array<unsigned, MAX_STAGE + 1> QUARTER_TURNS = {0, 14, 10, 7};

    unsigned sailImage(const unsigned frame) { return FIRST_SAIL_IMAGE + (SAIL_IMAGE_STEP * frame); }
} // namespace

unsigned getStage()
{
    return static_cast<unsigned>(reg::value(reg::Key::mill_sails_smooth));
}

SailPosition getPosition(const float workStep, const unsigned stage)
{
    RTTR_Assert(stage >= 1 && stage <= MAX_STAGE);
    // The sails go from the image before frame 0 (that of the sails standing still) to the last frame of the last turn
    const auto lastImage = static_cast<float>((NUM_SAIL_FRAMES * QUARTER_TURNS[stage]) - 1);
    const float progress = (workStep - FIRST_TURNING_STEP) / (LAST_TURNING_STEP - FIRST_TURNING_STEP);
    const float image = std::clamp(-1.f + (progress * (lastImage + 1.f)), -1.f, lastImage);
    const float whole = std::floor(image);
    return SailPosition{.frame = math::wrapIndex(static_cast<int>(whole), NUM_SAIL_FRAMES), .fraction = image - whole};
}

SailImages SailImages::of(const Nation nation)
{
    SailImages result;
    for(unsigned frame = 0; frame < NUM_SAIL_FRAMES; frame++)
    {
        result.sails[frame] = LOADER.getNationImage(nation, sailImage(frame));
        result.shadows[frame] = LOADER.getNationImage(nation, sailImage(frame) + 1);
    }
    return result;
}

std::optional<SailImages::Image> SailImages::find(const glArchivItem_Bitmap& bmp) const
{
    for(unsigned frame = 0; frame < NUM_SAIL_FRAMES; frame++)
    {
        if(sails[frame] == &bmp)
            return Image{.frame = frame, .isShadow = false};
        if(shadows[frame] == &bmp)
            return Image{.frame = frame, .isShadow = true};
    }
    return std::nullopt;
}

glArchivItem_Bitmap* SailImages::get(const Image& image) const
{
    return (image.isShadow ? shadows : sails)[image.frame];
}

SailsScope::SailsScope(const SailImages& images, const float workStep)
    : images_(images), workStep_(workStep), scope_(*this)
{}

bool SailsScope::replace(const glArchivItem_Bitmap& bmp, const Position& origin, const unsigned color)
{
    if(isDrawing_)
        return false;
    const std::optional<SailImages::Image> drawn = images_.find(bmp);
    if(!drawn)
        return false;
    const unsigned stage = getStage();
    if(stage == 0 || !hdAssets::isActive() || !hdAssets::areVariantsShown())
        return false;
    const SailPosition pos = getPosition(workStep_, std::min(stage, MAX_STAGE));
    // Without in-between images the sails turn as in the original
    const glArchivItem_Bitmap* const current = images_.sails[pos.frame];
    const unsigned numInBetween = current ? hdAssets::getNumVariants(*current) : 0;
    if(numInBetween < 2)
        return false;
    // The nearest in-between image of the quarter turn, and the image it belongs to (the one it is nearest to)
    const auto inBetween =
      static_cast<int>(std::lround((static_cast<float>(pos.frame) + pos.fraction) * static_cast<float>(numInBetween)));
    const int nearest = (inBetween + static_cast<int>(numInBetween / 2)) / static_cast<int>(numInBetween);
    const unsigned frame = math::wrapIndex(nearest, NUM_SAIL_FRAMES);
    const unsigned variant = math::wrapIndex(inBetween - (nearest * static_cast<int>(numInBetween)), numInBetween);
    glArchivItem_Bitmap* const image = images_.get(SailImages::Image{.frame = frame, .isShadow = drawn->isShadow});
    if(!image)
        return false;
    isDrawing_ = true;
    {
        const hdAssets::VariantScope variantScope(variant);
        image->drawFull(origin, color);
    }
    isDrawing_ = false;
    return true;
}

} // namespace graphicsMod::millSails
