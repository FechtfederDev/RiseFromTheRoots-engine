// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/Nation.h"
#include <array>
#include <optional>

class glArchivItem_Bitmap;

/// The sails of a mill turning while the miller works, drawn smoothly from HD in-between images (graphics mod). The
/// original shows one of eight images per quarter turn of the sails for each step of the work animation of the miller.
/// With the setting "mill_sails_smooth" above 0 the sails follow the time of the work instead and show the in-between
/// images an HD package gives as variants of these images, as fast as in the original or slower. Variant j of n of an
/// image shows the sails turned by j / n of the way from one image to the next, wrapped into -1/2 .. 1/2 (the variants
/// above n / 2 turn back towards the previous image), so the in-between images stay within the area of their image.
/// Display only; without the setting, without HD or without in-between images the sails are drawn as in the original.
namespace graphicsMod::millSails {

/// Steps of the work animation of the miller (nofMiller::drawWorking)
constexpr unsigned WORK_STEPS = 120;
/// Images of the turning sails, a quarter turn
constexpr unsigned NUM_SAIL_FRAMES = 8;
/// Highest stage of the setting
constexpr unsigned MAX_STAGE = 3;

/// Stage of the setting, 0: as the original
unsigned getStage();

/// Position of the sails: the image of the turn (0 .. NUM_SAIL_FRAMES - 1) and how far they are on the way to the next
/// image (0 .. < 1)
struct SailPosition
{
    unsigned frame;
    float fraction;
};

/// Position of the sails at the step of the work animation (fractional, 0 .. WORK_STEPS) for a stage 1 .. MAX_STAGE:
/// stage 1 turns as fast as the original, the higher stages slower. Before and after the steps in which the original
/// turns them, the sails stand at the image of the sails standing still, and they start from and stop at it without a
/// jump.
SailPosition getPosition(float workStep, unsigned stage);

/// The images of the turning sails of the mills of one nation (nofMiller::drawWorking)
struct SailImages
{
    /// One of the images: the sails at a frame of the quarter turn or their shadow
    struct Image
    {
        unsigned frame;
        bool isShadow;
    };

    /// The image of the sails at each frame, nullptr if missing
    std::array<glArchivItem_Bitmap*, NUM_SAIL_FRAMES> sails{};
    /// Its shadow
    std::array<glArchivItem_Bitmap*, NUM_SAIL_FRAMES> shadows{};

    /// Those of a nation whose building graphics are loaded (the nation of a player of the running game)
    static SailImages of(Nation nation);
    /// The image bmp is, nullopt if it is none of these
    std::optional<Image> find(const glArchivItem_Bitmap& bmp) const;
    /// The image, nullptr if missing
    glArchivItem_Bitmap* get(const Image& image) const;
};

/// The sails of the mill of a working miller drawn at the step workStep of its work animation: while the miller is
/// drawn, the object hook gives it each sprite drawn (spriteHook::ReplaceScope), and it draws the images of the turning
/// sails of its mill and their shadows at the position of that step instead. Only the given images are looked at:
/// those of the other nations may not be loaded.
class Sails
{
public:
    Sails(const SailImages& images, float workStep);

    /// Draws the image of the sails at the step instead of bmp at origin in color; false if bmp is none of the images
    /// or is drawn as in the original
    bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color);

private:
    SailImages images_;
    float workStep_;
    /// The replacing image is being drawn (it is not replaced again)
    bool isDrawing_ = false;
};

} // namespace graphicsMod::millSails
