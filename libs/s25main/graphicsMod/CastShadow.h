// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace graphicsMod::effectBatch {
class Cover;
} // namespace graphicsMod::effectBatch

/// Cast shadows of the objects in the world instead of the shadow bitmaps of the original (graphics mod).
///
/// The original draws a flat shadow bitmap (black, alpha 0x40) with every building, tree, figure and static object:
/// either baked into the sprite (glSmartBitmap with a shadow layer) or drawn on its own (BobType::BitmapShadow with
/// COLOR_SHADOW). While shown, these are left out. Instead every object casts a shadow made from its own silhouette
/// (the opaque pixels of the sprite or its HD texture): the rows above the foot of the sprite are sheared along the
/// direction of the sun of the original shadows, dark and sharp at the foot, lighter and softer towards the end.
///
/// The silhouettes of one frame are collected while the objects are drawn and rendered into a shadow buffer with the
/// maximum blend (overlapping shadows do not darken twice). After the objects the buffer is blurred (the far end is
/// softer) and multiplied once onto the pixels that are still ground: a snapshot of the frame taken after the terrain
/// and roads tells which pixels the objects left untouched. So shadows lie on ground and roads, on objects only with
/// getReceiveRamp. Flat objects on the ground (fields, see Receiver) are drawn into the snapshot as well and receive
/// shadows too.
///
/// Display only: no game state, nothing in the mask pass of the capture mode (the mask keeps the
/// shadows of the original), only while the world look is shown and the switch (setting "cast_shadow") is on. Without
/// it, everything is drawn as in the original.
///
/// The cast shadows of the world are a Renderer: its owner (the object hook of the adapter) marks the begin and the end
/// of the objects, hands it every sprite drawn and releases it with the GL context. The scopes below set how the
/// sprites drawn under them cast into it.
namespace graphicsMod::castShadow {

class Renderer;

namespace detail {
    struct State;

    /// Base of the scopes: the state of the cast shadows they set while they exist
    class Scope
    {
    protected:
        explicit Scope(Renderer& shadows);
        State& state() const { return state_; }

