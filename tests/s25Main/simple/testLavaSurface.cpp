// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using graphicsMod::lavaSurface::Kind;

BOOST_AUTO_TEST_SUITE(LavaSurfaceSuite)

namespace {
/// Map of w x h nodes: lava in the rows from firstLavaRow on (both triangles of their nodes), ground above
std::vector<Kind> lavaBelow(unsigned w, unsigned h, unsigned firstLavaRow, Kind lava = Kind::Lava)
{
    std::vector<Kind> kind(2 * w * h, Kind::Ground);
    for(unsigned y = firstLavaRow; y < h; y++)
        for(unsigned x = 0; x < w; x++)
            kind[(y * w + x) * 2] = kind[(y * w + x) * 2 + 1] = lava;
    return kind;
}
bool isLava(Kind k)
{
    return k == Kind::Lava || k == Kind::Stones;
}
} // namespace

BOOST_AUTO_TEST_CASE(EmptyWithoutLava)
{
    graphicsMod::lavaSurface::LavaField field;
    field.build(8, 6, std::vector<Kind>(2 * 8 * 6, Kind::Ground));
    BOOST_TEST(field.empty());
    BOOST_TEST(field.getVertexAttributes().empty());
    BOOST_TEST(!field.isSeamTriangle(0));
    BOOST_CHECK_THROW(field.build(8, 6, std::vector<Kind>(5, Kind::Lava)), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(RaysDepthAndFlowAtAStraightBorder)
{
    const unsigned w = 16, h = 32;
    graphicsMod::lavaSurface::LavaField field;
    field.build(w, h, lavaBelow(w, h, 8));
    BOOST_TEST(!field.empty());
    for(unsigned x = 0; x < w; x++)
    {
        // Nodes of row 8 touch the ground above (triangles of row 7 are ground): border along east and west
        BOOST_TEST(field.getRays(x, 8) == ((1u << 0) | (1u << 3)));
        BOOST_TEST(field.getRays(x, 4) == 0u);
        BOOST_TEST(field.getRays(x, 12) == 0u);
        BOOST_TEST(field.getDepth(x, 8) == 0.f);
        BOOST_TEST(field.getLavaShare(x, 8) == 0.5f);
        BOOST_TEST(field.getLavaShare(x, 12) == 1.f);
    }
    // Deeper inside it gets deeper (hotter), steadily
    float prev = 0.f;
    for(unsigned y = 9; y < 14; y++)
    {
        BOOST_TEST(field.getDepth(5, y) > prev);
        prev = field.getDepth(5, y);
    }
    BOOST_TEST(field.getDepth(5, 13) <= float(graphicsMod::lavaSurface::LavaField::MAX_DEPTH));
    // Near the rim the lava flows along it (mostly along x), not towards it
    const auto flow = field.getFlow(5, 10);
    BOOST_TEST(std::abs(flow[0]) > 2.f * std::abs(flow[1]));
    BOOST_TEST(std::hypot(flow[0], flow[1]) <= 1.0001f);
}

BOOST_AUTO_TEST_CASE(SeamOnlyOnGroundAtTheBorder)
{
    const unsigned w = 12, h = 16;
    std::vector<Kind> kind = lavaBelow(w, h, 8);
    // A node of water at the border: no seam on water
    kind[(7 * w + 3) * 2] = kind[(7 * w + 3) * 2 + 1] = Kind::Other;
    graphicsMod::lavaSurface::LavaField field;
    field.build(w, h, kind);
    for(unsigned t = 0; t < kind.size(); t++)
    {
        const unsigned y = t / 2 / w;
        if(kind[t] != Kind::Ground)
            BOOST_TEST(!field.isSeamTriangle(t));
        else if(y == 7)
            BOOST_TEST(field.isSeamTriangle(t)); // (both triangles of row 7 touch row 8)
        else if(y >= 1 && y < 6)                 // (row 0 touches the lava of the last row: the map wraps around)
            BOOST_TEST(!field.isSeamTriangle(t));
    }
}

BOOST_AUTO_TEST_CASE(GroundColorIntoTheLava)
{
    // Ground above row 8, lava below; the ground of the left half red, of the right half blue, one terrain unknown
    const unsigned w = 16, h = 32;
    const std::vector<Kind> kind = lavaBelow(w, h, 8);
    std::vector<std::array<float, 3>> colors(kind.size(), {{-1.f, -1.f, -1.f}});
    for(unsigned t = 0; t < kind.size(); t++)
    {
        const unsigned x = (t / 2) % w;
        if(x != 7)
            colors[t] = x < 8 ? std::array<float, 3>{{0.8f, 0.2f, 0.1f}} : std::array<float, 3>{{0.1f, 0.2f, 0.9f}};
    }
    graphicsMod::lavaSurface::LavaField field;
    BOOST_CHECK_THROW(field.build(w, h, kind, std::vector<std::array<float, 3>>(3)), std::invalid_argument);
    field.build(w, h, kind, colors);
    // At the border: the ground around the node; deep in the lava carried in, still known
    const auto a = field.getGroundColor(3, 8);
    BOOST_TEST(a[3] == 1.f);
    BOOST_TEST(std::abs(a[0] - 0.8f) < 1e-5f);
    BOOST_TEST(std::abs(field.getGroundColor(12, 8)[2] - 0.9f) < 1e-5f);
    const auto deep = field.getGroundColor(3, 12);
    BOOST_TEST(deep[3] == 1.f);
    BOOST_TEST(deep[0] > deep[2]);
    // Without colors: unknown everywhere (the shader takes the ash of the landscape)
    field.build(w, h, kind);
    BOOST_TEST(field.getGroundColor(3, 8)[3] == 0.f);
    // The attributes carry it on unit 3
    field.build(w, h, kind, colors);
    constexpr unsigned n = graphicsMod::lavaSurface::LavaField::VERTEX_FLOATS;
    const unsigned tri = (8 * w + 3) * 2;
    BOOST_TEST(std::abs(field.getVertexAttributes()[tri * 3 * n + 8] - 0.8f) < 1e-5f);
    BOOST_TEST(field.getVertexAttributes()[tri * 3 * n + 11] == 1.f);
}

BOOST_AUTO_TEST_CASE(AttributesPerVertex)
{
    const unsigned w = 10, h = 10;
    std::vector<Kind> kind = lavaBelow(w, h, 5, Kind::Stones);
    graphicsMod::lavaSurface::LavaField field;
    field.build(w, h, kind);
    const auto& attr = field.getVertexAttributes();
    constexpr unsigned n = graphicsMod::lavaSurface::LavaField::VERTEX_FLOATS;
    BOOST_TEST(attr.size() == kind.size() * 3 * n);
    for(unsigned t = 0; t < kind.size(); t++)
    {
        for(unsigned k = 0; k < 3; k++)
        {
            const float* a = &attr[(t * 3 + k) * n];
            // corner index, the cell (second triangle, lava) and the packed rays are the same on all three corners
            BOOST_TEST(a[6] == float(k));
            BOOST_TEST(a[5] == float(t % 2) + (isLava(kind[t]) ? 2.f : 0.f));
            BOOST_TEST(a[4] == attr[t * 3 * n + 4]);
            BOOST_TEST(a[3] >= 0.f);
            BOOST_TEST(a[3] <= 1.f);
        }
    }
    // Node (0, 0) is the first corner of triangle 0 (ground): its rays are the lowest 6 bits. The ground sees only
    // the borders of plain lava: next to lava with stones none, no seam (the edges of the terrain stay there)
    BOOST_TEST(field.getRays(0, 0) != 0u); // (row 0 touches the lava of the last row: the map wraps around)
    BOOST_TEST(field.getPlainRays(0, 0) == 0u);
    BOOST_TEST(unsigned(attr[4]) % 64u == field.getPlainRays(0, 0));
    // (the lava itself keeps all its borders: triangle of node (0, 9), lava, first corner)
    const unsigned lavaTri = (9 * w) * 2;
    BOOST_TEST(unsigned(attr[lavaTri * 3 * n + 4]) % 64u == field.getRays(0, 9));
    for(unsigned t = 0; t < kind.size(); t++)
        BOOST_TEST(!field.isSeamTriangle(t));
    // All lava here has stones
    BOOST_TEST(field.getStoneShare(3, 8) == 1.f);
}

BOOST_AUTO_TEST_CASE(BorderDistanceKeepsTheLogicalBorder)
{
    // Random map: the signed distance is positive in lava, negative on ground, equal on both sides of every edge and
    // 0 on the border (so the lava drawn inside its triangles starts at the logical border at the earliest)
    const unsigned w = 12, h = 12;
    std::mt19937 rng(7);
    std::vector<Kind> kind(2 * w * h);
    std::vector<bool> lava(kind.size());
    for(unsigned t = 0; t < kind.size(); t++)
    {
        lava[t] = rng() % 3 == 0;
        kind[t] = lava[t] ? Kind::Lava : Kind::Ground;
    }
    graphicsMod::lavaSurface::LavaField field;
    field.build(w, h, kind);
    const auto corner = [&](unsigned x, unsigned y, unsigned dir) {
        // (corners of the triangles as in TerrainRenderer: 0 node, 1 south west or south east, 2 south east or east)
        const unsigned odd = y & 1u;
        if(dir == 0)
            return std::array<unsigned, 2>{{x, y}};
        if(dir == 1)
            return std::array<unsigned, 2>{{(x + w - 1 + odd) % w, (y + 1) % h}};
        if(dir == 2)
            return std::array<unsigned, 2>{{(x + odd) % w, (y + 1) % h}};
        return std::array<unsigned, 2>{{(x + 1) % w, y}};
    };
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            for(unsigned second = 0; second < 2; second++)
            {
                const unsigned t = (y * w + x) * 2 + second;
                std::array<unsigned, 3> rays;
                const std::array<unsigned, 3> dirs =
                  second ? std::array<unsigned, 3>{{0, 2, 3}} : std::array<unsigned, 3>{{0, 1, 2}};
                for(unsigned k = 0; k < 3; k++)
                {
                    const auto c = corner(x, y, dirs[k]);
                    rays[k] = field.getRays(c[0], c[1]);
                    BOOST_TEST(rays[k] == graphicsMod::triangleBorder::getRays(w, h, lava, c[0], c[1]));
                }
                const float mid = graphicsMod::lavaSurface::getBorderSignedDistance(second, lava[t], rays,
                                                                                    {{1 / 3.f, 1 / 3.f, 1 / 3.f}});
                if(lava[t])
                    BOOST_TEST(mid > -graphicsMod::lavaSurface::NODE_KEEP_RADIUS);
                else
                    BOOST_TEST(mid <= 0.f);
                // Middle of the edge between corners 1 and 2: 0 if it is a border, same sign as the triangle otherwise
                const float edge =
                  graphicsMod::lavaSurface::getBorderSignedDistance(second, lava[t], rays, {{0.f, 0.5f, 0.5f}});
                if(lava[t])
                    BOOST_TEST(edge >= -1e-5f);
                else
                    BOOST_TEST(edge <= 1e-5f);
            }
        }
    }
    // The molten lava starts inside the lava: at least RIM_BIAS (the reach of rim 0 is checked below)
    BOOST_TEST(graphicsMod::lavaSurface::RIM_BIAS > 0.f);
    // The soft border has larger breaks and a wander, but the molten edge stays within the triangles with
    // a border (reach plus the width of the cooling crust below the 0.87 nodes of triangles without a border); the
    // charred rim (lava_rim 0) has neither
    const unsigned rimBefore = graphicsMod::lavaSurface::getRim();
    graphicsMod::lavaSurface::setRim(graphicsMod::lavaSurface::RIM_SOFT);
    BOOST_TEST(graphicsMod::lavaSurface::getRimBreakScale() > 1.f);
    BOOST_TEST(graphicsMod::lavaSurface::getRimReach() < 0.45f);
    const float softReach = graphicsMod::lavaSurface::getRimReach();
    graphicsMod::lavaSurface::setRim(0);
    BOOST_TEST(graphicsMod::lavaSurface::getRimBreakScale() == 1.f);
    BOOST_TEST(graphicsMod::lavaSurface::getRimReach() < softReach);
    BOOST_TEST(graphicsMod::lavaSurface::getRimReach() < 0.25f);
    graphicsMod::lavaSurface::setRim(rimBefore);
}

