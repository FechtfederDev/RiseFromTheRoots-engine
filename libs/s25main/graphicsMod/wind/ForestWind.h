// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <array>
#include <optional>
#include <vector>

/// Gusts running through the forests (graphics mod): a wide field of gusts moves over the map with the wind
/// of the frame (frame::WIND_DIRECTION); the crowns of the trees lean with the wind while a gust passes, swing
/// back a little after it, and the leaves show their lighter underside in it. The trunks stay where they are: the
/// lower share of the sprite (wind_forest_trunk_percent) is rigid, the crown above it is cut into strips across and
/// each strip moves the more the higher it is (the move grows with the square of the height above the trunk, so the
/// crown bends out of the trunk without a kink, and its top moves by the height of the crown times the lean).
///
/// The field is a pure function of the position of the node on the ground plane (x, y * frame::GROUND_Y_SCALE) and the
/// time, a sum of three travelling waves whose wave numbers fit the map a whole number of times, so the gusts run on
/// over the border of the map without a seam, and no tree has a phase of its own: one sees a wave go through the
/// forest. Time of the wind (frame::getWindSeconds: real time, with reproducible frames the time of the game).
///
/// The gusts come now and then, not all the time: in the time between them the forests are calm (no lean, no
/// brightening). Time is cut into slots as long as the gap set (wind_forest_gust_gap_s); in each slot one front of
/// gusts starts at a random time in its middle half, runs GUST_DURATION_S and fades in and out smoothly (GUST_FADE_S).
/// The fronts follow each other between half and one and a half times the gap. The luck comes from the time and a seed
/// of its own (never from the game: no state of the game, no random numbers of the game). Gap 0: the gusts blow all
/// the time.
///
/// Display only: the sprites of the trees keep their texture, only the corners of the quads of the body move (the mask
/// pass, shadows and the object list keep the sprite as the original draws it). Only with HD graphics shown: without
/// them, or with the setting "wind_forest" off, nothing changes.
namespace graphicsMod::forestWind {

/// The values of the settings in their units
struct Params
{
    /// Largest lean of the crown against the vertical (degrees)
    float tiltDeg = 2.f;
    /// Speed of the gusts over the ground (nodes per second)
    float speedNodesPerSec = 7.f;
    /// Width of a gust across its way (nodes); the gusts follow each other at twice this distance
    float widthNodes = 26.f;
    /// Share of the lean the crown swings back beyond upright after the gust (0 .. 1)
    float recoil = 0.24f;
    /// Brightening of the leaves in the middle of a gust (0 .. 1: share of their colour added at the top)
    float brighten = 0.02f;
    /// Mean time between two fronts of gusts (seconds); 0: the gusts never rest
    float gapSeconds = 45.f;
    /// Share of the height of the sprite from its foot that stays rigid (0 .. 1); the crown above it bends
    float trunkShare = 0.65f;
};
/// The settings now; unchanged defaults without register entries are the values above
Params getParams();
/// True if the setting is on
bool isOn();

/// Time the swing back lags behind the gust (seconds)
constexpr double RECOIL_LAG_S = 0.8;
/// Strips the crown is cut into across (the trunk is one strip more)
constexpr unsigned NUM_CROWN_STRIPS = 4;
/// Largest rigid share of the sprite: some crown is left to bend
constexpr float MAX_TRUNK_SHARE = 0.8f;
/// Time a front of gusts lasts including the fading in and out, and the time of each fade (seconds)
constexpr double GUST_DURATION_S = 24.;
constexpr double GUST_FADE_S = 6.;
/// Strength of the fronts at a time (0 .. 1: calm .. full gusts); pure function of the time, the gap and the seed
float getEnvelope(double seconds, float gapSeconds, unsigned seed);
/// The seed of this run: fixed with reproducible frames, else from the clock at the first use
unsigned getSeed();

/// Tint of the added light (display colour: a little yellow, the underside of leaves)
constexpr std::array<GLubyte, 3> TINT = {255, 252, 210};

/// The position of a node on the ground plane in world pixels and the size of the map the same way
PointF getGroundPos(int nodeX, int nodeY);
PointF getGroundSize(unsigned width, unsigned height);

/// What a tree gets at a time: gust (0 .. 1, strength of the gust at the node) and lean (-recoil .. 1, the lean in
/// units of the largest lean, negative while it swings back)
struct Sway
{
    float gust = 0.f;
    float lean = 0.f;
};
/// The field of the gusts at one time: what is the same for all trees of an image
class Field
{
public:
    /// mapSize: period of the waves on the ground plane
    Field(const PointF& mapSize, double seconds, const Params& params);
    /// The field at a point of the ground plane
    Sway getSway(const PointF& groundPos) const;
    /// Between two fronts: no tree sways
    bool isCalm() const { return envelopeNow_ <= 0.f && envelopeBefore_ <= 0.f; }
    const Params& getParams() const { return params_; }

private:
    /// Waves the field is the sum of
    static constexpr unsigned NUM_WAVES = 3;
    /// The phase of a wave at a point of the ground plane: (x, y) * (kx, ky) + its phase at the origin
    struct Wave
    {
        float kx, ky, phaseNow, phaseBefore;
    };
    float getGust(const PointF& groundPos, float Wave::*phase) const;

