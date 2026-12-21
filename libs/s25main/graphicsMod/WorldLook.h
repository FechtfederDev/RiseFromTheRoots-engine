// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/UnwindCheck.h"
#include "graphicsMod/terrain/HdGround.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class GameWorldView;
class GameWorldViewer;

namespace graphicsMod::objectShadow {
class Pass;
}

/// New look of the game world: after drawing the world, a chain of GLSL shaders from a look package (--look <dir>,
/// graphicsMod::PostChainDesc) processes it on the GPU and writes the result back. Overlays of the world view
/// (names, build marks, mouse) and the user interface are drawn afterwards, unchanged.
///
/// Display only: nothing in game state, savegames, replays or network changes. An own key (look_key of the graphics
/// mod, independent of the key for HD graphics) switches instantly between new and original look. Without a package,
/// when switched off or when the OpenGL driver lacks something (framebuffer objects, GLSL version), the world is drawn
/// directly as before.
namespace graphicsMod::worldLook {

/// Load the package <dir>/look.json (shaders are compiled on first use). Returns false on errors.
bool load(const std::string& dir);
/// Drop the package and its GL resources (needs the GL context if it was used)
void unload();
/// True if a package is loaded
bool isLoaded();
/// Shaders of the world (water, terrain, coast, lava; each with its own switch) also without a package: the world
/// pass then only draws them, without passes. Off by default, so without package nothing changes (settings key
/// "shaders", command line --shaders). A package loaded later takes precedence.
void setShadersWithoutPackage(bool enabled);
bool isShadersWithoutPackage();
/// The look and the shaders of the world are available only while this function returns true (nullptr: always)
void setNeeded(bool (*isThere)());
/// True if the look can be shown: a package is loaded or the shaders are switched on without one, and what it needs is
/// there (setNeeded)
bool isAvailable();
/// Main switch: true if the look is available and switched on
bool isShown();
void setShown(bool shown);
/// While held back the look is not shown, its switch keeps its value and goes on to take changes
void setHeldBack(bool heldBack);
/// Switch the look on or off (sets the shaders up when switched on, needs the GL context). Returns false (and does
/// nothing) if the look is not available
bool toggle();
/// Switch of the passes of the package (color and light), default on. Off: while the look is shown, the world is drawn
/// without the passes, the water and terrain shaders stay (they follow isShown, see appliesToWorld). Display only, for
/// comparing single features in game (graphicsMod::modKeys, feature "look_net").
void setPassesEnabled(bool enabled);
bool arePassesEnabled();
/// Mood of the light (setting look_mood): 0 the package itself, n > 0 the package in its sub folder mood<n> (same
/// format, e.g. the light net trained on another target). Moods are found when the package is loaded (mood1, mood2,
/// ... as long as the folder has a look.json). A mood the package lacks falls back to the highest one it has (0
/// without moods). MOOD_GRASS_CLOSER is no sub folder: see there. The shaders of the new mood are set up on first use
/// (needs the GL context). Display only.
void setMood(unsigned mood);
/// Mood of the package with the original light (the colour world Original)
constexpr unsigned MOOD_ORIGINAL = 2;
/// Setting look_mood that shows the mood MOOD_ORIGINAL with the HD ground of the grass of the greenland moved towards
/// the colors of the original textures (getGroundColorMatch)
constexpr unsigned MOOD_GRASS_CLOSER = 4;
/// Highest mood of the setting look_mood
constexpr unsigned MAX_MOOD = MOOD_GRASS_CLOSER;
/// Mood shown (after the fall back; MOOD_GRASS_CLOSER while it shows MOOD_ORIGINAL for it) and the number of moods of
/// the package (without 0)
unsigned getMood();
unsigned getNumMoods();
/// How far the HD ground of the terrain with this name (in the game data) moves its mean color towards that of its
/// original texture by the mood wanted (hdGround::getTint): for the grass of the greenland with MOOD_GRASS_CLOSER the
/// switch "look_grass_match" in percent of the whole way, else 0
float getGroundColorMatch(const std::string& terrain);
/// Terrain whose grass the grounds of a hdGround::GrassMix show: the meadow of the greenland
constexpr const char* MIXED_GRASS_TERRAIN = "gl_meadow1";
/// What the ground of the terrain with this name (in the game data) shows with the grass of MIXED_GRASS_TERRAIN: the
/// steppe and the savannah of the greenland show it on sand, the flower meadow with flowers, any other terrain is a
/// ground of its own. The color match of such a ground takes the tint of that terrain and moves only its grass
hdGround::GrassMix getGrassMix(const std::string& terrain);

/// State for status displays
struct Info
{
    /// Name of the package, empty for the shaders without package
    std::string name;
    /// A package is loaded (false: only the shaders of the world, see setShadersWithoutPackage)
    bool package = false;
    unsigned numPasses = 0;
    bool needsMask = false;
    /// Selected variant of the package (landscape)
    std::string variant;
    /// The look could not be set up with this driver (the world is drawn as before), see error
    bool failed = false;
    std::string error;
    /// GPU time of the shaders in an earlier frame, negative if unknown
    double gpuMs = -1;
    /// Video memory of the buffers in MB
    double textureMB = 0;
    /// Mood shown (setMood) and number of moods of the package
    unsigned mood = 0;
    unsigned numMoods = 0;
};
Info getInfo();
/// The pass of the shadows the objects cast on each other, drawn by finish() (its statistics for the control channel)
const objectShadow::Pass& getObjectShadow();

/// The mask of the last frame drawn with the look (control channel, diagnosis): rows bottom-up as glReadPixels, RGBA.
/// False without mask.
bool readMask(std::vector<uint8_t>& rgba, unsigned& width, unsigned& height);

/// Brackets the drawing of the game world in GameWorldView::Draw: while the look is shown, finish() applies the
/// shaders to what was drawn since construction (the mask, if the look needs it, is drawn in the constructor).
/// Inactive in the mask pass of the capture mode, while suppressed and when drawn recursively. While it exists, the
/// viewer of the view is the viewer of the frame context (graphicsMod::frame::World::viewer). Left by an exception, it
/// applies nothing (UnwindCheck).
class DrawScope
{
public:
    explicit DrawScope(GameWorldView& view);
    ~DrawScope();
    DrawScope(const DrawScope&) = delete;
    DrawScope& operator=(const DrawScope&) = delete;

