// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/UnwindCheck.h"
#include <glad/glad.h>
#include <cstdint>
#include <vector>

enum class GO_Type : uint16_t;
class noBase;
enum class FoW_Type : uint8_t;
enum class TerrainKind : uint8_t;

/// Mask pass of the capture mode: the world is drawn a second time with flat ids instead of colors.
/// Red = layer (see Layer), green = player (index + 1) on player color pixels, blue = shadow strength: 255 on the
/// shadow pixels of the original graphics (black with alpha 0x40), alpha * 4 on the black pixels of HD textures.
/// Outside of the mask pass all functions draw exactly as before.
namespace graphicsMod::maskProgram {
struct Values;
}

namespace captureMask {

/// Layer ids in the red channel. External tools that read the masks depend on these values.
enum class Layer : uint8_t
{
    None = 0, ///< nothing drawn (outside the map)
    Terrain = 1,
    Water = 2,
    Lava = 3,
    Road = 4,
    Building = 5, ///< including building sites and ship building sites
    Flag = 6,     ///< including the wares lying at the flag
    Figure = 7,   ///< settlers, soldiers, animals, ships
    Tree = 8,
    Nature = 9, ///< granite, static and environment objects
    Border = 10,
    Other = 11, ///< fire, signs, skeletons, catapult stones, charburner piles, ...
    Field = 12  ///< grain and grape fields, also harvested ones (environment objects)
};
/// Green value of player color pixels whose color belongs to no player
constexpr uint8_t UNKNOWN_PLAYER = 255;

bool isActive();
/// Starts the mask pass. playerColors[i] is the color of player i.
void begin(std::vector<unsigned> playerColors);
/// Ends the mask pass and restores the default GL state of the video driver
void end();

Layer layerOf(GO_Type got);
/// Like layerOf(obj.getGOT()), but harvested fields (environment objects left by farmer and winegrower) are fields
Layer layerOf(const noBase& obj);
Layer layerOf(FoW_Type type);
Layer layerOf(TerrainKind kind);

/// Layer of what is drawn now (also outside of the mask pass, see ScopedLayer)
Layer getLayer();

/// Sets the layer for everything drawn in its scope
class ScopedLayer
{
public:
    explicit ScopedLayer(Layer layer);
    ~ScopedLayer();
    ScopedLayer(const ScopedLayer&) = delete;
    ScopedLayer& operator=(const ScopedLayer&) = delete;

private:
    Layer prev_;
};

/// The mask pass sets only the GL state that changes from draw to draw (texture environment, color, write mask,
/// alpha test, blending, its program). Code that changes any of it between two draws of the mask pass calls this; it
/// unbinds the program of the mask pass.
void forgetState();
/// Other code draws in the mask pass (text): sets the GL state the draws of the mask pass would have left with the
/// fixed function (no program bound). Outside of the mask pass it only tells the object list of the mask pass that
/// something other than a sprite is drawn (graphicsMod::objectList::addOtherDraw).
void restoreState();

/// Objects of the mask pass drawn from the object list (graphicsMod::objectHook): from beginBatch to endBatch the draws
/// of the sprites drawn in a ListedSprite are collected and then drawn in runs of the same state (kind, texture, write
/// mask), a run with one call instead of two or three draws with their changes of state per sprite. A draw moves only
/// past draws it cannot overlap where the order matters (graphicsMod::maskBatch): the mask is the same bit for bit.
/// Anything else drawn in the mask pass (forgetState, restoreState, a draw outside of a ListedSprite) draws the batch
/// first. False (nothing collected, the sprites draw one by one) without GLSL or buffer objects.
bool beginBatch();
void endBatch();
/// Draws what the batch has collected so far (before other code draws in the mask pass)
void flushBatch();
/// The sprite of the object list drawn now (graphicsMod::spriteHook::drawListed): in a batch its draws are collected
/// from these arrays (2 floats per vertex each) and this texture, which the sprite does not set in GL then
class ListedSprite
{
public:
    ListedSprite(unsigned texture, const float* vertices, const float* texCoords);
    ~ListedSprite();
    ListedSprite(const ListedSprite&) = delete;
    ListedSprite& operator=(const ListedSprite&) = delete;
    /// The draws are collected (else the sprite sets its arrays and texture and draws as before)
    bool isBatched() const { return batched_; }

private:
    bool batched_;
};

/// Opaque surface (terrain, terrain edges, roads): replaces glDrawArrays
void drawSurface(GLenum mode, GLint first, GLsizei count);

/// Most draws of one glMultiDrawArrays call made by multiDrawArrays
constexpr GLsizei MAX_MULTI_DRAWS = 128;
/// glMultiDrawArrays in calls of at most MAX_MULTI_DRAWS draws. A driver reserves the space of a call in its command
/// buffer from the number of draws; radeonsi on RDNA4 writes more per draw of a multi draw than it reserves (14 instead
/// of 10 dwords), so a call of several hundred draws can overflow the command buffer. Draws the same as one call.
void multiDrawArrays(GLenum mode, const GLint* firsts, const GLsizei* counts, GLsizei drawCount);

/// Consecutive surface draws with the same state (the runs of one terrain texture at one offset): replaces
/// glDrawArrays as drawSurface. Outside of the mask pass each run is drawn at once. In the mask pass the runs are
/// collected and drawn with one call (glMultiDrawArrays) and the state is set once: at small zoom the terrain has
/// thousands of runs per frame, each with the state of a draw of the mask pass. Left by an exception, the collected
/// runs are not drawn.
class SurfaceBatch
{
public:
    explicit SurfaceBatch(GLenum mode) : mode_(mode) {}
    ~SurfaceBatch()
    {
        if(!unwind_.isUnwinding())
            flush();
    }
    SurfaceBatch(const SurfaceBatch&) = delete;
    SurfaceBatch& operator=(const SurfaceBatch&) = delete;

    void add(GLint first, GLsizei count);
    /// Draws the collected runs. Call before anything changes the state of the draws (matrix, texture, layer).
    void flush();

private:
    GLenum mode_;
    std::vector<GLint> firsts_;
    std::vector<GLsizei> counts_;
    graphicsMod::UnwindCheck unwind_;
};
/// Sprite of numQuads quads from the current vertex arrays. The first quad is the body, whose semi-transparent
/// pixels are its shadow; a second quad is the player color layer (numQuads == 8). Replaces glDrawArrays.
/// softEdges: the texture is an HD texture with soft alpha. Then only its black pixels are shadow (soft edges of the
/// body are not), with their alpha as strength. Needs GLSL, without it the sprite is drawn like an original.
void drawSprite(GLsizei numQuads, unsigned playerColor = 0, bool softEdges = false);
/// Sprite that is entirely a shadow. Replaces glDrawArrays. softEdges: HD texture whose alpha is the strength of the
/// shadow (graphicsMod::spriteHook), blue = alpha * 255 then. Needs GLSL, without it every shadow pixel is 255.
void drawShadow(GLenum mode, GLint first, GLsizei count, bool softEdges = false);

} // namespace captureMask
