// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "RttrForeachPt.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/RiverFlow.h"
#include "graphicsMod/ShipWake.h"
#include "graphicsMod/WaterReflection.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameTypes/MapCoordinates.h"
#include "gameData/MapConsts.h"
#include <glad/glad.h>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
/// Every switch at its default before and after each test: the tests set the stages freely
struct DefaultSwitches
{
    DefaultSwitches() { graphicsMod::reg::resetToDefaults(); }
    ~DefaultSwitches() { graphicsMod::reg::resetToDefaults(); }
};

/// Triangles of a node in the flags ShoreDistance::build reads (the first and the second triangle of the node)
constexpr unsigned TRIANGLES_PER_NODE = 2;
/// Corners of a triangle in the corner values of ShoreDistance
constexpr unsigned CORNERS_PER_TRIANGLE = 3;

/// Index of the first triangle of node (x, y) in a map w nodes wide
constexpr unsigned firstTriangle(unsigned x, unsigned y, unsigned w)
{
    return (y * w + x) * TRIANGLES_PER_NODE;
}

/// Flags of all triangles of a map of w x h nodes
std::vector<bool> triangleFlags(unsigned w, unsigned h, bool value)
{
    return std::vector<bool>(TRIANGLES_PER_NODE * w * h, value);
}

/// Sets both triangles of node (x, y) of a map w nodes wide
void setNode(std::vector<bool>& flags, unsigned x, unsigned y, unsigned w, bool value)
{
    flags[firstTriangle(x, y, w)] = flags[firstTriangle(x, y, w) + 1] = value;
}

/// Sets both triangles of every node in the rows [fromY, toY) of a map w nodes wide
void setRows(std::vector<bool>& flags, unsigned fromY, unsigned toY, unsigned w, bool value)
{
    for(unsigned y = fromY; y < toY; y++)
    {
        for(unsigned x = 0; x < w; x++)
            setNode(flags, x, y, w, value);
    }
}

