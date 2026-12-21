// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/terrain/DecoClusters.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace dc = graphicsMod::decoClusters;
namespace reg = graphicsMod::reg;

namespace {
struct DefaultSettings
{
    DefaultSettings() { reg::resetToDefaults(); }
    ~DefaultSettings() { reg::resetToDefaults(); }
};
constexpr unsigned MAP_WIDTH = 96;
constexpr unsigned MAP_HEIGHT = 80;
constexpr dc::Params SHAPE{0.4f, 0.15f, 2.f, 6.f};

float mean(const std::vector<float>& v)
{
    return std::accumulate(v.begin(), v.end(), 0.f) / static_cast<float>(v.size());
}
float shareAbove(const std::vector<float>& v, float limit)
{
    return static_cast<float>(std::count_if(v.begin(), v.end(), [limit](float f) { return f > limit; }))
           / static_cast<float>(v.size());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(DecoClustersSuite, DefaultSettings)

BOOST_AUTO_TEST_CASE(ParamsComeFromTheSettings)
{
    BOOST_TEST(dc::isEnabled());
    const dc::Params p = dc::getParams();
    BOOST_TEST(p.amount == 0.5f);
    BOOST_TEST(p.single == 0.15f);
    BOOST_TEST(p.radiusNodes == 3.f);
    BOOST_TEST(p.spacingNodes == 6.f);
    reg::set(reg::Key::deco_clusters_radius_nodes, 2);
    BOOST_TEST((dc::getParams() != p));
    reg::set(reg::Key::deco_clusters, 0);
    BOOST_TEST(!dc::isEnabled());
}

BOOST_AUTO_TEST_CASE(FieldKeepsTheAmountInFewDenseGroups)
{
    const std::vector<float> field = dc::makeField(MAP_WIDTH, MAP_HEIGHT, SHAPE);
    BOOST_TEST_REQUIRE(field.size() == MAP_WIDTH * MAP_HEIGHT);
    // The mean over the map is the amount
    BOOST_TEST(mean(field) == SHAPE.amount, boost::test_tools::tolerance(0.01f));
    BOOST_TEST(*std::max_element(field.begin(), field.end()) <= dc::MAX_GAIN);
    // Most of the plants stand in the groups, which cover a small share of the map: much denser there
    BOOST_TEST(shareAbove(field, SHAPE.amount) < 0.3f);
    BOOST_TEST(*std::max_element(field.begin(), field.end()) > 4.f * SHAPE.amount);
    // Between the groups only the single plants: far below the amount on most of the map
    BOOST_TEST(shareAbove(field, 0.5f * SHAPE.amount) < 0.35f);
    // (the single plants spread over the free ground: a bit more than their share of the amount there)
    const float singleOnly = *std::min_element(field.begin(), field.end());
    BOOST_TEST(singleOnly >= SHAPE.amount * SHAPE.single);
    BOOST_TEST(singleOnly < 1.5f * SHAPE.amount * SHAPE.single);
}

BOOST_AUTO_TEST_CASE(FullGroupsGrowToKeepTheAmount)
{
    // Few groups far apart: their cores are full (MAX_GAIN), their rims take the rest of the amount
    const dc::Params farApart{0.2f, 0.15f, 2.f, 10.f};
    const std::vector<float> field = dc::makeField(MAP_WIDTH, MAP_HEIGHT, farApart);
    BOOST_TEST(*std::max_element(field.begin(), field.end()) == dc::MAX_GAIN);
    BOOST_TEST(mean(field) == farApart.amount, boost::test_tools::tolerance(0.02f));
}

BOOST_AUTO_TEST_CASE(FieldIsFixedToTheMapAndWraps)
{
    BOOST_TEST(dc::makeField(MAP_WIDTH, MAP_HEIGHT, SHAPE) == dc::makeField(MAP_WIDTH, MAP_HEIGHT, SHAPE));
    // Without single plants nothing grows between the groups
    const std::vector<float> none = dc::makeField(MAP_WIDTH, MAP_HEIGHT, dc::Params{0.4f, 0.f, 2.f, 6.f});
    BOOST_TEST(*std::min_element(none.begin(), none.end()) == 0.f);
    // Across the edge of the map the weights continue: neighbours there differ no more than anywhere inside
    const auto weight = [](unsigned x, unsigned y) {
        return dc::getGroupWeight(x, y, MAP_WIDTH, MAP_HEIGHT, 2.f, 6.f);
    };
    float seam = 0.f, inner = 0.f;
    for(unsigned y = 0; y < MAP_HEIGHT; y++)
    {
        seam = std::max(seam, std::abs(weight(MAP_WIDTH - 1, y) - weight(0, y)));
        for(unsigned x = 0; x + 1 < MAP_WIDTH; x++)
            inner = std::max(inner, std::abs(weight(x, y) - weight(x + 1, y)));
    }
    BOOST_TEST(seam <= inner);
    // Larger groups cover more of the map
    const auto covered = [](float radius) {
        return shareAbove(dc::makeField(MAP_WIDTH, MAP_HEIGHT, dc::Params{0.4f, 0.f, radius, 6.f}), 0.f);
    };
    BOOST_TEST(covered(3.f) > covered(2.f));
}

BOOST_AUTO_TEST_SUITE_END()