    /// Apply the look now (everything drawn afterwards is not affected). Called automatically at the end. With a
    /// mask it first draws the mask pass of the image just drawn (objects from the object list of the image).
    void finish();

private:
    /// The mask pass the image asked for (drawn in finish)
    struct Mask
    {
        bool wallLight, gbuffer, objectShadow, waterReflection;
        float screenPerWorld;
        /// Share of the far view (frame::FrameContext::farViewShare): that share of the pixels of the mask is neutral
        /// ground; at 1 the objects of the world are not drawn again
        float farShare;
        /// The neutral ground keeps the layers of the terrain (water, lava, ways): drawGroundMask
        bool groundLayers;
        unsigned width, height;
        /// Matrices of the frame before GameWorldView::Draw changes them (the mask pass draws the world again)
        std::array<float, 16> projection, modelview;
    };
    void drawMask(const Mask& mask);
    /// Draws the ground of the world without its objects into the mask bound now, below full share of the far view
    /// into its share of the pixels only
    void drawGroundMask(const Mask& mask);
    /// Ends the scope without applying the look
    void abandon();

    GameWorldView& view_;
    bool active_;
    const GameWorldViewer* prevViewer_;
    /// View of the frame context before this scope (graphicsMod::frame::World): restored by the destructor
    float prevZoom_, prevScreenArea_, prevScreenPerView_;
    std::optional<Mask> mask_;
    /// The mask pass left the share of the far view for the neutral ground with the layers of the terrain (finish)
    std::optional<Mask> ditheredGround_;
    UnwindCheck unwind_;
};

/// True if what is drawn of the world now gets the new look: the look is shown, not suppressed and this is not a
/// mask pass. For parts of the look drawn with the world itself (e.g. the water surface), also when its shaders
/// are not available.
bool appliesToWorld();

/// True while the look draws the world a second time for its mask (GameWorldView must not advance its zoom then)
bool isMaskPass();

/// True while the look draws the image of the world, before its mask pass in the same frame (the mask pass may take
/// what the image prepared for the same view, e.g. the sorted roads)
bool isImageBeforeMaskPass();

/// What a mask pass draws of the world
enum class MaskContent
{
    World,     ///< the ground and the objects on it
    GroundOnly ///< the ground only: terrain and ways
};

/// While an instance exists, the mask is drawn (captureMask::begin .. end, the mask pass of the look and the masks of
/// the capture mode): nothing drawn gets the new look (graphicsMod::frame::FrameContext::maskActive)
class MaskScope
{
public:
    explicit MaskScope(std::vector<unsigned> playerColors, MaskContent content = MaskContent::World);
    ~MaskScope();
    MaskScope(const MaskScope&) = delete;
    MaskScope& operator=(const MaskScope&) = delete;
};

/// While an instance exists, the world is drawn without the look (e.g. raw images of the capture mode)
class Suppress
{
public:
    Suppress();
    ~Suppress();
    Suppress(const Suppress&) = delete;
    Suppress& operator=(const Suppress&) = delete;
};

} // namespace graphicsMod::worldLook
