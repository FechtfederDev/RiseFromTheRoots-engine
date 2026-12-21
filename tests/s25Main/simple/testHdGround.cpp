// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GermanNumbers.h"
#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/terrain/HdGround.h"
#include "rttr/test/TmpFolder.hpp"
#include <glad/glad.h>
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace bnw = boost::nowide;
namespace hdg = graphicsMod::hdGround;

namespace {
boost::property_tree::ptree parseJson(const std::string& text)
{
    std::istringstream in(text);
    boost::property_tree::ptree tree;
    boost::property_tree::read_json(in, tree);
    return tree;
}

/// Names of the terrains of the map in the tests of sync
const std::vector<std::string> MAP_TERRAINS = {"gl_meadow1", "gl_meadow2", "gl_steppe", "gl_desert1", "gl_desert2"};

/// A map of 64 x 64 nodes in ground pixels (node distance 56 in both directions on the ground plane)
constexpr std::array<float, 2> PERIOD_PX = {{64.f * 56.f, 64.f * 28.f * 1.7320508f}};

bool isWhole(float value)
{
    return std::abs(value - std::round(value)) < 1e-3f;
}
} // namespace

BOOST_AUTO_TEST_SUITE(HdGroundSuite)

BOOST_AUTO_TEST_CASE(BlendOfMaterialsByDefault)
{
    // The HD ground blends the materials of a terrain by default; stage 0 draws one texture per terrain
    const graphicsMod::reg::Entry& entry = graphicsMod::reg::entry(graphicsMod::reg::Key::terrain_hd_materials);
    BOOST_TEST((entry.status == graphicsMod::reg::Status::Accepted));
    BOOST_TEST(entry.defaultValue == 1);
    BOOST_TEST(entry.maxValue == 1);
}

BOOST_AUTO_TEST_CASE(SpecsOfTheGroundBlock)
{
    BOOST_TEST(hdg::parseSpecs(parseJson(R"({"version": 1, "eintraege": []})")).empty());
    const auto specs = hdg::parseSpecs(parseJson(R"({"version": 1, "boden": [
        {"terrain": "gl_meadow1", "datei": "boden/meadow1.png", "px_pro_knoten": 128, "farbangleich": 0.5},
        {"terrain": "gl_steppe", "datei": "boden/steppe.png"}]})"));
    BOOST_TEST_REQUIRE(specs.size() == 2u);
    BOOST_TEST(specs[0].terrain == "gl_meadow1");
    BOOST_TEST(specs[0].file == "boden/meadow1.png");
    BOOST_TEST(specs[0].pxPerNode == 128.f);
    BOOST_TEST(specs[0].colorMatch == 0.5f);
    BOOST_TEST(specs[1].pxPerNode == hdg::DEFAULT_PX_PER_NODE);
    BOOST_TEST(specs[1].colorMatch == 0.f);
}

BOOST_AUTO_TEST_CASE(NumbersIgnoreTheLocaleOfTheGame)
{
    const germanNumbers::GlobalLocale german;
    const auto specs = hdg::parseSpecs(parseJson(R"({"version": 1, "boden": [
        {"terrain": "gl_meadow1", "datei": "boden/meadow1.png", "px_pro_knoten": 224, "farbangleich": 0.5,
         "mischung": {"gras": 0.6, "erde": -0.4}, "vielfalt": 0.3, "kante": 0.1, "hoehenblende": 0.35}]})"));
    BOOST_TEST_REQUIRE(specs.size() == 1u);
    BOOST_TEST(specs[0].pxPerNode == 224.f);
    BOOST_TEST(specs[0].colorMatch == 0.5f);
    BOOST_TEST(specs[0].variety == 0.3f);
    BOOST_TEST(specs[0].edge == 0.1f);
    BOOST_TEST(specs[0].heightBlend == 0.35f);
    BOOST_TEST_REQUIRE(specs[0].mix.size() == 2u);
    BOOST_TEST(specs[0].mix[0].lead == 0.6f);
    BOOST_TEST(specs[0].mix[1].lead == -0.4f);
}