    Params params_;
    std::array<Wave, NUM_WAVES> waves_;
    /// Strength of the fronts now and the lag of the swing back before
    float envelopeNow_, envelopeBefore_;
};

/// Where a height of the sprite lies in the crown: 0 at the trunk and below it, 1 at the top, linear between
/// (heightShare: height above the foot in units of the height of the sprite)
float getCrownShare(float heightShare, float trunkShare);
/// How far a height of the sprite moves in units of the move of its top: 0 on the trunk, rising with the square of
/// the crown share, so the crown leaves the trunk without a kink
float getBend(float heightShare, float trunkShare);

/// The sprite of the body as a strip of quads leaning to the side of the wind
struct Strips
{
    std::vector<GLfloat> vertices, texCoords;
    /// Empty if the sprite has a constant color
    std::vector<GLubyte> colors;
    /// The tint of the added light (alpha: that of the sprite); empty without brightening
    std::vector<GLubyte> lightColors;
    unsigned numVertices = 0;
};
/// Cuts the quad (4 vertices, upright rectangle as the sprite classes draw them) into the strip of the trunk and
/// NUM_CROWN_STRIPS strips of the crown and bends them by the lean (getBend); false if the quad is no upright rectangle
/// (nothing changes). The added light rises with the crown share up to the brightening at the top (none on the trunk)
/// and is as opaque as the sprite at each corner. direction: +1 right, -1 left.
bool makeStrips(const frame::SpriteArrays& in, const Sway& sway, const Params& params, float direction, Strips& out);

/// Start of the objects of an image of a map of this size: the wind its trees sway in (none without HD graphics or
/// switched off)
void beginImage(bool isHdShown, unsigned mapWidth, unsigned mapHeight);

/// While an instance exists, the quads of the bodies collected (spriteHook::collect) lean in the wind of the image
/// (beginImage) at the node. Set around trees by the object hook.
class TreeScope
{
public:
    TreeScope(int nodeX, int nodeY);
    ~TreeScope();
    TreeScope(const TreeScope&) = delete;
    TreeScope& operator=(const TreeScope&) = delete;

private:
    std::optional<Sway> prev_;
};
/// The sway of the tree being drawn (nullopt: outside a tree, no wind)
const std::optional<Sway>& currentSway();
/// Strips for the sprite of the tree being drawn if it sways in this gust: its quads and the quads of the added light
/// (empty lightColors: no brightening). false: draw the sprite as it is.
bool shear(const frame::SpriteArrays& in, GLsizei numVertices, Strips& out);

} // namespace graphicsMod::forestWind