BOOST_AUTO_TEST_CASE(TimeFollowsTheGame)
{
    // Common clock of the surfaces (gameTime): 20 game frames at normal speed are one second, fractions interpolate,
    // clamped to the next frame
    BOOST_TEST(std::abs(graphicsMod::gameTime::getSeconds(20, 0.) - 1.0) < 1e-12);
    BOOST_TEST(std::abs(graphicsMod::gameTime::getSeconds(20, 0.5) - 1.025) < 1e-12);
    BOOST_TEST(graphicsMod::gameTime::getSeconds(20, 3.) == graphicsMod::gameTime::getSeconds(21, 0.));
    BOOST_TEST(graphicsMod::gameTime::getSeconds(20, -1.) == graphicsMod::gameTime::getSeconds(20, 0.));
    // Same game frame, same time: two sessions are comparable
    BOOST_TEST(graphicsMod::gameTime::getSeconds(123456, 0.25) == graphicsMod::gameTime::getSeconds(123456, 0.25));
    for(const double s : {0., 1.5, 7., 1e7 + 0.3, -2.})
    {
        const float p = graphicsMod::lavaSurface::getPhase(s, graphicsMod::lavaSurface::PULSE_PERIOD_S);
        BOOST_TEST(p >= 0.f);
        BOOST_TEST(p < 1.f);
    }
}

