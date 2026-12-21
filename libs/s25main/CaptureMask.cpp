// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "FoWObject.h"
#include "gameTypes/GO_Type.h"
#include "gameData/TerrainDesc.h"
#include <algorithm>
#include <array>
#include <utility>

namespace captureMask {
namespace {
    bool active = false;
    Layer curLayer = Layer::Other;
    std::vector<unsigned> colors;

    /// Alpha of the shadow pixels of a glSmartBitmap is 0x40, the body is opaque
    constexpr GLfloat BODY_MIN_ALPHA = 0.5f;

    /// Output = constant color, alpha = texture alpha; only the channels in `mask` are written
    void setup(std::array<uint8_t, 3> rgb, std::array<GLboolean, 3> mask, GLfloat minAlpha)
    {
        const std::array<GLfloat, 4> color = {rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f, 1.f};
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_CONSTANT);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, color.data());
        glDisable(GL_BLEND);
        glAlphaFunc(GL_GREATER, minAlpha);
        glColorMask(mask[0], mask[1], mask[2], GL_FALSE);
    }

    uint8_t layerValue() { return static_cast<uint8_t>(curLayer); }

    uint8_t playerValue(unsigned color)
    {
        const auto it = std::find(colors.begin(), colors.end(), color);
        return it == colors.end() ? UNKNOWN_PLAYER : static_cast<uint8_t>(it - colors.begin() + 1);
    }

    void drawBody(GLenum mode, GLint first, GLsizei count)
    {
        // Semi-transparent pixels are the shadow: mark all, then the opaque body overwrites its pixels
        setup({0, 0, 255}, {GL_FALSE, GL_FALSE, GL_TRUE}, 0.f);
        glDrawArrays(mode, first, count);
        setup({layerValue(), 0, 0}, {GL_TRUE, GL_TRUE, GL_TRUE}, BODY_MIN_ALPHA);
        glDrawArrays(mode, first, count);
    }
} // namespace

bool isActive()
{
    return active;
}

void begin(std::vector<unsigned> playerColors)
{
    active = true;
    curLayer = Layer::Other;
    colors = std::move(playerColors);
}

void end()
{
    active = false;
    // Defaults as set by VideoDriverWrapper::Initialize and expected by TerrainRenderer (GL_COMBINE)
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
    const std::array<GLfloat, 4> black = {0.f, 0.f, 0.f, 0.f};
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, black.data());
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glAlphaFunc(GL_GREATER, 0.f);
    glEnable(GL_BLEND);
}

Layer layerOf(GO_Type got)
{
    switch(got)
    {
        case GO_Type::NobHq:
        case GO_Type::NobMilitary:
        case GO_Type::NobStorehouse:
        case GO_Type::NobUsual:
        case GO_Type::NobShipyard:
        case GO_Type::NobHarborbuilding:
        case GO_Type::NobTemple:
        case GO_Type::Buildingsite:
        case GO_Type::Shipbuildingsite:
        case GO_Type::Extension: return Layer::Building;
        case GO_Type::Flag: return Layer::Flag;
        case GO_Type::Tree: return Layer::Tree;
        case GO_Type::Granite:
        case GO_Type::Grainfield:
        case GO_Type::Grapefield:
        case GO_Type::Envobject:
        case GO_Type::Staticobject:
        case GO_Type::Disappearingmapenvobject: return Layer::Nature;
        case GO_Type::Animal:
        case GO_Type::Ship:
        case GO_Type::Fighting: return Layer::Figure;
        case GO_Type::Nothing:
        case GO_Type::Fire:
        case GO_Type::Sign:
        case GO_Type::Skeleton:
        case GO_Type::Roadsegment:
        case GO_Type::Ware:
        case GO_Type::Catapultstone:
        case GO_Type::Burnedwarehouse:
        case GO_Type::Charburnerpile:
        case GO_Type::Economymodehandler: return Layer::Other;
        default: return Layer::Figure; // all Nof* types
    }
}

Layer layerOf(FoW_Type type)
{
    switch(type)
    {
        case FoW_Type::Building:
        case FoW_Type::Buildingsite: return Layer::Building;
        case FoW_Type::Flag: return Layer::Flag;
        case FoW_Type::Tree: return Layer::Tree;
        case FoW_Type::Granite: return Layer::Nature;
        default: return Layer::Other;
    }
}

Layer layerOf(TerrainKind kind)
{
    switch(kind)
    {
        case TerrainKind::Water: return Layer::Water;
        case TerrainKind::Lava: return Layer::Lava;
        default: return Layer::Terrain;
    }
}

ScopedLayer::ScopedLayer(Layer layer) : prev_(curLayer)
{
    curLayer = layer;
}

ScopedLayer::~ScopedLayer()
{
    curLayer = prev_;
}

void drawSurface(GLenum mode, GLint first, GLsizei count)
{
    if(active)
        setup({layerValue(), 0, 0}, {GL_TRUE, GL_TRUE, GL_TRUE}, BODY_MIN_ALPHA);
    glDrawArrays(mode, first, count);
}

void drawSprite(GLsizei numQuads, unsigned playerColor)
{
    if(!active)
    {
        glDrawArrays(GL_QUADS, 0, numQuads);
        return;
    }
    drawBody(GL_QUADS, 0, 4);
    if(numQuads > 4)
    {
        setup({0, playerValue(playerColor), 0}, {GL_FALSE, GL_TRUE, GL_FALSE}, BODY_MIN_ALPHA);
        glDrawArrays(GL_QUADS, 4, numQuads - 4);
    }
}

void drawShadow(GLenum mode, GLint first, GLsizei count)
{
    if(active)
        setup({0, 0, 255}, {GL_FALSE, GL_FALSE, GL_TRUE}, 0.f);
    glDrawArrays(mode, first, count);
}

} // namespace captureMask