/// Map of w x h nodes, all water except the two triangles of the given nodes
std::vector<bool> waterExcept(unsigned w, unsigned h, const std::vector<MapPoint>& land)
{
    std::vector<bool> isWater = triangleFlags(w, h, true);
    for(const MapPoint& pt : land)
        setNode(isWater, pt.x, pt.y, w, false);
    return isWater;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(WaterSurfaceSuite, DefaultSwitches)

BOOST_AUTO_TEST_CASE(ShoreDistanceAllWater)
{
    const MapExtent size(8, 6);
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(size.x, size.y, triangleFlags(size.x, size.y, true));
    RTTR_FOREACH_PT(MapPoint, size)
        BOOST_TEST(shore.getNodeDistance(pt.x, pt.y) == graphicsMod::waterSurface::ShoreDistance::MAX_DISTANCE);
    BOOST_TEST(shore.getCornerValues().size() == prodOfComponents(size) * TRIANGLES_PER_NODE * CORNERS_PER_TRIANGLE);
    const float maxValue = float(graphicsMod::waterSurface::ShoreDistance::MAX_DISTANCE)
                           / graphicsMod::waterSurface::ShoreDistance::UNIT_DISTANCE;
    for(const float v : shore.getCornerValues())
        BOOST_TEST(v == maxValue);
}

BOOST_AUTO_TEST_CASE(ShoreDistanceSmooth)
{
    // Straight coast: land in the first two rows of a wide map, open water below
    const unsigned w = 16, h = 64;
    std::vector<bool> isWater = triangleFlags(w, h, true);
    setRows(isWater, 0, 2, w, false);
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(w, h, isWater);
    // Far out the smoothed distance reaches the maximum (nodes beyond MAX_DISTANCE rows from both coasts)
    BOOST_TEST(shore.getSmoothDistance(3, 30) > graphicsMod::waterSurface::ShoreDistance::MAX_DISTANCE - 1.f);
    float prev = -1.f;
    for(unsigned y = 2; y < 32; y++)
    {
        const float d = shore.getSmoothDistance(5, y);
        // Shore stays 0, then rises steadily without steps larger than one node per row
        if(shore.getNodeDistance(5, y) == 0)
            BOOST_TEST(d == 0.f);
        BOOST_TEST(d >= prev);
        BOOST_TEST(d - prev <= 1.01f);
        BOOST_TEST(std::abs(d - float(shore.getNodeDistance(5, y))) <= 1.5f);
        // Same distance along the coast
        BOOST_TEST(std::abs(shore.getSmoothDistance(12, y) - d) < 1e-4f);
        prev = d;
    }
    // Corner values in units of UNIT_DISTANCE nodes
    const unsigned node = 20 * w + 5;
    BOOST_TEST(shore.getCornerValues()[node * TRIANGLES_PER_NODE * CORNERS_PER_TRIANGLE]
               == shore.getSmoothDistance(5, 20) / graphicsMod::waterSurface::ShoreDistance::UNIT_DISTANCE);
}

BOOST_AUTO_TEST_CASE(ShoreDistanceSmallLakeKeepsDepth)
{
    // Lake of 9 x 9 nodes in land: smoothing (shore fixed at 0) does not pull its middle to the shore
    const unsigned w = 24, h = 24;
    std::vector<bool> isWater = triangleFlags(w, h, false);
    for(unsigned y = 8; y < 17; y++)
    {
        for(unsigned x = 8; x < 17; x++)
            setNode(isWater, x, y, w, true);
    }
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(w, h, isWater);
    const unsigned steps = shore.getNodeDistance(12, 12);
    BOOST_TEST(steps >= 3u);
    const float drop = graphicsMod::waterSurface::ShoreDistance::SMOOTHING_DROP;
    BOOST_TEST(shore.getSmoothDistance(12, 12) >= float(steps) - drop - 1e-4f);
    RTTR_FOREACH_PT(MapPoint, MapExtent(w, h))
        BOOST_TEST(shore.getSmoothDistance(pt.x, pt.y) >= float(shore.getNodeDistance(pt.x, pt.y)) - drop - 1e-4f);
}

BOOST_AUTO_TEST_CASE(WaveTrainsWrapWithTheMap)
{
    const double twoPi = 6.283185307179586;
    for(const std::array<float, 2> period :
        {std::array<float, 2>{{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}},
         std::array<float, 2>{{40 * 56.f, 256 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}}})
    {
        const auto k = graphicsMod::waterSurface::getTrainK(period);
        BOOST_TEST((k[0] != 0.f || k[1] != 0.f));
        for(unsigned i = 0; i < 2; i++)
        {
            // Whole number of waves across the map
            const double waves = k[i] * period[i] / twoPi;
            BOOST_TEST(std::abs(waves - std::round(waves)) < 1e-3);
        }
        const double wavePx = twoPi / std::hypot(k[0], k[1]);
        BOOST_TEST(wavePx > 40.);
        BOOST_TEST(wavePx < 100.);
        for(const double t : {0., 1., 3600., 1e6})
        {
            const float phase = graphicsMod::waterSurface::getTrainPhase(k, t);
            BOOST_TEST(phase >= 0.f);
            BOOST_TEST(phase < float(twoPi));
        }
        for(const graphicsMod::waterSurface::WaveLayer& layer : graphicsMod::waterSurface::getTrainLayers())
        {
            const auto cells = graphicsMod::waterSurface::getCells(layer, period);
            BOOST_TEST(cells[0] >= 1.f);
            BOOST_TEST(cells[1] >= 1.f);
        }
    }
}

BOOST_AUTO_TEST_CASE(SwellOfTheOpenSea)
{
    // water_waves 3: every wave of the swell wraps with the map, is long and keeps its phase and drift in range
    const double twoPi = 6.283185307179586;
    for(const auto& period : {std::array<float, 2>{{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}},
                              std::array<float, 2>{{40 * 56.f, 256 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}}})
    {
        const auto k = graphicsMod::waterSurface::getSwellK(period);
        for(unsigned w = 0; w < graphicsMod::waterSurface::NUM_SWELL_WAVES; w++)
        {
            BOOST_TEST((k[2 * w] != 0.f || k[2 * w + 1] != 0.f));
            for(unsigned i = 0; i < 2; i++)
            {
                const double waves = k[2 * w + i] * period[i] / twoPi;
                BOOST_TEST(std::abs(waves - std::round(waves)) < 1e-3);
            }
            const double wavePx = twoPi / std::hypot(k[2 * w], k[2 * w + 1]);
            BOOST_TEST(wavePx > 50.);
            BOOST_TEST(wavePx < 250.);
        }
        for(const double t : {0., 1., 3600., 1e6})
        {
            for(const float phase : graphicsMod::waterSurface::getSwellPhases(k, t))
            {
                BOOST_TEST(phase >= 0.f);
                BOOST_TEST(phase < float(twoPi));
            }
            const auto drift = graphicsMod::waterSurface::getSwellDrift(period, t);
            for(unsigned i = 0; i < 2; i++)
            {
                BOOST_TEST(drift[i] >= 0.f);
                BOOST_TEST(drift[i] <= period[i]);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(SwellCapsSteadyWhereTheDriftWraps)
{
    // water_waves 3: the whitecaps are drawn at the stretched position q = M (ground - drift) + shift (swellCapFoam,
    // M stretches along the mean direction of the swell). The drift wraps around the map, M of a whole map is no whole
    // map: q must still move on steadily up to whole maps (the foam wraps with the map, also right after the start,
    // where the drift running backwards wraps at once), and the shift is 0 in the first round of the drift across the
    // map (the foam as before)
    for(const auto& period : {std::array<float, 2>{{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}},
                              std::array<float, 2>{{40 * 56.f, 256 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}}})
    {
        const auto k = graphicsMod::waterSurface::getSwellK(period);
        std::array<double, 2> dir = {{0., 0.}};
        for(unsigned w = 0; w < graphicsMod::waterSurface::NUM_SWELL_WAVES; w++)
        {
            dir[0] += k[2 * w];
            dir[1] += k[2 * w + 1];
        }
        const double len = std::hypot(dir[0], dir[1]);
        dir = {{dir[0] / len, dir[1] / len}};
        const auto stretched = [&](const std::array<double, 2>& ground, double t) {
            const auto drift = graphicsMod::waterSurface::getSwellDrift(period, t);
            const auto shift = graphicsMod::waterSurface::getSwellCapShift(k, period, t);
            const std::array<double, 2> p = {{ground[0] - drift[0], ground[1] - drift[1]}};
            const double along = (p[0] * dir[0] + p[1] * dir[1]) * (graphicsMod::waterSurface::SWELL_CAP_STRETCH - 1.);
            return std::array<double, 2>{{p[0] + dir[0] * along + shift[0], p[1] + dir[1] * along + shift[1]}};
        };
        for(const double t : {0.05, 1., 60.})
        {
            const auto shift = graphicsMod::waterSurface::getSwellCapShift(k, period, t);
            BOOST_TEST(shift[0] == 0.f);
            BOOST_TEST(shift[1] == 0.f);
        }
        std::array<unsigned, 2> wraps = {{0, 0}};
        bool shiftInMap = true;
        double maxMove = 0.;
        const double step = 0.25;
        for(double t = 0.; t < 7200.; t += step)
        {
            const auto d0 = graphicsMod::waterSurface::getSwellDrift(period, t);
            const auto d1 = graphicsMod::waterSurface::getSwellDrift(period, t + step);
            const auto shift = graphicsMod::waterSurface::getSwellCapShift(k, period, t + step);
            for(unsigned i = 0; i < 2; i++)
            {
                shiftInMap = shiftInMap && shift[i] >= 0.f && shift[i] <= period[i];
                if(std::abs(d1[i] - d0[i]) > period[i] / 2)
                    wraps[i]++;
            }
            for(const auto& ground : {std::array<double, 2>{{100., 200.}}, std::array<double, 2>{{3000., 1500.}}})
            {
                const auto q0 = stretched(ground, t);
                const auto q1 = stretched(ground, t + step);
                // (moved by a few pixels, up to whole maps)
                for(unsigned i = 0; i < 2; i++)
                    maxMove = std::max(maxMove, std::abs(std::remainder(q1[i] - q0[i], double(period[i]))));
            }
        }
        BOOST_TEST(shiftInMap);
        BOOST_TEST(maxMove < 10.);
        BOOST_TEST(wraps[0] >= 1u);
        BOOST_TEST(wraps[1] >= 1u);
    }
}

BOOST_AUTO_TEST_CASE(NaturalSeaLayers)
{
    // water_style 3: the layers of the depth stand still and are large, those of the caustics drift slowly and are
    // small; all wrap with the map
    const std::array<float, 2> period = {{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    const auto& layers = graphicsMod::waterSurface::getSeaLayers();
    for(unsigned k = 0; k < graphicsMod::waterSurface::NUM_SEA_LAYERS; k++)
    {
        const graphicsMod::waterSurface::WaveLayer& layer = layers[k];
        const auto cells = graphicsMod::waterSurface::getCells(layer, period);
        BOOST_TEST(cells[0] >= 1.f);
        BOOST_TEST(cells[1] >= 1.f);
        const float speed = std::hypot(layer.motion[0], layer.motion[1]);
        if(k < 2)
        {
            BOOST_TEST(layer.cellSize >= 200.f);
            BOOST_TEST(speed == 0.f);
        } else
        {
            BOOST_TEST(layer.cellSize <= 60.f);
            BOOST_TEST(speed > 0.f);
            BOOST_TEST(speed < 8.f);
            const auto shift = graphicsMod::waterSurface::getShift(layer, cells, period, 1e6);
            BOOST_TEST(shift[0] >= 0.f);
            BOOST_TEST(shift[0] < cells[0]);
        }
    }
    BOOST_TEST(graphicsMod::waterSurface::SEA_STYLE == graphicsMod::waterSurface::MAX_STYLE);
}

BOOST_AUTO_TEST_CASE(ShoreDistanceAroundIsland)
{
    // Land triangles of node (5, 4) (even row): corners are the node, SW (4, 5), SE (5, 5), E (6, 4)
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(12, 10, waterExcept(12, 10, {{5, 4}}));
    BOOST_TEST(shore.getNodeDistance(5, 4) == 0u);
    BOOST_TEST(shore.getNodeDistance(4, 5) == 0u);
    BOOST_TEST(shore.getNodeDistance(5, 5) == 0u);
    BOOST_TEST(shore.getNodeDistance(6, 4) == 0u);
    // Direct neighbours of the land corners
    BOOST_TEST(shore.getNodeDistance(4, 4) == 1u);
    BOOST_TEST(shore.getNodeDistance(7, 4) == 1u);
    BOOST_TEST(shore.getNodeDistance(5, 6) == 1u);
    BOOST_TEST(shore.getNodeDistance(8, 4) == 2u);
    BOOST_TEST(shore.getNodeDistance(0, 0) > 2u);
    BOOST_TEST(shore.getNodeDistance(0, 0) <= graphicsMod::waterSurface::ShoreDistance::MAX_DISTANCE);
    // Corner values of the land node: triangle 0 (node, SW, SE) all at the shore
    const unsigned tri = firstTriangle(5, 4, 12);
    for(unsigned i = 0; i < CORNERS_PER_TRIANGLE; i++)
        BOOST_TEST(shore.getCornerValues()[tri * CORNERS_PER_TRIANGLE + i] == 0.f);
}

BOOST_AUTO_TEST_CASE(ShoreDistanceWrapsAround)
{
    // Land at the left border: water at the right border of the same row is close to the shore
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(10, 8, waterExcept(10, 8, {{0, 2}}));
    BOOST_TEST(shore.getNodeDistance(9, 2) == 1u);
    BOOST_TEST(shore.getNodeDistance(9, 3) == 0u); // south west corner of (0, 2) wraps to the right border
    BOOST_TEST(shore.getNodeDistance(0, 1) == 1u); // north east of (0, 2)
    BOOST_CHECK_THROW(shore.build(10, 8, std::vector<bool>(3)), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(WavesWrapWithTheMap)
{
    const std::array<float, 2> period = {{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    for(const graphicsMod::waterSurface::WaveLayer& layer : graphicsMod::waterSurface::getWaveLayers())
    {
        const auto cells = graphicsMod::waterSurface::getCells(layer, period);
        const float n = layer.rotation[0] * layer.rotation[0] + layer.rotation[1] * layer.rotation[1];
        // Rotated lattice (not along the axes)
        BOOST_TEST(layer.rotation[0] != 0.f);
        BOOST_TEST(layer.rotation[1] != 0.f);
        for(unsigned i = 0; i < 2; i++)
        {
            BOOST_TEST(cells[i] >= n);
            // Whole number of base units, a multiple of p^2 + q^2: the rotated lattice repeats with the map
            BOOST_TEST(cells[i] == std::round(cells[i]));
            BOOST_TEST(std::fmod(cells[i], n) == 0.f);
            // Cell size stays close to the wave length
            BOOST_TEST(std::abs(std::sqrt(n) * period[i] / cells[i] - layer.cellSize) <= layer.cellSize * 0.5f);
        }
        BOOST_TEST(std::abs(graphicsMod::worldNoise::getCellPx(layer.rotation, cells, period) - layer.cellSize)
                   <= layer.cellSize * 0.5f);
        // The shift stays within one period of cells, also after a long time, and moves continuously
        for(const double t : {0., 1., 3600., 1e6})
        {
            const auto shift = graphicsMod::waterSurface::getShift(layer, cells, period, t);
            for(unsigned i = 0; i < 2; i++)
            {
                BOOST_TEST(shift[i] >= 0.f);
                BOOST_TEST(shift[i] < cells[i]);
            }
        }
        const auto a = graphicsMod::waterSurface::getShift(layer, cells, period, 10.);
        const auto b = graphicsMod::waterSurface::getShift(layer, cells, period, 10.1);
        // 0.1 s: drift in cells, possibly wrapped
        for(unsigned i = 0; i < 2; i++)
        {
            const float expected = static_cast<float>(0.1 * layer.motion[i] * cells[i] / period[i]);
            float d = b[i] - a[i];
            if(d > cells[i] / 2)
                d -= cells[i];
            if(d < -cells[i] / 2)
                d += cells[i];
            BOOST_TEST(std::abs(d - expected) < 1e-4f);
        }
    }
}

BOOST_AUTO_TEST_CASE(WaveLayersRotatedDifferently)
{
    // Angles of the lattices modulo 90 degrees differ between all wave layers, so no axis is shared
    const auto& layers = graphicsMod::waterSurface::getWaveLayers();
    std::vector<double> angles;
    for(const auto& layer : layers)
    {
        double a = std::atan2(layer.rotation[0], layer.rotation[1]) * 180. / 3.141592653589793;
        a = std::fmod(a + 360., 90.);
        BOOST_TEST(a > 5.);
        BOOST_TEST(a < 85.);
        for(const double b : angles)
            BOOST_TEST(std::abs(a - b) > 5.);
        angles.push_back(a);
    }
}

BOOST_AUTO_TEST_CASE(WorldNoiseLatticeWrapsWithTheMap)
{
    // Rotated lattice spanned by (q, p) and (-p, q): the map period (base, 0) and (0, base) are lattice vectors
    for(const std::array<float, 2> rot :
        {std::array<float, 2>{{1.f, 2.f}}, std::array<float, 2>{{-2.f, 3.f}}, std::array<float, 2>{{-1.f, 3.f}}})
    {
        for(const std::array<float, 2> period :
            {std::array<float, 2>{{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}},
             std::array<float, 2>{{32 * 56.f, 32 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}}})
        {
            for(const float cell : {5.f, 83.f, 380.f})
            {
                const auto base = graphicsMod::worldNoise::getBase(cell, rot, period);
                const float n = rot[0] * rot[0] + rot[1] * rot[1];
                for(unsigned i = 0; i < 2; i++)
                {
                    // Lattice coordinates of the period vector are whole numbers
                    const std::array<float, 2> v = {{i == 0 ? base[0] : 0.f, i == 1 ? base[1] : 0.f}};
                    const float a = (rot[1] * v[0] + rot[0] * v[1]) / n;
                    const float b = (rot[1] * v[1] - rot[0] * v[0]) / n;
                    BOOST_TEST(a == std::round(a));
                    BOOST_TEST(b == std::round(b));
                }
            }
        }
    }
    // The functions for the shaders, inserted after their version line (so without one)
    const glslTest::Interface glsl = glslTest::parse(graphicsMod::worldNoise::getGlsl());
    BOOST_TEST(glsl.functions.count("worldNoise") == 1u);
    BOOST_TEST(glsl.version == 0u);
}

BOOST_AUTO_TEST_CASE(WorldNoiseBakeMatchesTheNoise)
{
    // The baked grid (read with linear filtering by the water shader) follows the noise and wraps with the map
    const std::array<float, 2> period = {{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    const std::array<float, 2> rot = {{1.f, 3.f}};
    const auto base = graphicsMod::worldNoise::getBase(41.f, rot, period);
    const float n = rot[0] * rot[0] + rot[1] * rot[1];
    const unsigned w = static_cast<unsigned>(std::ceil(base[0] * 8.f / std::sqrt(n)));
    const unsigned h = static_cast<unsigned>(std::ceil(base[1] * 8.f / std::sqrt(n)));
    const auto grid = graphicsMod::worldNoise::bake(base, rot, w, h);
    BOOST_REQUIRE_EQUAL(grid.size(), static_cast<size_t>(w) * h);
    // Texel centers: the grid holds the noise there up to the byte
    double worst = 0;
    for(unsigned j = 0; j < h; j += 7)
        for(unsigned i = 0; i < w; i += 5)
        {
            const std::array<float, 2> b = {{(i + 0.5f) / w * base[0], (j + 0.5f) / h * base[1]}};
            const float v = graphicsMod::worldNoise::evaluate(b, base, rot);
            BOOST_TEST(std::abs(v) < graphicsMod::worldNoise::BAKE_RANGE);
            const float baked =
              (grid[static_cast<size_t>(j) * w + i] / 255.f * 2.f - 1.f) * graphicsMod::worldNoise::BAKE_RANGE;
            worst = std::max<double>(worst, std::abs(baked - v));
        }
    BOOST_TEST(worst < 0.5 * 2 * graphicsMod::worldNoise::BAKE_RANGE / 255. + 1e-4);
    // Between the texels (bilinear, as the hardware reads it): small error against the noise itself
    double between = 0;
    for(unsigned j = 1; j + 1 < h; j += 11)
        for(unsigned i = 1; i + 1 < w; i += 13)
        {
            const std::array<float, 2> b = {
              {(i + 1.f) / w * base[0], (j + 1.f) / h * base[1]}}; // halfway between two texels
            const auto at = [&](unsigned x, unsigned y) { return grid[static_cast<size_t>(y) * w + x] / 255.f; };
            const float lin = 0.25f * (at(i, j) + at(i + 1, j) + at(i, j + 1) + at(i + 1, j + 1));
            const float baked = (lin * 2.f - 1.f) * graphicsMod::worldNoise::BAKE_RANGE;
            between = std::max<double>(between, std::abs(baked - graphicsMod::worldNoise::evaluate(b, base, rot)));
        }
    BOOST_TEST(between < 0.06);
    // Wraps: the noise one period further is the same
    const std::array<float, 2> b = {{base[0] * 0.3f, base[1] * 0.6f}};
    BOOST_TEST(std::abs(graphicsMod::worldNoise::evaluate(b, base, rot)
                        - graphicsMod::worldNoise::evaluate({{b[0] + base[0], b[1] + base[1]}}, base, rot))
               < 1e-3);
}

BOOST_AUTO_TEST_CASE(ShadersAndSwitch)
{
    graphicsMod::waterSurface::setEnabled(false);
    BOOST_TEST(!graphicsMod::waterSurface::getInfo().enabled);
    graphicsMod::waterSurface::setEnabled(true);
    BOOST_TEST(graphicsMod::waterSurface::getInfo().enabled);
    BOOST_TEST(graphicsMod::waterSurface::getDepth()
               == static_cast<unsigned>(graphicsMod::reg::entry(graphicsMod::reg::Key::water_depth).defaultValue));
    graphicsMod::waterSurface::setStyle(7);
    BOOST_TEST(graphicsMod::waterSurface::getStyle() == graphicsMod::waterSurface::MAX_STYLE);
    graphicsMod::waterSurface::setWaves(9);
    BOOST_TEST(graphicsMod::waterSurface::getWaves() == graphicsMod::waterSurface::MAX_WAVES);
    BOOST_TEST(graphicsMod::waterSurface::getInfo().waves == graphicsMod::waterSurface::MAX_WAVES);
    graphicsMod::waterSurface::setDepth(0);
    BOOST_TEST(graphicsMod::waterSurface::getDepth() == graphicsMod::waterSurface::MIN_DEPTH);
    graphicsMod::waterSurface::setDepth(5);
    BOOST_TEST(graphicsMod::waterSurface::getInfo().depth == graphicsMod::waterSurface::MAX_DEPTH);
}

BOOST_AUTO_TEST_CASE(WaterwayLine)
{
    using namespace graphicsMod::waterSurface;
    // Thin at every zoom, a bit wider and less opaque zoomed in, still visible zoomed out
    BOOST_TEST(getWaterwayWidthPx(0.5f) >= 1.f);
    BOOST_TEST(getWaterwayWidthPx(0.5f) < getWaterwayWidthPx(1.f));
    BOOST_TEST(getWaterwayWidthPx(1.f) < getWaterwayWidthPx(3.f));
    BOOST_TEST(getWaterwayWidthPx(3.f) <= 3.2f);
    BOOST_TEST(getWaterwayOpacity(0.5f) > getWaterwayOpacity(1.f));
    BOOST_TEST(getWaterwayOpacity(1.f) > getWaterwayOpacity(3.f));
    BOOST_TEST(getWaterwayOpacity(3.f) >= 0.45f);
    BOOST_TEST(getWaterwayOpacity(0.5f) < 1.f);
    // Stage 1 (default) halves the opacity, stage 0 keeps it
    BOOST_TEST(graphicsMod::reg::entry(graphicsMod::reg::Key::water_route_alpha).defaultValue == 1);
    const unsigned routeAlpha = getRouteAlpha();
    BOOST_TEST(ROUTE_ALPHA_STAGES[0] == 1.f);
    BOOST_TEST(ROUTE_ALPHA_STAGES[MAX_ROUTE_ALPHA] == 0.5f);
    setRouteAlpha(7);
    BOOST_TEST(getRouteAlpha() == MAX_ROUTE_ALPHA);
    setRouteAlpha(routeAlpha);
    // Horizontal (56 px) and diagonal (28, 28) segments get dashes of about the same period
    const unsigned horizontal = getWaterwayDashes(56.f);
    const unsigned diagonal = getWaterwayDashes(std::sqrt(2.f) * 28.f);
    BOOST_TEST(horizontal == 4u);
    BOOST_TEST(diagonal == 3u);
    BOOST_TEST(std::abs(56.f / horizontal - std::sqrt(2.f) * 28.f / diagonal) < 1.5f);
    BOOST_TEST(getWaterwayDashes(0.f) == 1u);
    // Zoomed out the period grows so dashes stay at least WATERWAY_MIN_PERIOD_SCREEN_PX long on screen
    BOOST_TEST(getWaterwayDashPeriod(1.f) == WATERWAY_DASH_PX);
    BOOST_TEST(getWaterwayDashPeriod(3.f) == WATERWAY_DASH_PX);
    BOOST_TEST(getWaterwayDashPeriod(0.5f) == 2.f * WATERWAY_MIN_PERIOD_SCREEN_PX);
    BOOST_TEST(getWaterwayDashes(56.f, getWaterwayDashPeriod(0.5f)) == 3u);
    BOOST_TEST(getWaterwayDashes(std::sqrt(2.f) * 28.f, getWaterwayDashPeriod(0.5f)) == 2u);

    // Quads around the route, parameter fixed to the segment (not to the view). The two segments meet at (156, 50):
    // that bend is rounded, the free ends are not.
    const std::vector<WaterwaySegment> segments = {{{{100.f, 50.f}}, {{156.f, 50.f}}, 0.4f, 0.6f},
                                                   {{{156.f, 50.f}}, {{128.f, 78.f}}, 0.6f, 0.5f},
                                                   {{{10.f, 10.f}}, {{10.f, 10.f}}, 0.5f, 0.5f}};
    const std::vector<WaterwayVertex> straight = buildWaterwayQuads(segments, 2.f, WATERWAY_DASH_PX, 0.f);
    BOOST_TEST_REQUIRE(straight.size() == 8u); // not rounded: one quad per segment, the empty segment is skipped
    BOOST_TEST(straight[0].t == 0.f);
    BOOST_TEST(straight[2].t == 1.f);
    BOOST_TEST(straight[0].length == 56.f);
    BOOST_TEST(straight[0].dashes == 4.f);
    BOOST_TEST(straight[0].x == 100.f);
    BOOST_TEST(std::abs(straight[0].y - 48.f) < 1e-4f);
    BOOST_TEST(std::abs(straight[1].y - 52.f) < 1e-4f);
    BOOST_TEST(straight[0].across == -2.f);
    BOOST_TEST(straight[1].across == 2.f);
    BOOST_TEST(straight[0].r == 0.4f);
    BOOST_TEST(straight[3].g == 0.6f);
    // Across the diagonal: perpendicular offsets of the given extent
    const float ox = straight[4].x - 156.f, oy = straight[4].y - 50.f;
    BOOST_TEST(std::abs(std::sqrt(ox * ox + oy * oy) - 2.f) < 1e-4f);
    BOOST_TEST(std::abs(ox * -28.f + oy * 28.f) < 1e-3f);

    const std::vector<WaterwayVertex> quads = buildWaterwayQuads(segments, 2.f);
    BOOST_TEST_REQUIRE(quads.size() > 8u);
    BOOST_TEST_REQUIRE(quads.size() % 4 == 0u);
    // Free ends unchanged, the along parameter runs from 0 to 1 per segment and never backwards
    BOOST_TEST(quads[0].x == 100.f);
    BOOST_TEST(quads[0].t == 0.f);
    float lastT = 0.f;
    unsigned firstOfSecond = 0;
    for(unsigned i = 0; i < quads.size(); i += 4)
    {
        if(quads[i].length != 56.f)
        {
            firstOfSecond = i;
            break;
        }
        BOOST_TEST(quads[i].t >= lastT);
        BOOST_TEST(quads[i + 2].t >= quads[i].t);
        lastT = quads[i + 2].t;
    }
    BOOST_TEST_REQUIRE(firstOfSecond > 0u);
    BOOST_TEST(lastT == 1.f);
    // Both segments meet at the same two corners in the middle of the arc (no crack), a few pixels off the node
    const WaterwayVertex& endA = quads[firstOfSecond - 2];
    const WaterwayVertex& endB = quads[firstOfSecond - 1];
    const WaterwayVertex& startA = quads[firstOfSecond];
    const WaterwayVertex& startB = quads[firstOfSecond + 1];
    const bool same = (endA.x == startA.x && endA.y == startA.y && endB.x == startB.x && endB.y == startB.y)
                      || (endA.x == startB.x && endA.y == startB.y && endB.x == startA.x && endB.y == startA.y);
    BOOST_TEST(same);
    const float midX = 0.5f * (endA.x + endB.x) - 156.f, midY = 0.5f * (endA.y + endB.y) - 50.f;
    const float dev = std::sqrt(midX * midX + midY * midY);
    BOOST_TEST(dev > 0.5f);
    BOOST_TEST(dev < 4.f);
    BOOST_TEST(startA.t == 0.f);

    // The program of the line: the uniforms the drawing sets, the stages link
    const glslTest::Interface vs = glslTest::parse(getWaterwayVertexShader());
    const glslTest::Interface fs = glslTest::parse(getWaterwayFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(
      fs.getUniformNames()
        == (std::set<std::string>{"uColor", "uDashFill", "uHalfWidthPx", "uOpacity", "uPxPerWorld", "uShadeScale"}),
      boost::test_tools::per_element());
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty());
}

BOOST_AUTO_TEST_CASE(ShoreFlowPointsToTheShore)
{
    using namespace graphicsMod::waterSurface;
    // Land in the western column: the flow points west (towards it), in the middle of a channel it is short
    const unsigned w = 16, h = 8;
    std::vector<MapPoint> land;
    for(unsigned y = 0; y < h; y++)
    {
        land.emplace_back(0, y);
        land.emplace_back(8, y);
    }
    ShoreDistance shore;
    shore.build(w, h, waterExcept(w, h, land));
    const auto nearWest = shore.getNodeFlow(3, 4);
    BOOST_TEST(nearWest[0] < -0.3f);
    BOOST_TEST(std::abs(nearWest[1]) < 0.2f);
    const auto nearEast = shore.getNodeFlow(6, 4);
    BOOST_TEST(nearEast[0] > 0.3f);
    for(unsigned x = 0; x < w; x++)
    {
        const auto f = shore.getNodeFlow(x, 3);
        BOOST_TEST(std::sqrt(f[0] * f[0] + f[1] * f[1]) <= ShoreDistance::MAX_FLOW + 1e-4f);
    }
    // The shader gets (distance, flow, distance to land) per corner, appended triangles without flow
    BOOST_TEST(shore.getCornerAttributes().size() == 4u * shore.getCornerValues().size());
    BOOST_TEST(shore.getCornerAttributes()[4] == shore.getCornerValues()[1]);
    BOOST_TEST(shore.getCornerAttributes()[7] == shore.getCornerValues()[1]);
    shore.appendTriangles({0.f, 0.f, -1.f});
    BOOST_TEST(shore.getCornerAttributes().size() == 4u * shore.getCornerValues().size());
    BOOST_TEST(shore.getCornerAttributes().back() == -1.f);
    BOOST_TEST(shore.getCornerAttributes()[shore.getCornerAttributes().size() - 2] == 0.f);
    // Phase of the surge within [0, 1) after a long time
    BOOST_TEST(getFlowPhase(0.) == 0.f);
    BOOST_TEST(std::abs(getFlowPhase(FLOW_PERIOD_S * 2.5e6 + 0.5 * FLOW_PERIOD_S) - 0.5f) < 1e-3f);
    BOOST_TEST(getFlowPhase(-0.5) > 0.f);
    // The surge reaches only close to the shore
    BOOST_TEST(COAST_FULL_NODES < COAST_NODES);
    BOOST_TEST(COAST_NODES <= 1.f);
}

BOOST_AUTO_TEST_CASE(IceShoreKeepsTheWaterDeep)
{
    using namespace graphicsMod::waterSurface;
    // Land (beach) in column 0, ice in column 8: both are shores, but only the beach makes the water shallow
    const unsigned w = 16, h = 8;
    std::vector<MapPoint> land;
    for(unsigned y = 0; y < h; y++)
    {
        land.emplace_back(0, y);
        land.emplace_back(8, y);
    }
    std::vector<bool> isIce = triangleFlags(w, h, false);
    for(unsigned y = 0; y < h; y++)
        setNode(isIce, 8, y, w, true);
    ShoreDistance shore;
    shore.build(w, h, waterExcept(w, h, land), isIce);
    ShoreDistance noIce;
    noIce.build(w, h, waterExcept(w, h, land));
    // Distance (flow, foam) as without ice
    for(unsigned x = 0; x < w; x++)
        BOOST_TEST(shore.getSmoothDistance(x, 4) == noIce.getSmoothDistance(x, 4));
    // Next to the beach shallow, next to the ice further out
    BOOST_TEST(shore.getSmoothLandDistance(1, 4) < 1.5f);
    BOOST_TEST(shore.getSmoothLandDistance(9, 4) > noIce.getSmoothLandDistance(9, 4) + 3.f);
    BOOST_TEST(shore.getSmoothLandDistance(8, 4) > 3.f);
    // Without ice the distance to land is the distance
    for(unsigned x = 0; x < w; x++)
        BOOST_TEST(noIce.getSmoothLandDistance(x, 4) == noIce.getSmoothDistance(x, 4));
    // (attributes per corner: distance, flow, distance to land)
    constexpr unsigned attributesPerCorner = 4;
    BOOST_TEST(shore.getCornerAttributes()[firstTriangle(9, 4, w) * CORNERS_PER_TRIANGLE * attributesPerCorner + 3]
               > 3.f / ShoreDistance::UNIT_DISTANCE);
    BOOST_CHECK_THROW(shore.build(w, h, waterExcept(w, h, land), std::vector<bool>(3)), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(WaterProfilesPerLandscape)
{
    using namespace graphicsMod::waterSurface;
    // Greenland with the base look (form and strength exactly 1, motion 20 % slower), winter calmer,
    // wasteland mud: much slower, no trains, no foam
    const WaterProfile& green = getProfile(Landscape::Greenland);
    BOOST_TEST(green.waveHeight == 1.f);
    BOOST_TEST(green.trains == 1.f);
    BOOST_TEST(green.foam == 1.f);
    BOOST_TEST(green.speed == 0.8);
    BOOST_TEST(!green.mud);
    const WaterProfile& winter = getProfile(Landscape::Winter);
    BOOST_TEST(!winter.mud);
    BOOST_TEST(winter.waveHeight < 1.f);
    BOOST_TEST(winter.trains < 1.f);
    BOOST_TEST(winter.foam < 1.f);
    BOOST_TEST(winter.speed <= 1.);
    const WaterProfile& mud = getProfile(Landscape::Wasteland);
    BOOST_TEST(mud.mud);
    BOOST_TEST(mud.speed <= 0.5);
    BOOST_TEST(mud.speed > 0.2);
    BOOST_TEST(mud.flow == 0.);
    BOOST_TEST(green.flow == 1.);
    BOOST_TEST(winter.flow < 1.);
    BOOST_TEST(mud.trains == 0.f);
    BOOST_TEST(mud.foam == 0.f);
    // Calm strip along ice and the brightness of the mud
    BOOST_TEST(ICE_CALM_NODES > 0.f);
    BOOST_TEST(ICE_CALM_NODES < COAST_NODES);
    BOOST_TEST(MUD_BRIGHTNESS > 1.f);
    // Slower drift: the same layer moves less in the same time
    const WaveLayer& layer = getWaveLayers()[0];
    const std::array<float, 2> period = {{56.f * 64.f, 28.f * 64.f * graphicsMod::frame::GROUND_Y_SCALE}};
    const auto cells = getCells(layer, period);
    const auto water = getShift(layer, cells, period, 1.);
    const auto slow = getShift(layer, cells, period, mud.speed);
    BOOST_TEST(std::abs(slow[0]) < std::abs(water[0]));
}

BOOST_AUTO_TEST_CASE(CoastProfilesPerShore)
{
    using namespace graphicsMod::waterSurface;
    // Readable as not buildable: no profile moves the water line more than SHORE_EDGE_MAX_REACH (at most half a node)
    BOOST_TEST(SHORE_EDGE_MAX_REACH <= 0.5f);
    for(const Landscape l : {Landscape::Greenland, Landscape::Winter, Landscape::Wasteland})
    {
        for(const ShoreKind k : {ShoreKind::Sand, ShoreKind::Land, ShoreKind::Ice})
        {
            const CoastProfile& c = getCoastProfile(l, k);
            BOOST_TEST(getShoreReach(c) <= SHORE_EDGE_MAX_REACH + 1e-6f);
            BOOST_TEST(c.soft > 0.f);
            BOOST_TEST(c.line >= 0.45f);
            BOOST_TEST(c.line <= 0.55f);
        }
    }
    // The snow shore of the winter (water_surf_winter) is mixed in over the land profile: the same bounds
    BOOST_TEST(getShoreReach(COAST_SNOW) <= SHORE_EDGE_MAX_REACH + 1e-6f);
    BOOST_TEST(COAST_SNOW.soft > 0.f);
    BOOST_TEST(COAST_SNOW.broken == 0.f);
    // Greenland: the beach flat and scattered with a wide wet band and a far surge, grass steep and
    // short with a bank; winter keeps its base shores of land and gets the lip of ice
    const CoastProfile& sand = getCoastProfile(Landscape::Greenland, ShoreKind::Sand);
    const CoastProfile& grass = getCoastProfile(Landscape::Greenland, ShoreKind::Land);
    BOOST_TEST(sand.scatter == 1.f);
    BOOST_TEST(sand.film > 0.f);
    // (grass: a wider, irregular damp zone on the land side: the water line was too clean)
    BOOST_TEST(grass.wet > sand.wet);
    BOOST_TEST(sand.run > grass.run);
    BOOST_TEST(grass.soft < sand.soft);
    BOOST_TEST(grass.bank > 0.f);
    BOOST_TEST(sand.bank == 0.f);
    const CoastProfile& winterLand = getCoastProfile(Landscape::Winter, ShoreKind::Land);
    BOOST_TEST(winterLand.line == COAST_RELEASED.line);
    BOOST_TEST(winterLand.amp == COAST_RELEASED.amp);
    BOOST_TEST(winterLand.scatter == 0.f);
    BOOST_TEST(getCoastProfile(Landscape::Winter, ShoreKind::Sand).wet == COAST_RELEASED.wet);
    const CoastProfile& ice = getCoastProfile(Landscape::Winter, ShoreKind::Ice);
    BOOST_TEST(ice.lip > 0.f);
    BOOST_TEST(ice.run == 0.f);
    BOOST_TEST(ice.wet == 0.f);
    BOOST_TEST(ice.foam == 0.f);
    BOOST_TEST(ice.soft < winterLand.soft);
    // Only ice follows the triangle edges and breaks
    BOOST_TEST(ice.broken == 1.f);
    BOOST_TEST(sand.broken == 0.f);
    BOOST_TEST(grass.broken == 0.f);
    BOOST_TEST(winterLand.broken == 0.f);
    // The vertex carries the share of sand for the shader
    ShoreDistance shore;
    std::vector<bool> isWater = triangleFlags(8, 8, false);
    setRows(isWater, 4, 8, 8, true);
    shore.build(8, 8, isWater);
    ShoreEdgeLayer layer{};
    layer.value = {{0.5f, 0.5f, 1.f}};
    layer.below = {{1.f, 1.f, 1.f}};
    layer.sand = {{1.f, 0.5f, 0.f}};
    layer.edges = {{0, 1, -1}};
    std::vector<ShoreEdgeVertex> out;
    appendShoreEdge(out, shore, 70, layer, {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}}, {{0.5f, 0.5f, 0.5f}});
    BOOST_TEST(out.size() == 3u);
    BOOST_TEST(out[1].sand == 0.5f);
    BOOST_TEST(out[0].edges == packShoreEdges(layer.edges));
    // (triangle 70 is the first of its node, land)
    BOOST_TEST(out[2].cell == 0.f);
    BOOST_TEST(out[1].rays2 == 0.f);
    layer.rays = {{1u, 6u, 63u}};
    layer.water = true;
    out.clear();
    appendShoreEdge(out, shore, 71, layer, {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}}, {{0.5f, 0.5f, 0.5f}});
    BOOST_TEST(out[0].cell == 3.f);
    BOOST_TEST(out[2].rays1 == 6.f);
    BOOST_TEST(out[1].rays2 == 63.f);
}

BOOST_AUTO_TEST_CASE(IceEdgeFollowsTheBorder)
{
    using namespace graphicsMod::waterSurface;
    // Straight shore: rows 0-3 land, 4-7 water. A node in row 4 has land above (sectors north west to north east)
    // and water below: the edges west and east lie on the border.
    std::vector<bool> isWater = triangleFlags(8, 8, false);
    setRows(isWater, 4, 8, 8, true);
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, isWater, 3, 4) == ((1u << 0) | (1u << 3)));
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, isWater, 3, 2) == 0u);
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, isWater, 3, 6) == 0u);
    // One land triangle (the second of node (3, 5): node, south east, east) in the water: its three edges
    std::vector<bool> lake = triangleFlags(8, 8, true);
    lake[firstTriangle(3, 5, 8) + 1] = false;
    // (node: edges east and south east; row 5 is odd, so its south east neighbour is (4, 6), its east (4, 5))
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, lake, 3, 5) == ((1u << 0) | (1u << 1)));
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, lake, 4, 6) == ((1u << 4) | (1u << 5)));
    BOOST_TEST(graphicsMod::triangleBorder::getRays(8, 8, lake, 4, 5) == ((1u << 2) | (1u << 3)));

    // Pseudo random water: the distance agrees on both sides of every edge (as far as the line can get), what is not
    // water never shows water, nodes on the border keep ice around them
    const unsigned w = 10, h = 10;
    std::vector<bool> water = triangleFlags(w, h, false);
    unsigned seed = 12345;
    for(unsigned t = 0; t < water.size(); t++)
    {
        seed = seed * 1103515245u + 12345u;
        water[t] = (seed >> 16) % 3u != 0u;
    }
    const auto raysOf = [&](unsigned x, unsigned y) {
        return graphicsMod::triangleBorder::getRays(w, h, water, x % w, (y + h) % h);
    };
    // Corners of the triangles of node (x, y) as in RttR
    const auto corners = [&](unsigned x, unsigned y, bool second) {
        const unsigned sx = (y & 1u) ? x : x + w - 1, ex = x + 1;
        return second ? std::array<unsigned, 3>{{raysOf(x, y), raysOf(sx + 1, y + 1), raysOf(ex, y)}} :
                        std::array<unsigned, 3>{{raysOf(x, y), raysOf(sx, y + 1), raysOf(sx + 1, y + 1)}};
    };
    const float reach = 0.4f;
    const auto clip = [&](float v) { return std::clamp(v, -reach, reach); };
    unsigned borderNodes = 0;
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            const unsigned t0 = firstTriangle(x, y, w);
            const auto c0 = corners(x, y, false), c1 = corners(x, y, true);
            const auto cE = corners(x + 1, y, false);
            const bool wE = water[firstTriangle((x + 1) % w, y, w)];
            for(float t = 0.f; t <= 1.f; t += 0.125f)
            {
                // Edge node - south east between the two triangles of the node
                const float a = getShoreSignedDistance(false, water[t0], c0, {{1.f - t, 0.f, t}});
                const float b = getShoreSignedDistance(true, water[t0 + 1], c1, {{1.f - t, t, 0.f}});
                BOOST_TEST(std::abs(clip(a) - clip(b)) < 1e-5f);
                // Edge south east - east between the second triangle and the first of the east node
                const float c = getShoreSignedDistance(true, water[t0 + 1], c1, {{0.f, 1.f - t, t}});
                const float d = getShoreSignedDistance(false, wE, cE, {{t, 1.f - t, 0.f}});
                BOOST_TEST(std::abs(clip(c) - clip(d)) < 1e-5f);
                for(const bool second : {false, true})
                {
                    if(!water[t0 + second])
                    {
                        const auto& cs = second ? c1 : c0;
                        BOOST_TEST(getShoreSignedDistance(second, false, cs, {{1.f - t, 0.5f * t, 0.5f * t}}) <= 0.f);
                    }
                }
            }
            if(c0[0])
            {
                borderNodes++;
                BOOST_TEST(getShoreSignedDistance(false, water[t0], c0, {{1.f, 0.f, 0.f}}) <= -ICE_NODE_RADIUS + 1e-6f);
            }
        }
    }
    BOOST_TEST(borderNodes > 10u);
    // Close to the border and small: the line of ice stays near the logical border, well within
    // what the soft water line may reach
    BOOST_TEST(getIceEdgeReach() <= 0.25f);
    const CoastProfile& ice = getCoastProfile(Landscape::Winter, ShoreKind::Ice);
    BOOST_TEST(getShoreReach(ice) <= SHORE_EDGE_MAX_REACH);
    BOOST_TEST(getShoreReach(ice) >= getIceEdgeReach());
    for(const IceBreak& b : ICE_BREAKS)
        BOOST_TEST(b.amp > 0.f);
}

BOOST_AUTO_TEST_CASE(SwampJoinsTheWater)
{
    using namespace graphicsMod::waterSurface;
    // 8 x 12 nodes: rows 0-1 land, rows 2-6 swamp, rows 7-11 water (the swamp counts as water: one
    // surface with the water, only its color and motion differ)
    constexpr unsigned w = 8, h = 12;
    std::vector<bool> isWater = triangleFlags(w, h, false), isSwamp = triangleFlags(w, h, false);
    setRows(isWater, 2, h, w, true);
    setRows(isSwamp, 2, 7, w, true);
    ShoreDistance plain;
    plain.build(w, h, isWater);
    BOOST_TEST(!plain.hasSwamp());
    BOOST_TEST(plain.getNodeSwamp(3, 3) == 0.f);
    BOOST_TEST(plain.getCornerSwamp().empty());
    ShoreDistance shore;
    shore.build(w, h, isWater, std::vector<bool>(), isSwamp);
    BOOST_TEST(shore.hasSwamp());
    // The same distances as without swamp: the swamp is water
    RTTR_FOREACH_PT(MapPoint, MapExtent(w, h))
        BOOST_TEST(shore.getNodeDistance(pt.x, pt.y) == plain.getNodeDistance(pt.x, pt.y));
    // Share of swamp: 1 inside the swamp, 0 in the open water, in between at the border (row 7) and fading over
    // several nodes (a long, soft change from blue to brown), falling from the swamp to the water
    BOOST_TEST(shore.getNodeSwamp(3, 2) > 0.999f);
    BOOST_TEST(shore.getNodeSwamp(3, 11) < 0.01f);
    BOOST_TEST(shore.getNodeSwamp(3, 7) > 0.3f);
    BOOST_TEST(shore.getNodeSwamp(3, 7) < 0.7f);
    unsigned fading = 0;
    for(unsigned y = 2; y < h; y++)
    {
        const float s = shore.getNodeSwamp(3, y);
        fading += s > 0.1f && s < 0.9f ? 1u : 0u;
        if(y > 2)
            BOOST_TEST(s <= shore.getNodeSwamp(3, y - 1) + 1e-6f);
    }
    BOOST_TEST(fading >= 3u);
    // A land node without water triangles takes the mean share of its neighbours with water (row 1: the swamp below,
    // above the open water of row 11 across the edge of the map, which reaches row 0)
    BOOST_TEST(shore.getNodeSwamp(3, 1) > 0.f);
    BOOST_TEST(shore.getNodeSwamp(3, 1) < 1.f);
    BOOST_TEST(plain.getNodeSwamp(3, 1) == 0.f);
    BOOST_TEST(shore.getCornerSwamp().size() == shore.getCornerValues().size());
    // Appended triangles (edges) carry their own share, 0 if none given
    shore.appendTriangles(std::vector<float>(6, 0.f), std::vector<float>(), {{0.5f, 0.5f, 0.5f, 1.f, 1.f, 1.f}});
    shore.appendTriangles(std::vector<float>(3, 0.f));
    BOOST_TEST(shore.getCornerSwamp().size() == shore.getCornerValues().size());
    BOOST_TEST(shore.getCornerSwamp()[shore.getCornerSwamp().size() - 4] == 1.f);
    BOOST_TEST(shore.getCornerSwamp().back() == 0.f);
    BOOST_CHECK_THROW(shore.appendTriangles(std::vector<float>(3, 0.f), std::vector<float>(), std::vector<float>(2)),
                      std::invalid_argument);
    // The water layer of the coast carries the share of swamp of its corners
    ShoreEdgeLayer layer{};
    layer.value = {{0.5f, 0.5f, 1.f}};
    layer.below = {{1.f, 1.f, 1.f}};
    std::vector<ShoreEdgeVertex> out;
    const unsigned triangle = firstTriangle(3, 6, w);
    appendShoreEdge(out, shore, triangle, layer, {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}}, {{0.5f, 0.5f, 0.5f}});
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(out[i].swamp == shore.getCornerSwamp()[triangle * CORNERS_PER_TRIANGLE + i]);
    out.clear();
    appendShoreEdge(out, plain, triangle, layer, {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}}, {{0.5f, 0.5f, 0.5f}});
    BOOST_TEST(out[0].swamp == 0.f);
}

