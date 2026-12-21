// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <glad/glad.h>
#include <cstdint>
#include <vector>

enum class GO_Type : uint16_t;
enum class FoW_Type : uint8_t;
enum class TerrainKind : uint8_t;

/// Mask pass of the capture mode: the world is drawn a second time with flat ids instead of colors.
/// Red = layer (see Layer), green = player (index + 1) on player color pixels, blue = 255 on shadow pixels.
/// Outside of the mask pass all functions draw exactly as before.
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
    Nature = 9, ///< granite, fields, static and environment objects
    Border = 10,
    Other = 11 ///< fire, signs, skeletons, catapult stones, charburner piles, ...
};
/// Green value of player color pixels whose color belongs to no player
constexpr uint8_t UNKNOWN_PLAYER = 255;

bool isActive();
/// Starts the mask pass. playerColors[i] is the color of player i.
void begin(std::vector<unsigned> playerColors);
/// Ends the mask pass and restores the default GL state of the video driver
void end();

Layer layerOf(GO_Type got);
Layer layerOf(FoW_Type type);
Layer layerOf(TerrainKind kind);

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

/// Opaque surface (terrain, terrain edges, roads): replaces glDrawArrays
void drawSurface(GLenum mode, GLint first, GLsizei count);
/// Sprite of numQuads quads from the current vertex arrays. The first quad is the body, whose semi-transparent
/// pixels are its shadow; a second quad is the player color layer (numQuads == 8). Replaces glDrawArrays.
void drawSprite(GLsizei numQuads, unsigned playerColor = 0);
/// Sprite that is entirely a shadow. Replaces glDrawArrays.
void drawShadow(GLenum mode, GLint first, GLsizei count);

} // namespace captureMask