    private:
        State& state_;
    };
} // namespace detail

/// Setting "cast_shadow": 0 the shadow bitmaps of the original, 1 subtle, 2 standard, 3 strong (presets)
constexpr unsigned MAX_LEVEL = 3;
/// Fine settings "cast_shadow_strength", "cast_shadow_length", "cast_shadow_soft": 0 the value of the preset,
/// 1..MAX_FINE an own value (see getParams)
constexpr unsigned MAX_FINE = 4;

void setLevel(unsigned level);
unsigned getLevel();
void setStrength(unsigned value);
unsigned getStrength();
void setLength(unsigned value);
unsigned getLength();
void setSoftness(unsigned value);
unsigned getSoftness();

/// Effective parameters of the shadow
struct Params
{
    /// Darkness at the foot (share of the light taken away). Above 1 the shadow is black from the foot up to where its
    /// darkness falls below 1.
    float strength;
    /// Length relative to the shadows of the original
    float length;
    /// Share of the darkness lost towards the end of a tall shadow (0 even, 1 vanishes)
    float fade;
    /// Softness of the far end (0 sharp everywhere, 1 the full blur radius)
    float softness;
};
/// Parameters of a level with the fine values (0: that of the preset)
Params getParams(unsigned level, unsigned strength, unsigned length, unsigned softness);
/// Parameters in effect now
Params getParams();
/// Blur radius of the far end at full softness, in pixels of the original sprites
constexpr float BLUR_RADIUS = 7.f;

/// Lower edge of each column of the image of a body (Foot::Body, width x height texels, its origin in row originY): the
/// number of rows the row below the lowest texel of the column that belongs to the body (isBody(x, y), y from the
/// top) lies above the origin, NO_EDGE for a column without such a texel
constexpr int NO_EDGE = std::numeric_limits<int>::min();
std::vector<int> getLowerEdges(unsigned width, unsigned height, int originY,
                               const std::function<bool(unsigned x, unsigned y)>& isBody);

/// True if cast shadows are drawn now: switched on, the world look applies, not in the mask pass
bool isShown(const frame::FrameContext& context);

/// Where the sprites drawn under a Caster or an OwnShadowScope stand
enum class Foot
{
    /// On the foot given (sprites with a baked shadow on their own origin): trees, figures, wares, signs
    Origin,
    /// Buildings: on the lower edge of their body above that foot (the median over the columns of their bitmap, higher
    /// where a part ends higher). A deep building has its origin at the front edge of its yard, its wings stand further
    /// back; standing on the origin they would cast their shadow in front of their walls. Nothing below that line is
    /// shadowed in place (the gaps in the paving of the yard).
    Body,
    /// Ships (OwnShadowScope): the silhouette stands on its foot (as Origin). The sheared silhouette leaves the hull
    /// without a shadow at its waterline (the shear moves the low rows up, behind the hull), the ship floats. So the
    /// shadow bitmap of the original (or of the HD package) goes flat into the shadow buffer as well, its rows up to
    /// HULL_PAD_HEIGHT above the foot, fading upwards (getHullPad): a soft pad on the water and the sand beside the
    /// hull.
    Hull
};

/// Rows (sprite pixels) above the foot of a ship that keep the shadow bitmap of the original (Foot::Hull); its rows
/// above belong to the sails, which cast through the sheared silhouette
constexpr float HULL_PAD_HEIGHT = 16.f;
/// Darkness of the flat shadow of an object lying on the ground (HD entry "schatten_flach") relative to the darkness at
/// the foot (Params::strength), and its share of the soft shadow buffer (the rest from the sharp one): the sliver of
/// shadow beside a lying trunk is narrow: sharp and at full darkness it showed as black specks
constexpr float LYING_DARKNESS = 0.85f;
constexpr float LYING_SOFTNESS = 0.6f;
/// Darkness of the pad relative to the darkness at the foot (Params::strength)
constexpr float HULL_PAD_DARKNESS = 0.8f;
/// The shadow bitmaps have an alpha of at most 0x40: texels of the pad above this (soft edges of the HD shadows)
constexpr float HULL_PAD_MIN_ALPHA = 0x10 / 255.f;
/// Share of the shadow of the pad on the outermost pixels of an object next to the shadowed ground (soft edge of the
/// hull, partly ground)
constexpr float HULL_PAD_EDGE = 0.9f;
/// Blue channel of the silhouette of the nature of the map in the shadow buffer (EdgeScope): marks where the outermost
/// pixels of an object take the shadow as at the pad of a ship (HULL_PAD_EDGE), the sprites of rocks, dead trees and
/// lying trunks have a filtered edge next to their shadow
constexpr GLubyte EDGE_MARK = 255;
/// Share of the darkness of the pad at heightAboveFoot sprite pixels above the foot (1 at and below the foot, 0 from
/// HULL_PAD_HEIGHT on)
float getHullPad(float heightAboveFoot);

/// A share in [0, 1] as a byte of a color array, as std::lround(std::clamp(value, 0, 1) * 255) (rounding half away from
/// zero, NaN as 0) without the call into the library: the sum in double is exact for every float up to 255
inline GLubyte toByte(float value)
{
    const float clamped = value > 0.f ? (value < 1.f ? value : 1.f) : 0.f;
    return static_cast<GLubyte>(static_cast<int>(static_cast<double>(clamped * 255.f) + 0.5));
}

/// Objects whose whole drawing casts with one foot (set by the object hook of the adapter around signs, static objects,
/// building sites, ship yards, trees in the fog of war): while an instance exists and cast shadows are active, every
/// sprite drawn casts a shadow standing on foot (sprites with a baked shadow on their own origin), the shadow bitmaps
/// are left out (onSprite). Without cast shadows it does nothing.
class Caster : private detail::Scope
{
public:
    Caster(Renderer& shadows, const DrawPoint& foot, Foot stand = Foot::Origin);
    ~Caster();
    Caster(const Caster&) = delete;
    Caster& operator=(const Caster&) = delete;

private:
    bool prevOn_;
    DrawPoint prevFoot_;
    Foot prevStand_;
};

/// Objects that draw the shadow bitmaps of the original on their own (COLOR_SHADOW) next to some of their sprites
/// (figures, ships, the sails of a mill, pigs; set by the object hook of the adapter around them): while an instance
/// exists and cast shadows are active, a single bitmap (not of the sprite caches) casts a shadow standing on its own
/// foot if the object draws a shadow bitmap (or a bitmap with the colour COLOR_SHADOW) on that foot as well, before or
/// after it. Everything else it draws casts as without the scope. Bitmaps of the type of a shadow are left out. stand:
/// Foot::Origin, or Foot::Hull for ships. Without cast shadows it does nothing. Instances do not nest.
class OwnShadowScope : private detail::Scope
{
public:
    explicit OwnShadowScope(Renderer& shadows, Foot stand = Foot::Origin);
    ~OwnShadowScope();
    OwnShadowScope(const OwnShadowScope&) = delete;
    OwnShadowScope& operator=(const OwnShadowScope&) = delete;
};

/// Flat objects lying on the ground (grain and grape fields): while an instance exists and cast shadows are active,
/// every sprite drawn is also drawn into the snapshot of the ground (in the order of drawing, before the shadows are
/// put on), so the shadows of the objects around fall on it as on the terrain. It casts no shadow of its own (its
/// silhouette would darken itself) and its shadow bitmap of the original is left out. Without cast shadows it does
/// nothing.
class Receiver : private detail::Scope
{
public:
    explicit Receiver(Renderer& shadows);
    ~Receiver();
    Receiver(const Receiver&) = delete;
    Receiver& operator=(const Receiver&) = delete;

private:
    bool prevOn_;
};

/// What is drawn over the world as a help to the player (the building qualities): while an instance exists, the sprites
/// drawn neither cast nor take on shadows, as in the original. Without cast shadows it does nothing.
class Unshaded : private detail::Scope
{
public:
    explicit Unshaded(Renderer& shadows);
    ~Unshaded();
    Unshaded(const Unshaded&) = delete;
    Unshaded& operator=(const Unshaded&) = delete;

private:
    bool prevOn_;
};

/// One of two neighbouring frames of the sway of a tree drawn blended (set by the sprite hook of the adapter around
/// their sprites, treePace::getDrawnShare): while an instance exists and cast shadows are active, the sprites drawn put
/// their cover into the shadows (addCover, isBlending) and cast getBlendCast of the darkness. share: that of the frame
/// (1 the frame below, up to 1/2 the one above). Without it the faint frame coming in turned a pixel from the shaded
/// ground into an object out of the shadow at once and its silhouette cast at full darkness. Without cast shadows it
/// does nothing.
class BlendScope : private detail::Scope
{
public:
    BlendScope(Renderer& shadows, float share);
    ~BlendScope();
    BlendScope(const BlendScope&) = delete;
    BlendScope& operator=(const BlendScope&) = delete;

private:
    float prevShare_;
};

/// Share of the darkness a frame of a blend casts at its share of the blend (BlendScope): the frame coming in from 0 to
/// the whole at the middle of the blend, where the two frames swap, so the silhouettes of both make the shadow there
/// and it has no jump; the frame below casts the whole
float getBlendCast(float share);

/// Length of the shadow a frame of a blend (BlendScope) casts onto the objects (cast_shadow_receive) at its share of
/// the blend: getBlendCast of its length, as its darkness. The height buffer keeps the highest caster, it does not
/// blend: at full length the frame leaving and the one coming in would rise at once where the frames change, and the
/// shadow on a wall next to a swaying tree would jump with each frame of the sway.
float getBlendLength(float length, float share);

/// Setting "cast_shadow_rock_length": length of the shadow of a rock relative to that of other objects, in percent
/// (never shorter). The sheared silhouette of a low, wide rock lies mostly behind it, a longer one reaches the ground
/// to its right as the shadow of a tree does.
float getRockLength();

/// The rocks among the decoration of the map (map_?_z.lst, file 0xFFFF of a static object: the group of rocks 511, the
/// rocks 504 and 552-555): low and wide like granite, they cast as long as granite (RockScope) instead of as the low
/// decoration (DecoScope, its boost ends at DECO_TALL)
bool isDecoRock(unsigned file, unsigned id);

/// Rocks (granite and isDecoRock, set by the object hook of the adapter around it if getRockLength is above 1): while
/// an instance exists and cast shadows are active, the sprites drawn cast getRockLength times as long. Without cast
/// shadows it does nothing.
class RockScope : private detail::Scope
{
public:
    explicit RockScope(Renderer& shadows);
    ~RockScope();
    RockScope(const RockScope&) = delete;
    RockScope& operator=(const RockScope&) = delete;

private:
    float prevLength_;
};

/// The nature of the map (granite and the decoration, set by the object hook of the adapter around it): while an
/// instance exists, the silhouettes of the sprites drawn carry EDGE_MARK, so the filtered edge of a sprite next to the
/// ground takes their shadow. Without cast shadows it does nothing.
class EdgeScope : private detail::Scope
{
public:
    explicit EdgeScope(Renderer& shadows);
    ~EdgeScope();
    EdgeScope(const EdgeScope&) = delete;
    EdgeScope& operator=(const EdgeScope&) = delete;

private:
    bool prevOn_;
};

/// Setting "cast_shadow_deco_length": length of the shadow of the low decoration (stones, bones, tufts) relative to
/// that of other objects, in percent (100 to 400, 100 as before). The sheared silhouette of a flat stone is a sliver
/// behind it and the shadow bitmap of the original is left out under cast shadows: such a stone then casts next to no
/// shadow.
float getDecoLength();
/// Factor of the length of the shadow of a decoration sprite of this height (world pixels): getDecoLength for a flat
/// one, falling to 1 at DECO_TALL
float getDecoBoost(float height);

/// Decoration (Envobject, Staticobject, set by the object hook of the adapter around it if getDecoLength is above 1):
/// while an instance exists and cast shadows are active, the low sprites drawn cast getDecoBoost times as long. Without
/// cast shadows it does nothing.
class DecoScope : private detail::Scope
{
public:
    explicit DecoScope(Renderer& shadows);
    ~DecoScope();
    DecoScope(const DecoScope&) = delete;
    DecoScope& operator=(const DecoScope&) = delete;

private:
    bool prevOn_;
};

/// Settings "cast_shadow_building_length" and "cast_shadow_building_strength": length and darkness of the shadow of a
/// building (everything cast standing on its body, Foot::Body) relative to that of other objects, in percent. A house
/// is low and wide: at the length of a tree its sheared silhouette lies mostly behind it.
float getBuildingLength();
float getBuildingStrength();
/// Setting "cast_shadow_building_soft": blur radius of the far end of the shadow of a building in pixels of the world,
/// 0 that of other objects (BLUR_RADIUS times Params::softness). With a radius of their own the buildings cast into a
/// shadow buffer of their own, blurred apart from the others (the blur of one buffer has one radius).
float getBuildingBlurRadius();
/// Setting "cast_shadow_building_foot_soft_percent": share of the blurred shadow of a building at its foot, 0 to 1 (0:
/// sharp at the foot, blurred towards the far end; 1: blurred all along)
float getBuildingFootSoftness();
/// Setting "cast_shadow_object_soft": blur radius of the far end of the shadow of the other objects (trees, rocks,
/// decoration, flags, figures) in pixels of the world, 0 the one of the stage (BLUR_RADIUS times Params::softness)
float getObjectBlurRadius(const Params& params);
/// Setting "cast_shadow_object_foot_soft_percent": share of the blurred shadow of the other objects at their foot, 0
/// to 1 (0: sharp at the foot, blurred towards the far end; 1: blurred all along)
float getObjectFootSoftness();

/// Setting "cast_shadow_receive": the objects (buildings, trees, figures) take on the cast shadows of the others, not
/// only the ground. A point of an object at a height h above its foot lies in the shadow where its sun ray meets the
/// ground in the shadow of a caster that rises higher on that ray: a height buffer keeps per place the length of the
/// shadow of the highest silhouette ending there (as sheared into the shadow buffer). Its own silhouette lands there
/// with the length of the point itself and never shades it. The darkness is that of the ground where the ray lands; the
/// wall light takes the sunny side back by the same share. The value: height in world pixels over which the shadow
/// fades out at its upper edge on the object, 0 off (only the ground takes the shadows).
float getReceiveRamp();
/// Share of the shadow of other objects on a point (0..1): casterLength the length of the shadow of the highest
/// caster where the sun ray of the point lands, height its height above its foot (world pixels), lengthPerHeight the
/// length of its shadow per pixel of height, margin the spread of its own silhouette in the height buffer (length),
/// ramp as getReceiveRamp (above 0). As the receive shader computes it.
float getReceivedShare(float casterLength, float height, float lengthPerHeight, float margin, float ramp);

/// The image of a building at a node (noBaseBuilding::getBuildingImage, set by the object hook of the adapter around
/// the building): while an instance exists and cast shadows are active, the sprites of this bitmap cast as under a
/// Caster(foot, Foot::Body). Everything else the building draws (door, smoke, flags, animals) stays as it is, so the
/// building needs no Caster of its own around its image.
class BodyScope : private detail::Scope
{
public:
    BodyScope(Renderer& shadows, const glSmartBitmap& image, const DrawPoint& foot);
    ~BodyScope();
    BodyScope(const BodyScope&) = delete;
    BodyScope& operator=(const BodyScope&) = delete;

private:
    const glSmartBitmap* prevImage_;
    DrawPoint prevFoot_;
};

/// Foot (row of the world) a visible sprite on the facade of a building takes on the shadows of others from: its own
/// footY if it stands in front of the foot line lineY of the body of the building, else that line (FacadeScope)
float getFacadeFoot(float footY, float lineY);

/// The facade of a building at a node (set by the object hook of the adapter around the building and around a figure
/// standing on its node): while an instance exists and the objects take on the shadows of others, a sprite drawn whose
/// foot lies behind the foot line of the body of the building (the worker at work in its windows, the donkeys in their
/// stalls) takes them on as the wall of the building does: standing on that line, with the length of the shadow of
/// the building. Standing on its own foot, it would lie in the shadow its own building casts behind its walls. What
/// it casts stays as it is. Without cast shadows it does nothing.
class FacadeScope : private detail::Scope
{
public:
    FacadeScope(Renderer& shadows, const glSmartBitmap& image, const DrawPoint& foot);
    ~FacadeScope();
    FacadeScope(const FacadeScope&) = delete;
    FacadeScope& operator=(const FacadeScope&) = delete;

private:
    const glSmartBitmap* prevImage_;
    DrawPoint prevFoot_;
};

/// How spriteHook::draw goes on with a sprite
enum class SpriteUse
{
    /// Draw it as always
    Draw,
    /// Do not draw it (a shadow bitmap of the original, or only collected as a silhouette)
    Skip,
    /// Draw it without the shadow baked into its texture (alpha test, see BODY_MIN_ALPHA)
    DrawBody
};
/// Alpha of the pixels of a body: the shadow baked into a glSmartBitmap has alpha 0x40 (at most, in HD)
constexpr GLfloat BODY_MIN_ALPHA = 0x40 / 255.f + 0.02f;

/// Statistics of the last frame with cast shadows
struct Stats
{
    unsigned casters = 0;
    /// CPU time of drawing the shadows at the end of the objects. Collecting the sprites is not timed: a clock read
    /// per sprite costs about a microsecond where the clock source is the HPET (TSC unstable).
    double cpuMs = 0;
};

/// The cast shadows of the objects of the images of the world: the sprites collected between beginObjects and
/// endObjects and the GL objects of the passes for the current GL context. Its owner releases it with the GL context.
class Renderer
{
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// GameWorldView::Draw: after the terrain and the roads, before the objects (takes the snapshot of the ground)
    void beginObjects(const frame::FrameContext& context);
    /// GameWorldView::Draw: after the objects, before the world look is applied (draws the shadows of this frame)
    void endObjects();
    /// True between beginObjects and endObjects while shown: shadow bitmaps are left out and silhouettes collected
    bool isActive() const;