BOOST_AUTO_TEST_CASE(SwampIsStandingBrownWater)
{
    using namespace graphicsMod::waterSurface;
    // Very slow (slower than the mud of the wasteland), low ripples, brown-green (no blue: red and green over blue),
    // darker in its middle; no surge, wave trains or foam on it
    for(unsigned s = 1; s <= MAX_SWAMP; s++)
    {
        const SwampStyle& style = getSwampStyle(s);
        BOOST_TEST(style.speed < getProfile(Landscape::Wasteland).speed);
        BOOST_TEST(style.speed > 0.);
        BOOST_TEST(style.waveHeight < 1.f);
        for(const auto& c : {style.shallow, style.deep})
        {
            BOOST_TEST(c[2] < c[0]);
            BOOST_TEST(c[2] < c[1]);
        }
        BOOST_TEST(style.deep[1] < style.shallow[1]);
    }
    // (greener than pure brown; the styles around it browner and greener)
    const auto greenOverRed = [](const SwampStyle& st) { return st.shallow[1] - st.shallow[0]; };
    BOOST_TEST(greenOverRed(getSwampStyle(2)) < greenOverRed(getSwampStyle(1)));
    BOOST_TEST(greenOverRed(getSwampStyle(3)) > greenOverRed(getSwampStyle(1)));
    BOOST_TEST(getSwampStyle(1).shallow[1] / getSwampStyle(1).shallow[0] > 0.9f);
    BOOST_TEST(&getSwampStyle(0) == &getSwampStyle(1));
    BOOST_TEST(&getSwampStyle(MAX_SWAMP + 1) == &getSwampStyle(MAX_SWAMP));
    BOOST_TEST(COAST_SWAMP.run == 0.f);
    BOOST_TEST(COAST_SWAMP.foam == 0.f);
    BOOST_TEST(COAST_SWAMP.broken == 0.f);
    BOOST_TEST(getShoreReach(COAST_SWAMP) <= SHORE_EDGE_MAX_REACH);
    BOOST_TEST(COAST_SWAMP.wet > 0.f);
    // Switch: 0 (original swamp) to MAX_SWAMP, clamped
    setSwamp(MAX_SWAMP + 3);
    BOOST_TEST(getSwamp() == MAX_SWAMP);
    setSwamp(0);
    BOOST_TEST(getSwamp() == 0u);
}