BOOST_AUTO_TEST_CASE(ProfilesAndSwitches)
{
    using graphicsMod::lavaSurface::Landscape;
    const auto& waste = graphicsMod::lavaSurface::getProfile(Landscape::Wasteland);
    const auto& green = graphicsMod::lavaSurface::getProfile(Landscape::Greenland);
    // Wasteland threatening (more crust, darker, slower, stronger pulse), greenland friendlier (hotter, brighter)
    BOOST_TEST(waste.crust > green.crust);
    BOOST_TEST(waste.heat < green.heat);
    BOOST_TEST(waste.speed < green.speed);
    BOOST_TEST(waste.pulse > green.pulse);
    BOOST_TEST(graphicsMod::lavaSurface::getStyleFactors(0).crust > graphicsMod::lavaSurface::getStyleFactors(2).crust);
    // Rim: light ash and a soft, wider seam in the greenland, dark in the wasteland
    const auto& greenRim = graphicsMod::lavaSurface::getRimLook(Landscape::Greenland);
    const auto& wasteRim = graphicsMod::lavaSurface::getRimLook(Landscape::Wasteland);
    BOOST_TEST(greenRim.ash[0] > 2.f * wasteRim.ash[0]);
    BOOST_TEST(greenRim.fade > wasteRim.fade);
    BOOST_TEST(greenRim.seamWidth >= wasteRim.seamWidth);
    // Brightness stages: stage 0 unchanged, each stage brighter
    BOOST_TEST(graphicsMod::lavaSurface::getBrightFactors(0)[0] == 1.f);
    BOOST_TEST(graphicsMod::lavaSurface::getBrightFactors(0)[1] == 1.f);
    BOOST_TEST(graphicsMod::lavaSurface::getBrightFactors(2)[0] > graphicsMod::lavaSurface::getBrightFactors(1)[0]);
    BOOST_TEST(graphicsMod::lavaSurface::getBrightFactors(1)[0] > 1.f);
    graphicsMod::lavaSurface::setBright(9);
    BOOST_TEST(graphicsMod::lavaSurface::getInfo().bright == graphicsMod::lavaSurface::MAX_BRIGHT);
    graphicsMod::lavaSurface::setBright(graphicsMod::lavaSurface::DEFAULT_BRIGHT);
    // Rim from the ground: the default soft border, scorched darker and warmer (less blue than red)
    BOOST_TEST(graphicsMod::lavaSurface::DEFAULT_RIM == graphicsMod::lavaSurface::RIM_SOFT);
    graphicsMod::lavaSurface::setRim(9);
    BOOST_TEST(graphicsMod::lavaSurface::getInfo().rim == graphicsMod::lavaSurface::MAX_RIM);
    graphicsMod::lavaSurface::setRim(graphicsMod::lavaSurface::DEFAULT_RIM);
    for(const auto* rim : {&greenRim, &wasteRim, &graphicsMod::lavaSurface::getRimLook(Landscape::Winter)})
    {
        BOOST_TEST(rim->sear[0] < 1.f);
        BOOST_TEST(rim->sear[2] < rim->sear[0]);
        BOOST_TEST(rim->lip > 0.f);
        BOOST_TEST(rim->lip < 0.2f); // narrow, but wide enough for 3 pixels of anti-aliasing at zoom 1
    }
    // Random values of the plates: in [0, 1), different per cell
    float sum = 0.f;
    for(unsigned y = 0; y < 20; y++)
    {
        for(unsigned x = 0; x < 20; x++)
        {
            for(const float v : graphicsMod::lavaSurface::getCellRandom(x, y))
            {
                BOOST_TEST(v >= 0.f);
                BOOST_TEST(v < 1.f);
                sum += v;
            }
        }
    }
    BOOST_TEST(sum / 1200.f > 0.4f);
    BOOST_TEST(sum / 1200.f < 0.6f);
    BOOST_TEST(graphicsMod::lavaSurface::getCellRandom(3, 4)[0] != graphicsMod::lavaSurface::getCellRandom(4, 3)[0]);

    const bool prev = graphicsMod::lavaSurface::isEnabled();
    graphicsMod::lavaSurface::setEnabled(false);
    BOOST_TEST(!graphicsMod::lavaSurface::getInfo().enabled);
    graphicsMod::lavaSurface::setEnabled(prev);
    graphicsMod::lavaSurface::setStyle(9);
    BOOST_TEST(graphicsMod::lavaSurface::getInfo().style == graphicsMod::lavaSurface::MAX_STYLE);
    graphicsMod::lavaSurface::setStyle(graphicsMod::lavaSurface::DEFAULT_STYLE);
    // Without a GL context nothing is drawn: never shown in the tests (no world look)
    BOOST_TEST(!graphicsMod::lavaSurface::isShown(graphicsMod::frame::current()));
}

