// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "resources/ResourceId.h"
#include "texturePacks/TexturePacks.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferPaletted.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bfs = boost::filesystem;
using texturePacks::FileKind;

namespace {
constexpr unsigned ATLAS_SIZE = 256;
/// Run type of an LBM body: this many pixels (128) of the next byte
constexpr uint8_t RUN_OF_128 = 0x81;
constexpr unsigned NUM_RUNS_OF_ATLAS = ATLAS_SIZE * ATLAS_SIZE / 128;

using Bytes = std::vector<uint8_t>;

void appendU16(Bytes& data, const unsigned value)
{
    data.push_back(static_cast<uint8_t>(value >> 8));
    data.push_back(static_cast<uint8_t>(value));
}

void appendChunk(Bytes& data, const std::string& id, const Bytes& content)
{
    data.insert(data.end(), id.begin(), id.end());
    appendU16(data, static_cast<unsigned>(content.size()) >> 16);
    appendU16(data, static_cast<unsigned>(content.size()));
    data.insert(data.end(), content.begin(), content.end());
    if(content.size() % 2u)
        data.push_back(0);
}

/// LBM file of the format of the original game. All colors of the palette have this red value.
Bytes makeLbm(const Bytes& body, const unsigned size = ATLAS_SIZE, const uint8_t compression = 0, const uint8_t red = 1)
{
    Bytes header;
    appendU16(header, size);
    appendU16(header, size);
    appendU16(header, 0);
    appendU16(header, 0);
    header.push_back(8); // Planes
    header.push_back(0); // Mask
    header.push_back(compression);
    header.resize(20, 0);
    Bytes palette(3u * 256u, 0);
    for(unsigned i = 0; i < 256; i++)
    {
        palette[3 * i] = red;
        palette[3 * i + 1] = static_cast<uint8_t>(i);
    }
    Bytes data{'F', 'O', 'R', 'M', 0, 0, 0, 0, 'P', 'B', 'M', ' '};
    appendChunk(data, "BMHD", header);
    appendChunk(data, "CMAP", palette);
    appendChunk(data, "BODY", body);
    return data;
}

Bytes makeAtlas(const uint8_t red = 1)
{
    return makeLbm(Bytes(ATLAS_SIZE * ATLAS_SIZE, 240), ATLAS_SIZE, 0, red);
}

/// Body of runs of 128 pixels
Bytes makeRuns(const unsigned numRuns)
{
    Bytes body;
    for(unsigned i = 0; i < numRuns; i++)
    {
        body.push_back(RUN_OF_128);
        body.push_back(240);
    }
    return body;
}

std::unique_ptr<glArchivItem_Bitmap_Raw> makeOriginal()
{
    auto palette = std::make_unique<libsiedler2::ArchivItem_Palette>();
    libsiedler2::PixelBufferPaletted buffer(ATLAS_SIZE, ATLAS_SIZE, 240);
    auto image = std::make_unique<glArchivItem_Bitmap_Raw>();
    BOOST_TEST_REQUIRE(image->create(buffer, palette.get()) == 0);
    image->setPalette(std::move(palette));
    return image;
}

struct PacksFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const std::unique_ptr<glArchivItem_Bitmap_Raw> original = makeOriginal();
    const ResourceId tex5 = "tex5", tex6 = "tex6", other = "other";

    ~PacksFixture() { texturePacks::deactivate(); }