BOOST_AUTO_TEST_CASE(MaterialsAndTheirMix)
{
    const auto description = parseJson(R"({"version": 1,
        "boden_materialien": {"gras": {"datei": "mat/gras.png", "px_pro_knoten": 224},
                              "erde": {"datei": "mat/erde.png"}},
        "boden": [{"terrain": "gl_meadow1", "datei": "m1.png", "vielfalt": 0.3, "kante": 0.2, "hoehenblende": 0.35,
                   "mischung": {"erde": -0.4, "gras": 0.6, "klee": -0.2, "trocken": 0.0, "dunkel": 0.1}},
                  {"terrain": "gl_steppe", "datei": "steppe.png"}]})");
    const auto materials = hdg::parseMaterialSpecs(description);
    BOOST_TEST_REQUIRE(materials.size() == 2u);
    BOOST_TEST(materials[0].name == "gras");
    BOOST_TEST(materials[0].file == "mat/gras.png");
    BOOST_TEST(materials[0].pxPerNode == 224.f);
    BOOST_TEST(materials[1].pxPerNode == hdg::DEFAULT_PX_PER_NODE);
    const auto specs = hdg::parseSpecs(description);
    BOOST_TEST_REQUIRE(specs.size() == 2u);
    // The materials with the highest leads, highest first
    BOOST_TEST_REQUIRE(specs[0].mix.size() == hdg::MAX_MATERIALS);
    BOOST_TEST(specs[0].mix[0].material == "gras");
    BOOST_TEST(specs[0].mix[1].material == "dunkel");
    BOOST_TEST(specs[0].mix[2].material == "trocken");
    BOOST_TEST(specs[0].mix[3].material == "klee");
    BOOST_TEST(specs[0].mix[3].lead == -0.2f);
    BOOST_TEST(specs[0].variety == 0.3f);
    BOOST_TEST(specs[0].edge == 0.2f);
    BOOST_TEST(specs[0].heightBlend == 0.35f);
    BOOST_TEST(specs[1].mix.empty());
    BOOST_TEST(hdg::parseMaterialSpecs(parseJson(R"({"version": 1})")).empty());
    BOOST_CHECK_THROW(hdg::parseMaterialSpecs(parseJson(R"({"boden_materialien": {"gras": {}}})")), std::runtime_error);
    BOOST_CHECK_THROW(hdg::parseSpecs(parseJson(R"({"boden": [{"terrain": "a", "datei": "a.png",
                                                    "mischung": {"gras": 9}}]})")),
                      std::runtime_error);
    BOOST_CHECK_THROW(hdg::parseSpecs(parseJson(R"({"boden": [{"terrain": "a", "datei": "a.png", "kante": 0,
                                                    "mischung": {"gras": 1}}]})")),
                      std::runtime_error);
}

BOOST_AUTO_TEST_CASE(SharesOfTheBlendFollowTheLeads)
{
    const std::array<float, hdg::MAX_MATERIALS> equal = {{0.f, 0.f, 0.f, 0.f}};
    const auto even = hdg::getBlendShares(equal, 3, 0.3f, 0.1f);
    BOOST_TEST(even[0] + even[1] + even[2] == 1.f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(even[3] == 0.f);
    for(unsigned k = 0; k < 3; k++)
        BOOST_TEST(even[k] == 1.f / 3.f, boost::test_tools::tolerance(0.1f));
    // A lead of more than the noise: that material almost alone
    const auto dominant = hdg::getBlendShares({{2.f, 0.f, -0.2f, -0.4f}}, 4, 0.3f, 0.1f);
    BOOST_TEST(dominant[0] > 0.95f);
    // More noise: the others show in patches, in the order of their leads
    const auto mixed = hdg::getBlendShares({{0.6f, 0.1f, 0.f, -0.4f}}, 4, 0.5f, 0.1f);
    BOOST_TEST(mixed[0] > mixed[1]);
    BOOST_TEST(mixed[1] > mixed[2]);
    BOOST_TEST(mixed[2] > mixed[3]);
    BOOST_TEST(mixed[1] > 0.05f);
}

BOOST_AUTO_TEST_CASE(WeightMapIsOneNoisePerMaterial)
{
    const auto size = hdg::getWeightMapSize(PERIOD_PX);
    // (about two texels per node distance, the ground plane is shortened in y)
    BOOST_TEST(size[0] == 128u);
    BOOST_TEST(size[1] == 111u);
    const std::vector<uint8_t> map = hdg::getWeightMap(PERIOD_PX, size[0], size[1]);
    BOOST_TEST_REQUIRE(map.size() == size_t(size[0]) * size[1] * hdg::MAX_MATERIALS);
    const size_t n = map.size() / hdg::MAX_MATERIALS;
    // Per channel mean 0 and deviation 1 (in units of WEIGHT_RANGE: 255 / 2 / 3), the channels independent
    std::array<double, hdg::MAX_MATERIALS> mean = {}, deviation = {};
    for(unsigned c = 0; c < hdg::MAX_MATERIALS; c++)
    {
        double sum = 0., sumSq = 0.;
        for(size_t i = 0; i < n; i++)
        {
            sum += map[i * hdg::MAX_MATERIALS + c];
            sumSq += double(map[i * hdg::MAX_MATERIALS + c]) * map[i * hdg::MAX_MATERIALS + c];
        }
        mean[c] = sum / n;
        deviation[c] = std::sqrt(sumSq / n - mean[c] * mean[c]);
        BOOST_TEST(mean[c] == 127.5, boost::test_tools::tolerance(0.01));
        BOOST_TEST(deviation[c] == 127.5 / hdg::WEIGHT_RANGE, boost::test_tools::tolerance(0.05));
    }
    double covariance = 0.;
    for(size_t i = 0; i < n; i++)
        covariance += (map[i * hdg::MAX_MATERIALS] - mean[0]) * (map[i * hdg::MAX_MATERIALS + 1] - mean[1]);
    BOOST_TEST(std::abs(covariance / n / (deviation[0] * deviation[1])) < 0.3);
    // Smooth: neighbouring texels differ by a small part of the range (it wraps with the map, read with repeat)
    unsigned maxStep = 0;
    for(unsigned y = 0; y < size[1]; y++)
    {
        for(unsigned x = 0; x < size[0]; x++)
        {
            const size_t i = (size_t(y) * size[0] + x) * hdg::MAX_MATERIALS;
            const size_t right = (size_t(y) * size[0] + (x + 1) % size[0]) * hdg::MAX_MATERIALS;
            const size_t below = (size_t((y + 1) % size[1]) * size[0] + x) * hdg::MAX_MATERIALS;
            maxStep =
              std::max({maxStep, unsigned(std::abs(map[i] - map[right])), unsigned(std::abs(map[i] - map[below]))});
        }
    }
    BOOST_TEST(maxStep < 64u);
}

BOOST_AUTO_TEST_CASE(BrokenGroundBlocksAreRejected)
{
    for(const char* text : {R"({"boden": [{"datei": "a.png"}]})", R"({"boden": [{"terrain": "gl_meadow1"}]})",
                            R"({"boden": [{"terrain": "a", "datei": "a.png", "farbangleich": 2}]})",
                            R"({"boden": [{"terrain": "a", "datei": "a.png", "farbangleich": "half"}]})",
                            R"({"boden": [{"terrain": "a", "datei": "a.png", "px_pro_knoten": 0}]})",
                            R"({"boden": [{"terrain": "a", "datei": "a.png"}, {"terrain": "a", "datei": "b.png"}]})"})
    {
        BOOST_CHECK_THROW(hdg::parseSpecs(parseJson(text)), std::runtime_error);
    }
}

BOOST_AUTO_TEST_CASE(StonesOfTheLavaBlock)
{
    BOOST_TEST(
      hdg::parseLavaSpecs(parseJson(R"({"version": 1, "boden": [{"terrain": "a", "datei": "a.png"}]})")).empty());
    const auto specs = hdg::parseLavaSpecs(parseJson(R"({"version": 1, "boden_lava": [
        {"terrain": "wl_lavaManyStone", "datei": "lava/many.png", "px_pro_knoten": 168, "farbangleich": 0.5},
        {"terrain": "wl_lavaFewStone", "datei": "lava/few.png"}]})"));
    BOOST_TEST_REQUIRE(specs.size() == 2u);
    BOOST_TEST(specs[0].terrain == "wl_lavaManyStone");
    BOOST_TEST(specs[0].file == "lava/many.png");
    BOOST_TEST(specs[0].pxPerNode == 168.f);
    // (only terrain, file and texture pixels per node)
    BOOST_TEST(specs[0].colorMatch == 0.f);
    BOOST_TEST(specs[1].pxPerNode == hdg::DEFAULT_PX_PER_NODE);
    for(const char* text :
        {R"({"boden_lava": [{"datei": "a.png"}]})",
         R"({"boden_lava": [{"terrain": "a", "datei": "a.png", "px_pro_knoten": 0}]})",
         R"({"boden_lava": [{"terrain": "a", "datei": "a.png"}, {"terrain": "a", "datei": "b.png"}]})"})
    {
        BOOST_CHECK_THROW(hdg::parseLavaSpecs(parseJson(text)), std::runtime_error);
    }
}