BOOST_AUTO_TEST_CASE(ShadersOfTheLava)
{
    namespace ls = graphicsMod::lavaSurface;
    const glslTest::Interface vs = glslTest::parse(ls::getVertexShader()),
                              fs = glslTest::parse(ls::getFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    // Both include the world noise, the fragment shader also the distance to the triangle border shared with the edge
    // of ice of the water
    const glslTest::Interface noise = glslTest::parse(graphicsMod::worldNoise::getGlsl());
    BOOST_TEST(glslTest::getMissingFunctions(vs, noise).empty(), boost::test_tools::per_element());
    BOOST_TEST(glslTest::getMissingFunctions(fs, noise).empty(), boost::test_tools::per_element());
    BOOST_TEST(glslTest::getMissingFunctions(fs, glslTest::parse(graphicsMod::triangleBorder::getGlsl())).empty(),
               boost::test_tools::per_element());
    // The breaks of the rim as the code uploads them
    BOOST_TEST((fs.uniforms.at("uRimBreaks") == glslTest::Variable{"vec2", ls::NUM_RIM_BREAKS}));
    // The HD stones as the lattice of the HD ground maps the ground position (hdGround::Lattice::uv, row major 2 x 2)
    BOOST_TEST((fs.uniforms.at("uStoneHdUv") == glslTest::Variable{"vec4"}));
    // The basalt look is its own program: it links with the same vertex shader and reads the detail of the rock as
    // the code binds it (a texture and its repeats across the map); the smooth look has no detail
    const glslTest::Interface basalt = glslTest::parse(ls::getFragmentShader(ls::LOOK_BASALT));
    BOOST_TEST(glslTest::getLinkErrors(vs, basalt).empty(), boost::test_tools::per_element());
    BOOST_TEST(glslTest::getMissingFunctions(basalt, noise).empty(), boost::test_tools::per_element());
    BOOST_TEST((basalt.uniforms.at("uDetail") == glslTest::Variable{"sampler2D"}));
    BOOST_TEST((basalt.uniforms.at("uDetailTiles") == glslTest::Variable{"vec2"}));
    BOOST_TEST(!fs.uniforms.count("uDetail"));
    BOOST_TEST(std::string(ls::getFragmentShader(0)) == ls::getFragmentShader());
    // The looks of lava with stones are programs of their own with the interface of the basalt look
    for(const unsigned look : {ls::LOOK_STONES_MELT, ls::LOOK_STONES_CRUST})
    {
        const std::string source = ls::getFragmentShader(look);
        BOOST_TEST(source != ls::getFragmentShader(ls::LOOK_BASALT));
        const glslTest::Interface stones = glslTest::parse(source);
        BOOST_TEST(glslTest::getLinkErrors(vs, stones).empty(), boost::test_tools::per_element());
        BOOST_TEST(glslTest::getMissingFunctions(stones, noise).empty(), boost::test_tools::per_element());
        BOOST_TEST((stones.uniforms == basalt.uniforms));
    }
    BOOST_TEST(std::string(ls::getFragmentShader(ls::MAX_LOOK + 1)) == ls::getFragmentShader(ls::MAX_LOOK));
}

BOOST_AUTO_TEST_CASE(LookOfTheLava)
{
    namespace ls = graphicsMod::lavaSurface;
    namespace reg = graphicsMod::reg;
    // The switch is optional: without it the basalt look, with it its value
    const reg::Entry* const entry = reg::find("lava_look");
    if(!entry)
    {
        BOOST_TEST(ls::getLook() == ls::LOOK_BASALT);
        return;
    }
    const reg::Key key = reg::keyOf(*entry);
    const int prev = reg::value(key);
    reg::set(key, 0);
    BOOST_TEST(ls::getLook() == 0u);
    reg::set(key, static_cast<int>(ls::LOOK_BASALT));
    BOOST_TEST(ls::getLook() == ls::LOOK_BASALT);
    // Each look up to the last is a stage of the switch
    BOOST_TEST(entry->maxValue == static_cast<int>(ls::MAX_LOOK));
    reg::set(key, static_cast<int>(ls::MAX_LOOK));
    BOOST_TEST(ls::getLook() == ls::MAX_LOOK);
    reg::set(key, prev);
}

BOOST_AUTO_TEST_SUITE_END()