BOOST_AUTO_TEST_CASE(WetBandWider)
{
    using namespace graphicsMod::waterSurface;
    // At stage 3 the wet grass is as wide as the narrow beach, the beach about twice as wide. Stage 0 is the narrow
    // band, the others only change the width of the wet band of the greenland; the narrow beach keeps the grass of 3
    BOOST_TEST(COAST_WET_STAGES[0].grass == COAST_GRASS.wet);
    BOOST_TEST(COAST_WET_STAGES[0].sand == COAST_SAND.wet);
    BOOST_TEST(COAST_WET_STAGES[WET_NARROW_BEACH].grass == COAST_WET_STAGES[3].grass);
    BOOST_TEST(COAST_WET_STAGES[WET_NARROW_BEACH].sand == COAST_WET_STAGES[0].sand);
    for(unsigned s = 1; s < WET_NARROW_BEACH; s++)
    {
        BOOST_TEST(COAST_WET_STAGES[s].grass > COAST_WET_STAGES[s - 1].grass);
        BOOST_TEST(COAST_WET_STAGES[s].sand > COAST_WET_STAGES[s - 1].sand);
    }
    for(unsigned s = 0; s <= MAX_WET; s++)
    {
        setWet(s);
        const CoastProfile grass = getDrawnCoastProfile(Landscape::Greenland, ShoreKind::Land);
        const CoastProfile sand = getDrawnCoastProfile(Landscape::Greenland, ShoreKind::Sand);
        BOOST_TEST(grass.wet == COAST_WET_STAGES[s].grass);
        BOOST_TEST(sand.wet == COAST_WET_STAGES[s].sand);
        BOOST_TEST(grass.line == COAST_GRASS.line);
        BOOST_TEST(sand.amp == COAST_SAND.amp);
        // Winter, wasteland and ice keep theirs
        BOOST_TEST(getDrawnCoastProfile(Landscape::Winter, ShoreKind::Land).wet == COAST_RELEASED.wet);
        BOOST_TEST(getDrawnCoastProfile(Landscape::Wasteland, ShoreKind::Sand).wet == COAST_RELEASED.wet);
        BOOST_TEST(getDrawnCoastProfile(Landscape::Winter, ShoreKind::Ice).wet == COAST_ICE.wet);
        // The wet band lies on the land above the line, it does not move the water line (reach unchanged)
        BOOST_TEST(getShoreReach(grass) == getShoreReach(COAST_GRASS));
    }
    setWet(MAX_WET + 1);
    BOOST_TEST(getWet() == MAX_WET);
}

BOOST_AUTO_TEST_CASE(ToxicMudAndCoastOfTheMud)
{
    using namespace graphicsMod::waterSurface;
    // Wasteland: now and then a bubble or a small gas fountain on the mud, off by default. The coast profile of the
    // mud keeps its narrow wet width, the greenland keeps its own
    BOOST_TEST(MUD_WET_WIDTH == COAST_RELEASED.wet);
    BOOST_TEST(MUD_WET_DARK == COAST_RELEASED.wetDark);
    BOOST_TEST(TOXIC_STAGES[0].share == 0.f);
    for(unsigned s = 1; s <= MAX_TOXIC; s++)
    {
        BOOST_TEST(TOXIC_STAGES[s].share > TOXIC_STAGES[s - 1].share);
        BOOST_TEST(TOXIC_STAGES[s].size >= TOXIC_STAGES[s - 1].size);
        BOOST_TEST(TOXIC_STAGES[s].share < 1.f);
    }
    // (rare: an event takes a small share of its cycle)
    BOOST_TEST(TOXIC_JET_S < TOXIC_PERIOD_MIN_S / 5.f);
    BOOST_TEST(TOXIC_BUBBLE_S < TOXIC_JET_S);
    BOOST_TEST(getDrawnCoastProfile(Landscape::Wasteland, ShoreKind::Sand).wet == MUD_WET_WIDTH);
    BOOST_TEST(getDrawnCoastProfile(Landscape::Wasteland, ShoreKind::Land).wetDark == MUD_WET_DARK);
    BOOST_TEST(getDrawnCoastProfile(Landscape::Wasteland, ShoreKind::Land).line == COAST_RELEASED.line);
    // (greenland and winter unaffected)
    BOOST_TEST(getDrawnCoastProfile(Landscape::Winter, ShoreKind::Land).wet == COAST_RELEASED.wet);
    BOOST_TEST(getDrawnCoastProfile(Landscape::Greenland, ShoreKind::Land).wet == COAST_WET_STAGES[getWet()].grass);
    setToxic(MAX_TOXIC_LEVEL + 1);
    BOOST_TEST(getToxic() == MAX_TOXIC_LEVEL);
    // Living mud (prototype, water_toxic 4, 5): nothing up to stage 3, stage 5 adds to stage 4
    BOOST_TEST(MUD_LIFE_STAGES[0].flow == 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[0].crust == 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[0].rings == 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[1].flow > 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[1].crust == 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[2].flow == MUD_LIFE_STAGES[1].flow);
    BOOST_TEST(MUD_LIFE_STAGES[2].crust > 0.f);
    BOOST_TEST(MUD_LIFE_STAGES[2].rings > 0.f);
    // Mud shore: stage 0 is the old look (no extra softness, no transparency, rim kept)
    BOOST_TEST(MUD_SHORE_STAGES[0].rimOff == 0.f);
    BOOST_TEST(MUD_SHORE_STAGES[0].soft == 0.f);
    BOOST_TEST(MUD_SHORE_STAGES[0].clear == 0.f);
    BOOST_TEST(MUD_SHORE_STAGES[1].soft == 0.f);
    setMudShore(MAX_MUD_SHORE + 1);
    BOOST_TEST(getMudShore() == MAX_MUD_SHORE);
}

BOOST_AUTO_TEST_CASE(SurfAtOpenShores)
{
    using namespace graphicsMod::waterSurface;
    // Stage 0 is the water as before (all factors 0), the stages grow
    BOOST_TEST(SURF_STAGES[0].surf == 0.f);
    BOOST_TEST(SURF_STAGES[0].spray == 0.f);
    BOOST_TEST(SURF_STAGES[0].ripple == 0.f);
    BOOST_TEST(SURF_STAGES[0].color == 0.f);
    for(unsigned s = 1; s < SURF_LACE_STAGE; s++)
    {
        BOOST_TEST(SURF_STAGES[s].surf > SURF_STAGES[s - 1].surf);
        BOOST_TEST(SURF_STAGES[s].color >= SURF_STAGES[s - 1].color);
    }
    // The lace of the foam (prototype) is the largest stage, otherwise the same as the one before; its fine cells are
    // smaller than the big ones and both at least a few ground pixels
    BOOST_TEST(SURF_LACE_STAGE == MAX_SURF);
    BOOST_TEST(SURF_STAGES[SURF_LACE_STAGE].surf == SURF_STAGES[SURF_LACE_STAGE - 1].surf);
    BOOST_TEST(SURF_STAGES[SURF_LACE_STAGE].spray == SURF_STAGES[SURF_LACE_STAGE - 1].spray);
    BOOST_TEST(SURF_STAGES[SURF_LACE_STAGE].ripple == SURF_STAGES[SURF_LACE_STAGE - 1].ripple);
    BOOST_TEST(SURF_STAGES[SURF_LACE_STAGE].color == SURF_STAGES[SURF_LACE_STAGE - 1].color);
    BOOST_TEST(SURF_LACE_FINE_PX < SURF_LACE_CELL_PX);
    BOOST_TEST(SURF_LACE_FINE_PX >= SURF_GRAIN_PX);
    const unsigned before = getSurf();
    setSurf(MAX_SURF + 1);
    BOOST_TEST(getSurf() == MAX_SURF);
    BOOST_TEST(getInfo().surf == MAX_SURF);
    setSurf(before);
    // The crests break within the reach of the surge and the swell starts close to the shore (no motion far out)
    BOOST_TEST(SURF_BREAK_NODES < SURF_FROM_NODES);
    BOOST_TEST(SURF_FROM_NODES <= 2.f);
    BOOST_TEST(SURF_PER_CYCLE == std::round(SURF_PER_CYCLE));
    // The swash runs up and back within one cycle; without lobes it stays well inside the water layer of a beach (its
    // far side is at share 0; the wet band ends 0.06 before it), the lobes fade out before the layer ends
    BOOST_TEST(SWASH_UP < SWASH_BACK);
    BOOST_TEST(SWASH_BACK < 1.f);
    BOOST_TEST(COAST_SAND.line - 0.5f * COAST_SAND.run - getSwashReach() * SWASH_SHARE_PER_NODE > 0.12f);
    // The swash fades out by the smooth distance before the water layer ends (at least sqrt(3)/2 nodes into the land)
    BOOST_TEST(SWASH_LAND < 0.8f);
    BOOST_TEST(SWASH_LAND_FADE < SWASH_LAND);
    BOOST_TEST(SWASH_LAYER_GUARD < 0.05f);
    // The backwash drains below the mean line, but less than the swash runs up
    BOOST_TEST(SWASH_DOWN > 0.f);
    BOOST_TEST(SWASH_DOWN < SWASH_RUN);
    BOOST_TEST(SWASH_DRAIN < 1.f);

    // A wide sea with a beach along its top (land rows 0 and 1, sandy) and a small pond in the land below
    const unsigned w = 24, h = 40;
    std::vector<bool> isWater = triangleFlags(w, h, true);
    setRows(isWater, 0, 2, w, false);
    // Land rows 20..39 with a pond of one node at (10, 30)
    setRows(isWater, 20, h, w, false);
    setNode(isWater, 10, 30, w, true);
    std::vector<float> nodeSand(w * h, 0.f);
    for(unsigned y = 0; y < 3; y++)
        for(unsigned x = 0; x < w; x++)
            nodeSand[y * w + x] = 1.f;
    ShoreDistance shore;
    shore.build(w, h, isWater, std::vector<bool>(), std::vector<bool>(), nodeSand);
    // Near the beach: its sand and open water in front; near the grass shore of row 20: no sand
    BOOST_TEST(shore.getNodeSurf(5, 4)[0] > 0.9f);
    BOOST_TEST(shore.getNodeSurf(5, 4)[1] == 1.f);
    BOOST_TEST(shore.getNodeSurf(5, 18)[0] < 0.1f);
    BOOST_TEST(shore.getNodeSurf(5, 18)[1] == 1.f);
    // The pond has no open water in front: no surf
    BOOST_TEST(shore.getNodeSurf(10, 30)[1] == 0.f);
    BOOST_TEST(shore.getCornerSurf().size() == ShoreDistance::SURF_FLOATS * shore.getCornerValues().size());
    // Appended triangles take their surf, or 0
    shore.appendTriangles(std::vector<float>(3, 0.f), std::vector<float>(), std::vector<float>(),
                          std::vector<float>(3 * ShoreDistance::SURF_FLOATS, 0.5f));
    shore.appendTriangles(std::vector<float>(3, 0.f));
    BOOST_TEST(shore.getCornerSurf().size() == ShoreDistance::SURF_FLOATS * shore.getCornerValues().size());
    BOOST_TEST(shore.getCornerSurf()[shore.getCornerSurf().size() - 4 * ShoreDistance::SURF_FLOATS] == 0.5f);
    BOOST_TEST(shore.getCornerSurf()[shore.getCornerSurf().size() - 4 * ShoreDistance::SURF_FLOATS + 1] == 0.5f);
    BOOST_TEST(shore.getCornerSurf().back() == 0.f);
    BOOST_CHECK_THROW(shore.appendTriangles(std::vector<float>(3, 0.f), std::vector<float>(), std::vector<float>(),
                                            std::vector<float>(3, 0.f)),
                      std::invalid_argument);
    // Without the sand of the shore the surf has no beaches, the open water stays
    ShoreDistance noSand;
    noSand.build(w, h, isWater);
    BOOST_TEST(noSand.getNodeSurf(5, 4)[0] == 0.f);
    BOOST_TEST(noSand.getNodeSurf(5, 4)[1] == 1.f);
    // The edge layer carries the surf of its triangle
    std::vector<ShoreEdgeVertex> out;
    ShoreEdgeLayer layer{};
    const unsigned tri = firstTriangle(5, 4, w);
    appendShoreEdge(out, shore, tri, layer, {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}}, {{1.f, 1.f, 1.f}});
    BOOST_TEST(out.size() == 3u);
    BOOST_TEST(out[0].surfSand == shore.getCornerSurf()[tri * CORNERS_PER_TRIANGLE * ShoreDistance::SURF_FLOATS]);
    BOOST_TEST(out[0].surfOpen == 1.f);
    // (corner 2 of the first triangle of node (5, 4): its south east neighbour (5, 5) at 5.5, 5 rows down)
    BOOST_TEST(out[2].surfX == 5.5f);
    BOOST_TEST(out[2].surfY == 5.f * ShoreDistance::SURF_ROW, boost::test_tools::tolerance(1e-5f));
}

