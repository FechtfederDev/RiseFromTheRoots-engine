// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WaterFish.h"
#include "CaptureMask.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "helpers/MaxEnumValue.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/Direction.h"
#include "gameData/MapConsts.h"
#include "gameData/TerrainDesc.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::waterFish {

namespace {
    /// Texture unit of the copy of the water
    constexpr unsigned IMAGE_UNIT = 13;

    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint time = -1, imageOrigin = -1, imageSize = -1;
        /// Copy of the water drawn so far (the fish darken it, refracted)
        gl::Texture image;
        int imageWidth = 0, imageHeight = 0;
    };

    struct State
    {
        std::string error;
        /// This frame draws the fish (beginFrame), time of the frame
        bool frame = false;
        double seconds = 0.;
        std::vector<Fish> fish;
        unsigned numDrawn = 0;
        NodeCounts counts;
        /// Kind of water per node of the world it was found for (255: not yet known)
        const GameWorldBase* world = nullptr;
        std::vector<uint8_t> kinds;
        Gl gl;
    };

    void releaseGl(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }

    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.gl = Gl();
    }

    float toUnit(uint32_t h) { return static_cast<float>(h >> 8) / static_cast<float>(1u << 24); }

    /// Slot of time of a node (each node starts its slots at its own offset)
    struct TimeSlot
    {
        uint32_t index;
        /// Seconds since the start of the slot
        double elapsed;
    };

    TimeSlot slotOf(MapPoint pt, double seconds, float slotLength)
    {
        const double t = seconds + static_cast<double>(toUnit(hashNode(pt, 0x51u)) * slotLength);
        const double slot = std::floor(t / slotLength);
        return {static_cast<uint32_t>(static_cast<int64_t>(slot)), t - slot * slotLength};
    }

    Water findKind(const GameWorldBase& world, const MapPoint pt)
    {
        if(!world.isWaterPoint(pt))
            return Water::None;
        bool allWater = true, walkable = false;
        for(const MapPoint nb : world.getNeighbours(pt))
        {
            if(world.isWaterPoint(nb))
                continue;
            allWater = false;
            if(world.hasTerrain(nb, [](const auto& desc) { return desc.is(ETerrain::Walkable); }))
                walkable = true;
        }
        if(allWater)
        {
            // Water several nodes around it (whales and monsters need room)
            for(int dy = -DEEP_RADIUS; dy <= DEEP_RADIUS; dy++)
                for(int dx = -DEEP_RADIUS; dx <= DEEP_RADIUS; dx++)
                    if(!world.isWaterPoint(world.makeMapPoint(Position(pt) + Position(dx, dy))))
                        return Water::Open;
            return Water::Deep;
        }
        return walkable ? Water::Shore : Water::None;
    }

    Water kindOf(State& s, const GameWorldBase& world, const MapPoint pt)
    {
        const size_t size = static_cast<size_t>(world.getWidth()) * world.getHeight();
        if(s.world != &world || s.kinds.size() != size)
        {
            s.world = &world;
            s.kinds.assign(size, 255u);
        }
        uint8_t& kind = s.kinds[world.getIdx(pt)];
        if(kind == 255u)
            kind = static_cast<uint8_t>(findKind(world, pt));
        return static_cast<Water>(kind);
    }

    const graphicsMod::glsl::Source VERTEX_SHADER("water/WaterFish.vert.glsl");

    // Soft silhouette of a fish under the water surface
    const graphicsMod::glsl::Source FRAGMENT_SHADER("water/WaterFish.frag.glsl");

    gl::Program link()
    {
        return glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "water fish shader", "water fish shader",
                                "water fish program");
    }

    bool ensureProgram(State& s)
    {
        if(s.gl.tried)
            return s.gl.program.isValid();
        s.gl.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture, "OpenGL 2.0 functions are missing");
            s.gl.program = link();
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::water_fish, e.what());
            s.error = e.what();
            LOG.write("Fish in the water are not available: %1%\n") % s.error;
            return false;
        }
        s.gl.time = glGetUniformLocation(s.gl.program.get(), "time");
        s.gl.imageOrigin = glGetUniformLocation(s.gl.program.get(), "imageOrigin");
        s.gl.imageSize = glGetUniformLocation(s.gl.program.get(), "imageSize");
        glUseProgram(s.gl.program.get());
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "image"), static_cast<GLint>(IMAGE_UNIT));
        glUseProgram(0);
        return true;
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::water_fish).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::water_fish, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_fish));
}

