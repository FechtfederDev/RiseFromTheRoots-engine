// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/RiverFlow.h"
#include "graphicsMod/WaterSurface.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace graphicsMod;

BOOST_AUTO_TEST_SUITE(RiverFlowSuite)

namespace {
/// Builds the shore distance of the water triangles and the flow field with the given height per node
template<class AltitudeAt>
riverFlow::Field buildField(unsigned w, unsigned h, const std::vector<bool>& isWater, const AltitudeAt& altitudeAt)
{
    graphicsMod::waterSurface::ShoreDistance shore;
    shore.build(w, h, isWater);
    std::vector<float> altitude(w * h), shoreFlow(2 * w * h);
    std::vector<unsigned char> steps(w * h);
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            const unsigned i = y * w + x;
            altitude[i] = altitudeAt(x, y);
            steps[i] = static_cast<unsigned char>(shore.getNodeDistance(x, y));
            const std::array<float, 2> f = shore.getNodeFlow(x, y);
            shoreFlow[2 * i] = f[0];
            shoreFlow[2 * i + 1] = f[1];
        }
    }
    riverFlow::Field field;
    field.build(w, h, isWater, altitude, steps, shoreFlow);
    return field;
}

/// Land everywhere except a channel along x: water triangles of the nodes x0..x1, y0..y1
std::vector<bool> channel(unsigned w, unsigned h, unsigned x0, unsigned x1, unsigned y0, unsigned y1)
{
    std::vector<bool> isWater(2 * w * h, false);
    for(unsigned y = y0; y <= y1; y++)
        for(unsigned x = x0; x <= x1; x++)
            isWater[(y * w + x) * 2] = isWater[(y * w + x) * 2 + 1] = true;
    return isWater;
}

float maxStrength(const riverFlow::Field& field)
{
    float res = 0.f;
    for(unsigned y = 0; y < field.getHeight(); y++)
        for(unsigned x = 0; x < field.getWidth(); x++)
            res = std::max(res, field.getStrength(x, y));
    return res;
}
} // namespace

BOOST_AUTO_TEST_CASE(SeaStaysCalm)
{
    // Wide sea with an uneven, sloped ground and a coast along the top: no flow anywhere
    const unsigned w = 48, h = 48;
    std::vector<bool> isWater(2 * w * h, true);
    for(unsigned i = 0; i < 2 * w * 3; i++)
        isWater[i] = false;
    const riverFlow::Field field =
      buildField(w, h, isWater, [](unsigned x, unsigned y) { return 60.f - float(y) + float((x * 7 + y * 3) % 5); });
    BOOST_TEST(field.getNumFlowing() == 0u);
    BOOST_TEST(maxStrength(field) == 0.f);
}

BOOST_AUTO_TEST_CASE(NarrowSlopedChannelFlowsDownhill)
{
    // Narrow channel along x falling by one height step per node: flows in +x along its axis
    const unsigned w = 40, h = 24;
    const riverFlow::Field field =
      buildField(w, h, channel(w, h, 4, 33, 9, 13), [](unsigned x, unsigned) { return 50.f - float(x); });
    BOOST_TEST(field.getNumFlowing() > 0u);
    unsigned numChecked = 0;
    for(unsigned x = 10; x < 28; x++)
    {
        const float strength = field.getStrength(x, 11);
        BOOST_TEST(strength > 0.5f);
        const std::array<float, 2> dir = field.getDirection(x, 11);
        BOOST_TEST(dir[0] > 0.9f);
        BOOST_TEST(std::abs(dir[1]) < 0.3f);
        numChecked++;
    }
    BOOST_TEST(numChecked > 0u);
    // Land stays without flow
    BOOST_TEST(field.getStrength(20, 3) == 0.f);
}

BOOST_AUTO_TEST_CASE(FlatChannelStaysCalm)
{
    const unsigned w = 40, h = 24;
    const riverFlow::Field field =
      buildField(w, h, channel(w, h, 4, 33, 9, 13), [](unsigned, unsigned) { return 20.f; });
    BOOST_TEST(field.getNumFlowing() == 0u);
    BOOST_TEST(maxStrength(field) == 0.f);
}

BOOST_AUTO_TEST_CASE(ShortDropStaysCalm)
{
    // Steep but short: the piece falls by less than MIN_DROP in all
    const unsigned w = 40, h = 24;
    const riverFlow::Field field = buildField(w, h, channel(w, h, 10, 12, 9, 13), [](unsigned x, unsigned) {
        return 50.f - std::min(1.f, float(riverFlow::MIN_DROP) / 6.f) * float(x);
    });
    BOOST_TEST(maxStrength(field) == 0.f);
}