namespace {
/// Island with bays and headlands: a triangle is land if its centre lies within a wavy radius around the middle
std::vector<bool> wavyIsland(unsigned w, unsigned h)
{
    std::vector<bool> isWater = triangleFlags(w, h, true);
    const float cx = 0.5f * static_cast<float>(w), cy = 0.5f * static_cast<float>(h) * 0.8660254f;
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            const float px = static_cast<float>(x) + 0.5f * static_cast<float>(y & 1u),
                        py = static_cast<float>(y) * 0.8660254f;
            for(unsigned t = 0; t < TRIANGLES_PER_NODE; t++)
            {
                const float tx = px + (t == 0 ? 0.f : 0.5f), ty = py + (t == 0 ? 0.577f : 0.289f);
                const float a = std::atan2(ty - cy, tx - cx);
                const float r =
                  11.f + 3.f * std::sin(3.f * a) + 1.6f * std::sin(7.f * a + 1.f) + 0.8f * std::sin(13.f * a);
                if(std::hypot(tx - cx, ty - cy) < r)
                    isWater[firstTriangle(x, y, w) + t] = false;
            }
        }
    }
    return isWater;
}

/// Jump of the gradient of the distance across the edges between two water triangles near the shore (nodes per node
/// spacing): mean, 90th percentile, largest. linear: the smoothed step distance interpolated linearly per triangle (the
/// surf before), else the surf distance as the shader samples it. Also the largest jump of the value itself.
struct EdgeJumps
{
    float mean, p90, max, value;
};
EdgeJumps measureEdgeJumps(const graphicsMod::waterSurface::ShoreDistance& shore, unsigned w, unsigned h, bool linear)
{
    using graphicsMod::waterSurface::ShoreDistance;
    constexpr float ROW = ShoreDistance::SURF_ROW;
    // Corners of triangle t (0: node, SW, SE; 1: node, SE, E) on the ground plane, and the value of the field at a
    // point as triangle t extends it
    const auto corners = [&](unsigned triangle) {
        const unsigned node = triangle / 2, x = node % w, y = node / w;
        const float px = static_cast<float>(x) + 0.5f * static_cast<float>(y & 1u), py = static_cast<float>(y) * ROW;
        return triangle % 2u == 0 ?
                 std::array<std::array<float, 2>, 3>{{{{px, py}}, {{px - 0.5f, py + ROW}}, {{px + 0.5f, py + ROW}}}} :
                 std::array<std::array<float, 2>, 3>{{{{px, py}}, {{px + 0.5f, py + ROW}}, {{px + 1.f, py}}}};
    };
    const auto field = [&](unsigned triangle, float x, float y) {
        if(!linear)
            return shore.sampleSurfDistance(x, y);
        const auto c = corners(triangle);
        const float d = (c[1][1] - c[2][1]) * (c[0][0] - c[2][0]) + (c[2][0] - c[1][0]) * (c[0][1] - c[2][1]);
        const float b0 = ((c[1][1] - c[2][1]) * (x - c[2][0]) + (c[2][0] - c[1][0]) * (y - c[2][1])) / d;
        const float b1 = ((c[2][1] - c[0][1]) * (x - c[2][0]) + (c[0][0] - c[2][0]) * (y - c[2][1])) / d;
        const float* v = &shore.getCornerValues()[triangle * 3];
        return (b0 * v[0] + b1 * v[1] + (1.f - b0 - b1) * v[2]) * ShoreDistance::UNIT_DISTANCE;
    };
    // Gradient at a point (central differences)
    const auto gradient = [&](unsigned triangle, float x, float y) {
        constexpr float e = 2e-3f;
        return std::array<float, 2>{{(field(triangle, x + e, y) - field(triangle, x - e, y)) / (2.f * e),
                                     (field(triangle, x, y + e) - field(triangle, x, y - e)) / (2.f * e)}};
    };
    std::vector<float> jumps;
    float worstValue = 0.f;
    for(unsigned y = 1; y + 2 < h; y++)
    {
        for(unsigned x = 1; x + 2 < w; x++)
        {
            const unsigned node = firstTriangle(x, y, w), east = firstTriangle(x + 1, y, w);
            const unsigned sw = firstTriangle(x - 1 + (y & 1u), y + 1, w);
            // Pairs of triangles with a shared edge: node-SE, E-SE, SW-SE
            for(const auto& pr : {std::array<unsigned, 2>{{node, node + 1}}, std::array<unsigned, 2>{{node + 1, east}},
                                  std::array<unsigned, 2>{{node, sw + 1}}})
            {
                const auto ca = corners(pr[0]);
                const auto cb = corners(pr[1]);
                // Shared corners and the midpoint of the edge, the centres of both triangles for the sides
                std::vector<std::array<float, 2>> shared;
                for(const auto& p : ca)
                    for(const auto& q : cb)
                        if(std::abs(p[0] - q[0]) < 1e-4f && std::abs(p[1] - q[1]) < 1e-4f)
                            shared.push_back(p);
                BOOST_TEST_REQUIRE(shared.size() == 2u);
                const float mx = 0.5f * (shared[0][0] + shared[1][0]), my = 0.5f * (shared[0][1] + shared[1][1]);
                const float d = shore.sampleSurfDistance(mx, my);
                if(d < 0.2f || d > graphicsMod::waterSurface::SURF_FROM_NODES)
                    continue;
                const auto towards = [&](const std::array<std::array<float, 2>, 3>& c, float t) {
                    const float cx = (c[0][0] + c[1][0] + c[2][0]) / 3.f, cy = (c[0][1] + c[1][1] + c[2][1]) / 3.f;
                    return std::array<float, 2>{{mx + t * (cx - mx), my + t * (cy - my)}};
                };
                // (a little inside each triangle: the gradient on its side of the edge)
                const auto pa = towards(ca, 0.05f), pb = towards(cb, 0.05f);
                const auto ga = gradient(pr[0], pa[0], pa[1]), gb = gradient(pr[1], pb[0], pb[1]);
                worstValue = std::max(worstValue, std::abs(field(pr[0], mx, my) - field(pr[1], mx, my)));
                jumps.push_back(std::hypot(ga[0] - gb[0], ga[1] - gb[1]));
            }
        }
    }
    std::sort(jumps.begin(), jumps.end());
    EdgeJumps r{0.f, 0.f, 0.f, worstValue};
    if(jumps.empty())
        return r;
    for(const float j : jumps)
        r.mean += j / static_cast<float>(jumps.size());
    r.p90 = jumps[jumps.size() * 9 / 10];
    r.max = jumps.back();
    return r;
}
} // namespace

BOOST_AUTO_TEST_CASE(SwashBodyStages)
{
    using namespace graphicsMod::waterSurface;
    // The waves running up the beach bluer and less clear. Stage 0 is the plain swash (bit identical: the shader only
    // takes the new branches with a factor above 0), the stages grow
    BOOST_TEST(SWASH_STAGES[0].cover == 0.f);
    BOOST_TEST(SWASH_STAGES[0].blue == 0.f);
    BOOST_TEST(SWASH_STAGES[0].keep == 0.f);
    for(unsigned s = 1; s <= MAX_SWASH; s++)
    {
        BOOST_TEST(SWASH_STAGES[s].cover > SWASH_STAGES[s - 1].cover);
        BOOST_TEST(SWASH_STAGES[s].blue > SWASH_STAGES[s - 1].blue);
        BOOST_TEST(SWASH_STAGES[s].keep > SWASH_STAGES[s - 1].keep);
        BOOST_TEST(SWASH_STAGES[s].blue <= 1.f);
        BOOST_TEST(SWASH_STAGES[s].keep < 1.f);
    }
    // The sheet never covers fully: the sand and the logical shore below stay readable
    BOOST_TEST(SWASH_MAX_COVER < 1.f);
    setSwash(MAX_SWASH + 1);
    BOOST_TEST(getSwash() == MAX_SWASH);
    BOOST_TEST(getInfo().swash == MAX_SWASH);
}

BOOST_AUTO_TEST_CASE(SurfAtRockyShores)
{
    using namespace graphicsMod::waterSurface;
    // Where the water meets rock the waves hit harder. Stage 0 as before, the stages
    // grow
    BOOST_TEST(ROCK_SURF_STAGES[0].surf == 0.f);
    BOOST_TEST(ROCK_SURF_STAGES[0].burst == 0.f);
    BOOST_TEST(ROCK_SURF_STAGES[0].height == 0.f);
    BOOST_TEST(ROCK_SURF_STAGES[0].spray == 0.f);
    for(unsigned s = 1; s <= MAX_SURF_ROCK; s++)
    {
        // (stronger than a grass shore, the burst within the reach of the surf distance)
        BOOST_TEST(ROCK_SURF_STAGES[s].surf > SURF_GRASS);
        BOOST_TEST(ROCK_SURF_STAGES[s].burst > ROCK_SURF_STAGES[s - 1].burst);
        BOOST_TEST(ROCK_SURF_STAGES[s].height > ROCK_SURF_STAGES[s - 1].height);
        BOOST_TEST(ROCK_SURF_STAGES[s].height <= 1.5f);
    }
    BOOST_TEST(ROCK_LEAD < ROCK_RISE);
    BOOST_TEST(ROCK_RISE < ROCK_FALL);
    BOOST_TEST(ROCK_FALL < 1.f);
    // (the white water stays at the foot of the rock, below the reach of the swash on a beach)
    BOOST_TEST(ROCK_FOOT < SWASH_RUN);
    const unsigned before = getSurfRock();
    setSurfRock(MAX_SURF_ROCK + 1);
    BOOST_TEST(getSurfRock() == MAX_SURF_ROCK);
    BOOST_TEST(getInfo().surfRock == MAX_SURF_ROCK);
    setSurfRock(before);

    // A sea with a rocky shore along its top (land rows 0 and 1) and a beach along its bottom (rows 20..)
    const unsigned w = 24, h = 40;
    std::vector<bool> isWater = triangleFlags(w, h, true);
    setRows(isWater, 0, 2, w, false);
    setRows(isWater, 20, h, w, false);
    std::vector<float> nodeSand(w * h, 0.f), nodeRock(w * h, 0.f);
    for(unsigned x = 0; x < w; x++)
    {
        for(unsigned y = 0; y < 3; y++)
            nodeRock[y * w + x] = 1.f;
        for(unsigned y = 19; y < h; y++)
            nodeSand[y * w + x] = 1.f;
    }
    ShoreDistance shore;
    shore.build(w, h, isWater, std::vector<bool>(), std::vector<bool>(), nodeSand, nodeRock);
    // Near the rock: rock; near the beach: none; the sand as without rock
    BOOST_TEST(shore.getNodeRock(5, 4) > 0.9f);
    BOOST_TEST(shore.getNodeRock(5, 17) < 0.1f);
    ShoreDistance sandOnly;
    sandOnly.build(w, h, isWater, std::vector<bool>(), std::vector<bool>(), nodeSand);
    BOOST_TEST(sandOnly.getNodeRock(5, 4) == 0.f);
    RTTR_FOREACH_PT(MapPoint, MapExtent(w, h))
        BOOST_TEST(shore.getNodeSurf(pt.x, pt.y)[0] == sandOnly.getNodeSurf(pt.x, pt.y)[0]);
    // The texture of the surf distance (the same as without rock) carries the rock per texel: high at the rocky shore,
    // 0 at the beach
    BOOST_TEST(shore.getSurfTexture() == sandOnly.getSurfTexture());
    const auto size = shore.getSurfTextureSize();
    BOOST_TEST_REQUIRE(shore.getSurfRockTexture().size() == size[0] * size[1]);
    const auto texel = [&](float x, float row) {
        const unsigned i = static_cast<unsigned>(x * ShoreDistance::SURF_TEXELS);
        const unsigned j = static_cast<unsigned>(row * ShoreDistance::SURF_TEXELS);
        return shore.getSurfRockTexture()[j * size[0] + i];
    };
    BOOST_TEST(texel(5.f, 3.f) > 220);
    BOOST_TEST(texel(5.f, 17.f) < 30);
    // On the land the rock of its own nodes: the swash stays off the rocky land and runs up the beach
    BOOST_TEST(texel(5.f, 0.5f) / 255.f > SWASH_ROCK_TO);
    BOOST_TEST(texel(5.f, 30.f) / 255.f < SWASH_ROCK_FROM);
    BOOST_TEST(SWASH_ROCK_FROM < SWASH_ROCK_TO);
    BOOST_TEST(std::all_of(sandOnly.getSurfRockTexture().begin(), sandOnly.getSurfRockTexture().end(),
                           [](uint8_t v) { return v == 0; }));
}