    void writeFile(const bfs::path& file, const Bytes& data) const
    {
        bfs::create_directories(file.parent_path());
        boost::nowide::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    /// The only pack in the folder of the fixture with a file of this name and content
    texturePacks::Pack makePack(const std::string& fileName, const Bytes& data) const
    {
        writeFile(dir / "packs/pack" / fileName, data);
        const auto packs = texturePacks::findPacks({dir / "packs"});
        BOOST_TEST_REQUIRE(packs.size() == 1u);
        return packs[0];
    }
    bool isOriginalShown(const ResourceId& atlas = "tex5") const
    {
        return &texturePacks::getAtlas(atlas, *original) == original.get();
    }
    /// Red value of the colors of the atlas shown
    unsigned getShownRed() const { return texturePacks::getAtlas(tex5, *original).getPalette()->get(0).getRed(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TexturePacks, PacksFixture)

BOOST_AUTO_TEST_CASE(FileNamesAreReadTolerantly)
{
    const auto check = [](const std::string& name, const FileKind kind, const unsigned landscape) {
        BOOST_TEST_INFO(name);
        const auto file = texturePacks::parseFileName(name);
        BOOST_TEST_REQUIRE(file.has_value());
        BOOST_TEST((file->kind == kind));
        BOOST_TEST(file->landscape == landscape);
    };
    check("TEX5.LBM", FileKind::Atlas, 0u);
    check("TEX5(Tropical).LBM", FileKind::Atlas, 0u);
    check("tex6.lbm", FileKind::Atlas, 1u);
    check("Tex7(a (b) c).Lbm", FileKind::Atlas, 2u);
    check("MAP_0_Z.LST", FileKind::Objects, 0u);
    check("map_1_z(Name).lst", FileKind::Objects, 1u);
    check("MAP_2_Z(x).lst", FileKind::Objects, 2u);
    for(const std::string name : {"", "TEX4.LBM", "TEX8.LBM", "TEX55.LBM", "TEX5", "TEX5 (x).LBM", "TEX5(x.LBM",
                                  "TEX5.BMP", "aTEX5.LBM", "TEX5.LBM.bak", "MAP_3_Z.LST", "MAP_0.LST", "readme.txt",
                                  // An atlas is an image, the objects are an archive
                                  "TEX5.LST", "MAP_0_Z.LBM"})
    {
        BOOST_TEST_INFO(name);
        BOOST_TEST(!texturePacks::parseFileName(name).has_value());
    }
}

BOOST_AUTO_TEST_CASE(PacksAreFoundWithTheirFilesByLandscape)
{
    writeFile(dir / "packs/b/TEX7(x).LBM", {1});
    writeFile(dir / "packs/b/MAP_2_Z(x).LST", {1});
    writeFile(dir / "packs/b/readme.txt", {1});
    writeFile(dir / "packs/a/tex5.lbm", {1});
    writeFile(dir / "packs/file.lbm", {1});
    const auto packs = texturePacks::findPacks({dir / "packs", dir / "missing"});
    BOOST_TEST_REQUIRE(packs.size() == 2u);
    BOOST_TEST(packs[0].name == "a");
    BOOST_TEST(packs[0].atlases[0].filename() == "tex5.lbm");
    BOOST_TEST(packs[0].atlases[2].empty());
    BOOST_TEST(packs[0].objects[0].empty());
    BOOST_TEST(packs[1].name == "b");
    BOOST_TEST(packs[1].dir == dir / "packs/b");
    BOOST_TEST(packs[1].atlases[2].filename() == "TEX7(x).LBM");
    BOOST_TEST(packs[1].objects[2].filename() == "MAP_2_Z(x).LST");
    BOOST_TEST(!packs[1].isHd);
}

BOOST_AUTO_TEST_CASE(PackTellsItsLandscapes)
{
    writeFile(dir / "packs/a/TEX6.LBM", {1});
    writeFile(dir / "packs/a/MAP_2_Z.LST", {1});
    const auto packs = texturePacks::findPacks({dir / "packs"});
    BOOST_TEST_REQUIRE(packs.size() == 1u);
    BOOST_TEST(!texturePacks::hasLandscape(packs[0], 0));
    BOOST_TEST(texturePacks::hasLandscape(packs[0], 1));
    BOOST_TEST(texturePacks::hasLandscape(packs[0], 2));
}

BOOST_AUTO_TEST_CASE(FolderCalledLikeTheOriginalFilesIsNoPack)
{
    for(const std::string name : {"original", "Original", "ORIGINAL"})
    {
        BOOST_TEST_CONTEXT(name)
        {
            rttr::test::TmpFolder root;
            writeFile(root / name / "TEX5.LBM", {1});
            writeFile(root / "originals/TEX5.LBM", {1});
            const auto packs = texturePacks::findPacks({root});
            BOOST_TEST_REQUIRE(packs.size() == 1u);
            BOOST_TEST(packs[0].name == "originals");
            RTTR_REQUIRE_LOG_CONTAINS_SOME("ignored", false);
        }
    }
}

BOOST_AUTO_TEST_CASE(PacksOfTheUserComeFirst)
{
    const bfs::path oldUser = RTTRCONFIG.expandPath("<RTTR_USERDATA>");
    const bfs::path oldGame = RTTRCONFIG.expandPath("<RTTR_GAME>");
    RTTRCONFIG.overridePathMapping("USERDATA", dir / "user");
    RTTRCONFIG.overridePathMapping("GAME", dir / "game");
    const std::vector<bfs::path> roots = texturePacks::getDefaultRoots();
    RTTRCONFIG.overridePathMapping("USERDATA", oldUser);
    RTTRCONFIG.overridePathMapping("GAME", oldGame);
    BOOST_TEST_REQUIRE(roots.size() == 2u);
    BOOST_TEST(roots[0] == dir / "user/textures");
    BOOST_TEST(roots[1] == dir / "game/textures");

    writeFile(dir / "user/textures/same/TEX5.LBM", {1});
    writeFile(dir / "game/textures/same/TEX6.LBM", {1});
    writeFile(dir / "game/textures/onlyGame/TEX7.LBM", {1});
    const auto packs = texturePacks::findPacks(roots);
    BOOST_TEST_REQUIRE(packs.size() == 2u);
    BOOST_TEST(packs[0].name == "onlyGame");
    BOOST_TEST(packs[1].name == "same");
    BOOST_TEST(packs[1].dir == dir / "user/textures/same");
    BOOST_TEST(!packs[1].atlases[0].empty());
    BOOST_TEST(packs[1].atlases[1].empty());
}

BOOST_AUTO_TEST_CASE(FolderWithHdDescriptionIsNoPackToActivate)
{
    writeFile(dir / "packs/hd/hd.json", {'{', '}'});
    writeFile(dir / "packs/hd/TEX5.LBM", makeAtlas());
    const auto packs = texturePacks::findPacks({dir / "packs"});
    BOOST_TEST_REQUIRE(packs.size() == 1u);
    BOOST_TEST(packs[0].isHd);
    BOOST_TEST(!texturePacks::activate(packs[0]));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("HD package", false);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(isOriginalShown());
}

BOOST_AUTO_TEST_CASE(AtlasIsSwappedAndSwappedBack)
{
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(isOriginalShown());

    const auto pack = makePack("TEX5(Test).LBM", makeAtlas(7));
    BOOST_TEST_REQUIRE(texturePacks::activate(pack));
    BOOST_TEST_REQUIRE(texturePacks::getActive());
    BOOST_TEST(texturePacks::getActive()->name == "pack");
    BOOST_TEST(!isOriginalShown());
    BOOST_TEST(getShownRed() == 7u);
    // A landscape the pack has no file for and any other image stay original
    BOOST_TEST(isOriginalShown(tex6));
    BOOST_TEST(isOriginalShown(other));

    texturePacks::deactivate();
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(isOriginalShown());

    // The next pack replaces the active one without going through the original
    BOOST_TEST_REQUIRE(texturePacks::activate(pack));
    writeFile(dir / "other/second/TEX5.LBM", makeAtlas(9));
    BOOST_TEST_REQUIRE(texturePacks::activate(texturePacks::findPacks({dir / "other"})[0]));
    BOOST_TEST(getShownRed() == 9u);
    BOOST_TEST(texturePacks::getActive()->name == "second");
}

BOOST_AUTO_TEST_CASE(CompressedAtlasIsRead)
{
    BOOST_TEST_REQUIRE(
      texturePacks::activate(makePack("TEX5.LBM", makeLbm(makeRuns(NUM_RUNS_OF_ATLAS), ATLAS_SIZE, 1))));
    BOOST_TEST(!isOriginalShown());
    BOOST_TEST(texturePacks::getAtlas(tex5, *original).getPixelClrIdx(ATLAS_SIZE - 1, ATLAS_SIZE - 1) == 240u);
}

// The textures of water and lava are made with the palette animation of the original file: its colors rotate over the
// colors of the pack, a pack without animations still has moving water
BOOST_AUTO_TEST_CASE(AnimationRunsOverTheColorsOfThePack)
{
    BOOST_TEST_REQUIRE(texturePacks::activate(makePack("TEX5.LBM", makeAtlas(7))));
    const unsigned numColors = 8;
    const auto frames =
      LOADER.extractAnimatedTexture(texturePacks::getAtlas(tex5, *original), Rect(0, 0, 16, 16), 240, numColors);
    BOOST_TEST_REQUIRE(frames->size() == numColors);
    std::vector<unsigned> greens;
    for(unsigned i = 0; i < numColors; i++)
    {
        const auto* frame = dynamic_cast<const glArchivItem_Bitmap*>(frames->get(i));
        BOOST_TEST_REQUIRE(frame);
        const libsiedler2::ColorRGB color = frame->getPalette()->get(240);
        BOOST_TEST(color.getRed() == 7u);
        greens.push_back(color.getGreen());
    }
    BOOST_TEST(greens[0] == 240u);
    BOOST_TEST(greens[1] != greens[0]);
}

BOOST_AUTO_TEST_CASE(DamagedPackIsNotActivated)
{
    const Bytes atlas = makeAtlas();
    const std::vector<std::pair<std::string, Bytes>> damaged = {
      {"empty", {}},
      {"garbage", Bytes(5000, 0x5a)},
      {"other format", {'F', 'O', 'R', 'M', 0, 0, 0, 0, 'I', 'L', 'B', 'M'}},
      {"cut in the header", Bytes(atlas.begin(), atlas.begin() + 30)},
      {"cut in the palette", Bytes(atlas.begin(), atlas.begin() + 100)},
      {"cut in the image", Bytes(atlas.begin(), atlas.end() - 1000)},
      {"too small", makeLbm(Bytes(128 * 128, 240), 128)},
      {"too large", makeLbm(Bytes(512 * 512, 240), 512)},
      {"run longer than the image", makeLbm(makeRuns(NUM_RUNS_OF_ATLAS + 1), ATLAS_SIZE, 1)},
    };
    for(const auto& [name, data] : damaged)
    {
        BOOST_TEST_CONTEXT(name)
        {
            const auto pack = makePack("TEX5.LBM", data);
            BOOST_TEST(!texturePacks::activate(pack));
            RTTR_REQUIRE_LOG_CONTAINS_SOME("Texture pack pack: TEX5.LBM", false);
            BOOST_TEST(!texturePacks::getActive());
            BOOST_TEST(isOriginalShown());
        }
    }
}

BOOST_AUTO_TEST_CASE(MissingFilesAreDamaged)
{
    // Removed after the pack was found, as the folder can change any time
    const auto pack = makePack("TEX5.LBM", makeAtlas());
    bfs::remove(pack.atlases[0]);
    BOOST_TEST(!texturePacks::activate(pack));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("cannot be opened", false);

    // A folder without any file of a pack
    bfs::create_directories(dir / "empty/pack");
    const auto empty = texturePacks::findPacks({dir / "empty"});
    BOOST_TEST_REQUIRE(empty.size() == 1u);
    BOOST_TEST(!texturePacks::activate(empty[0]));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("no files", false);

    // An archive of objects that cannot be read
    writeFile(dir / "objects/pack/TEX5.LBM", makeAtlas());
    writeFile(dir / "objects/pack/MAP_0_Z.LST", {});
    BOOST_TEST(!texturePacks::activate(texturePacks::findPacks({dir / "objects"})[0]));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("MAP_0_Z.LST", false);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(isOriginalShown());
}

BOOST_AUTO_TEST_CASE(DamagedPackKeepsTheActiveOne)
{
    BOOST_TEST_REQUIRE(texturePacks::activate(makePack("TEX5.LBM", makeAtlas(7))));
    // One good and one damaged atlas: the pack counts as a whole
    writeFile(dir / "damaged/pack/TEX5.LBM", makeAtlas(9));
    writeFile(dir / "damaged/pack/TEX6.LBM", {1, 2, 3});
    BOOST_TEST(!texturePacks::activate(texturePacks::findPacks({dir / "damaged"})[0]));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("TEX6.LBM", false);
    BOOST_TEST(getShownRed() == 7u);
    BOOST_TEST(isOriginalShown(tex6));
}

BOOST_AUTO_TEST_SUITE_END()