BOOST_AUTO_TEST_CASE(SteepPieceAtOpenWaterStaysCalm)
{
    // A steep narrow channel falling straight into wide water (half width HALF_TO, not yet the sea of SEA_FROM): a
    // mountain coast among reefs or a strait, not a river; it would flow without the rule of OPEN_GAP
    const unsigned w = 48, h = 30;
    std::vector<bool> isWater = channel(w, h, 20, 23, 2, 14);
    const std::vector<bool> lake = channel(w, h, 0, w - 1, 15, 23);
    for(unsigned i = 0; i < isWater.size(); i++)
        isWater[i] = isWater[i] || lake[i];
    const riverFlow::Field field =
      buildField(w, h, isWater, [](unsigned, unsigned y) { return y < 15 ? 60.f - 2.f * float(y) : 20.f; });
    BOOST_TEST(field.getNumFlowing() == 0u);
    BOOST_TEST(maxStrength(field) == 0.f);
}

BOOST_AUTO_TEST_CASE(TiltedLakeAsCascadeCalmCascadeOrCalm)
{
    // A small lake tilted along x: no longer along its flow than across, a tilted lake; the mode of setLakes scales it
    const unsigned w = 30, h = 24;
    riverFlow::Field field =
      buildField(w, h, channel(w, h, 10, 16, 8, 14), [](unsigned x, unsigned) { return 50.f - 1.5f * float(x); });
    const unsigned flowing = field.getNumFlowing();
    const float strongest = maxStrength(field);
    BOOST_TEST(flowing > 0u);
    BOOST_TEST(strongest > 0.5f);
    BOOST_TEST(field.isLake(13, 11));
    const unsigned serial = field.getSerial();
    field.setLakes(1);
    BOOST_TEST(field.getSerial() != serial);
    BOOST_TEST(field.getNumFlowing() == flowing);
    BOOST_TEST(std::abs(maxStrength(field) - riverFlow::LAKE_CALM * strongest) < 1e-5f);
    field.setLakes(2);
    BOOST_TEST(field.getNumFlowing() == 0u);
    field.setLakes(0);
    BOOST_TEST(maxStrength(field) == strongest);
    // A long channel is a river: the mode of the lakes does not touch it
    riverFlow::Field river =
      buildField(w + 10, h, channel(w + 10, h, 4, 33, 9, 13), [](unsigned x, unsigned) { return 50.f - float(x); });
    BOOST_TEST(!river.isLake(20, 11));
    const float riverStrength = maxStrength(river);
    river.setLakes(2);
    BOOST_TEST(maxStrength(river) == riverStrength);
}

BOOST_AUTO_TEST_CASE(WildOnlyWhereSteep)
{
    // Whitewater only where it is steep: a channel falling one height step per node flows fully without wildness, one
    // falling three steps is wild (alpha of the texture 0.5 + 0.5 * wildness); calm tilted lakes are never wild
    const unsigned w = 40, h = 24;
    const riverFlow::Field gentle =
      buildField(w, h, channel(w, h, 4, 33, 9, 13), [](unsigned x, unsigned) { return 50.f - float(x); });
    const riverFlow::Field steep =
      buildField(w, h, channel(w, h, 4, 33, 9, 13), [](unsigned x, unsigned) { return 130.f - 3.f * float(x); });
    for(unsigned x = 10; x < 28; x++)
    {
        BOOST_TEST(gentle.getStrength(x, 11) > 0.5f);
        BOOST_TEST(gentle.getWild(x, 11) == 0.f);
        BOOST_TEST(steep.getWild(x, 11) > 0.9f);
    }
    BOOST_TEST(steep.getWild(20, 3) == 0.f);
    const std::array<unsigned, 2> size = steep.getTextureSize();
    const size_t texel = (size_t(11 * riverFlow::TEXELS) * size[0] + 18 * riverFlow::TEXELS) * 4u;
    BOOST_TEST(steep.getTexture()[texel + 3] > 220u);
    BOOST_TEST(std::abs(int(gentle.getTexture()[texel + 3]) - 128) <= 1);
    riverFlow::Field lake =
      buildField(30, h, channel(30, h, 10, 16, 8, 14), [](unsigned x, unsigned) { return 90.f - 3.f * float(x); });
    const auto maxWild = [](const riverFlow::Field& field) {
        float res = 0.f;
        for(unsigned y = 0; y < field.getHeight(); y++)
            for(unsigned x = 0; x < field.getWidth(); x++)
                res = std::max(res, field.getWild(x, y));
        return res;
    };
    BOOST_TEST(lake.isLake(13, 11));
    BOOST_TEST(maxWild(lake) > 0.5f);
    lake.setLakes(1);
    BOOST_TEST(maxWild(lake) == 0.f);
}

BOOST_AUTO_TEST_CASE(TextureMatchesField)
{
    const unsigned w = 40, h = 24;
    const riverFlow::Field field =
      buildField(w, h, channel(w, h, 4, 33, 9, 13), [](unsigned x, unsigned) { return 50.f - float(x); });
    const std::array<unsigned, 2> size = field.getTextureSize();
    BOOST_TEST(size[0] == w * riverFlow::TEXELS);
    BOOST_TEST(size[1] == h * riverFlow::TEXELS);
    BOOST_TEST(field.getTexture().size() == size_t(size[0]) * size[1] * 4u);
}

BOOST_AUTO_TEST_SUITE_END()