BOOST_AUTO_TEST_CASE(OnlySquarePowerOfTwoTextures)
{
    BOOST_TEST(hdg::isValidSize(512, 512));
    BOOST_TEST(hdg::isValidSize(hdg::MIN_TEXTURE_SIZE, hdg::MIN_TEXTURE_SIZE));
    BOOST_TEST(hdg::isValidSize(hdg::MAX_TEXTURE_SIZE, hdg::MAX_TEXTURE_SIZE));
    BOOST_TEST(!hdg::isValidSize(512, 256));
    BOOST_TEST(!hdg::isValidSize(500, 500));
    BOOST_TEST(!hdg::isValidSize(hdg::MIN_TEXTURE_SIZE / 2, hdg::MIN_TEXTURE_SIZE / 2));
    BOOST_TEST(!hdg::isValidSize(hdg::MAX_TEXTURE_SIZE * 2, hdg::MAX_TEXTURE_SIZE * 2));
}

BOOST_AUTO_TEST_CASE(ColorMatchMovesTheMeanToTheOriginal)
{
    hdg::Image image;
    image.width = image.height = 2;
    // BGRA: two pixels (r, g, b) = (100, 200, 50), two (60, 120, 30)
    image.bgra = {50, 200, 100, 255, 50, 200, 100, 255, 30, 120, 60, 255, 30, 120, 60, 255};
    hdg::Tile tile;
    tile.meanColor = hdg::getMeanColor(image);
    BOOST_TEST(tile.meanColor[0] == 80.f / 255.f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(tile.meanColor[1] == 160.f / 255.f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(tile.meanColor[2] == 40.f / 255.f, boost::test_tools::tolerance(1e-5f));
    const std::array<float, 3> original = {{0.4f, 0.4f, 0.2f}};
    tile.colorMatch = 0.f;
    BOOST_TEST(hdg::getTint(tile, original, tile.colorMatch) == (std::array<float, 3>{{1.f, 1.f, 1.f}}));
    tile.colorMatch = 1.f;
    const auto full = hdg::getTint(tile, original, tile.colorMatch);
    for(unsigned c = 0; c < 3; c++)
        BOOST_TEST(tile.meanColor[c] * full[c] == original[c], boost::test_tools::tolerance(1e-5f));
    tile.colorMatch = 0.5f;
    const auto half = hdg::getTint(tile, original, tile.colorMatch);
    for(unsigned c = 0; c < 3; c++)
        BOOST_TEST(half[c] == 0.5f * (1.f + full[c]), boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(hdg::getTint(tile, std::nullopt, 1.f) == (std::array<float, 3>{{1.f, 1.f, 1.f}}));
}

BOOST_AUTO_TEST_CASE(ToneIsTheShownGroundAgainstTheOriginal)
{
    namespace cm = graphicsMod::colorMatrix;
    const auto chroma = [](const cm::Color& color) {
        const float luma = cm::getLuma(color);
        return std::sqrt((color[0] - luma) * (color[0] - luma) + (color[1] - luma) * (color[1] - luma)
                         + (color[2] - luma) * (color[2] - luma));
    };
    // A meadow: the original saturated green with hardly any blue, the HD ground paler and as bright
    const cm::Color original = {{0.35f, 0.53f, 0.07f}};
    hdg::Tile tile;
    tile.meanColor = {{0.38f, 0.51f, 0.18f}};
    hdg::Paint paint;
    // Without an HD ground or an original color: the colors of the original
    BOOST_TEST(hdg::getTone(paint, original) == cm::IDENTITY);
    paint.tile = &tile;
    BOOST_TEST(hdg::getTone(paint, std::nullopt) == cm::IDENTITY);
    // The original color moves to the luma and the chroma of the ground, the hue of the original kept
    const cm::Matrix tone = hdg::getTone(paint, original);
    const cm::Color moved = cm::apply(tone, original);
    BOOST_TEST(cm::getLuma(moved) == cm::getLuma(tile.meanColor), boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(chroma(moved) == chroma(tile.meanColor), boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(moved[1] > moved[0]);
    BOOST_TEST(moved[0] > moved[2]);
    // A clump of the original stays green, paler
    const cm::Color clump = cm::apply(tone, {{0.2f, 0.4f, 0.05f}});
    BOOST_TEST(clump[1] > clump[0]);
    BOOST_TEST(clump[0] > clump[2]);
    BOOST_TEST(clump[1] - clump[2] < 0.35f);
    // The ground matched fully to the original: its color
    tile.colorMatch = 1.f;
    paint.tint = hdg::getTint(tile, original, tile.colorMatch);
    const cm::Matrix matched = hdg::getTone(paint, original);
    for(unsigned i = 0; i < matched.size(); i++)
        BOOST_TEST(matched[i] == cm::IDENTITY[i], boost::test_tools::tolerance(1e-4f));
    // A tint on the grass only leaves the sand that makes most of the ground: the tone of the ground without the tint
    const std::array<float, 9> tinted = hdg::getTone(paint, original);
    paint.grassMix = hdg::GrassMix::OnSand;
    hdg::Paint untinted;
    untinted.tile = &tile;
    BOOST_TEST(hdg::getTone(paint, original) == hdg::getTone(untinted, original));
    // The few flowers among the grass leave the mean to the grass: the tone with the tint
    paint.grassMix = hdg::GrassMix::WithFlowers;
    BOOST_TEST(hdg::getTone(paint, original) == tinted);
    paint.grassMix = hdg::GrassMix::None;
    // Limited for a gray original and a far off ground
    paint.tint = {{1.f, 1.f, 1.f}};
    BOOST_TEST(hdg::getTone(paint, cm::Color{{0.5f, 0.5f, 0.5f}})
               == cm::makeToneMatrix(cm::getLuma(tile.meanColor) / 0.5f, 1.f));
    BOOST_TEST(hdg::getTone(paint, cm::Color{{0.02f, 0.02f, 0.02f}}) == cm::makeToneMatrix(hdg::MAX_TONE, 1.f));
}

BOOST_AUTO_TEST_CASE(TextureAndCellsWrapWithTheMap)
{
    for(const float pxPerNode : {32.f, 64.f, 100.f, 128.f})
    {
        for(const unsigned size : {512u, 1024u, 2048u})
        {
            const hdg::Lattice lattice = hdg::getLattice(pxPerNode, size, PERIOD_PX);
            // Whole repeats of the texture over one period in each direction
            BOOST_TEST(isWhole(lattice.uv[0] * PERIOD_PX[0]));
            BOOST_TEST(isWhole(lattice.uv[3] * PERIOD_PX[1]));
            BOOST_TEST(lattice.uv[1] == 0.f);
            BOOST_TEST(lattice.uv[2] == 0.f);
            BOOST_TEST(lattice.uv[0] * PERIOD_PX[0] >= 1.f);
            // The period vectors of the map are whole vectors of the cells: (cellsX, 0) and (-cellsY / 2, cellsY)
            BOOST_TEST(lattice.cellsY % 2 == 0u);
            const auto& m = lattice.cell;
            BOOST_TEST(m[0] * PERIOD_PX[0] == float(lattice.cellsX), boost::test_tools::tolerance(1e-3f));
            BOOST_TEST(m[2] * PERIOD_PX[0] == 0.f);
            BOOST_TEST(m[1] * PERIOD_PX[1] == -0.5f * float(lattice.cellsY), boost::test_tools::tolerance(1e-3f));
            BOOST_TEST(m[3] * PERIOD_PX[1] == float(lattice.cellsY), boost::test_tools::tolerance(1e-3f));
            // A corner and its copies one period away get the same offset
            const int cellsX = static_cast<int>(lattice.cellsX), cellsY = static_cast<int>(lattice.cellsY);
            for(const auto& corner : {std::array<int, 2>{{0, 0}}, {{3, -5}}, {{-7, 11}}, {{cellsX - 1, cellsY - 1}}})
            {
                const auto wrapped = hdg::wrapCorner(corner[0], corner[1], lattice);
                BOOST_TEST(wrapped[0] >= 0);
                BOOST_TEST(wrapped[0] < cellsX);
                BOOST_TEST(wrapped[1] >= 0);
                BOOST_TEST(wrapped[1] < cellsY);
                BOOST_TEST(hdg::wrapCorner(corner[0] + cellsX, corner[1], lattice) == wrapped);
                BOOST_TEST(hdg::wrapCorner(corner[0] - cellsY / 2, corner[1] + cellsY, lattice) == wrapped);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(CellsAreAboutHalfATile)
{
    // 1024 texels at 64 per node: a tile of 16 nodes, cells of about 8 nodes (rows sqrt(3) / 2 of that apart)
    constexpr std::array<float, 2> largePeriod = {{1024.f * 56.f, 1024.f * 28.f * 1.7320508f}};
    const hdg::Lattice lattice = hdg::getLattice(64.f, 1024, largePeriod);
    const float tileNodes = 1.f / (lattice.uv[0] * 56.f);
    BOOST_TEST(tileNodes == 16.f, boost::test_tools::tolerance(0.01f));
    const float cellNodes = 1.f / (lattice.cell[0] * 56.f);
    BOOST_TEST(cellNodes == hdg::CELL_PER_TILE * 16.f, boost::test_tools::tolerance(0.02f));
    const float rowNodes = 1.f / (lattice.cell[3] * 56.f);
    BOOST_TEST(rowNodes == cellNodes * std::sqrt(3.f) / 2.f, boost::test_tools::tolerance(0.02f));
}

namespace {
/// A GL driver without a context for the upload of the textures: hands out names and records the names deleted
struct FakeTextureGl
{
    static GLuint nextName;
    static std::vector<GLuint> deleted;
    static std::string extensions;
    /// Anisotropy set per texture parameter call (0x84FE)
    static std::vector<GLfloat> anisotropy;

    static void APIENTRY gen(GLsizei n, GLuint* names)
    {
        for(GLsizei i = 0; i < n; i++)
            names[i] = ++nextName;
    }
    static void APIENTRY remove(GLsizei n, const GLuint* names) { deleted.insert(deleted.end(), names, names + n); }
    static void APIENTRY bind(GLenum, GLuint) {}
    static void APIENTRY parameter(GLenum, GLenum, GLint) {}
    static void APIENTRY image(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) {}
    static void APIENTRY getInteger(GLenum name, GLint* value) { *value = name == GL_MAX_TEXTURE_IMAGE_UNITS ? 16 : 0; }
    static void APIENTRY getFloat(GLenum, GLfloat* value) { *value = 16.f; }
    static void APIENTRY parameterFloat(GLenum, GLenum name, GLfloat value)
    {
        if(name == 0x84FE)
            anisotropy.push_back(value);
    }
    static const GLubyte* APIENTRY getString(GLenum name)
    {
        return reinterpret_cast<const GLubyte*>(name == GL_EXTENSIONS ? extensions.c_str() : "");
    }
};
GLuint FakeTextureGl::nextName = 0;
std::vector<GLuint> FakeTextureGl::deleted;
std::string FakeTextureGl::extensions;
std::vector<GLfloat> FakeTextureGl::anisotropy;

/// The fake driver in the glad pointers (in a context of its own), the real ones back and no package after the test
struct FakeTextureGlFixture
{
    PFNGLGENTEXTURESPROC genTextures = glad_glGenTextures;
    PFNGLDELETETEXTURESPROC deleteTextures = glad_glDeleteTextures;
    PFNGLBINDTEXTUREPROC bindTexture = glad_glBindTexture;
    PFNGLTEXPARAMETERIPROC texParameteri = glad_glTexParameteri;
    PFNGLTEXIMAGE2DPROC texImage2D = glad_glTexImage2D;
    PFNGLGETINTEGERVPROC getIntegerv = glad_glGetIntegerv;
    PFNGLGETFLOATVPROC getFloatv = glad_glGetFloatv;
    PFNGLTEXPARAMETERFPROC texParameterf = glad_glTexParameterf;
    PFNGLGETSTRINGPROC getString = glad_glGetString;

    FakeTextureGlFixture()
    {
        glad_glGenTextures = &FakeTextureGl::gen;
        glad_glDeleteTextures = &FakeTextureGl::remove;
        glad_glBindTexture = &FakeTextureGl::bind;
        glad_glTexParameteri = &FakeTextureGl::parameter;
        glad_glTexImage2D = &FakeTextureGl::image;
        glad_glGetIntegerv = &FakeTextureGl::getInteger;
        glad_glGetFloatv = &FakeTextureGl::getFloat;
        glad_glTexParameterf = &FakeTextureGl::parameterFloat;
        glad_glGetString = &FakeTextureGl::getString;
        FakeTextureGl::deleted.clear();
        FakeTextureGl::anisotropy.clear();
        FakeTextureGl::extensions.clear();
        graphicsMod::glContext::created();
    }
    ~FakeTextureGlFixture()
    {
        hdg::sync("", decode, MAP_TERRAINS);
        graphicsMod::glContext::destroying();
        glad_glGenTextures = genTextures;
        glad_glDeleteTextures = deleteTextures;
        glad_glBindTexture = bindTexture;
        glad_glTexParameteri = texParameteri;
        glad_glTexImage2D = texImage2D;
        glad_glGetIntegerv = getIntegerv;
        glad_glGetFloatv = getFloatv;
        glad_glTexParameterf = texParameterf;
        glad_glGetString = getString;
    }

    /// Images by file name: "<edge>.png" gives a gray square of that edge, other names fail
    static hdg::Image decode(const std::string& path)
    {
        const unsigned edge = std::stoul(bfs::path(path).stem().string());
        hdg::Image image;
        image.width = image.height = edge;
        image.bgra.assign(static_cast<size_t>(edge) * edge * 4u, 128u);
        return image;
    }

    /// A package in its own folder with the given block "boden"
    static void writePackage(const bfs::path& dir, const std::string& ground)
    {
        bfs::create_directories(dir);
        bnw::ofstream(dir / "hd.json") << R"({"version": 1, "eintraege": [], "boden": )" << ground << "}";
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(SwitchingThePackageReadsItsGround, FakeTextureGlFixture)
{
    const rttr::test::TmpFolder tmp;
    const bfs::path dirA = tmp.get() / "a", dirB = tmp.get() / "b";
    writePackage(dirA, R"([{"terrain": "gl_meadow1", "datei": "512.png", "px_pro_knoten": 128},
                          {"terrain": "gl_steppe", "datei": "broken.png"}])");
    writePackage(dirB, R"([{"terrain": "gl_steppe", "datei": "1024.png"}])");

    BOOST_TEST(!hdg::sync(dirA.string(), decode, MAP_TERRAINS).empty());
    const hdg::Tile* meadow = hdg::find("gl_meadow1");
    BOOST_TEST_REQUIRE(meadow);
    BOOST_TEST(meadow->size == 512u);
    BOOST_TEST(meadow->pxPerNode == 128.f);
    // A broken image keeps the original texture of its terrain only
    BOOST_TEST(!hdg::find("gl_steppe"));
    const unsigned textureA = meadow->texture;

    // The same package again: nothing is read
    BOOST_TEST(hdg::sync(dirA.string(), decode, MAP_TERRAINS).empty());
    BOOST_TEST(hdg::find("gl_meadow1") == meadow);

    // Another package: its ground only, the textures of the first one are deleted
    BOOST_TEST(!hdg::sync(dirB.string(), decode, MAP_TERRAINS).empty());
    BOOST_TEST(!hdg::find("gl_meadow1"));
    const hdg::Tile* steppe = hdg::find("gl_steppe");
    BOOST_TEST_REQUIRE(steppe);
    BOOST_TEST(steppe->size == 1024u);
    BOOST_TEST(steppe->pxPerNode == hdg::DEFAULT_PX_PER_NODE);
    BOOST_TEST((FakeTextureGl::deleted == std::vector<GLuint>{textureA}));

    // No package: every terrain original
    BOOST_TEST(hdg::sync("", decode, MAP_TERRAINS).empty());
    BOOST_TEST(!hdg::find("gl_steppe"));
}

BOOST_FIXTURE_TEST_CASE(TerrainsWithAMixBlendTheirMaterials, FakeTextureGlFixture)
{
    const rttr::test::TmpFolder tmp;
    const bfs::path dir = tmp.get() / "a";
    bfs::create_directories(dir);
    bnw::ofstream(dir / "hd.json") << R"({"version": 1, "eintraege": [],
        "boden_materialien": {"gras": {"datei": "256.png", "px_pro_knoten": 128}, "erde": {"datei": "128.png"},
                              "fels": {"datei": "broken.png"}},
        "boden": [{"terrain": "gl_meadow1", "datei": "512.png", "mischung": {"gras": 0.5, "erde": -0.2},
                   "vielfalt": 0.3},
                  {"terrain": "gl_meadow2", "datei": "1024.png", "mischung": {"gras": 0.5, "fels": 0.2}},
                  {"terrain": "gl_steppe", "datei": "64.png"}]})";

    BOOST_TEST(!hdg::sync(dir.string(), decode, MAP_TERRAINS).empty());
    const hdg::Tile* meadow = hdg::find("gl_meadow1");
    BOOST_TEST_REQUIRE(meadow);
    BOOST_TEST(meadow->numMaterials == 2u);
    BOOST_TEST(meadow->texture == 0u);
    BOOST_TEST_REQUIRE(meadow->materials[0]);
    BOOST_TEST(meadow->materials[0]->size == 256u);
    BOOST_TEST(meadow->materials[0]->pxPerNode == 128.f);
    BOOST_TEST(meadow->materials[1]->size == 128u);
    BOOST_TEST(meadow->leads[1] == -0.2f);
    BOOST_TEST(meadow->variety == 0.3f);
    // (the lattice of the cells follows the first material, the mean color is that of the gray images)
    BOOST_TEST(meadow->size == 256u);
    BOOST_TEST(meadow->meanColor[0] == 128.f / 255.f, boost::test_tools::tolerance(1e-3f));
    // A material that cannot be read: its terrain shows its texture
    const hdg::Tile* meadow2 = hdg::find("gl_meadow2");
    BOOST_TEST_REQUIRE(meadow2);
    BOOST_TEST(meadow2->numMaterials == 0u);
    BOOST_TEST(meadow2->size == 1024u);
    BOOST_TEST_REQUIRE(hdg::find("gl_steppe"));
    BOOST_TEST(hdg::find("gl_steppe")->size == 64u);

    // The textures only: every terrain its texture, the materials are not read
    const GLuint before = FakeTextureGl::nextName;
    BOOST_TEST(!hdg::sync(dir.string(), decode, MAP_TERRAINS, hdg::Source::Texture).empty());
    BOOST_TEST(FakeTextureGl::nextName - before == 3u);
    meadow = hdg::find("gl_meadow1");
    BOOST_TEST_REQUIRE(meadow);
    BOOST_TEST(meadow->numMaterials == 0u);
    BOOST_TEST(meadow->size == 512u);
}

BOOST_FIXTURE_TEST_CASE(OnlyTheTerrainsOfTheMapAndEachImageOnce, FakeTextureGlFixture)
{
    const rttr::test::TmpFolder tmp;
    const bfs::path dir = tmp.get() / "a";
    bfs::create_directories(dir);
    bnw::ofstream(dir / "hd.json") << R"({"version": 1, "eintraege": [],
        "boden_materialien": {"gras": {"datei": "256.png"}, "trocken": {"datei": "512.png"},
                              "schnee": {"datei": "128.png"}},
        "boden": [{"terrain": "gl_meadow1", "datei": "1024.png", "mischung": {"gras": 0.5, "trocken": 0.1}},
                  {"terrain": "gl_desert1", "datei": "512.png"}, {"terrain": "gl_desert2", "datei": "512.png"},
                  {"terrain": "wi_snow", "datei": "64.png", "mischung": {"schnee": 0.5}}]})";

    const GLuint before = FakeTextureGl::nextName;
    BOOST_TEST(!hdg::sync(dir.string(), decode, MAP_TERRAINS).empty());
    // A terrain not on the map is not read, nor the materials only it blends
    BOOST_TEST(!hdg::find("wi_snow"));
    // The deserts and the material share one texture: 256 and 512
    BOOST_TEST(FakeTextureGl::nextName - before == 2u);
    const hdg::Tile* desert1 = hdg::find("gl_desert1");
    const hdg::Tile* desert2 = hdg::find("gl_desert2");
    const hdg::Tile* meadow = hdg::find("gl_meadow1");
    BOOST_TEST_REQUIRE(desert1);
    BOOST_TEST_REQUIRE(desert2);
    BOOST_TEST_REQUIRE(meadow);
    BOOST_TEST(desert1->texture == desert2->texture);
    BOOST_TEST_REQUIRE(meadow->numMaterials == 2u);
    BOOST_TEST(meadow->materials[1]->texture == desert1->texture);

    // Another map: its terrains read again
    BOOST_TEST(!hdg::sync(dir.string(), decode, {"wi_snow"}).empty());
    BOOST_TEST(!hdg::find("gl_desert1"));
    BOOST_TEST_REQUIRE(hdg::find("wi_snow"));
    BOOST_TEST(hdg::find("wi_snow")->numMaterials == 1u);
}

BOOST_FIXTURE_TEST_CASE(LavaTerrainsGetTheirHdStones, FakeTextureGlFixture)
{
    const rttr::test::TmpFolder tmp;
    const bfs::path dir = tmp.get() / "a";
    bfs::create_directories(dir);
    bnw::ofstream(dir / "hd.json") << R"({"version": 1, "eintraege": [],
        "boden": [{"terrain": "wl_alpPasture", "datei": "512.png"}],
        "boden_lava": [{"terrain": "wl_lavaManyStone", "datei": "512.png", "px_pro_knoten": 168},
                       {"terrain": "wl_lavaFewStone", "datei": "broken.png"},
                       {"terrain": "wl_lava", "datei": "256.png"}]})";
    const std::vector<std::string> terrains = {"wl_alpPasture", "wl_lavaManyStone", "wl_lavaFewStone"};

    const GLuint before = FakeTextureGl::nextName;
    BOOST_TEST(!hdg::sync(dir.string(), decode, terrains).empty());
    const hdg::Tile* stones = hdg::findLava("wl_lavaManyStone");
    BOOST_TEST_REQUIRE(stones);
    BOOST_TEST(stones->size == 512u);
    BOOST_TEST(stones->pxPerNode == 168.f);
    // The stones are no ground of their terrain, and the image of the ground is read once
    BOOST_TEST(!hdg::find("wl_lavaManyStone"));
    BOOST_TEST(!hdg::findLava("wl_alpPasture"));
    BOOST_TEST_REQUIRE(hdg::find("wl_alpPasture"));
    BOOST_TEST(hdg::find("wl_alpPasture")->texture == stones->texture);
    BOOST_TEST(FakeTextureGl::nextName - before == 1u);
    // A broken image keeps the original stones, a terrain not on the map is not read
    BOOST_TEST(!hdg::findLava("wl_lavaFewStone"));
    BOOST_TEST(!hdg::findLava("wl_lava"));

    // No package: the original stones
    hdg::sync("", decode, terrains);
    BOOST_TEST(!hdg::findLava("wl_lavaManyStone"));
}

BOOST_FIXTURE_TEST_CASE(TexturesAreFilteredAnisotropicallyWhereTheDriverCan, FakeTextureGlFixture)
{
    const rttr::test::TmpFolder tmp;
    const bfs::path dirA = tmp.get() / "a", dirB = tmp.get() / "b";
    writePackage(dirA, R"([{"terrain": "gl_meadow1", "datei": "512.png"}])");
    writePackage(dirB, R"([{"terrain": "gl_meadow2", "datei": "512.png"}])");
    hdg::sync(dirA.string(), decode, MAP_TERRAINS);
    BOOST_TEST(FakeTextureGl::anisotropy.empty());

    FakeTextureGl::extensions = "GL_ARB_texture_rg GL_EXT_texture_filter_anisotropic";
    hdg::sync(dirB.string(), decode, MAP_TERRAINS);
    BOOST_TEST_REQUIRE(FakeTextureGl::anisotropy.size() == 1u);
    // (more than the shortening of the ground plane, less than the driver allows)
    BOOST_TEST(FakeTextureGl::anisotropy[0] > 1.8f);
    BOOST_TEST(FakeTextureGl::anisotropy[0] < 16.f);
}

BOOST_AUTO_TEST_CASE(GlslIsPartOfTheTerrainShader)
{
    const glslTest::Interface glsl = glslTest::parse(hdg::getGlsl());
    BOOST_TEST(glsl.functions.count("terrainHdGround") == 1u);
    BOOST_TEST((glsl.uniforms.at("uHdOn") == glslTest::Variable{"float"}));
    BOOST_TEST((glsl.uniforms.at("uHdTex") == glslTest::Variable{"sampler2D"}));
    BOOST_TEST((glsl.uniforms.at("uHdUv") == glslTest::Variable{"vec4"}));
    BOOST_TEST((glsl.uniforms.at("uHdCell") == glslTest::Variable{"vec4"}));
    BOOST_TEST((glsl.uniforms.at("uHdCells") == glslTest::Variable{"vec4"}));
    BOOST_TEST((glsl.uniforms.at("uHdMean") == glslTest::Variable{"vec3"}));
    BOOST_TEST((glsl.uniforms.at("uHdTint") == glslTest::Variable{"vec3"}));
    BOOST_TEST((glsl.uniforms.at("uHdTintOnGrass") == glslTest::Variable{"float"}));
    BOOST_TEST(glsl.functions.count("hdGrassShare") == 1u);
    BOOST_TEST((glsl.uniforms.at("uHdMaterials") == glslTest::Variable{"float"}));
    BOOST_TEST((glsl.uniforms.at("uHdMat") == glslTest::Variable{"sampler2D", hdg::MAX_MATERIALS}));
    BOOST_TEST((glsl.uniforms.at("uHdMatUv") == glslTest::Variable{"vec4", hdg::MAX_MATERIALS}));
    BOOST_TEST((glsl.uniforms.at("uHdMatMean") == glslTest::Variable{"vec4", hdg::MAX_MATERIALS}));
    BOOST_TEST((glsl.uniforms.at("uHdLead") == glslTest::Variable{"vec4"}));
    BOOST_TEST((glsl.uniforms.at("uHdBlend") == glslTest::Variable{"vec4"}));
    BOOST_TEST((glsl.uniforms.at("uHdWeights") == glslTest::Variable{"sampler2D"}));
    BOOST_TEST((glsl.uniforms.at("uHdWeightScale") == glslTest::Variable{"vec2"}));
    BOOST_TEST(glsl.constants.at("HD_WEIGHT_RANGE") == hdg::WEIGHT_RANGE);
}

BOOST_AUTO_TEST_SUITE_END()