    /// Called by spriteHook::draw with the vertex arrays of the sprite set (first quad: the body, numVertices in all).
    /// shadow: the bitmap is a shadow of the original drawn on its own.
    SpriteUse onSprite(const frame::SpriteTexture& texture, GLsizei numVertices, bool shadow,
                       const frame::SpriteArrays* arrays = nullptr);
    /// The body of a tree leaning in the wind drawn now as given (DrawBody, minAlpha its alpha test): its soft edges
    /// take the shadow on the ground behind them in their share, as behind the effects. Without them an edge pixel that
    /// the alpha test lets through in one frame and not in the next would switch between the bright and the shaded
    /// ground.
    void addCover(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha);
    /// True while a BlendScope exists and cast shadows are active: the sprites drawn put their cover into the shadows
    bool isBlending() const;
    /// True while an EdgeScope exists
    bool isEdgeScopeActive() const;

    /// Texture of the shadow of other objects on the objects of this frame (red: darkness, green: share of the shadow,
    /// alpha: cover of the effects drawn over them, which keep out of it), in the size of the frame; 0 if there is none
    GLuint getReceivedTexture() const;
    /// Target for the effects of the objects (effectBatch::setCover) while the objects take on the shadows of others:
    /// their alpha into that of getReceivedTexture. nullptr if they do not.
    const effectBatch::Cover* getEffectCover() const;
    /// Statistics of the last frame with cast shadows (control channel)
    Stats getStats() const;

    /// Deletes the GL objects (only forgets them if their context is gone) and what was collected; the next image
    /// creates them again
    void release() noexcept;

private:
    friend class detail::Scope;
    std::unique_ptr<detail::State> state_;
};

} // namespace graphicsMod::castShadow