BOOST_AUTO_TEST_CASE(WaterLineUnderTheSwash)
{
    using namespace graphicsMod::waterSurface;
    // No visible edge under the water: where the layer keeps a triangle in, the water line runs along the triangle
    // edges; under the swash it follows the smooth surf distance. Stage 0 as before, the last fully smooth
    BOOST_TEST(SWASH_EDGE_STAGES[0] == 0.f);
    for(unsigned s = 1; s <= MAX_SWASH_EDGE; s++)
        BOOST_TEST(SWASH_EDGE_STAGES[s] > SWASH_EDGE_STAGES[s - 1]);
    BOOST_TEST(SWASH_EDGE_STAGES[MAX_SWASH_EDGE] == 1.f);
    setSwashEdge(MAX_SWASH_EDGE + 1);
    BOOST_TEST(getSwashEdge() == MAX_SWASH_EDGE);
    BOOST_TEST(getInfo().swashEdge == MAX_SWASH_EDGE);
}

BOOST_AUTO_TEST_CASE(SurfDistanceSmoothAcrossEdges)
{
    using namespace graphicsMod::waterSurface;
    constexpr float ROW = ShoreDistance::SURF_ROW;
    // Straight beach along the top (land rows 0 and 1): the surf distance grows by a row spacing per row into the sea,
    // the land is negative; the texture follows it closely
    {
        const unsigned w = 16, h = 20;
        std::vector<bool> isWater = triangleFlags(w, h, true);
        setRows(isWater, 0, 2, w, false);
        ShoreDistance shore;
        shore.build(w, h, isWater);
        BOOST_TEST(shore.getSurfDistanceAt(isWater, 5.f, 2.f * ROW) == 0.f);
        BOOST_TEST(shore.getSurfDistanceAt(isWater, 5.3f, 3.5f * ROW) == 1.5f * ROW,
                   boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(shore.getSurfDistanceAt(isWater, 5.f, 1.5f * ROW) == -0.5f * ROW,
                   boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(shore.getSurfDistanceAt(isWater, 5.f, 12.f * ROW) == float(ShoreDistance::SURF_DISTANCE_RADIUS));
        BOOST_TEST(shore.getSurfTextureSize()[0] == w * ShoreDistance::SURF_TEXELS);
        BOOST_TEST(shore.getSurfTexture().size()
                   == size_t(w * h) * ShoreDistance::SURF_TEXELS * ShoreDistance::SURF_TEXELS);
        for(const float y : {2.f, 3.f, 4.f})
            BOOST_TEST(shore.sampleSurfDistance(5.25f, y * ROW) == (y - 2.f) * ROW,
                       boost::test_tools::tolerance(0.02f));
        // Built again: a new serial (the shader uploads the texture again)
        const unsigned serial = shore.getSurfSerial();
        shore.build(w, h, isWater);
        BOOST_TEST(shore.getSurfSerial() != serial);
    }
    // Wavy island (bays, headlands, notches): across the edges between water triangles near the shore the surf
    // distance is continuous and its gradient hardly jumps, unlike the smoothed step distance interpolated per triangle
    // the surf used before (the crests bent and shifted at the triangle edges)
    const unsigned w = 48, h = 48;
    ShoreDistance shore;
    shore.build(w, h, wavyIsland(w, h));
    const EdgeJumps before = measureEdgeJumps(shore, w, h, true);
    const EdgeJumps after = measureEdgeJumps(shore, w, h, false);
    BOOST_TEST_MESSAGE(
      "Surf distance, jump of the gradient across triangle edges (nodes per node spacing): step distance "
      "mean "
      << before.mean << " p90 " << before.p90 << " max " << before.max << ", surf distance mean " << after.mean
      << " p90 " << after.p90 << " max " << after.max << " (value jump " << after.value << ")");
    BOOST_TEST(after.value < 1e-3f);
    BOOST_TEST(after.mean < 0.2f * before.mean);
    BOOST_TEST(after.p90 < 0.2f * before.p90);
}

// Water reflections (prototype): off by default, levels clamped, gone far out and full from zoom 1
BOOST_AUTO_TEST_CASE(WaterReflectionLevelsAndZoomFade)
{
    namespace wr = graphicsMod::waterReflection;
    wr::setLevel(0);
    BOOST_TEST(wr::getLevel() == 0u);
    wr::setLevel(5);
    BOOST_TEST(wr::getLevel() == wr::MAX_LEVEL);
    wr::setLevel(0);
    BOOST_TEST(wr::getLevel() == 0u);
    BOOST_TEST(wr::getZoomFade(0.5f) == 0.f);
    BOOST_TEST(wr::getZoomFade(wr::FADE_GONE) == 0.f);
    BOOST_TEST(wr::getZoomFade(wr::FADE_FULL) == 1.f);
    BOOST_TEST(wr::getZoomFade(3.f) == 1.f);
    const float mid = wr::getZoomFade(0.5f * (wr::FADE_GONE + wr::FADE_FULL));
    BOOST_TEST(mid > 0.f);
    BOOST_TEST(mid < 1.f);
    // Level 2 reaches farther out, level 1 stays as before
    BOOST_TEST(wr::FADE_FULL_WIDE < wr::FADE_FULL);
    BOOST_TEST(wr::getZoomFade(wr::FADE_FULL_WIDE, 2) == 1.f);
    BOOST_TEST(wr::getZoomFade(wr::FADE_GONE_WIDE, 2) == 0.f);
    BOOST_TEST(wr::getZoomFade(wr::FADE_FULL_WIDE, 1) < 1.f);
    BOOST_TEST(wr::TERRAIN_MIN_WIDE < wr::TERRAIN_MIN);
    // Far out (zoom 0.5) nothing at all: no pass, no figures in the G-buffer; from zoom 0.75 on as before
    BOOST_TEST(wr::getZoomFade(0.5f, 2) == 0.f);
    BOOST_TEST(wr::getZoomFade(0.75f, 2) == 1.f);
    BOOST_TEST(wr::getZoomFade(0.65f, 2) > 0.f);
    BOOST_TEST(!wr::beginFrame(1.f));
    wr::setLevel(2);
    BOOST_TEST(!wr::beginFrame(0.5f));
    BOOST_TEST(!wr::beginFrame(wr::FADE_GONE_WIDE));
    BOOST_TEST(wr::beginFrame(0.6f) == graphicsMod::gbuffer::isAvailable());
    BOOST_TEST(wr::beginFrame(1.f) == graphicsMod::gbuffer::isAvailable());
    BOOST_TEST(!wr::wasShown());
}

// Level 2 of the water reflections draws the figures into the G-buffer, the other levels leave it as before; figure ids
// lie above all node ids
BOOST_AUTO_TEST_CASE(WaterReflectionFiguresInGBuffer)
{
    namespace wr = graphicsMod::waterReflection;
    namespace gb = graphicsMod::gbuffer;
    wr::setLevel(0);
    BOOST_TEST(!gb::getExtras());
    wr::setLevel(1);
    BOOST_TEST(!gb::getExtras());
    wr::setLevel(2);
    BOOST_TEST(gb::getExtras());
    wr::setLevel(0);
    BOOST_TEST(!gb::getExtras());
    BOOST_TEST(gb::nodeId(MapPoint(127, 255)) <= gb::FIGURE_ID);
    BOOST_TEST(gb::figureId(MapPoint(0, 0)) == gb::FIGURE_ID + 1u);
    BOOST_TEST(gb::figureId(MapPoint(127, 255)) <= 65535u);
    BOOST_TEST(gb::figureId(MapPoint(3, 130)) == gb::figureId(MapPoint(3, 2)));
}

// Figures and flags are thin: thinner than the other surfaces (no rectangle of the sprite in the reflection), but
// thicker than a step of the march (no ray passes through a body); their reflection fades out below a ship
BOOST_AUTO_TEST_CASE(WaterReflectionThinFigures)
{
    namespace wr = graphicsMod::waterReflection;
    BOOST_TEST(wr::FIGURE_THICKNESS < wr::THICKNESS);
    BOOST_TEST(wr::FIGURE_THICKNESS > wr::U_MAX / static_cast<float>(wr::STEPS));
    BOOST_TEST(wr::FIGURE_FADE_START < wr::FIGURE_FADE_END);
    BOOST_TEST(wr::FIGURE_FADE_END < wr::U_MAX);
    BOOST_TEST(wr::FIGURE_SOFT > 0.f);
}

// Figures go into the G-buffer only where their reflection can fall on water: the reach covers the march, the body
// thickness, the sides of the sprites and a node of walking; the nodes wrap like the map
BOOST_AUTO_TEST_CASE(WaterReflectionReflectingNodes)
{
    namespace wr = graphicsMod::waterReflection;
    namespace gb = graphicsMod::gbuffer;
    BOOST_TEST(gb::REFLECT_ROWS_BELOW * TR_H >= wr::U_MAX + wr::FIGURE_THICKNESS + TR_H);
    BOOST_TEST(gb::REFLECT_ROWS_ABOVE * TR_H >= wr::FIGURE_THICKNESS + TR_H);
    BOOST_TEST(static_cast<float>(gb::REFLECT_COLUMNS * TR_W) >= gb::SPRITE_SIDE + 1.5f * TR_W + wr::FIGURE_SOFT);
    constexpr unsigned w = 20, h = 16;
    const auto at = [](const std::vector<bool>& v, int x, int y) { return static_cast<bool>(v[y * w + x]); };
    std::vector<bool> water(w * h * 2u, false);
    water[(8u * w + 9u) * 2u + 1u] = true; // second triangle of node (9, 8)
    const std::vector<bool> nodes = gb::buildReflectingNodes(water, w, h);
    BOOST_TEST_REQUIRE(nodes.size() == w * h);
    BOOST_TEST(at(nodes, 9, 8));
    BOOST_TEST(at(nodes, 9, 8 - gb::REFLECT_ROWS_BELOW));
    BOOST_TEST(!at(nodes, 9, 8 - gb::REFLECT_ROWS_BELOW - 1));
    BOOST_TEST(at(nodes, 9, 8 + gb::REFLECT_ROWS_ABOVE));
    BOOST_TEST(!at(nodes, 9, 8 + gb::REFLECT_ROWS_ABOVE + 1));
    BOOST_TEST(at(nodes, 9 + gb::REFLECT_COLUMNS, 8));
    BOOST_TEST(!at(nodes, 9 + gb::REFLECT_COLUMNS + 1, 8));
    BOOST_TEST(at(nodes, 9 - gb::REFLECT_COLUMNS, 8));
    BOOST_TEST(!at(nodes, 9 - gb::REFLECT_COLUMNS - 1, 8));
    // Wrapping: water at the corner reaches the other side of the map
    std::vector<bool> corner(w * h * 2u, false);
    corner[0] = true;
    const std::vector<bool> wrapped = gb::buildReflectingNodes(corner, w, h);
    BOOST_TEST(at(wrapped, w - 1, h - 1));
    BOOST_TEST(at(wrapped, w - gb::REFLECT_COLUMNS, h - gb::REFLECT_ROWS_BELOW));
    BOOST_TEST(!at(wrapped, w / 2, h / 2));
    // Without fitting triangles all figures stay
    const std::vector<bool> all = gb::buildReflectingNodes(std::vector<bool>(3, true), w, h);
    BOOST_TEST(std::count(all.begin(), all.end(), true) == static_cast<long>(w * h));
}

namespace {
namespace ws = graphicsMod::waterSurface;

/// Uniforms of the water shader whatever the parts
const std::set<std::string> BASE_UNIFORMS = {
  "uBase",        "uCoast",           "uColor",      "uDark",         "uDepth",
  "uEdge",        "uFloes",           "uFlowPhase",  "uFoam",         "uIceBreaks",
  "uIceEdge",     "uObstacleSea",     "uPeriod",     "uRiver",        "uRiverFlow",
  "uRot",         "uSeaColor",        "uShadeScale", "uShift",        "uSurf",
  "uSurfTexture", "uSurfTextureSize", "uStone",      "uSwampShallow", "uSwampShift",
  "uTexture",     "uWaveHeight"};
/// Uniforms each part brings (bit i of the parts): only the variants with the part declare them
const std::array<std::set<std::string>, ws::NUM_PARTS> PART_UNIFORMS = {{
  {"uSwell", "uSwellCapShift", "uSwellDrift", "uSwellK", "uSwellPhase", "uTrainBase", "uTrainK", "uTrainPhase",
   "uTrainRot", "uTrainShift", "uWaves"},
  {"uSea", "uSeaBase", "uSeaRot", "uSeaShift"},
  {"uPondCalm", "uSurfCycle", "uSurfLace", "uSurfRock", "uSwashEdge", "uSwashFollow", "uSwashLook"},
  {"uCoastSwamp", "uSwamp", "uSwampDeep"},
  {"uMud", "uMudBank", "uMudBankLook", "uMudLife", "uMudNoise", "uMudNoiseOn", "uMudShore", "uMudSize", "uToxic"},
  {"uRiverTexture", "uRiverTextureSize"},
  {"uWake", "uWakePts"},
  {"uFloeLook", "uFloeMean", "uFloePack", "uFloeTexture", "uFloeTint", "uFloeUv"},
  {"uCoastSnow", "uSnowShore"},
}};
/// vec4 per kind of shore in uCoast and in uCoastSwamp, uCoastSnow (the profile of the coast)
constexpr unsigned VEC4_PER_COAST_PROFILE = 3;

std::set<std::string> without(const std::set<std::string>& from, const std::set<std::string>& names)
{
    std::set<std::string> rest;
    std::set_difference(from.begin(), from.end(), names.begin(), names.end(), std::inserter(rest, rest.end()));
    return rest;
}
} // namespace

BOOST_AUTO_TEST_CASE(PartsBringTheirUniforms)
{
    // A part that is off is not compiled in: its uniforms exist only in the variants with it, the others stay
    const glslTest::Interface none = glslTest::parse(ws::getFragmentShader(0));
    BOOST_TEST(none.getUniformNames() == BASE_UNIFORMS, boost::test_tools::per_element());
    std::set<std::string> all = BASE_UNIFORMS;
    for(unsigned i = 0; i < ws::NUM_PARTS; i++)
    {
        BOOST_TEST_CONTEXT(ws::getPartDefine(i))
        {
            BOOST_TEST(none.defines.at(ws::getPartDefine(i)) == "0");
            const glslTest::Interface part = glslTest::parse(ws::getFragmentShader(1u << i));
            BOOST_TEST(part.defines.at(ws::getPartDefine(i)) == "1");
            BOOST_TEST(without(part.getUniformNames(), BASE_UNIFORMS) == PART_UNIFORMS[i],
                       boost::test_tools::per_element());
            const glslTest::Interface others = glslTest::parse(ws::getFragmentShader(ws::ALL_PARTS & ~(1u << i)));
            BOOST_TEST(without(others.getUniformNames(), PART_UNIFORMS[i]) == others.getUniformNames(),
                       boost::test_tools::per_element());
            all.insert(PART_UNIFORMS[i].begin(), PART_UNIFORMS[i].end());
        }
    }
    // The default program has all parts
    BOOST_TEST(glslTest::parse(ws::getFragmentShader()).getUniformNames() == all, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(EveryVariantLinksAndDrawsFromTheWorld)
{
    // Each combination of parts is a program of its own: it links with the vertex shader, includes the world noise
    // and the triangle border, and its look follows the world position, not the screen (no gl_FragCoord), so it does
    // not swim when the view scrolls
    const glslTest::Interface vs = glslTest::parse(ws::getVertexShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    const std::set<std::string> library = [] {
        std::set<std::string> names = glslTest::parse(graphicsMod::worldNoise::getGlsl()).functions;
        const std::set<std::string> border = glslTest::parse(graphicsMod::triangleBorder::getGlsl()).functions;
        names.insert(border.begin(), border.end());
        return names;
    }();
    BOOST_TEST_REQUIRE(library.size() > 2u);
    for(unsigned parts = 0; parts <= ws::ALL_PARTS; parts++)
    {
        BOOST_TEST_CONTEXT("parts " << parts)
        {
            const glslTest::Interface fs = glslTest::parse(ws::getFragmentShader(parts));
            BOOST_TEST(fs.version == glslTest::MOD_VERSION);
            BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty());
            BOOST_TEST(without(library, fs.functions).empty());
            BOOST_TEST(!fs.uses("gl_FragCoord"));
        }
    }
}

BOOST_AUTO_TEST_CASE(ArraysHoldWhatTheCodeUploads)
{
    using namespace graphicsMod::waterSurface;
    // The counts of the glUniform*v of the drawing: a shorter array in the shader would lose the rest
    const std::map<std::string, glslTest::Variable> arrays = {
      {"uBase", {"vec2", NUM_WAVE_LAYERS}},
      {"uRot", {"vec2", NUM_WAVE_LAYERS}},
      {"uShift", {"vec2", NUM_WAVE_LAYERS}},
      {"uSwampShift", {"vec2", NUM_WAVE_LAYERS}},
      {"uCoast", {"vec4", VEC4_PER_COAST_PROFILE * NUM_SHORE_KINDS}},
      {"uCoastSwamp", {"vec4", VEC4_PER_COAST_PROFILE}},
      {"uCoastSnow", {"vec4", VEC4_PER_COAST_PROFILE}},
      {"uIceBreaks", {"vec2", NUM_ICE_BREAKS}},
      {"uTrainBase", {"vec2", NUM_TRAIN_LAYERS}},
      {"uTrainRot", {"vec2", NUM_TRAIN_LAYERS}},
      {"uTrainShift", {"vec2", NUM_TRAIN_LAYERS}},
      {"uSwellK", {"vec2", NUM_SWELL_WAVES}},
      {"uSwellPhase", {"float", NUM_SWELL_WAVES}},
      {"uSeaBase", {"vec2", NUM_SEA_LAYERS}},
      {"uSeaRot", {"vec2", NUM_SEA_LAYERS}},
      {"uSeaShift", {"vec2", NUM_SEA_LAYERS}},
      {"uSeaColor", {"vec3", NUM_SEA_COLORS}},
      {"uWakePts", {"vec4", graphicsMod::shipWake::MAX_POINTS}},
    };
    const glslTest::Interface fs = glslTest::parse(getFragmentShader());
    for(const auto& uniform : fs.uniforms)
    {
        const auto it = arrays.find(uniform.first);
        if(it == arrays.end())
            BOOST_TEST(uniform.second.count == 0u, uniform.first << " is no array of the code");
        else
            BOOST_TEST(uniform.second == it->second, uniform.first);
    }
    for(const auto& array : arrays)
        BOOST_TEST(fs.uniforms.count(array.first) == 1u, array.first);
}

/// Least relative luminance of a color of the winter sea: that of the deep water of the original winter texture
/// (sRGB 0/52/114, L* about 23), so the sea is as deep as the original but never darker; at most this much (L* about
/// 34) keeps it clearly darker than the ice of the ground (about 42)
constexpr float MIN_WINTER_SEA_LUMINANCE = 0.036f;
constexpr float MAX_WINTER_SEA_LUMINANCE = 0.08f;
/// Least ratio of blue to green of a color of the winter sea: a deep blue, not the light cyan of the ice
constexpr float MIN_WINTER_SEA_BLUE_OVER_GREEN = 1.6f;

BOOST_AUTO_TEST_CASE(WinterSeaStaysStrongBlue)
{
    using namespace graphicsMod::waterSurface;
    // The open sea of the winter stays a deep blue out to the deep sea (blue the strongest channel, as light as the
    // original deep water, not black); the greenland and the wasteland keep the colors of the greenland
    const auto linear = [](float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
    for(const auto& color : getSeaColors(Landscape::Winter))
    {
        BOOST_TEST(color[2] > color[1]);
        BOOST_TEST(color[1] > color[0]);
        const float luminance = 0.2126f * linear(color[0]) + 0.7152f * linear(color[1]) + 0.0722f * linear(color[2]);
        BOOST_TEST(luminance >= MIN_WINTER_SEA_LUMINANCE);
        BOOST_TEST(luminance <= MAX_WINTER_SEA_LUMINANCE);
        BOOST_TEST(color[2] >= MIN_WINTER_SEA_BLUE_OVER_GREEN * color[1]);
    }
    BOOST_TEST((getSeaColors(Landscape::Greenland) == SEA_COLORS_GREENLAND));
    BOOST_TEST((getSeaColors(Landscape::Wasteland) == SEA_COLORS_GREENLAND));
}

BOOST_AUTO_TEST_CASE(IceFloesNeverTouch)
{
    using namespace graphicsMod::waterSurface;
    // At most one floe per cell of a hexagonal lattice (all six neighbours one cell away), its center in the middle
    // FLOE_JITTER of the cell along both axes, so two centers are at least 1 - sqrt(2) * FLOE_JITTER cells apart: the
    // farthest edge, the side below it (a quarter more when tilted) and the sway of each floe stay inside half of it,
    // so neighbouring floes keep open water between them and none is cut by another
    const glslTest::Interface fs = glslTest::parse(getFragmentShader(PART_FLOES));
    const auto c = [&fs](const char* name) { return fs.constants.at(name); };
    const double cellPx = c("FLOE_CELL_PX");
    BOOST_TEST(c("FLOE_ROW") == std::sqrt(3.0) / 2.0, boost::test_tools::tolerance(1e-6));
    const double maxEdgePx =
      (c("FLOE_RADIUS") + c("FLOE_RADIUS_RANGE")) * (c("FLOE_EDGE_NEAR") + c("FLOE_EDGE_RANGE")) * cellPx;
    const double swayPx = std::hypot(c("FLOE_SWAY_ALONG_PX"), c("FLOE_SWAY_ACROSS_PX"));
    const double halfGapPx = (1.0 - std::sqrt(2.0) * c("FLOE_JITTER")) / 2.0 * cellPx;
    BOOST_TEST(maxEdgePx + 1.25 * c("FLOE_SIDE_PX") + swayPx < halfGapPx);
    BOOST_TEST(c("FLOE_CELLS") <= 1.0);
}

BOOST_AUTO_TEST_CASE(DriftIceFloesStayInsideTheirSearch)
{
    using namespace graphicsMod::waterSurface;
    // Drift ice: a floe reaches at most FLOE_DRIFT_REACH radii from its center (corners cut at FLOE_DRIFT_CLIP radii,
    // stretched by the square root of 1 + FLOE_DRIFT_STRETCH, the ragged border) and the center stays in the middle
    // FLOE_DRIFT_JITTER of its cell, so the search of the 3 x 3 cells around a place finds every floe over it, large
    // and small (the last cell across the map is wider, its floe has only more room). The small floes stay below the
    // smallest setting of the largest; the covers are shares of the water
    const glslTest::Interface fs = glslTest::parse(getFragmentShader(PART_FLOES));
    const auto c = [&fs](const char* name) { return fs.constants.at(name); };
    BOOST_TEST(c("FLOE_DRIFT_JITTER") < 1.0);
    const double reach = c("FLOE_DRIFT_REACH");
    BOOST_TEST(reach >= c("FLOE_DRIFT_CLIP") * std::sqrt(1.0 + c("FLOE_DRIFT_STRETCH")) + c("FLOE_DRIFT_RAGGED") / 2.0);
    BOOST_TEST(c("FLOE_DRIFT_EDGE_NEAR") + c("FLOE_DRIFT_EDGE_RANGE") <= c("FLOE_DRIFT_CLIP"));
    // (no place nearer to a cell two away than this many cells)
    const double halfFree = (1.0 - c("FLOE_DRIFT_JITTER")) / 2.0 + 1.0;
    const double largeRadius = c("FLOE_DRIFT_LARGE_RADIUS") + c("FLOE_DRIFT_LARGE_RANGE");
    // (a margin of 0.15 cells for the flank, the tilt and the sway: the cells of the largest floes are at least
    // 30 / (2 * largeRadius) world pixels)
    BOOST_TEST(largeRadius * reach + 0.15 < halfFree);
    BOOST_TEST(1.25 * c("FLOE_DRIFT_FLANK_MAX_PX") + c("FLOE_DRIFT_LARGE_SWAY") * c("FLOE_SWAY_ALONG_PX")
               < 0.15 * 30.0 / (2.0 * largeRadius));
    const double smallPx = c("FLOE_DRIFT_SMALL_PX");
    const double smallRadius = c("FLOE_DRIFT_SMALL_RADIUS") + c("FLOE_DRIFT_SMALL_RANGE");
    BOOST_TEST(smallRadius * reach * smallPx + 1.25 * c("FLOE_SIDE_PX") + c("FLOE_SWAY_ALONG_PX") < halfFree * smallPx);
    BOOST_TEST(2.0 * smallRadius * smallPx < 30.0);
    for(const char* cover : {"FLOE_DRIFT_SMALL_COVER", "FLOE_DRIFT_LARGE_COVER", "FLOE_DRIFT_LARGE_SHARE"})
    {
        BOOST_TEST(c(cover) > 0.0, cover);
        BOOST_TEST(c(cover) < 1.0, cover);
    }
    BOOST_TEST(c("FLOE_DRIFT_EDGE") < c("FLOE_DRIFT_FULL"));
    BOOST_TEST(c("FLOE_DRIFT_GAP_PX") > 0.0);
}

BOOST_AUTO_TEST_CASE(DriftIceEndsShortOfTheLandAndOfTheFringe)
{
    using namespace graphicsMod::waterSurface;
    // Drift ice: close to the land a floe is pulled in by up to its reach, none comes closer than FLOE_DRIFT_COAST_PX
    // to it; towards the fringe of the field the floes are gone before the share of floes ends (the smooth share at
    // FLOE_SHARE_MIN), so none is cut there
    const glslTest::Interface fs = glslTest::parse(getFragmentShader(PART_FLOES));
    const auto c = [&fs](const char* name) { return fs.constants.at(name); };
    BOOST_TEST(c("FLOE_DRIFT_COAST_PX") > 0.0);
    BOOST_TEST(c("FLOE_DRIFT_COAST_SLOPE") > 0.0);
    const double end = c("FLOE_DRIFT_FRINGE_END");
    BOOST_TEST(end < c("FLOE_DRIFT_FRINGE"));
    BOOST_TEST(end * end * (3.0 - 2.0 * end) > c("FLOE_SHARE_MIN"));
}

BOOST_AUTO_TEST_CASE(FloePackFromItsSettings)
{
    // Drift ice is off without its switch (the default); on, the share from which large floes form and the cover
    // (percent of the settings as a share), the size of the largest floes in world pixels. The program takes them in
    // one uniform
    namespace ws = graphicsMod::waterSurface;
    namespace reg = graphicsMod::reg;
    using K = reg::Key;
    BOOST_TEST(reg::entry(K::water_floes_pack).defaultValue == 0);
    const std::array<K, 4> keys = {
      {K::water_floes_pack, K::water_floes_pack_from, K::water_floes_pack_px, K::water_floes_pack_cover}};
    std::array<int, 4> prev{};
    for(unsigned i = 0; i < keys.size(); i++)
        prev[i] = reg::value(keys[i]);
    reg::set(K::water_floes_pack, 0);
    BOOST_TEST(!ws::getFloePack().on);
    BOOST_TEST(ws::getFloePack().from == 0.f);
    BOOST_TEST(ws::getFloePack().largestPx == 0.f);
    BOOST_TEST(ws::getFloePack().cover == 0.f);
    reg::set(K::water_floes_pack, 1);
    reg::set(K::water_floes_pack_from, 70);
    reg::set(K::water_floes_pack_px, 80);
    reg::set(K::water_floes_pack_cover, 35);
    BOOST_TEST(ws::getFloePack().on);
    BOOST_TEST(ws::getFloePack().from == 0.7f);
    BOOST_TEST(ws::getFloePack().largestPx == 80.f);
    BOOST_TEST(ws::getFloePack().cover == 0.35f);
    for(unsigned i = 0; i < keys.size(); i++)
        reg::set(keys[i], prev[i]);
    const glslTest::Interface fs = glslTest::parse(ws::getFragmentShader(ws::PART_FLOES));
    BOOST_TEST_REQUIRE(fs.uniforms.count("uFloePack") == 1u);
    BOOST_TEST((fs.uniforms.at("uFloePack") == glslTest::Variable{"vec4", 0}));
}

BOOST_AUTO_TEST_CASE(MudBankFromItsSettings)
{
    // The sunken mud is off without its switch (the default); on, the width of the bank and the spacing of the lines
    // in world pixels, the shading (percent of the settings as a share) and the number of lines. The program takes them
    // in one uniform of the mud
    namespace ws = graphicsMod::waterSurface;
    namespace reg = graphicsMod::reg;
    using K = reg::Key;
    BOOST_TEST(reg::entry(K::water_mud_bank).defaultValue == 0);
    const std::array<K, 8> keys = {{K::water_mud_bank, K::water_mud_bank_width_px, K::water_mud_bank_shade_percent,
                                    K::water_mud_bank_rings, K::water_mud_bank_ring_spacing_px,
                                    K::water_mud_bank_lip_percent, K::water_mud_bank_soft_px,
                                    K::water_mud_bank_vary_percent}};
    std::array<int, 8> prev{};
    for(unsigned i = 0; i < keys.size(); i++)
        prev[i] = reg::value(keys[i]);
    reg::set(K::water_mud_bank, 0);
    BOOST_TEST(!ws::getMudBank().on);
    BOOST_TEST(ws::getMudBank().widthPx == 0.f);
    BOOST_TEST(ws::getMudBank().shade == 0.f);
    BOOST_TEST(ws::getMudBank().rings == 0.f);
    BOOST_TEST(ws::getMudBank().lipShare == 0.f);
    BOOST_TEST(ws::getMudBank().softPx == 0.f);
    BOOST_TEST(ws::getMudBank().vary == 0.f);
    reg::set(K::water_mud_bank, 1);
    reg::set(K::water_mud_bank_width_px, 8);
    reg::set(K::water_mud_bank_shade_percent, 30);
    reg::set(K::water_mud_bank_rings, 3);
    reg::set(K::water_mud_bank_ring_spacing_px, 2);
    reg::set(K::water_mud_bank_lip_percent, 20);
    reg::set(K::water_mud_bank_soft_px, 3);
    reg::set(K::water_mud_bank_vary_percent, 50);
    BOOST_TEST(ws::getMudBank().on);
    BOOST_TEST(ws::getMudBank().widthPx == 8.f);
    BOOST_TEST(ws::getMudBank().shade == 0.3f);
    BOOST_TEST(ws::getMudBank().rings == 3.f);
    BOOST_TEST(ws::getMudBank().ringSpacingPx == 2.f);
    BOOST_TEST(ws::getMudBank().lipShare == 0.2f);
    BOOST_TEST(ws::getMudBank().softPx == 3.f);
    BOOST_TEST(ws::getMudBank().vary == 0.5f);
    for(unsigned i = 0; i < keys.size(); i++)
        reg::set(keys[i], prev[i]);
    const glslTest::Interface fs = glslTest::parse(ws::getFragmentShader(ws::PART_MUD));
    BOOST_TEST_REQUIRE(fs.uniforms.count("uMudBank") == 1u);
    BOOST_TEST((fs.uniforms.at("uMudBank") == glslTest::Variable{"vec4", 0}));
    BOOST_TEST((fs.uniforms.at("uMudBankLook") == glslTest::Variable{"vec3", 0}));
    // (the bank reads the surf distance: the program of the mud has it without the surf)
    BOOST_TEST(fs.uniforms.count("uSurfTexture") == 1u);
}

BOOST_AUTO_TEST_CASE(StonesAtTheShore)
{
    // Off by default; on, the values in world pixels become what the program takes: the line of the foot of a stone
    // in the disc of its node (1 at the node, 0 one node spacing away), the reach of the spray in node spacings. Not
    // without the surf
    namespace ws = graphicsMod::waterSurface;
    namespace reg = graphicsMod::reg;
    using K = reg::Key;
    BOOST_TEST(reg::entry(K::water_surf_stone).defaultValue == 0);
    // (the border stones in the water: a modest share by default)
    BOOST_TEST(reg::entry(K::water_surf_stone_border_percent).defaultValue == 35);
    const std::array<K, 6> keys = {{K::water_surf_stone, K::water_surf_stone_percent, K::water_surf_stone_reach_px,
                                    K::water_surf_stone_spray_px, K::water_surf_stone_grain_percent,
                                    K::water_surf_stone_border_percent}};
    std::array<int, 6> prev{};
    for(unsigned i = 0; i < keys.size(); i++)
        prev[i] = reg::value(keys[i]);
    const int surf = reg::value(K::water_surf);
    reg::set(K::water_surf, 2);
    reg::set(K::water_surf_stone, 0);
    BOOST_TEST(!ws::getStoneShore().on);
    BOOST_TEST(ws::getStoneShore().strength == 0.f);
    reg::set(K::water_surf_stone, 1);
    reg::set(K::water_surf_stone_percent, 50);
    reg::set(K::water_surf_stone_reach_px, 26);
    reg::set(K::water_surf_stone_spray_px, 13);
    reg::set(K::water_surf_stone_grain_percent, 80);
    reg::set(K::water_surf_stone_border_percent, 40);
    BOOST_TEST(ws::getStoneShore().on);
    BOOST_TEST(ws::getStoneShore().border == 0.4f);
    BOOST_TEST(ws::getStoneShore().strength == 0.5f);
    BOOST_TEST(ws::getStoneShore().reachPx == 26.f);
    BOOST_TEST(ws::getStoneShore().sprayPx == 13.f);
    BOOST_TEST(ws::getStoneShore().density == 0.8f);
    reg::set(K::water_surf, 0);
    BOOST_TEST(!ws::getStoneShore().on);
    reg::set(K::water_surf, surf);
    for(unsigned i = 0; i < keys.size(); i++)
        reg::set(keys[i], prev[i]);
    const glslTest::Interface fs = glslTest::parse(ws::getFragmentShader(ws::PART_SURF));
    BOOST_TEST_REQUIRE(fs.uniforms.count("uStone") == 1u);
    BOOST_TEST((fs.uniforms.at("uStone") == glslTest::Variable{"vec3", 0}));
    // (an obstacle in the open water: the waves come against the run of the swell, a unit vector)
    BOOST_TEST((fs.uniforms.at("uObstacleSea") == glslTest::Variable{"vec2", 0}));
    const std::array<float, 2> wave = ws::getWaveDirection();
    BOOST_TEST(std::hypot(wave[0], wave[1]) == 1.f, boost::test_tools::tolerance(1e-5f));

    // The footprint of an obstacle in the texture of the surf distance: the signed distance to its edge, more than half
    // inside, less outside, 0 beyond the range, nothing without obstacles; a wide foot covers more than a small one
    const unsigned w = 12, h = 12;
    ws::ShoreDistance shore;
    shore.build(w, h, triangleFlags(w, h, true));
    shore.setObstacles({});
    BOOST_TEST(shore.getObstacleTexture().empty());
    shore.setObstacles({ws::Obstacle{6.5f, 5.f * ws::ShoreDistance::SURF_ROW, ws::Footprint{}, 1.f}});
    BOOST_TEST(shore.getObstacleTexture().empty());
    const auto size = shore.getSurfTextureSize();
    const auto texel = [&](float x, float y) {
        const std::vector<uint8_t>& tex = shore.getObstacleTexture();
        const auto i = static_cast<unsigned>(x * ws::ShoreDistance::SURF_TEXELS);
        const auto j = static_cast<unsigned>(y / ws::ShoreDistance::SURF_ROW * ws::ShoreDistance::SURF_TEXELS);
        return tex[j * size[0] + i];
    };
    const auto inside = [&](const ws::Footprint& foot) {
        // (the stones are one source: an obstacle at a node, odd row shifted by half a node spacing)
        shore.setObstacles({ws::Obstacle{6.5f, 5.f * ws::ShoreDistance::SURF_ROW, foot, 1.f}});
        const std::vector<uint8_t>& tex = shore.getObstacleTexture();
        BOOST_TEST_REQUIRE(tex.size() == size_t(size[0]) * size[1]);
        unsigned in = 0, lit = 0;
        for(const uint8_t v : tex)
        {
            in += v > 128 ? 1u : 0u;
            lit += v ? 1u : 0u;
        }
        BOOST_TEST(lit < tex.size() / 2); // around the obstacle, not the map
        return in;
    };
    const unsigned small = inside({20, 20, 12, 12});
    const unsigned wide = inside({60, 60, 20, 35});
    BOOST_TEST(small >= 1u);
    BOOST_TEST(wide > 2 * small);
    // An obstacle that is no stone and stands on no node (like a ship between the nodes, long and narrow): the same
    // field, around its own centre; two obstacles overlap to the nearer edge
    const ws::Obstacle ship{3.3f, 7.4f * ws::ShoreDistance::SURF_ROW, ws::Footprint{50, 50, 10, 10}, 0.5f};
    shore.setObstacles({ship});
    BOOST_TEST(texel(3.3f, 7.4f * ws::ShoreDistance::SURF_ROW) > 128u);
    BOOST_TEST(texel(3.3f + 0.6f, 7.4f * ws::ShoreDistance::SURF_ROW) > 128u); // along the hull: inside
    BOOST_TEST(texel(3.3f, 8.4f * ws::ShoreDistance::SURF_ROW) < 128u);        // a row in front: outside
    BOOST_TEST(texel(3.3f, 8.4f * ws::ShoreDistance::SURF_ROW) > 0u);          // within the range
    BOOST_TEST(texel(9.3f, 7.4f * ws::ShoreDistance::SURF_ROW) == 0u);         // far away: nothing
    const unsigned serial = shore.getObstacleSerial();
    shore.setObstacles({ship, ws::Obstacle{9.3f, 7.4f * ws::ShoreDistance::SURF_ROW, ws::Footprint{20, 20, 12, 12}}});
    BOOST_TEST(shore.getObstacleSerial() != serial);
    BOOST_TEST(texel(9.3f, 7.4f * ws::ShoreDistance::SURF_ROW) > 128u);
    BOOST_TEST(texel(3.3f, 7.4f * ws::ShoreDistance::SURF_ROW) > 128u);
    // A weaker obstacle (like a border stone) reaches the waves over a shorter distance: the same inside, less outside;
    // one without strength is none
    const float row5 = 5.f * ws::ShoreDistance::SURF_ROW;
    shore.setObstacles({ws::Obstacle{6.5f, row5, ws::Footprint{20, 20, 12, 12}, 1.f}});
    const uint8_t fullCentre = texel(6.5f, row5), fullOut = texel(7.3f, row5);
    BOOST_TEST(fullOut > 0u);
    shore.setObstacles({ws::Obstacle{6.5f, row5, ws::Footprint{20, 20, 12, 12}, 0.35f}});
    BOOST_TEST(texel(6.5f, row5) == fullCentre);
    BOOST_TEST(texel(7.3f, row5) < fullOut);
    shore.setObstacles({ws::Obstacle{6.5f, row5, ws::Footprint{20, 20, 12, 12}, 0.f}});
    BOOST_TEST(shore.getObstacleTexture().empty());
    // The distance of the ellipse: negative inside, 0 on its edge, positive outside, per side its own semi-axis
    const ws::Footprint foot{56, 28, 14, 28};
    BOOST_TEST(ws::getFootprintDistance(foot, 0.f, 0.f) < 0.f);
    BOOST_TEST(ws::getFootprintDistance(foot, -1.f, 0.f) == 0.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ws::getFootprintDistance(foot, 0.5f, 0.f) == 0.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ws::getFootprintDistance(foot, 0.f, 0.5f * ws::ShoreDistance::SURF_ROW) == 0.f,
               boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ws::getFootprintDistance(foot, 1.f, 0.f) == 0.5f * ws::SURF_NODE_PX,
               boost::test_tools::tolerance(1e-2f));
}

BOOST_AUTO_TEST_CASE(ShaderConstantsMatchTheCode)
{
    using namespace graphicsMod::waterSurface;
    // Values the shader keeps as constants and the code uses for the geometry and the switches (reach of the coast,
    // swash, surf texture): both sides the same
    const std::map<std::string, float> shared = {
      {"COAST_END", COAST_NODES},
      {"COAST_FULL", COAST_FULL_NODES},
      {"SURGE_PX", SURGE_PX},
      {"ICE_CALM", ICE_CALM_NODES},
      {"ICE_CALM_FADE", ICE_CALM_FADE_NODES},
      {"MUD_BRIGHTNESS", MUD_BRIGHTNESS},
      {"OBSTACLE_RANGE_PX", OBSTACLE_RANGE_PX},
      {"SURF_GRASS", SURF_GRASS},
      {"SURF_PER_CYCLE", SURF_PER_CYCLE},
      {"SURF_WAVE", SURF_WAVE_NODES},
      {"SURF_GRAIN_PX", SURF_GRAIN_PX},
      {"SURF_FOAM_EDGE", SURF_FOAM_EDGE},
      {"SURF_FOAM_FROM", SURF_FOAM_FROM},
      {"SURF_FOAM_GRAIN", SURF_FOAM_GRAIN},
      {"SURF_LACE_CELL_PX", SURF_LACE_CELL_PX},
      {"SURF_LACE_FINE_PX", SURF_LACE_FINE_PX},
      {"SURF_LACE_DENS", SURF_LACE_DENS},
      {"SURF_LACE_FROM", SURF_LACE_FROM_NODES},
      {"SURF_LACE_OPEN_FROM", SURF_LACE_OPEN_FROM},
      {"SURF_LACE_GATE", SURF_LACE_GATE},
      {"SURF_LACE_WAVES", static_cast<float>(SURF_LACE_WAVES)},
      {"SURF_ROW", ShoreDistance::SURF_ROW},
      {"SURF_TEXELS", static_cast<float>(ShoreDistance::SURF_TEXELS)},
      {"SURF_RADIUS", static_cast<float>(ShoreDistance::SURF_DISTANCE_RADIUS)},
      {"SWASH_RUN", SWASH_RUN},
      {"SWASH_DOWN", SWASH_DOWN},
      {"SWASH_LOBES", SWASH_LOBES},
      {"SWASH_UP", SWASH_UP},
      {"SWASH_BACK", SWASH_BACK},
      {"SWASH_DRY", SWASH_DRY},
      {"SWASH_FILM", SWASH_FILM},
      {"SWASH_SHARE_PER_NODE", SWASH_SHARE_PER_NODE},
      {"SWASH_DRAIN", SWASH_DRAIN},
      {"SWASH_LAYER_GUARD", SWASH_LAYER_GUARD},
      {"SWASH_LAND", SWASH_LAND},
      {"SWASH_LAND_FADE", SWASH_LAND_FADE},
      {"SWASH_FRONT_BULGE_PX", SWASH_FRONT_BULGE_PX},
      {"SWASH_ROCK_FROM", SWASH_ROCK_FROM},
      {"SWASH_ROCK_TO", SWASH_ROCK_TO},
      {"SWASH_MAX_COVER", SWASH_MAX_COVER},
      {"ROCK_LEAD", ROCK_LEAD},
      {"ROCK_RISE", ROCK_RISE},
      {"ROCK_FALL", ROCK_FALL},
      {"ROCK_OPEN", ROCK_OPEN},
      {"ROCK_FOOT", ROCK_FOOT},
      {"SWELL_CAP_STRETCH", SWELL_CAP_STRETCH},
      {"RIVER_TEXELS", static_cast<float>(graphicsMod::riverFlow::TEXELS)},
      {"WAKE_MAX_POINTS", static_cast<float>(graphicsMod::shipWake::MAX_POINTS)},
    };
    const glslTest::Interface fs = glslTest::parse(getFragmentShader());
    for(const auto& constant : shared)
    {
        BOOST_TEST_CONTEXT(constant.first)
        {
            BOOST_TEST_REQUIRE(fs.constants.count(constant.first) == 1u);
            BOOST_TEST(static_cast<float>(fs.constants.at(constant.first)) == constant.second);
        }
    }
}

namespace {
/// A GL driver without a context for the wrap of the textures: the active unit, the 2D texture bound per unit and the
/// wrap along t per texture
struct FakeWrapGl
{
    static GLenum activeUnit;
    static std::map<GLenum, GLuint> bound;
    static std::map<GLuint, GLint> wrapT;

    static void APIENTRY activeTexture(GLenum unit) { activeUnit = unit; }
    static void APIENTRY bindTexture(GLenum, GLuint texture) { bound[activeUnit] = texture; }
    static void APIENTRY getInteger(GLenum name, GLint* value)
    {
        *value = name == GL_ACTIVE_TEXTURE ? static_cast<GLint>(activeUnit) : static_cast<GLint>(bound[activeUnit]);
    }
    static void APIENTRY getParameter(GLenum, GLenum, GLint* value) { *value = wrapT[bound[activeUnit]]; }
    static void APIENTRY parameter(GLenum, GLenum, GLint value) { wrapT[bound[activeUnit]] = value; }
};
GLenum FakeWrapGl::activeUnit = GL_TEXTURE0;
std::map<GLenum, GLuint> FakeWrapGl::bound;
std::map<GLuint, GLint> FakeWrapGl::wrapT;

/// The fake driver in the glad pointers, the real ones back after the test
struct FakeWrapGlFixture
{
    PFNGLACTIVETEXTUREPROC activeTexture = glad_glActiveTexture;
    PFNGLBINDTEXTUREPROC bindTexture = glad_glBindTexture;
    PFNGLGETINTEGERVPROC getIntegerv = glad_glGetIntegerv;
    PFNGLGETTEXPARAMETERIVPROC getTexParameteriv = glad_glGetTexParameteriv;
    PFNGLTEXPARAMETERIPROC texParameteri = glad_glTexParameteri;

    FakeWrapGlFixture()
    {
        glad_glActiveTexture = &FakeWrapGl::activeTexture;
        glad_glBindTexture = &FakeWrapGl::bindTexture;
        glad_glGetIntegerv = &FakeWrapGl::getInteger;
        glad_glGetTexParameteriv = &FakeWrapGl::getParameter;
        glad_glTexParameteri = &FakeWrapGl::parameter;
    }
    ~FakeWrapGlFixture()
    {
        glad_glActiveTexture = activeTexture;
        glad_glBindTexture = bindTexture;
        glad_glGetIntegerv = getIntegerv;
        glad_glGetTexParameteriv = getTexParameteriv;
        glad_glTexParameteri = texParameteri;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(EdgeTextureIsClampedWhileTheClampExists, FakeWrapGlFixture)
{
    using namespace graphicsMod::waterSurface;
    // The texture on unit 0 is clamped along t while the clamp exists, then repeats as before; the active unit and the
    // bindings stay as they are, also when another texture was bound on unit 0 meanwhile
    FakeWrapGl::activeUnit = GL_TEXTURE3;
    FakeWrapGl::bound = {{GL_TEXTURE0, 7u}, {GL_TEXTURE3, 9u}};
    FakeWrapGl::wrapT = {{7u, GL_REPEAT}, {8u, GL_REPEAT}, {9u, GL_REPEAT}};
    {
        const EdgeRowClamp clamp;
        BOOST_TEST(FakeWrapGl::wrapT[7u] == GL_CLAMP_TO_EDGE);
        BOOST_TEST(FakeWrapGl::wrapT[9u] == GL_REPEAT);
        BOOST_TEST(FakeWrapGl::activeUnit == static_cast<GLenum>(GL_TEXTURE3));
        FakeWrapGl::bound[GL_TEXTURE0] = 8u;
    }
    BOOST_TEST(FakeWrapGl::wrapT[7u] == GL_REPEAT);
    BOOST_TEST(FakeWrapGl::wrapT[8u] == GL_REPEAT);
    BOOST_TEST(FakeWrapGl::bound[GL_TEXTURE0] == 8u);
    BOOST_TEST(FakeWrapGl::bound[GL_TEXTURE3] == 9u);
    BOOST_TEST(FakeWrapGl::activeUnit == static_cast<GLenum>(GL_TEXTURE3));

    // Nothing bound on unit 0: no texture changes
    FakeWrapGl::bound[GL_TEXTURE0] = 0u;
    {
        const EdgeRowClamp clamp;
    }
    BOOST_TEST(FakeWrapGl::wrapT.count(0u) == 0u);
    BOOST_TEST(FakeWrapGl::wrapT[7u] == GL_REPEAT);
}

BOOST_AUTO_TEST_SUITE_END()