uint32_t hashNode(const MapPoint pt, const uint32_t salt)
{
    uint32_t h = (static_cast<uint32_t>(pt.x) * 0x8da6b343u) ^ (static_cast<uint32_t>(pt.y) * 0xd8163841u)
                 ^ (salt * 0xcb1ab31fu + 0x9e3779b9u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

namespace {
    /// A whale or a sea monster passing a deep node (level 2): a large, dark, slow shadow just under the surface that
    /// drifts in a line through the node, the whale breaks the surface with its back once, the monster is a long
    /// winding shadow whose humps come and go
    void getBigOne(std::vector<Fish>& out, const MapPoint pt, const PointF& home, const double seconds)
    {
        const auto [slot, inSlot] = slotOf(pt, seconds, WHALE_SLOT);
        if(toUnit(hashNode(pt, slot ^ 0x77u)) >= WHALE_CHANCE)
            return;
        const bool monster = toUnit(hashNode(pt, slot ^ 0x78u)) < MONSTER_SHARE;
        const float f = static_cast<float>(inSlot) / WHALE_SLOT;
        const float envelope = math::smoothstep(0.f, 6.f, static_cast<float>(inSlot))
                               * math::smoothstep(WHALE_SLOT, WHALE_SLOT - 6.f, static_cast<float>(inSlot));
        if(envelope <= 0.f)
            return;
        const float angle = 2.f * math::PI * toUnit(hashNode(pt, slot ^ 0x79u));
        const PointF dir(std::cos(angle), std::sin(angle));
        const float span = monster ? 90.f : 120.f;
        const float along = (f - 0.5f) * span;
        const float wobble = 5.f * std::sin(static_cast<float>(inSlot) * 0.35f);
        const PointF g(dir.x * along - dir.y * wobble, dir.y * along + dir.x * wobble);
        // Heading of the drift including the sideways wobble
        const float dWobble = 5.f * 0.35f * std::cos(static_cast<float>(inSlot) * 0.35f) * WHALE_SLOT / span;
        Fish fish;
        fish.pos = PointF(home.x + g.x, home.y + g.y * ISO);
        fish.heading = angle + std::atan2(dWobble, 1.f);
        fish.length = (monster ? MONSTER_LENGTH : WHALE_LENGTH) * (0.9f + 0.2f * toUnit(hashNode(pt, slot ^ 0x7au)));
        fish.opacity = (monster ? 0.55f : 0.7f) * envelope;
        fish.phase = toUnit(hashNode(pt, slot ^ 0x7bu));
        fish.softness = (monster ? 0.2f : 0.3f) + 0.3f * (1.f - envelope);
        fish.shape = monster ? Shape::Monster : Shape::Whale;
        fish.surface = monster ? 1.f : math::smoothstep(0.3f, 0.38f, f) * math::smoothstep(0.52f, 0.44f, f);
        out.push_back(fish);
    }
} // namespace

void getNodeFish(std::vector<Fish>& out, Water kind, const unsigned amount, const MapPoint pt, const PointF& home,
                 const PointF* neighbour, const double seconds, const unsigned level)
{
    if(kind == Water::Deep)
    {
        if(level >= 2)
            getBigOne(out, pt, home, seconds);
        kind = Water::Open;
    }
    if(kind == Water::None || (kind == Water::Shore && amount == 0))
        return;
    const bool shore = kind == Water::Shore;
    const bool more = !shore && level >= 2;
    const float slotLength = shore ? SHORE_SLOT : OPEN_SLOT;
    const auto [slot, inSlot] = slotOf(pt, seconds, slotLength);
    const float chance =
      shore ? SHORE_CHANCE_PER_FISH * static_cast<float>(std::min(amount, 4u)) : (more ? OPEN_CHANCE_2 : OPEN_CHANCE);
    if(toUnit(hashNode(pt, slot)) >= chance)
        return;
    const uint32_t h = hashNode(pt, slot ^ 0x2c1b3c6du);
    const float u = toUnit(h);
    unsigned count = 1;
    if(shore && u >= 0.55f)
        count = (u < 0.9f || amount < 3) ? 2 : 3;
    // A group may swim to the neighbour and back during the slot (only nodes with fish, see addNode)
    const bool travel = shore && neighbour && (h & 1u);
    const PointF toNeighbour = travel ? PointF(neighbour->x - home.x, (neighbour->y - home.y) / ISO) : PointF(0, 0);
    // Loop around the node on the ground (world pixels, y not squeezed)
    const float radius = shore ? 9.f : 16.f;
    const float speed = shore ? 1.f : 0.5f;
    const float w1 = speed * (0.33f + 0.14f * toUnit(hashNode(pt, slot + 11u)));
    const float w2 = speed * (0.25f + 0.12f * toUnit(hashNode(pt, slot + 12u)));
    const float p1 = 2.f * math::PI * toUnit(hashNode(pt, 13u));
    const float p2 = 2.f * math::PI * toUnit(hashNode(pt, 14u));
    const auto groundAt = [&](double t, double sinceStart) {
        PointF g(radius * std::sin(w1 * static_cast<float>(std::fmod(t, 3600.)) + p1),
                 radius * std::sin(w2 * static_cast<float>(std::fmod(t, 3600.)) + p2));
        if(travel)
        {
            const float f =
              0.5f
              - 0.5f
                  * std::cos(2.f * math::PI * std::clamp(static_cast<float>(sinceStart), 0.f, slotLength) / slotLength);
            g += toNeighbour * f;
        }
        return g;
    };
    const float envelope = math::smoothstep(0.f, FADE, static_cast<float>(inSlot))
                           * math::smoothstep(slotLength, slotLength - FADE, static_cast<float>(inSlot));
    if(envelope <= 0.f)
        return;
    const float length =
      (shore ? SHORE_LENGTH : (more ? OPEN_LENGTH_2 : OPEN_LENGTH)) * (0.85f + 0.3f * toUnit(hashNode(pt, slot + 15u)));
    for(unsigned i = 0; i < count; i++)
    {
        // The others follow the first a bit later, a little to the side
        const double lag = 0.8 * i;
        const PointF side(4.f * (toUnit(hashNode(pt, slot + 20u + i)) - 0.5f),
                          4.f * (toUnit(hashNode(pt, slot + 30u + i)) - 0.5f));
        const PointF g = groundAt(seconds - lag, inSlot - lag) + side;
        const PointF ahead =
          groundAt(seconds - lag + 0.1, inSlot - lag + 0.1) - groundAt(seconds - lag - 0.1, inSlot - lag - 0.1);
        Fish fish;
        fish.pos = PointF(home.x + g.x, home.y + g.y * ISO);
        fish.heading = std::atan2(ahead.y, ahead.x);
        fish.length = length * (i ? 0.85f + 0.2f * toUnit(hashNode(pt, slot + 40u + i)) : 1.f);
        fish.opacity = (shore ? SHORE_OPACITY : (more ? OPEN_OPACITY_2 : OPEN_OPACITY)) * envelope;
        fish.phase = toUnit(hashNode(pt, 50u + i));
        // Coming up and going down: softer while faint
        fish.softness = (shore ? 0.12f : 0.2f) + 0.25f * (1.f - envelope);
        if(more && !i)
        {
            // Every third fish comes up to the surface for a while: ripple of the fin
            const float f = static_cast<float>(inSlot) / slotLength;
            if(toUnit(hashNode(pt, slot ^ 0x7cu)) < 0.34f)
                fish.surface = math::smoothstep(0.2f, 0.3f, f) * math::smoothstep(0.75f, 0.65f, f);
        }
        out.push_back(fish);
    }
}

bool beginFrame(const frame::FrameContext& context)
{
    State& s = state();
    s.fish.clear();
    if(!captureMask::isActive())
        s.numDrawn = 0;
    // (they swim under the new water only: the original water stays as it was)
    s.frame = getLevel() > 0 && !reg::isFailed(reg::Key::water_fish) && waterSurface::isShown(context);
    if(s.frame)
    {
        s.seconds = gameTime::getSeconds();
        s.counts = NodeCounts();
    }
    return s.frame;
}

void addNode(const GameWorldViewer& viewer, const MapPoint pt, const PointF& pos)
{
    State& s = state();
    if(!s.frame)
        return;
    const GameWorldBase& world = viewer.getWorld();
    const Water kind = kindOf(s, world, pt);
    if(kind == Water::None || viewer.getVisibility(pt) != Visibility::Visible)
        return;
    unsigned amount = 0;
    PointF neighbourPos;
    const PointF* neighbour = nullptr;
    if(kind == Water::Shore)
    {
        const Resource res = world.getNode(pt).resources;
        amount = res.has(ResourceType::Fish) ? res.getAmount() : 0u;
        if(!amount)
        {
            s.counts.shoreEmpty++;
            return;
        }
        s.counts.shore++;
        // The neighbour the group of this slot may swim to: only water with fish the player sees
        const uint32_t slot = slotOf(pt, s.seconds, SHORE_SLOT).index;
        const auto dir = static_cast<Direction>(hashNode(pt, slot * 2u + 1u) % helpers::NumEnumValues_v<Direction>);
        const MapPoint nb = world.getNeighbour(pt, dir);
        if(world.getNode(nb).resources.has(ResourceType::Fish) && world.isWaterPoint(nb)
           && viewer.getVisibility(nb) == Visibility::Visible)
        {
            Position delta = world.getNodePos(nb) - world.getNodePos(pt);
            const int width = world.getWidth() * TR_W, height = world.getHeight() * TR_H;
            if(delta.x > width / 2)
                delta.x -= width;
            else if(delta.x < -width / 2)
                delta.x += width;
            if(delta.y > height / 2)
                delta.y -= height;
            else if(delta.y < -height / 2)
                delta.y += height;
            neighbourPos = pos + PointF(delta);
            neighbour = &neighbourPos;
        }
    }
    if(kind == Water::Open || kind == Water::Deep)
        s.counts.open++;
    getNodeFish(s.fish, kind, amount, pt, pos, neighbour, s.seconds, getLevel());
}

void draw()
{
    State& s = state();
    if(!s.frame || s.fish.empty() || !ensureProgram(s))
        return;
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    if(viewport[2] <= 0 || viewport[3] <= 0)
        return;
    // Copy of the water drawn so far (on an own unit, its binding is restored afterwards)
    glActiveTexture(GL_TEXTURE0 + IMAGE_UNIT);
    GLint boundBefore = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundBefore);
    if(!s.gl.image.isValid())
        s.gl.image.create();
    glBindTexture(GL_TEXTURE_2D, s.gl.image.get());
    if(s.gl.imageWidth != viewport[2] || s.gl.imageHeight != viewport[3])
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, viewport[2], viewport[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        s.gl.imageWidth = viewport[2];
        s.gl.imageHeight = viewport[3];
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], viewport[2], viewport[3]);
    glActiveTexture(GL_TEXTURE0);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(s.gl.program.get());
    glUniform1f(s.gl.time, static_cast<float>(std::fmod(s.seconds, 3600.)));
    glUniform2f(s.gl.imageOrigin, static_cast<float>(viewport[0]), static_cast<float>(viewport[1]));
    glUniform2f(s.gl.imageSize, static_cast<float>(viewport[2]), static_cast<float>(viewport[3]));
    // Quad around the fish in its own units (half the length is 1), squeezed on the screen like the ground
    constexpr float ALONG = 1.5f, ACROSS = 0.8f;
    glBegin(GL_QUADS);
    for(const Fish& fish : s.fish)
    {
        const float half = 0.5f * fish.length;
        const PointF f(std::cos(fish.heading) * half, std::sin(fish.heading) * half * ISO);
        const PointF g(-std::sin(fish.heading) * half, std::cos(fish.heading) * half * ISO);
        // Blue: kind of the shape (0 fish, 0.3 whale, 0.6 monster) plus a fifth of the surfacing
        glColor4f(fish.phase, fish.softness, 0.3f * static_cast<float>(fish.shape) + 0.2f * std::min(fish.surface, 1.f),
                  fish.opacity);
        for(const auto& c :
            {PointF(-ALONG, -ACROSS), PointF(ALONG, -ACROSS), PointF(ALONG, ACROSS), PointF(-ALONG, ACROSS)})
        {
            glTexCoord2f(c.x, c.y);
            glVertex2f(fish.pos.x + f.x * c.x + g.x * c.y, fish.pos.y + f.y * c.x + g.y * c.y);
        }
    }
    glEnd();
    glUseProgram(0);
    glPopAttrib();
    glActiveTexture(GL_TEXTURE0 + IMAGE_UNIT);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(boundBefore));
    glActiveTexture(GL_TEXTURE0);
    s.numDrawn = static_cast<unsigned>(s.fish.size());
}

unsigned getNumDrawn()
{
    return state().numDrawn;
}

NodeCounts getNodeCounts()
{
    return state().counts;
}

const char* getError()
{
    return state().error.c_str();
}

} // namespace graphicsMod::waterFish
