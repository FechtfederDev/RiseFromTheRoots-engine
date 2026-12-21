// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/CastShadow.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/SpriteHook.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "hd/HdPng.h"
#include "helpers/OptionalIO.h"
#include "ogl/glSmartBitmap.h"
#include "resources/ResourceId.h"
#include "uiHelper/pngFiles.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noGranite.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Bitmap_Raw.h"
#include "libsiedler2/ArchivItem_Bitmap_Shadow.h"
#include "libsiedler2/ArchivItem_Bob.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using libsiedler2::ColorBGRA;
using libsiedler2::PixelBufferBGRA;
namespace bfs = boost::filesystem;

namespace {
// Test images made with a reference encoder. RGBA uses a different row filter in each row (none, sub, up, average,
// paeth), pixel (x, y) = (r, g, b, a) = (10x + 40y, 200 - 30x - y, 7y + x, 255 - 50y).
const std::vector<uint8_t> PNG_RGBA = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x05, 0x08, 0x06, 0x00, 0x00, 0x00, 0x80, 0x71, 0x56, 0xa2, 0x00,
  0x00, 0x00, 0x3a, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x60, 0x38, 0xc1, 0xf0, 0x9f, 0x6b, 0x15,
  0xe3, 0x7f, 0x91, 0x1e, 0xa6, 0xff, 0x8c, 0x1a, 0xc7, 0xd9, 0xcf, 0x72, 0x3d, 0x62, 0x64, 0x00, 0x61,
  0x26, 0x8d, 0xff, 0xec, 0xe7, 0x60, 0x98, 0x39, 0x20, 0x89, 0x4f, 0x46, 0xf2, 0x23, 0xcb, 0x73, 0x10,
  0x66, 0x01, 0x89, 0x70, 0xfd, 0x67, 0x64, 0x00, 0x61, 0x00, 0x08, 0x44, 0x17, 0x8e, 0xa6, 0xbe, 0x9d,
  0xe2, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
const std::vector<uint8_t> PNG_GRAY = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
  0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x00, 0x00, 0x00, 0x00, 0x57, 0xdd, 0x52, 0xf8, 0x00, 0x00, 0x00,
  0x0e, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x64, 0x68, 0x60, 0x39, 0x61, 0x0e, 0x00, 0x03, 0xdf, 0x01,
  0x85, 0x64, 0xbb, 0xff, 0x9c, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
const std::vector<uint8_t> PNG_GRAYA = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
  0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x04, 0x00, 0x00, 0x00, 0x5e, 0x2b, 0xb7, 0x01, 0x00, 0x00, 0x00,
  0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x32, 0x62, 0xb0, 0xf9, 0x0f, 0x00, 0x02, 0x4e, 0x01, 0x70,
  0x53, 0x25, 0x16, 0xd4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
const std::vector<uint8_t> PNG_RGB = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
  0x01, 0x00, 0x00, 0x00, 0x02, 0x08, 0x02, 0x00, 0x00, 0x00, 0x16, 0xe3, 0x21, 0x70, 0x00, 0x00, 0x00, 0x10, 0x49,
  0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x66, 0x64, 0x62, 0x66, 0x66, 0x61, 0x61, 0x05, 0x00, 0x00, 0x67, 0x00, 0x1a,
  0xb6, 0x25, 0xc9, 0xda, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
const std::vector<uint8_t> PNG_PALETTE = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00,
  0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x03, 0x00, 0x00, 0x00, 0x28, 0xcb, 0x34, 0xbb, 0x00,
  0x00, 0x00, 0x0a, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x60, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01,
  0x48, 0xaf, 0xa4, 0x71, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
const std::vector<uint8_t> PNG_INTERLACED = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
  0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x01, 0x68, 0x12, 0xf4, 0x1f, 0x00, 0x00, 0x00,
  0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x60, 0x64, 0x62, 0x66, 0x01, 0x00, 0x00, 0x19, 0x00, 0x0b,
  0xe7, 0x5a, 0x46, 0xa4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

void writeFile(const bfs::path& path, const std::vector<uint8_t>& data)
{
    boost::nowide::ofstream file(path.string(), std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

using uiHelper::writePng;

PixelBufferBGRA loadPngData(const std::vector<uint8_t>& data)
{
    rttr::test::TmpFolder tmp;
    writeFile(tmp / "img.png", data);
    return hdAssets::loadPng((tmp / "img.png").string());
}

void checkPngRejected(const std::vector<uint8_t>& data)
{
    BOOST_CHECK_THROW(loadPngData(data), std::runtime_error);
}

/// Writes a package with the given entries (JSON objects) to the folder
void writePackage(const bfs::path& dir, const std::string& entries, int version = 1, const std::string& head = "")
{
    boost::nowide::ofstream file((dir / "hd.json").string());
    file << "{\"version\": " << version << ", \"name\": \"test\", " << head << "\"eintraege\": [" << entries << "]}";
}

/// The entry (JSON object) with a light map of the wall light
std::string withLight(std::string entryJson, const std::string& light)
{
    entryJson.pop_back();
    return entryJson + ", \"licht\": \"" + light + "\"}";
}

/// The entry (JSON object) with another field, its value as JSON
std::string withField(std::string entryJson, const std::string& field, const std::string& valueJson)
{
    entryJson.pop_back();
    return entryJson + ", \"" + field + "\": " + valueJson + "}";
}

std::string entry(const std::string& archive, unsigned index, const std::string& image, unsigned factor,
                  const std::string& area = "", unsigned width = 4, unsigned height = 3, int nx = 1, int ny = 2)
{
    std::string result = "{\"archiv\": \"" + archive + "\", \"index\": " + std::to_string(index)
                         + ", \"faktor\": " + std::to_string(factor) + ", \"nx\": " + std::to_string(nx)
                         + ", \"ny\": " + std::to_string(ny) + ", \"groesse\": [" + std::to_string(width) + ", "
                         + std::to_string(height) + "], \"ebenen\": {\"bild\": \"" + image + "\"}";
    if(!area.empty())
        result += ", \"bereich\": \"" + area + "\"";
    return result + "}";
}

/// Archive with an opaque 4x3 bitmap with origin (1, 2) at each of the indices
std::unique_ptr<libsiedler2::Archiv> makeArchiveWith(const std::vector<unsigned>& indices)
{
    auto archive = std::make_unique<libsiedler2::Archiv>();
    archive->alloc(*std::max_element(indices.begin(), indices.end()) + 1);
    for(const unsigned index : indices)
    {
        auto bmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Raw>();
        BOOST_TEST_REQUIRE(bmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF102030))) == 0);
        bmp->setNx(1);
        bmp->setNy(2);
        archive->set(index, std::move(bmp));
    }
    return archive;
}

/// Archive with the bitmap of makeArchiveWith at index 1
std::unique_ptr<libsiedler2::Archiv> makeArchive()
{
    return makeArchiveWith({1});
}

const libsiedler2::ArchivItem_BitmapBase& getBitmap(const libsiedler2::Archiv& archive)
{
    return dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*archive[1]);
}

struct HdFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    HdFixture()
    {
        // 4x3 image, factor 2
        writePng(dir / "img.png", PixelBufferBGRA(8, 6, ColorBGRA(0xFF808080)));
    }
    ~HdFixture()
    {
        hdAssets::unload();
        hdAssets::setLandscape("");
        hdAssets::setAreaEnabled(hdAssets::Area::World, true);
        hdAssets::setAreaEnabled(hdAssets::Area::Ui, true);
        hdAssets::setVariantsShown(true);
    }
};

/// Destroyed at exit like the sprite caches of the game, after the HD state if this file is initialized first
glSmartBitmap spriteDestroyedAtExit;

/// What the log reports as left out: "<graphic> without <map>" for each line "HD assets: <graphic> without <map>: ..."
std::set<std::string> getMissingMaps(const std::string& log)
{
    static const std::regex line("HD assets: (.+?) without ([a-z ]+?):");
    std::set<std::string> missing;
    for(std::sregex_iterator it(log.begin(), log.end(), line), end; it != end; ++it)
        missing.insert((*it)[1].str() + " without " + (*it)[2].str());
    return missing;
}
} // namespace

BOOST_AUTO_TEST_SUITE(HdPng)

BOOST_AUTO_TEST_CASE(DecodesAllFiltersAndColorTypes)
{
    if(!hdAssets::isPngSupported())
    {
        BOOST_CHECK_THROW(loadPngData(PNG_RGBA), std::runtime_error);
        return;
    }
    const PixelBufferBGRA rgba = loadPngData(PNG_RGBA);
    BOOST_TEST_REQUIRE(rgba.getWidth() == 3u);
    BOOST_TEST_REQUIRE(rgba.getHeight() == 5u);
    for(unsigned y = 0; y < 5; y++)
    {
        for(unsigned x = 0; x < 3; x++)
        {
            const ColorBGRA expected(static_cast<uint8_t>(7 * y + x), static_cast<uint8_t>(200 - 30 * x - y),
                                     static_cast<uint8_t>(10 * x + 40 * y), static_cast<uint8_t>(255 - 50 * y));
            BOOST_TEST(rgba.get(x, y).asValue() == expected.asValue());
        }
    }
    const PixelBufferBGRA gray = loadPngData(PNG_GRAY);
    BOOST_TEST(gray.get(0, 0).asValue() == ColorBGRA(0, 0, 0, 255).asValue());
    BOOST_TEST(gray.get(1, 0).asValue() == ColorBGRA(128, 128, 128, 255).asValue());
    BOOST_TEST(gray.get(0, 1).asValue() == ColorBGRA(200, 200, 200, 255).asValue());
    BOOST_TEST(gray.get(1, 1).asValue() == ColorBGRA(255, 255, 255, 255).asValue());
    const PixelBufferBGRA grayAlpha = loadPngData(PNG_GRAYA);
    BOOST_TEST(grayAlpha.get(0, 0).asValue() == ColorBGRA(50, 50, 50, 0).asValue());
    BOOST_TEST(grayAlpha.get(1, 0).asValue() == ColorBGRA(60, 60, 60, 255).asValue());
    const PixelBufferBGRA rgb = loadPngData(PNG_RGB);
    BOOST_TEST(rgb.get(0, 0).asValue() == ColorBGRA(3, 2, 1, 255).asValue());
    BOOST_TEST(rgb.get(0, 1).asValue() == ColorBGRA(6, 5, 4, 255).asValue());
}

BOOST_AUTO_TEST_CASE(RejectsUnsupportedFiles)
{
    checkPngRejected(PNG_PALETTE);
    checkPngRejected(PNG_INTERLACED);
    checkPngRejected({'n', 'o', ' ', 'p', 'n', 'g', 0, 0, 0, 0});
    std::vector<uint8_t> truncated = PNG_RGBA;
    truncated.resize(40);
    checkPngRejected(truncated);
    BOOST_CHECK_THROW(hdAssets::loadPng("/nonexistent/img.png"), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ReadsUncompressedBlocks)
{
    if(!hdAssets::isPngSupported())
        return;
    rttr::test::TmpFolder tmp;
    PixelBufferBGRA img(5, 2);
    for(unsigned i = 0; i < 10; i++)
        img.set(i, ColorBGRA(static_cast<uint8_t>(i), static_cast<uint8_t>(20 * i), 7, static_cast<uint8_t>(i * 25)));
    writePng(tmp / "img.png", img);
    const PixelBufferBGRA loaded = hdAssets::loadPng((tmp / "img.png").string());
    BOOST_TEST_REQUIRE(loaded.getWidth() == 5u);
    for(unsigned i = 0; i < 10; i++)
        BOOST_TEST(loaded.get(i).asValue() == img.get(i).asValue());
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(HdAssets, HdFixture)

BOOST_AUTO_TEST_CASE(AreaNames)
{
    BOOST_TEST(hdAssets::getAreaName(hdAssets::Area::World) == std::string("welt"));
    BOOST_TEST(hdAssets::getAreaName(hdAssets::Area::Ui) == std::string("ui"));
    BOOST_TEST((hdAssets::parseAreaName("welt") == hdAssets::Area::World));
    BOOST_TEST((hdAssets::parseAreaName("ui") == hdAssets::Area::Ui));
    BOOST_TEST(!hdAssets::parseAreaName("world"));
}

BOOST_AUTO_TEST_CASE(InvalidPackagesAreRejected)
{
    if(!hdAssets::isPngSupported())
    {
        writePackage(dir, entry("testarch", 1, "img.png", 2));
        BOOST_TEST(!hdAssets::load(dir.get().string()));
        return;
    }
    BOOST_TEST(!hdAssets::load((dir / "missing").string()));
    writePackage(dir, entry("testarch", 1, "img.png", 2), 2);
    BOOST_TEST(!hdAssets::load(dir.get().string()));
    writePackage(dir, entry("testarch", 1, "img.png", 0));
    BOOST_TEST(!hdAssets::load(dir.get().string()));
    writePackage(dir, entry("testarch", 1, "img.png", 17));
    BOOST_TEST(!hdAssets::load(dir.get().string()));
    writePackage(dir, entry("testarch", 1, "img.png", 2, "menu"));
    BOOST_TEST(!hdAssets::load(dir.get().string()));
    BOOST_TEST(!hdAssets::isLoaded());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!hdAssets::toggle());
}

BOOST_AUTO_TEST_CASE(EntriesMatchLoadedArchives)
{
    if(!hdAssets::isPngSupported())
        return;
    // Second entry: size differs from the original
    writePackage(dir, entry("testarch", 1, "img.png", 2) + ", " + entry("otherarch", 1, "img.png", 2, "welt", 5));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::isLoaded());
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(hdAssets::getNumEntries() == 2u);
    BOOST_TEST(hdAssets::getNumResolved() == 0u);

    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    const auto other = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("otherarch"), *other);
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    RTTR_REQUIRE_LOG_CONTAINS_SOME("otherarch[1] 5x3 uses the original: size or origin differ", false);

    // Entry without area is for the world
    {
        const hdAssets::WorldScope world;
        const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(getBitmap(*archive));
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->texture != 0u);
        // Texture size in pixels of the original: buffer (power of 2 >= 8 + gap) / factor
        BOOST_TEST(tex->texSize.x >= 4.f);
        BOOST_TEST(!hdAssets::getDirectTexture(getBitmap(*other)));
    }
    BOOST_TEST(!hdAssets::getDirectTexture(getBitmap(*archive)));

    // Reloading the archive maps the entry to the new bitmap only
    const auto reloaded = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *reloaded);
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    const hdAssets::WorldScope world;
    BOOST_TEST(!hdAssets::getDirectTexture(getBitmap(*archive)));
    BOOST_TEST(hdAssets::getDirectTexture(getBitmap(*reloaded)));
}

BOOST_AUTO_TEST_CASE(IndicesOfBobFilesReferToTheirImages)
{
    if(!hdAssets::isPngSupported())
        return;
    // A BOB file is loaded as an archive with a single ArchivItem_Bob that holds bodies and overlays
    auto bob = std::make_unique<libsiedler2::ArchivItem_Bob>();
    bob->alloc(98);
    for(const unsigned i : {1u, 97u})
    {
        auto bmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Raw>();
        BOOST_TEST_REQUIRE(bmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF102030))) == 0);
        bmp->setNx(1);
        bmp->setNy(2);
        bob->set(i, std::move(bmp));
    }
    libsiedler2::Archiv archive;
    archive.alloc(1);
    auto& body = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*bob)[1]);
    auto& overlay = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*bob)[97]);
    archive.set(0, std::move(bob));

    // Overlay with HD, body without; an index without image in the BOB stays with the original
    writePackage(dir, entry("testbob", 97, "img.png", 2) + ", " + entry("testbob", 0, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testbob"), archive);
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    RTTR_REQUIRE_LOG_CONTAINS_SOME("testbob[0] 4x3 uses the original: no bitmap at this index", false);

    // Carrier: body and ware composed at runtime; the body falls back to the original per image
    glSmartBitmap sprite;
    sprite.add(&body);
    sprite.add(&overlay);
    hdAssets::preload({&sprite});
    RTTR_REQUIRE_LOG_CONTAINS_SOME("1 layers match the loaded graphics, 1 textures", false);
    const hdAssets::WorldScope world;
    BOOST_TEST(hdAssets::getTexture(sprite));
    BOOST_TEST(hdAssets::getDirectTexture(overlay));
    BOOST_TEST(!hdAssets::getDirectTexture(body));
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(SwitchesPerArea)
{
    if(!hdAssets::isPngSupported())
        return;
    writePackage(dir, entry("worldarch", 1, "img.png", 2, "welt") + ", " + entry("uiarch", 1, "img.png", 2, "ui"));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto worldArchive = makeArchive(), uiArchive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("worldarch"), *worldArchive);
    hdAssets::onArchiveLoaded(ResourceId("uiarch"), *uiArchive);
    BOOST_TEST(hdAssets::getNumResolved() == 2u);
    const auto& worldBmp = getBitmap(*worldArchive);
    const auto& uiBmp = getBitmap(*uiArchive);

    // Outside of the world only UI entries
    BOOST_TEST(hdAssets::isActive());
    BOOST_TEST(!hdAssets::getDirectTexture(worldBmp));
    BOOST_TEST(hdAssets::getDirectTexture(uiBmp));
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getDirectTexture(worldBmp));
        BOOST_TEST(!hdAssets::getDirectTexture(uiBmp));
        hdAssets::setAreaEnabled(hdAssets::Area::World, false);
        BOOST_TEST(!hdAssets::isActive());
        BOOST_TEST(!hdAssets::getDirectTexture(worldBmp));
    }
    // UI still on
    BOOST_TEST(hdAssets::isActive());
    BOOST_TEST(hdAssets::getDirectTexture(uiBmp));
    hdAssets::setAreaEnabled(hdAssets::Area::World, true);

    // Main switch
    BOOST_TEST(hdAssets::toggle());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!hdAssets::getDirectTexture(uiBmp));
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(!hdAssets::getDirectTexture(worldBmp));
    }
    hdAssets::setShown(true);
    BOOST_TEST(hdAssets::getDirectTexture(uiBmp));
}

BOOST_AUTO_TEST_CASE(PreloadCreatesSpriteTextures)
{
    if(!hdAssets::isPngSupported())
        return;
    writePackage(dir, entry("testarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite, otherSprite;
    sprite.add(&bmp);
    hdAssets::preload({&sprite, &otherSprite});
    RTTR_REQUIRE_LOG_CONTAINS_SOME("1 layers match the loaded graphics, 1 textures", false);

    const hdAssets::WorldScope world;
    const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
    BOOST_TEST_REQUIRE(tex);
    BOOST_TEST(tex->margin == 0);
    // Same texture on every call
    BOOST_TEST(hdAssets::getTexture(sprite) == tex);
    BOOST_TEST(!hdAssets::getTexture(otherSprite));
    // Drawn only as part of the sprite: no direct texture preloaded, but created on demand
    BOOST_TEST(hdAssets::getDirectTexture(bmp));
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(SpritesMayBeDestroyedAfterTheState)
{
    // Remembered by the state until the sprite is destroyed at exit, after the tests
    hdAssets::preload({&spriteDestroyedAtExit});
}

BOOST_AUTO_TEST_CASE(ExtendToMargin)
{
    hdAssets::Texture tex;
    tex.margin = 2;
    Rect dst(10, 20, 4, 3), src(0, 0, 4, 3);
    hdAssets::extendToMargin(tex, Extent(4, 3), dst, src);
    BOOST_TEST(dst.left == 8);
    BOOST_TEST(dst.top == 18);
    BOOST_TEST(dst.right == 16);
    BOOST_TEST(dst.bottom == 25);
    BOOST_TEST(src.left == -2);
    BOOST_TEST(src.bottom == 5);
    // Cut edge (drawPercent) keeps its position
    Rect dst2(10, 21, 4, 2), src2(0, 1, 4, 2);
    hdAssets::extendToMargin(tex, Extent(4, 3), dst2, src2);
    BOOST_TEST(src2.top == 1);
    BOOST_TEST(dst2.top == 21);
    BOOST_TEST(src2.bottom == 5);
}

BOOST_AUTO_TEST_CASE(ShadowsDrawnOnTheirOwn)
{
    if(!hdAssets::isPngSupported())
        return;
    // Soft HD shadow of a 4x3 shadow bitmap, factor 2, 1 pixel border for the soft edges
    PixelBufferBGRA shadow(12, 10);
    shadow.set(0, 0, ColorBGRA(0, 0, 0, 0x10));
    shadow.set(6, 5, ColorBGRA(0, 0, 0, 0x40));
    writePng(dir / "shadow.png", shadow);
    std::string e = entry("testarch", 1, "img.png", 2);
    e.pop_back();
    e += R"(, "schatten": {"archiv": "testarch", "index": 2, "nx": 1, "ny": 2, "groesse": [4, 3], "rand": 1, )"
         R"("bild": "shadow.png"}})";
    writePackage(dir, e);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));

    auto archive = makeArchive();
    archive->allocInc(1);
    auto shadowBmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Shadow>();
    BOOST_TEST_REQUIRE(shadowBmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF000000))) == 0);
    shadowBmp->setNx(1);
    shadowBmp->setNy(2);
    BOOST_TEST_REQUIRE((shadowBmp->getBobType() == libsiedler2::BobType::BitmapShadow));
    archive->set(2, std::move(shadowBmp));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST(hdAssets::getNumResolved() == 2u);

    const hdAssets::WorldScope world;
    // A shadow drawn on its own does not keep the original
    const auto* tex =
      hdAssets::getDirectTexture(dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*(*archive)[2]));
    BOOST_TEST_REQUIRE(tex);
    BOOST_TEST(tex->texture != 0u);
    // The texture starts at the border: 1 pixel of the original before the bitmap
    BOOST_TEST(tex->margin == 1);
    BOOST_TEST(tex->texSize.x >= 6.f);
    BOOST_TEST(tex->texSize.y >= 5.f);
    // The body keeps its texture without margin
    const auto* body = hdAssets::getDirectTexture(getBitmap(*archive));
    BOOST_TEST_REQUIRE(body);
    BOOST_TEST(body->margin == 0);
    // Without the field "schatten_flach" the object stands: its silhouette casts
    BOOST_TEST(!tex->flatShadow);
    BOOST_TEST(!body->flatShadow);

    // Areas of a draw call: extended at the edges of the bitmap only
    Rect dst(10, 20, 4, 3), src(0, 0, 4, 3);
    hdAssets::extendToMargin(tex->margin, Extent(4, 3), dst, src);
    BOOST_TEST(dst.left == 9);
    BOOST_TEST(dst.bottom == 24);
    BOOST_TEST(src.left == -1);
    BOOST_TEST(src.right == 5);
}

BOOST_AUTO_TEST_CASE(ShadowLayerStaysBelowTheAlphaTestOfTheBody)
{
    // The soft edge keeps its alpha, the overshoot of an upscaled shadow image is cut to that of the original
    BOOST_TEST(static_cast<unsigned>(hdAssets::getShadowAlpha(0)) == 0u);
    BOOST_TEST(static_cast<unsigned>(hdAssets::getShadowAlpha(0x20)) == 0x20u);
    BOOST_TEST(static_cast<unsigned>(hdAssets::getShadowAlpha(0x40)) == 0x40u);
    BOOST_TEST(static_cast<unsigned>(hdAssets::getShadowAlpha(0x5F)) == 0x40u);
    // Under cast shadows the body is drawn with an alpha test that drops every texel of its shadow
    const float bodyMinAlpha = graphicsMod::castShadow::BODY_MIN_ALPHA;
    for(unsigned alpha = 0; alpha <= UINT8_MAX; alpha++)
        BOOST_TEST(hdAssets::getShadowAlpha(static_cast<uint8_t>(alpha)) / 255.f < bodyMinAlpha, alpha);
}

BOOST_AUTO_TEST_CASE(FlatShadowOfALyingObject)
{
    if(!hdAssets::isPngSupported())
        return;
    // A trunk lying on the ground: image and shadow of the entry carry the field, other entries do not
    writePng(dir / "shadow.png", PixelBufferBGRA(12, 10, ColorBGRA(0, 0, 0, 0x40)));
    std::string lying = entry("testarch", 1, "img.png", 2);
    lying.pop_back();
    lying += R"(, "schatten_flach": true, "schatten": {"archiv": "testarch", "index": 2, "nx": 1, "ny": 2, )"
             R"("groesse": [4, 3], "rand": 1, "bild": "shadow.png"}})";
    writePackage(dir, lying + ", " + entry("otherarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));

    auto archive = makeArchive();
    archive->allocInc(1);
    auto shadowBmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Shadow>();
    BOOST_TEST_REQUIRE(shadowBmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF000000))) == 0);
    shadowBmp->setNx(1);
    shadowBmp->setNy(2);
    archive->set(2, std::move(shadowBmp));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    const auto other = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("otherarch"), *other);

    const hdAssets::WorldScope world;
    const auto* shadow =
      hdAssets::getDirectTexture(dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*(*archive)[2]));
    BOOST_TEST_REQUIRE(shadow);
    BOOST_TEST(shadow->flatShadow);
    BOOST_TEST(shadow->margin == 1);
    const auto* body = hdAssets::getDirectTexture(getBitmap(*archive));
    BOOST_TEST_REQUIRE(body);
    BOOST_TEST(body->flatShadow);
    const auto* standing = hdAssets::getDirectTexture(getBitmap(*other));
    BOOST_TEST_REQUIRE(standing);
    BOOST_TEST(!standing->flatShadow);
}

BOOST_AUTO_TEST_CASE(GroundPatchOfAnEntry)
{
    if(!hdAssets::isPngSupported())
        return;
    writePng(dir / "patch.png", PixelBufferBGRA(8, 6, ColorBGRA(0xFFC0A080)));
    writePng(dir / "body.png", PixelBufferBGRA(8, 6, ColorBGRA(0x80404040)));
    // Patch and body, the patch alone, the patch broken (missing image) and no patch
    const std::string withBody = withField(withField(entry("testarch", 1, "img.png", 2), "bodenfleck", "\"patch.png\""),
                                           "koerper", "\"body.png\"");
    const std::string patchOnly = withField(entry("testarch", 2, "img.png", 2), "bodenfleck", "\"patch.png\"");
    const std::string broken = withField(entry("testarch", 3, "img.png", 2), "bodenfleck", "\"missing.png\"");
    writePackage(dir, withBody + ", " + patchOnly + ", " + broken + ", " + entry("testarch", 4, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getNumGroundPatches() == 3u);

    const auto archive = makeArchiveWith({1, 2, 3, 4});
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    const hdAssets::WorldScope world;
    const auto getTexture = [&archive](unsigned index) {
        return hdAssets::getDirectTexture(dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*(*archive)[index]));
    };
    const auto* patchAndBody = getTexture(1);
    BOOST_TEST_REQUIRE(patchAndBody);
    BOOST_TEST(patchAndBody->patch.texture != 0u);
    BOOST_TEST(patchAndBody->patch.core != 0u);
    BOOST_TEST(patchAndBody->patch.cover != 0u);
    BOOST_TEST(patchAndBody->patch.body != 0u);
    const auto* allPatch = getTexture(2);
    BOOST_TEST_REQUIRE(allPatch);
    BOOST_TEST(allPatch->patch.texture != 0u);
    BOOST_TEST(allPatch->patch.body == 0u);
    // A broken patch leaves the sprite whole as without the field
    const auto* brokenPatch = getTexture(3);
    BOOST_TEST_REQUIRE(brokenPatch);
    BOOST_TEST(brokenPatch->texture != 0u);
    BOOST_TEST(brokenPatch->patch.texture == 0u);
    const auto* noPatch = getTexture(4);
    BOOST_TEST_REQUIRE(noPatch);
    BOOST_TEST(noPatch->patch.texture == 0u);
    BOOST_TEST(noPatch->patch.cover == 0u);

    hdAssets::unload();
    BOOST_TEST(hdAssets::getNumGroundPatches() == 0u);
}

BOOST_AUTO_TEST_CASE(GroundPatchOfABuilding)
{
    if(!hdAssets::isPngSupported())
        return;
    // A patch 3 pixels of the original beyond the 4x3 image on each side, factor 2
    writePng(dir / "patch.png", PixelBufferBGRA(20, 18, ColorBGRA(0xFFC0A080)));
    writePng(dir / "body.png", PixelBufferBGRA(8, 6, ColorBGRA(0xFF404040)));
    const std::string building =
      withField(withField(withField(entry("testarch", 1, "img.png", 2), "bodenfleck", "\"patch.png\""), "koerper",
                          "\"body.png\""),
                "bodenfleck_rand", "3");
    writePackage(dir, building);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    hdAssets::preload({&sprite});

    const hdAssets::WorldScope world;
    // The sprite of the building reaches as far as its patch
    const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
    BOOST_TEST_REQUIRE(tex);
    BOOST_TEST(tex->margin == 3u);
    BOOST_TEST(tex->patch.texture != 0u);
    BOOST_TEST(tex->patch.core != 0u);
    BOOST_TEST(tex->patch.cover != 0u);
    BOOST_TEST(tex->patch.body != 0u);
    // The bitmap drawn on its own (as in a window) has no room for it: whole, without a patch
    const auto* direct = hdAssets::getDirectTexture(bmp);
    BOOST_TEST_REQUIRE(direct);
    BOOST_TEST(direct->texture != 0u);
    BOOST_TEST(direct->patch.texture == 0u);
    sprite.reset();
    hdAssets::unload();

    // A patch of the wrong size leaves the sprite whole
    writePackage(dir, withField(withField(entry("testarch", 1, "img.png", 2), "bodenfleck", "\"patch.png\""),
                                "bodenfleck_rand", "2"));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    glSmartBitmap wrongSize;
    wrongSize.add(&bmp);
    hdAssets::preload({&wrongSize});
    const hdAssets::Texture* whole = hdAssets::getTexture(wrongSize);
    BOOST_TEST_REQUIRE(whole);
    BOOST_TEST(whole->margin == 0u);
    BOOST_TEST(whole->patch.texture == 0u);
    wrongSize.reset();
    hdAssets::unload();

    // At most 64 pixels of the original
    writePackage(dir, withField(withField(entry("testarch", 1, "img.png", 2), "bodenfleck", "\"patch.png\""),
                                "bodenfleck_rand", "65"));
    BOOST_TEST(!hdAssets::load(dir.get().string()));
}

BOOST_AUTO_TEST_CASE(CoreAndCoverOfAGroundPatch)
{
    // A solid disc of the patch in a frame of nothing, with single grains in the frame, factor 2
    constexpr unsigned size = 64, factor = 2;
    PixelBufferBGRA patch(size, size);
    for(unsigned y = 0; y < size; y++)
    {
        for(unsigned x = 0; x < size; x++)
        {
            const int dx = static_cast<int>(x) - 32, dy = static_cast<int>(y) - 32;
            if(dx * dx + dy * dy <= 20 * 20)
                patch.set(x, y, ColorBGRA(0xFFC0A080));
        }
    }
    patch.set(4, 32, ColorBGRA(0xFFC0A080));
    patch.set(59, 32, ColorBGRA(0xFFC0A080));
    const PixelBufferBGRA core = hdAssets::makeGroundPatchCore(patch, factor);
    const PixelBufferBGRA cover = hdAssets::makeGroundPatchCover(patch, factor);
    BOOST_TEST_REQUIRE(core.getWidth() == size);
    BOOST_TEST_REQUIRE(cover.getHeight() == size);
    // Inside: the patch as it is, all covered
    BOOST_TEST(core.get(32, 32).getAlpha() == 255);
    BOOST_TEST(core.get(32, 32).getRed() == 0xC0);
    BOOST_TEST(cover.get(32, 32).getAlpha() == 255);
    BOOST_TEST(cover.get(32, 32).getRed() == 255);
    // A single grain drops out of the core, its cover is low
    BOOST_TEST(core.get(4, 32).getAlpha() == 0);
    BOOST_TEST(cover.get(4, 32).getAlpha() < 64);
    // The edge of the disc: about half covered, the core gone there
    BOOST_TEST(cover.get(52, 32).getAlpha() > 64);
    BOOST_TEST(cover.get(52, 32).getAlpha() < 192);
    BOOST_TEST(core.get(52, 32).getAlpha() < 64);
    // Nothing far away
    BOOST_TEST(cover.get(0, 0).getAlpha() == 0);
}

BOOST_AUTO_TEST_CASE(EntriesForALandscape)
{
    if(!hdAssets::isPngSupported())
        return;
    // The variant for wasteland is told apart by its ground mask
    writePng(dir / "ground.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    const std::string forWasteland =
      withField(withField(entry("testarch", 1, "img.png", 2), "bodenmaske", "\"ground.png\""), "landschaft", "\"oed\"");
    enum class Shown
    {
        Original,
        ForEveryLandscape,
        ForWasteland
    };
    const auto shown = [](const libsiedler2::ArchivItem_BitmapBase& bmp) {
        const hdAssets::WorldScope world;
        const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(bmp);
        if(!tex)
            return Shown::Original;
        return tex->groundTexture ? Shown::ForWasteland : Shown::ForEveryLandscape;
    };

    // Listed before the entry for every landscape, which it replaces on wasteland only
    writePackage(dir, forWasteland + ", " + entry("testarch", 1, "img.png", 2));
    hdAssets::setLandscape("greenland");
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    BOOST_TEST((shown(getBitmap(*archive)) == Shown::ForEveryLandscape));
    // A new map binds the loaded archives again
    hdAssets::setLandscape("wasteland");
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    BOOST_TEST((shown(getBitmap(*archive)) == Shown::ForWasteland));
    for(const std::string other : {"winterworld", "an unknown landscape"})
    {
        hdAssets::setLandscape(other);
        BOOST_TEST((shown(getBitmap(*archive)) == Shown::ForEveryLandscape), other);
    }

    // Without an entry for every landscape the others keep the original
    writePackage(dir, forWasteland);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST((shown(getBitmap(*archive)) == Shown::Original));
    hdAssets::setLandscape("wasteland");
    BOOST_TEST((shown(getBitmap(*archive)) == Shown::ForWasteland));

    writePackage(dir, withField(entry("testarch", 1, "img.png", 2), "landschaft", "\"wasteland\""));
    BOOST_TEST(!hdAssets::load(dir.get().string()));
}

BOOST_AUTO_TEST_CASE(ContentMd5OfTheOriginal)
{
    // Same values as computed by the tools that write packages: B, G, R, A per pixel, transparent ones as zeros
    BOOST_TEST(hdAssets::getContentMd5(getBitmap(*makeArchive())) == "a0457c757db2168b2a627072f6c434b9");
    PixelBufferBGRA buffer(40, 30);
    for(uint16_t y = 0; y < buffer.getHeight(); y++)
    {
        for(uint16_t x = 0; x < buffer.getWidth(); x++)
        {
            const auto alpha = static_cast<uint8_t>((x + y) % 7 == 0 ? 0 : 255);
            buffer.set(
              x, y,
              ColorBGRA(static_cast<uint8_t>(x * 6), static_cast<uint8_t>(y * 8), static_cast<uint8_t>(x + y), alpha));
        }
    }
    libsiedler2::ArchivItem_Bitmap_Raw bmp;
    BOOST_TEST_REQUIRE(bmp.create(buffer) == 0);
    BOOST_TEST(hdAssets::getContentMd5(bmp) == "b808258009aaf3a77af1604c0233ba25");
}

BOOST_AUTO_TEST_CASE(PixelsTellApartGraphicsOfTheSameSizeAndOrigin)
{
    if(!hdAssets::isPngSupported())
        return;
    // An addon replaces the archive: same index, size and origin, other pixels (one transparent)
    const auto original = makeArchive();
    auto replaced = makeArchive();
    PixelBufferBGRA buffer(4, 3, ColorBGRA(0xFF405060));
    buffer.set(0, 0, ColorBGRA(0x00ABCDEF));
    auto bmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Raw>();
    BOOST_TEST_REQUIRE(bmp->create(buffer) == 0);
    bmp->setNx(1);
    bmp->setNy(2);
    replaced->set(1, std::move(bmp));
    const std::string originalMd5 = hdAssets::getContentMd5(getBitmap(*original));
    const std::string replacedMd5 = hdAssets::getContentMd5(getBitmap(*replaced));
    BOOST_TEST(replacedMd5 == "d03d4ad36be4cff100218f0b9fee1c39");

    // The entry for the replaced graphic is told apart by its ground mask
    writePng(dir / "ground.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    const std::string forReplaced =
      withField(withField(entry("testarch", 1, "img.png", 2), "bodenmaske", "\"ground.png\""), "inhalt_md5",
                "\"" + replacedMd5 + "\"");
    const std::string forOriginal =
      withField(entry("testarch", 1, "img.png", 2), "inhalt_md5", "\"" + originalMd5 + "\"");
    enum class Shown
    {
        Original,
        ForOriginal,
        ForReplaced
    };
    const auto shown = [](const libsiedler2::ArchivItem_BitmapBase& bmp) {
        const hdAssets::WorldScope world;
        const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(bmp);
        if(!tex)
            return Shown::Original;
        return tex->groundTexture ? Shown::ForReplaced : Shown::ForOriginal;
    };
    for(const std::string& entries : {forOriginal + ", " + forReplaced, forReplaced + ", " + forOriginal})
    {
        writePackage(dir, entries);
        BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
        hdAssets::onArchiveLoaded(ResourceId("testarch"), *original);
        BOOST_TEST(hdAssets::getNumResolved() == 1u);
        BOOST_TEST((shown(getBitmap(*original)) == Shown::ForOriginal));
        hdAssets::onArchiveLoaded(ResourceId("testarch"), *replaced);
        BOOST_TEST(hdAssets::getNumResolved() == 1u);
        BOOST_TEST((shown(getBitmap(*replaced)) == Shown::ForReplaced));
    }

    // Only the entry with the other pixels: the original stays
    writePackage(dir, forReplaced);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *original);
    BOOST_TEST(hdAssets::getNumResolved() == 0u);
    BOOST_TEST((shown(getBitmap(*original)) == Shown::Original));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("testarch[1] 4x3 uses the original: pixels differ from the original", false);

    for(const std::string invalid : {"\"A0457C757DB2168B2A627072F6C434B9\"", "\"a0457c\"", "5"})
    {
        writePackage(dir, withField(entry("testarch", 1, "img.png", 2), "inhalt_md5", invalid));
        BOOST_TEST(!hdAssets::load(dir.get().string()), invalid);
    }
}

BOOST_AUTO_TEST_CASE(VariantsOfAGraphic)
{
    if(!hdAssets::isPngSupported())
        return;
    // Variant 1 is told apart by its ground mask, variant 2 by its light map
    writePng(dir / "map.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    const std::string base = entry("testarch", 1, "img.png", 2);
    const std::string variant1 = withField(withField(base, "bodenmaske", "\"map.png\""), "variante", "1");
    const std::string variant2 = withField(withLight(base, "map.png"), "variante", "2");
    enum class Shown
    {
        Original,
        Variant0,
        Variant1,
        Variant2
    };
    const auto shownBy = [](const auto* tex) {
        if(!tex)
            return Shown::Original;
        if(tex->groundTexture)
            return Shown::Variant1;
        return tex->lightTexture ? Shown::Variant2 : Shown::Variant0;
    };
    const auto archive = makeArchive();
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    // As a sprite and as a bitmap drawn on its own
    const auto shown = [&](unsigned variant) {
        const hdAssets::WorldScope world;
        const hdAssets::VariantScope scope(variant);
        const Shown bySprite = shownBy(hdAssets::getTexture(sprite));
        BOOST_TEST((shownBy(hdAssets::getDirectTexture(bmp)) == bySprite), variant);
        return bySprite;
    };

    writePackage(dir, variant2 + ", " + base + ", " + variant1);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST(hdAssets::getNumResolved() == 3u);
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getNumVariants(sprite) == 3u);
        BOOST_TEST((shownBy(hdAssets::getTexture(sprite)) == Shown::Variant0));
    }
    BOOST_TEST((shown(0) == Shown::Variant0));
    BOOST_TEST((shown(1) == Shown::Variant1));
    BOOST_TEST((shown(2) == Shown::Variant2));
    // A variant the graphic does not have: variant 0
    BOOST_TEST((shown(3) == Shown::Variant0));
    // The same texture on every call
    {
        const hdAssets::WorldScope world;
        const hdAssets::VariantScope scope(1);
        BOOST_TEST(hdAssets::getTexture(sprite) == hdAssets::getTexture(sprite));
    }

    // Without variant 0 the others keep the original
    writePackage(dir, variant1);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST((shown(0) == Shown::Original));
    BOOST_TEST((shown(1) == Shown::Variant1));
    BOOST_TEST((shown(2) == Shown::Original));

    // Without variants a variant scope changes nothing: the same texture as without it
    writePackage(dir, base);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getNumVariants(sprite) == 1u);
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        const hdAssets::VariantScope scope(1);
        BOOST_TEST(hdAssets::getTexture(sprite) == tex);
    }

    for(const std::string invalid : {"-1", "16", "1.5"})
    {
        writePackage(dir, withField(base, "variante", invalid));
        BOOST_TEST(!hdAssets::load(dir.get().string()), invalid);
    }
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(InBetweenImagesOfAFrame)
{
    if(!hdAssets::isPngSupported())
        return;
    // In-between image 1 is told apart by its ground mask, in-between image 1 of variant 1 by its light map
    writePng(dir / "map.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    const std::string base = entry("testarch", 1, "img.png", 2);
    const std::string inBetween1 = withField(withField(base, "bodenmaske", "\"map.png\""), "zwischen", "1");
    const std::string variant1 = withField(base, "variante", "1");
    const std::string variant1InBetween1 =
      withField(withField(withLight(base, "map.png"), "variante", "1"), "zwischen", "1");
    enum class Shown
    {
        Original,
        Frame,
        InBetween,
        InBetweenOfVariant1
    };
    const auto shownBy = [](const auto* tex) {
        if(!tex)
            return Shown::Original;
        if(tex->groundTexture)
            return Shown::InBetween;
        return tex->lightTexture ? Shown::InBetweenOfVariant1 : Shown::Frame;
    };
    const auto archive = makeArchive();
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    // As a sprite and as a bitmap drawn on its own
    const auto shown = [&](unsigned variant, unsigned inBetween) {
        const hdAssets::WorldScope world;
        const hdAssets::VariantScope variantScope(variant);
        const hdAssets::InBetweenScope inBetweenScope(inBetween);
        const Shown bySprite = shownBy(hdAssets::getTexture(sprite));
        BOOST_TEST((shownBy(hdAssets::getDirectTexture(bmp)) == bySprite), variant << "/" << inBetween);
        return bySprite;
    };

    writePackage(dir, inBetween1 + ", " + base + ", " + variant1InBetween1 + ", " + variant1);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    BOOST_TEST(hdAssets::getNumResolved() == 4u);
    {
        // In-between images are no variants
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getNumInBetween(sprite) == 2u);
        BOOST_TEST(hdAssets::getNumVariants(sprite) == 2u);
    }
    BOOST_TEST((shown(0, 0) == Shown::Frame));
    BOOST_TEST((shown(0, 1) == Shown::InBetween));
    BOOST_TEST((shown(1, 0) == Shown::Frame));
    BOOST_TEST((shown(1, 1) == Shown::InBetweenOfVariant1));
    // An in-between image the frame does not have: the frame
    BOOST_TEST((shown(0, 2) == Shown::Frame));
    // The same texture on every call
    {
        const hdAssets::WorldScope world;
        const hdAssets::InBetweenScope scope(1);
        BOOST_TEST(hdAssets::getTexture(sprite) == hdAssets::getTexture(sprite));
    }

    // Without in-between images an in-between scope changes nothing: the same texture as without it
    writePackage(dir, base);
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getNumInBetween(sprite) == 1u);
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        const hdAssets::InBetweenScope scope(1);
        BOOST_TEST(hdAssets::getTexture(sprite) == tex);
    }

    for(const std::string invalid : {"-1", "8", "1.5"})
    {
        writePackage(dir, withField(base, "zwischen", invalid));
        BOOST_TEST(!hdAssets::load(dir.get().string()), invalid);
    }
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(VariantIsFixedByThePositionAndWellSpread)
{
    constexpr unsigned NUM_VARIANTS = 3;
    constexpr unsigned MAP_SIZE = 64;
    // Share of the nodes per variant and of neighbours in each direction (east, south-east, south, south-west) with
    // the same variant: as by chance, 1 / NUM_VARIANTS, without stripes or diagonals
    std::array<unsigned, NUM_VARIANTS> perVariant{};
    std::array<unsigned, 4> sameAsNeighbour{};
    const std::array<std::array<int, 2>, 4> directions = {{{1, 0}, {1, 1}, {0, 1}, {-1, 1}}};
    for(unsigned y = 0; y < MAP_SIZE; y++)
    {
        for(unsigned x = 0; x < MAP_SIZE; x++)
        {
            const MapPoint pt(x, y);
            const unsigned variant = hdAssets::chooseVariant(pt, NUM_VARIANTS);
            BOOST_TEST_REQUIRE(variant < NUM_VARIANTS);
            BOOST_TEST(hdAssets::chooseVariant(pt, NUM_VARIANTS) == variant);
            BOOST_TEST(hdAssets::chooseVariant(pt, 1) == 0u);
            perVariant[variant]++;
            for(unsigned dir = 0; dir < directions.size(); dir++)
            {
                const MapPoint other((x + MAP_SIZE + directions[dir][0]) % MAP_SIZE,
                                     (y + directions[dir][1]) % MAP_SIZE);
                sameAsNeighbour[dir] += hdAssets::chooseVariant(other, NUM_VARIANTS) == variant ? 1 : 0;
            }
        }
    }
    constexpr float NUM_NODES = MAP_SIZE * MAP_SIZE;
    constexpr float TOLERANCE = 0.05f;
    for(const unsigned count : perVariant)
        BOOST_TEST(std::abs(count / NUM_NODES - 1.f / NUM_VARIANTS) < TOLERANCE);
    for(const unsigned count : sameAsNeighbour)
        BOOST_TEST(std::abs(count / NUM_NODES - 1.f / NUM_VARIANTS) < TOLERANCE);
}

BOOST_AUTO_TEST_CASE(EachGraphicTakesTheVariantOfTheNodeAmongItsOwn)
{
    if(!hdAssets::isPngSupported())
        return;
    // Variant 1 is told apart by its ground mask, variant 2 by its light map
    writePng(dir / "map.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    const auto variants = [](const std::string& archive, unsigned numVariants) {
        const std::string base = entry(archive, 1, "img.png", 2);
        std::string result = base;
        if(numVariants > 1)
            result += ", " + withField(withField(base, "bodenmaske", "\"map.png\""), "variante", "1");
        if(numVariants > 2)
            result += ", " + withField(withLight(base, "map.png"), "variante", "2");
        return result;
    };
    enum class Shown
    {
        Original,
        Variant0,
        Variant1,
        Variant2
    };
    const auto shownBy = [](const auto* tex) {
        if(!tex)
            return Shown::Original;
        if(tex->groundTexture)
            return Shown::Variant1;
        return tex->lightTexture ? Shown::Variant2 : Shown::Variant0;
    };
    writePackage(dir, variants("threearch", 3) + ", " + variants("twoarch", 2) + ", " + variants("onearch", 1));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto three = makeArchive();
    const auto two = makeArchive();
    const auto one = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("threearch"), *three);
    hdAssets::onArchiveLoaded(ResourceId("twoarch"), *two);
    hdAssets::onArchiveLoaded(ResourceId("onearch"), *one);
    // The graphic with three variants also as a sprite
    glSmartBitmap sprite;
    sprite.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*three)[1]));
    const hdAssets::WorldScope world;
    const hdAssets::DirectTexture* withoutVariants = hdAssets::getDirectTexture(getBitmap(*one));
    BOOST_TEST_REQUIRE(withoutVariants);

    constexpr unsigned MAP_SIZE = 32;
    std::array<unsigned, 3> perVariant{};
    for(unsigned y = 0; y < MAP_SIZE; y++)
    {
        for(unsigned x = 0; x < MAP_SIZE; x++)
        {
            const MapPoint pt(x, y);
            const hdAssets::NodeVariantScope node(pt);
            const Shown ofThree = shownBy(hdAssets::getDirectTexture(getBitmap(*three)));
            BOOST_TEST((ofThree == Shown(1 + hdAssets::chooseVariant(pt, 3))));
            BOOST_TEST((shownBy(hdAssets::getTexture(sprite)) == ofThree));
            // The same at every call
            BOOST_TEST((shownBy(hdAssets::getDirectTexture(getBitmap(*three))) == ofThree));
            perVariant[static_cast<unsigned>(ofThree) - 1]++;
            BOOST_TEST(
              (shownBy(hdAssets::getDirectTexture(getBitmap(*two))) == Shown(1 + hdAssets::chooseVariant(pt, 2))));
            // A graphic without variants as without the scope
            BOOST_TEST(hdAssets::getDirectTexture(getBitmap(*one)) == withoutVariants);
            // A variant scope inside sets the variant
            {
                const hdAssets::VariantScope fixed(2);
                BOOST_TEST((shownBy(hdAssets::getDirectTexture(getBitmap(*three))) == Shown::Variant2));
            }
        }
    }
    constexpr float NUM_NODES = MAP_SIZE * MAP_SIZE;
    for(const unsigned count : perVariant)
        BOOST_TEST(std::abs(count / NUM_NODES - 1.f / 3.f) < 0.06f);

    // Switched off every graphic shows variant 0, in both scopes
    hdAssets::setVariantsShown(false);
    for(unsigned x = 0; x < MAP_SIZE; x++)
    {
        const hdAssets::NodeVariantScope node(MapPoint(x, 0));
        BOOST_TEST((shownBy(hdAssets::getDirectTexture(getBitmap(*three))) == Shown::Variant0));
        BOOST_TEST((shownBy(hdAssets::getTexture(sprite)) == Shown::Variant0));
        const hdAssets::VariantScope fixed(1);
        BOOST_TEST((shownBy(hdAssets::getDirectTexture(getBitmap(*two))) == Shown::Variant0));
    }
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(GraniteShowsTheVariantOfItsNodeInEachStage)
{
    if(!hdAssets::isPngSupported())
        return;
    // Two stages with two variants each (variant 1 told apart by its ground mask), a third stage without variants
    writePng(dir / "map.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    std::string entries;
    for(const unsigned stage : {1u, 2u})
    {
        const std::string base = entry("granitearch", stage, "img.png", 2);
        entries += base + ", " + withField(withField(base, "bodenmaske", "\"map.png\""), "variante", "1") + ", ";
    }
    writePackage(dir, entries + entry("granitearch", 3, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const auto archive = makeArchiveWith({1, 2, 3});
    hdAssets::onArchiveLoaded(ResourceId("granitearch"), *archive);
    const auto textureOf = [&archive](const unsigned stage) {
        return hdAssets::getDirectTexture(dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*(*archive)[stage]));
    };
    const auto showsVariant1 = [&textureOf](const unsigned stage) {
        const hdAssets::DirectTexture* tex = textureOf(stage);
        BOOST_TEST_REQUIRE(tex);
        return tex->groundTexture != 0u;
    };

    WorldFixture<CreateEmptyWorld, 1> worldFixture;
    GameWorldViewer viewer(0, worldFixture.world);
    const GameWorldView view(viewer, Position(0, 0), Extent(200, 200));
    noGranite granite(GraniteType::One, 5);
    const hdAssets::WorldScope worldArea;
    const hdAssets::DirectTexture* const withoutVariants = textureOf(3);
    BOOST_TEST_REQUIRE(withoutVariants);
    BOOST_TEST_REQUIRE(graphicsMod::objectHook::beginObjects(view));
    constexpr unsigned NUM_NODES_PER_ROW = 8;
    std::array<unsigned, 2> perVariant{};
    for(unsigned y = 0; y < NUM_NODES_PER_ROW; y++)
    {
        for(unsigned x = 0; x < NUM_NODES_PER_ROW; x++)
        {
            const MapPoint pt(x, y);
            const graphicsMod::objectHook::NodeScope node(worldFixture.world, pt, DrawPoint(10, 10), granite);
            const bool isVariant1 = showsVariant1(1);
            BOOST_TEST(isVariant1 == (hdAssets::chooseVariant(pt, 2) == 1u));
            BOOST_TEST(showsVariant1(2) == isVariant1);
            // A stage without variants as without the scope
            BOOST_TEST(textureOf(3) == withoutVariants);
            perVariant[isVariant1 ? 1 : 0]++;
        }
    }
    graphicsMod::objectHook::endObjects();
    for(const unsigned count : perVariant)
        BOOST_TEST(count > 0u);
    // Outside of the scope of its node every stage shows variant 0
    BOOST_TEST(!showsVariant1(1));
}

BOOST_AUTO_TEST_CASE(WallLightMaps)
{
    if(!hdAssets::isPngSupported())
        return;
    // Image 8x6 (4x3 at factor 2): the map has 4x3 texels, a broken or wrongly sized one leaves the graphic neutral
    writePng(dir / "light.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFF404040)));
    writePng(dir / "small.png", PixelBufferBGRA(3, 3, ColorBGRA(0xFF404040)));
    writeFile(dir / "broken.png", {1, 2, 3});
    writePackage(dir,
                 withLight(entry("testarch", 1, "img.png", 2), "light.png") + ", "
                   + withLight(entry("smallarch", 1, "img.png", 2), "small.png") + ", "
                   + withLight(entry("brokenarch", 1, "img.png", 2), "broken.png") + ", "
                   + withLight(entry("missingarch", 1, "img.png", 2), "missing.png") + ", "
                   + entry("plainarch", 1, "img.png", 2),
                 1, "\"licht_bereich\": 1.5, ");
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getLightRange() == 1.5f);
    BOOST_TEST(hdAssets::getNumLightMaps() == 4u);

    std::vector<std::unique_ptr<libsiedler2::Archiv>> archives;
    for(const char* name : {"testarch", "smallarch", "brokenarch", "missingarch", "plainarch"})
    {
        archives.push_back(makeArchive());
        hdAssets::onArchiveLoaded(ResourceId(name), *archives.back());
    }
    BOOST_TEST(hdAssets::getNumResolved() == 5u);
    {
        const hdAssets::WorldScope world;
        for(unsigned i = 0; i < archives.size(); i++)
        {
            const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(getBitmap(*archives[i]));
            BOOST_TEST_REQUIRE(tex);
            // The image itself is used in every case, the light only with a valid map
            BOOST_TEST(tex->texture != 0u);
            BOOST_TEST((tex->lightTexture != 0u) == (i == 0));
        }
    }
    // getLog clears the log: read it once for all three
    const std::string log = logAcc.getLog();
    BOOST_TEST(
      getMissingMaps(log)
        == (std::set<std::string>{"brokenarch[1] 4x3 without wall light", "missingarch[1] 4x3 without wall light",
                                  "smallarch[1] 4x3 without wall light"}),
      boost::test_tools::per_element());

    // Sprite of the caches: the map in the layout of its texture
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[0])[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->lightTexture != 0u);
        BOOST_TEST(tex->lightScale.x > 0.5f);
        BOOST_TEST(tex->lightScale.x <= 1.f);
    }
    sprite.reset();

    hdAssets::unload();
    BOOST_TEST(hdAssets::getNumLightMaps() == 0u);
    BOOST_TEST(hdAssets::getLightRange() == hdAssets::DEFAULT_LIGHT_RANGE);
}

BOOST_AUTO_TEST_CASE(GBufferMaps)
{
    if(!hdAssets::isPngSupported())
        return;
    // Height and normal like the light map (4x3 texels for the 8x6 image), independent of each other
    writePng(dir / "height.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFF404040)));
    writePng(dir / "normal.png", PixelBufferBGRA(4, 3, ColorBGRA(0x60808080)));
    writePng(dir / "small.png", PixelBufferBGRA(3, 3, ColorBGRA(0xFF404040)));
    const auto withMaps = [](std::string entryJson, const std::string& height, const std::string& normal) {
        entryJson.pop_back();
        if(!height.empty())
            entryJson += ", \"hoehe\": \"" + height + "\"";
        if(!normal.empty())
            entryJson += ", \"normale\": \"" + normal + "\"";
        return entryJson + "}";
    };
    writePackage(dir, withMaps(entry("botharch", 1, "img.png", 2), "height.png", "normal.png") + ", "
                        + withMaps(entry("heightarch", 1, "img.png", 2), "height.png", "") + ", "
                        + withMaps(entry("normalarch", 1, "img.png", 2), "", "normal.png") + ", "
                        + withMaps(entry("smallarch", 1, "img.png", 2), "small.png", "missing.png") + ", "
                        + entry("plainarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getNumHeightMaps() == 3u);
    BOOST_TEST(hdAssets::getNumNormalMaps() == 3u);
    BOOST_TEST(hdAssets::getNumLightMaps() == 0u);

    const std::array<const char*, 5> names = {"botharch", "heightarch", "normalarch", "smallarch", "plainarch"};
    const std::array<bool, 5> hasHeight = {true, true, false, false, false};
    const std::array<bool, 5> hasNormal = {true, false, true, false, false};
    std::vector<std::unique_ptr<libsiedler2::Archiv>> archives;
    for(const char* name : names)
    {
        archives.push_back(makeArchive());
        hdAssets::onArchiveLoaded(ResourceId(name), *archives.back());
    }
    {
        const hdAssets::WorldScope world;
        for(unsigned i = 0; i < archives.size(); i++)
        {
            const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(getBitmap(*archives[i]));
            BOOST_TEST_REQUIRE(tex);
            BOOST_TEST(tex->texture != 0u);
            BOOST_TEST(tex->lightTexture == 0u);
            BOOST_TEST((tex->heightTexture != 0u) == hasHeight[i], names[i]);
            BOOST_TEST((tex->normalTexture != 0u) == hasNormal[i], names[i]);
        }
    }
    const std::string log = logAcc.getLog();
    BOOST_TEST(getMissingMaps(log)
                 == (std::set<std::string>{"smallarch[1] 4x3 without height", "smallarch[1] 4x3 without normal"}),
               boost::test_tools::per_element());

    // Sprite of the caches: the maps in the layout of its texture, the shadow layer needs none
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[0])[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->heightTexture != 0u);
        BOOST_TEST(tex->normalTexture != 0u);
        BOOST_TEST(tex->geometryScale.x > 0.5f);
        BOOST_TEST(tex->geometryScale.x <= 1.f);
    }
    sprite.reset();
    // A sprite with a layer without map (original or no field) goes without: billboard height (fallback per sprite)
    auto& plain = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[4])[1]);
    sprite.add(&bmp);
    sprite.add(&plain);
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->heightTexture == 0u);
        BOOST_TEST(tex->normalTexture == 0u);
    }
    sprite.reset();

    hdAssets::unload();
    BOOST_TEST(hdAssets::getNumHeightMaps() == 0u);
    BOOST_TEST(hdAssets::getNumNormalMaps() == 0u);
}

BOOST_AUTO_TEST_CASE(GroundMask)
{
    if(!hdAssets::isPngSupported())
        return;
    // Half the size of the 8x6 image like the other maps
    writePng(dir / "ground.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFFFFFFFF)));
    writePng(dir / "small.png", PixelBufferBGRA(3, 3, ColorBGRA(0xFFFFFFFF)));
    const auto withMask = [](std::string entryJson, const std::string& mask) {
        entryJson.pop_back();
        return entryJson + ", \"bodenmaske\": \"" + mask + "\"}";
    };
    writePackage(dir, withMask(entry("groundarch", 1, "img.png", 2), "ground.png") + ", "
                        + withMask(entry("smallarch", 1, "img.png", 2), "small.png") + ", "
                        + entry("plainarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getNumGroundMasks() == 2u);
    BOOST_TEST(hdAssets::getNumHeightMaps() == 0u);

    const std::array<const char*, 3> names = {"groundarch", "smallarch", "plainarch"};
    const std::array<bool, 3> hasGround = {true, false, false};
    std::vector<std::unique_ptr<libsiedler2::Archiv>> archives;
    for(const char* name : names)
    {
        archives.push_back(makeArchive());
        hdAssets::onArchiveLoaded(ResourceId(name), *archives.back());
    }
    {
        const hdAssets::WorldScope world;
        for(unsigned i = 0; i < archives.size(); i++)
        {
            const hdAssets::DirectTexture* tex = hdAssets::getDirectTexture(getBitmap(*archives[i]));
            BOOST_TEST_REQUIRE(tex);
            BOOST_TEST((tex->groundTexture != 0u) == hasGround[i], names[i]);
            BOOST_TEST(tex->heightTexture == 0u);
        }
    }
    BOOST_TEST(getMissingMaps(logAcc.getLog()) == (std::set<std::string>{"smallarch[1] 4x3 without ground mask"}),
               boost::test_tools::per_element());

    // Unlike the height map, a layer without a mask is no ground: the sprite keeps the mask of the other layer
    auto& ground = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[0])[1]);
    auto& plain = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[2])[1]);
    glSmartBitmap sprite;
    sprite.add(&ground);
    sprite.add(&plain);
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->groundTexture != 0u);
        BOOST_TEST(tex->heightTexture == 0u);
        BOOST_TEST(tex->geometryScale.x > 0.5f);
    }
    sprite.reset();
    sprite.add(&plain);
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        BOOST_TEST(tex->groundTexture == 0u);
    }
    sprite.reset();

    hdAssets::unload();
    BOOST_TEST(hdAssets::getNumGroundMasks() == 0u);
}

BOOST_AUTO_TEST_CASE(GroundColorTexels)
{
    // Not ground: the body as it is, the ground under it kept where it shows through
    BOOST_TEST(hdAssets::getGroundColorTexel(255, 0, 64).bodyAlpha == 255);
    BOOST_TEST(hdAssets::getGroundColorTexel(0, 255, 64).shade == hdAssets::GROUND_SHADING_NEUTRAL);
    // Ground: no body, the ground under it shaded as the sprite was
    const hdAssets::GroundColorTexel ground = hdAssets::getGroundColorTexel(255, 255, 64);
    BOOST_TEST(ground.bodyAlpha == 0);
    BOOST_TEST(ground.shade == 64);
    BOOST_TEST(hdAssets::getGroundColorTexel(255, 255, hdAssets::GROUND_SHADING_NEUTRAL).shade
               == hdAssets::GROUND_SHADING_NEUTRAL);
    // Half ground: half the body over the ground as it is
    const hdAssets::GroundColorTexel half = hdAssets::getGroundColorTexel(255, 128, hdAssets::GROUND_SHADING_NEUTRAL);
    BOOST_TEST(half.bodyAlpha == 127);
    BOOST_TEST(half.shade == hdAssets::GROUND_SHADING_NEUTRAL);
    // Brighter than the ground (at most twice)
    BOOST_TEST(hdAssets::getGroundColorTexel(255, 255, 255).shade > hdAssets::GROUND_SHADING_NEUTRAL);
}

BOOST_AUTO_TEST_CASE(GroundColorOfSprites)
{
    if(!hdAssets::isPngSupported())
        return;
    // Half the size of the 8x6 image like the other maps: all ground
    writePng(dir / "color.png", PixelBufferBGRA(4, 3, ColorBGRA(0xFF808080)));
    const auto withColor = [](std::string entryJson) {
        entryJson.pop_back();
        return entryJson + ", \"bodenfarbe\": \"color.png\"}";
    };
    writePackage(dir, withColor(entry("colorarch", 1, "img.png", 2)) + ", " + entry("plainarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getNumGroundColors() == 1u);

    std::vector<std::unique_ptr<libsiedler2::Archiv>> archives;
    for(const char* name : {"colorarch", "plainarch"})
    {
        archives.push_back(makeArchive());
        hdAssets::onArchiveLoaded(ResourceId(name), *archives.back());
    }
    for(unsigned i = 0; i < archives.size(); i++)
    {
        auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[i])[1]);
        glSmartBitmap sprite;
        sprite.add(&bmp);
        const hdAssets::WorldScope world;
        const hdAssets::Texture* tex = hdAssets::getTexture(sprite);
        BOOST_TEST_REQUIRE(tex);
        // Only the sprite of the entry with the field gets the textures of the ground color
        BOOST_TEST((tex->groundBodyTexture != 0u) == (i == 0u));
        BOOST_TEST((tex->groundShadeTexture != 0u) == (i == 0u));
        BOOST_TEST(tex->groundBodyTexture != tex->texture);
        sprite.reset();
    }
    hdAssets::unload();
    BOOST_TEST(hdAssets::getNumGroundColors() == 0u);
}

BOOST_AUTO_TEST_CASE(AttachmentMovesOntoTheBodyWithTheField)
{
    if(!hdAssets::isPngSupported())
        return;
    writePackage(dir, withField(entry("bodyarch", 1, "img.png", 2), "aufsatz_versatz", "[1.5, -3]") + ", "
                        + entry("plainarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    const std::array<const char*, 2> names = {"bodyarch", "plainarch"};
    std::vector<std::unique_ptr<libsiedler2::Archiv>> archives;
    for(const char* name : names)
    {
        archives.push_back(makeArchive());
        hdAssets::onArchiveLoaded(ResourceId(name), *archives.back());
    }
    glSmartBitmap body, plain;
    body.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[0])[1]));
    plain.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archives[1])[1]));
    // An attachment without an HD entry of its own
    const auto attachment = makeArchive();
    const auto isShift = [&attachment](const float x, const float y) {
        const PointF shift = graphicsMod::spriteHook::getAttachmentShift(getBitmap(*attachment));
        return shift.x == x && shift.y == y;
    };
    {
        const hdAssets::WorldScope world;
        const hdAssets::Texture* bodyTex = hdAssets::getTexture(body);
        const hdAssets::Texture* plainTex = hdAssets::getTexture(plain);
        BOOST_TEST_REQUIRE(bodyTex);
        BOOST_TEST_REQUIRE(plainTex);
        BOOST_TEST_REQUIRE(bodyTex->attachmentOffset.has_value());
        BOOST_TEST(bodyTex->attachmentOffset->x == 1.5f);
        BOOST_TEST(bodyTex->attachmentOffset->y == -3.f);
        BOOST_TEST(!plainTex->attachmentOffset);
        // Outside of a scope and on a body without the field the attachment stays where the original draws it
        BOOST_TEST(isShift(0.f, 0.f));
        {
            const graphicsMod::spriteHook::AttachmentScope onBody(body);
            BOOST_TEST(isShift(1.5f, -3.f));
            {
                const graphicsMod::spriteHook::AttachmentScope onPlain(plain);
                BOOST_TEST(isShift(0.f, 0.f));
            }
            BOOST_TEST(isShift(1.5f, -3.f));
        }
        BOOST_TEST(isShift(0.f, 0.f));
        // The original body is drawn: the attachment too
        hdAssets::setShown(false);
        {
            const graphicsMod::spriteHook::AttachmentScope onBody(body);
            BOOST_TEST(isShift(0.f, 0.f));
        }
        hdAssets::setShown(true);
    }
    body.reset();
    plain.reset();
    hdAssets::unload();
}

BOOST_AUTO_TEST_CASE(BrokenAttachmentOffsetIsRejected)
{
    writePackage(dir, withField(entry("bodyarch", 1, "img.png", 2), "aufsatz_versatz", "[-16, 16]"));
    BOOST_TEST(hdAssets::load(dir.get().string()) == hdAssets::isPngSupported());
    hdAssets::unload();
    for(const std::string value : {"[1]", "[1, 2, 3]", "[16.5, 0]", "[0, \"x\"]", "2"})
    {
        writePackage(dir, withField(entry("bodyarch", 1, "img.png", 2), "aufsatz_versatz", value));
        BOOST_TEST(!hdAssets::load(dir.get().string()), value);
        hdAssets::unload();
    }
}

namespace {
/// Archive with a bitmap of the size and origin of makeArchive at index 1 but other pixels
std::unique_ptr<libsiedler2::Archiv> makeArchiveWithOtherPixels()
{
    auto archive = makeArchive();
    auto bmp = std::make_unique<libsiedler2::ArchivItem_Bitmap_Raw>();
    BOOST_TEST_REQUIRE(bmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF405060))) == 0);
    bmp->setNx(1);
    bmp->setNy(2);
    archive->set(1, std::move(bmp));
    return archive;
}
} // namespace

BOOST_AUTO_TEST_CASE(AttachmentTakesTheOffsetOfItsTableForTheOriginalOfTheBody)
{
    if(!hdAssets::isPngSupported())
        return;
    const std::string bodyMd5 = hdAssets::getContentMd5(getBitmap(*makeArchive()));
    BOOST_TEST_REQUIRE(bodyMd5 != hdAssets::getContentMd5(getBitmap(*makeArchiveWithOtherPixels())));
    // Both bodies have an offset of their own, the attachment a table with an offset for the first one
    writePackage(dir, withField(entry("bodyarch", 1, "img.png", 2), "aufsatz_versatz", "[1.5, -3]") + ", "
                        + withField(entry("otherarch", 1, "img.png", 2), "aufsatz_versatz", "[2, 2]") + ", "
                        + withField(entry("attacharch", 1, "img.png", 2), "aufsatz_versatz_je_koerper",
                                    "{\"" + bodyMd5 + "\": [4.25, 0.5]}")
                        + ", " + entry("plainarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    auto bodyArchive = makeArchive();
    const auto otherArchive = makeArchiveWithOtherPixels();
    const auto attachArchive = makeArchive();
    const auto plainArchive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("bodyarch"), *bodyArchive);
    hdAssets::onArchiveLoaded(ResourceId("otherarch"), *otherArchive);
    hdAssets::onArchiveLoaded(ResourceId("attacharch"), *attachArchive);
    hdAssets::onArchiveLoaded(ResourceId("plainarch"), *plainArchive);
    glSmartBitmap body, other;
    body.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*bodyArchive)[1]));
    other.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*otherArchive)[1]));
    const auto isShift = [](const libsiedler2::Archiv& attachment, const float x, const float y) {
        const PointF shift = graphicsMod::spriteHook::getAttachmentShift(getBitmap(attachment));
        return shift.x == x && shift.y == y;
    };
    {
        const hdAssets::WorldScope world;
        {
            const graphicsMod::spriteHook::AttachmentScope onBody(body);
            // The table of the attachment wins over the offset of the body, without a table that one counts
            BOOST_TEST(isShift(*attachArchive, 4.25f, 0.5f));
            BOOST_TEST(isShift(*plainArchive, 1.5f, -3.f));
        }
        {
            const graphicsMod::spriteHook::AttachmentScope onOther(other);
            // A body not in the table: no offset at all
            BOOST_TEST(isShift(*attachArchive, 0.f, 0.f));
            BOOST_TEST(isShift(*plainArchive, 2.f, 2.f));
        }
        hdAssets::setShown(false);
        {
            const graphicsMod::spriteHook::AttachmentScope onBody(body);
            BOOST_TEST(isShift(*attachArchive, 0.f, 0.f));
        }
        hdAssets::setShown(true);
    }
    // The archive of the body is loaded again with other pixels: the table goes by the new original
    body.reset();
    bodyArchive = makeArchiveWithOtherPixels();
    hdAssets::onArchiveLoaded(ResourceId("bodyarch"), *bodyArchive);
    body.add(&dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*bodyArchive)[1]));
    {
        const hdAssets::WorldScope world;
        const graphicsMod::spriteHook::AttachmentScope onBody(body);
        BOOST_TEST(isShift(*attachArchive, 0.f, 0.f));
    }
    body.reset();
    other.reset();
    hdAssets::unload();
}

BOOST_AUTO_TEST_CASE(BrokenAttachmentTableIsRejected)
{
    const std::string md5(32, 'a');
    writePackage(dir, withField(entry("attacharch", 1, "img.png", 2), "aufsatz_versatz_je_koerper",
                                "{\"" + md5 + "\": [-16, 16]}"));
    BOOST_TEST(hdAssets::load(dir.get().string()) == hdAssets::isPngSupported());
    hdAssets::unload();
    for(const std::string& value :
        std::vector<std::string>{"[1, 2]", "2", "{\"abc\": [1, 2]}", "{\"" + std::string(32, 'A') + "\": [1, 2]}",
                                 "{\"" + md5 + "\": [16.5, 0]}", "{\"" + md5 + "\": [1]}"})
    {
        writePackage(dir, withField(entry("attacharch", 1, "img.png", 2), "aufsatz_versatz_je_koerper", value));
        BOOST_TEST(!hdAssets::load(dir.get().string()), value);
        hdAssets::unload();
    }
}

BOOST_AUTO_TEST_CASE(WallLightRange)
{
    BOOST_TEST(hdAssets::parseLightRange(std::nullopt) == hdAssets::DEFAULT_LIGHT_RANGE);
    BOOST_TEST(hdAssets::parseLightRange(std::string("1.5")) == 1.5f);
    BOOST_TEST(hdAssets::parseLightRange(std::string("4")) == 4.f);
    for(const char* bad : {"0", "-1", "4.5", "abc", "1.5x", ""})
        BOOST_TEST(hdAssets::parseLightRange(std::string(bad)) == hdAssets::DEFAULT_LIGHT_RANGE);
    if(!hdAssets::isPngSupported())
        return;
    // Without the head field: 1
    writePackage(dir, entry("testarch", 1, "img.png", 2));
    BOOST_TEST_REQUIRE(hdAssets::load(dir.get().string()));
    BOOST_TEST(hdAssets::getLightRange() == hdAssets::DEFAULT_LIGHT_RANGE);
    BOOST_TEST(hdAssets::getNumLightMaps() == 0u);
}

BOOST_AUTO_TEST_SUITE_END()

/// Several packages in one folder: each sub folder with a description is one
struct HdPackagesFixture : HdFixture
{
    /// Package in the sub folder with the entries (JSON objects, image img.png) and the given head fields
    bfs::path addPackageWith(const std::string& folder, const std::string& entries, const std::string& head)
    {
        const bfs::path packageDir = dir / folder;
        bfs::create_directories(packageDir);
        writePng(packageDir / "img.png", PixelBufferBGRA(8, 6, ColorBGRA(0xFF808080)));
        writePackage(packageDir, entries, 1, head);
        return packageDir;
    }
    /// Package in the sub folder with an entry for archive[1] and the given head fields
    bfs::path addPackage(const std::string& folder, const std::string& archive, const std::string& head)
    {
        return addPackageWith(folder, entry(archive, 1, "img.png", 2), head);
    }
    /// Head field of a package of crafted graphics
    static std::string craftedField() { return "\"ebene\": \"eigenbau\", "; }
    static std::string head(const std::string& id, const std::string& title, bool isExperimental)
    {
        return "\"id\": \"" + id + "\", \"titel\": \"" + title
               + "\", \"experimentell\": " + (isExperimental ? "true" : "false") + ", ";
    }
    /// Part of the head: a block "boden" with one ground texture
    static std::string groundBlock()
    {
        return "\"boden\": [{\"terrain\": \"gl_meadow1\", \"datei\": \"ground.png\"}], ";
    }
    /// Package in the sub folder with ground textures only
    bfs::path addGroundPackage(const std::string& folder, const std::string& head)
    {
        const bfs::path packageDir = dir / folder;
        bfs::create_directories(packageDir);
        writePackage(packageDir, "", 1, head + groundBlock());
        return packageDir;
    }
    static std::vector<std::string> getIds(const std::vector<hdAssets::PackageInfo>& packages)
    {
        std::vector<std::string> ids;
        for(const hdAssets::PackageInfo& package : packages)
            ids.push_back(package.id);
        return ids;
    }
    static std::vector<std::string> getIds(const std::vector<const hdAssets::PackageInfo*>& packages)
    {
        std::vector<std::string> ids;
        for(const hdAssets::PackageInfo* package : packages)
            ids.push_back(package->id);
        return ids;
    }
};

BOOST_FIXTURE_TEST_SUITE(HdPackages, HdPackagesFixture)

BOOST_AUTO_TEST_CASE(PackagesOfAFolderAreItsSubFolders)
{
    addPackage("uhd", "testarch", head("uhd-exp", "Experimental UHD", true));
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    // Without head fields: the name of the folder
    addPackage("plain", "testarch", "");
    bfs::create_directories(dir / "no-package");
    bfs::create_directories(dir / "broken");
    boost::nowide::ofstream((dir / "broken" / "hd.json").string()) << "{";
    BOOST_TEST(hdAssets::findPackages(dir.get().string()).size() == 3u);
    RTTR_REQUIRE_LOG_CONTAINS_SOME("broken", false);
    // The same id again
    addPackage("zcopy", "testarch", head("oshd", "Copy", false));

    const auto packages = hdAssets::findPackages(dir.get().string());
    RTTR_REQUIRE_LOG_CONTAINS_SOME("the id oshd is also that of", false);
    BOOST_TEST(getIds(packages) == (std::vector<std::string>{"oshd", "plain", "uhd-exp"}),
               boost::test_tools::per_element());
    BOOST_TEST_REQUIRE(packages.size() == 3u);
    BOOST_TEST(packages[0].title == "Open Source HD");
    BOOST_TEST(!packages[0].isExperimental);
    BOOST_TEST(packages[0].dir == (dir / "welt61").string());
    BOOST_TEST(packages[1].title == "plain");
    BOOST_TEST(packages[2].isExperimental);
    BOOST_TEST(packages[2].numEntries == 1u);
}

BOOST_AUTO_TEST_CASE(WallLightStrengthOfThePackage)
{
    addPackage("a", "testarch", head("rfr_flux", "FLUX", true) + "\"wandlicht_prozent\": 25, ");
    addPackage("b", "testarch", head("uhd-exp", "UHD", true) + "\"wandlicht_prozent\": 250, ");
    addPackage("c", "testarch", head("oshd", "Open Source HD", false));
    const auto packages = hdAssets::findPackages(dir.get().string());
    BOOST_TEST_REQUIRE(packages.size() == 3u);
    // Sorted by id: oshd, rfr_flux, uhd-exp; without the field and above the range 100
    BOOST_TEST(packages[0].wallLightPercent == 100);
    BOOST_TEST(packages[1].wallLightPercent == 25);
    BOOST_TEST(packages[2].wallLightPercent == 100);
}

BOOST_AUTO_TEST_CASE(FolderWithDescriptionIsOnePackage)
{
    addPackage("other", "testarch", head("uhd-exp", "Experimental UHD", true));
    writePackage(dir, entry("testarch", 1, "img.png", 2) + ", " + entry("otherarch", 1, "img.png", 2));
    const auto packages = hdAssets::findPackages(dir.get().string());
    BOOST_TEST_REQUIRE(packages.size() == 1u);
    BOOST_TEST(packages[0].id == dir.get().filename().string());
    BOOST_TEST(packages[0].title == packages[0].id);
    BOOST_TEST(packages[0].numEntries == 2u);
    BOOST_TEST(hdAssets::findPackages((dir / "missing").string()).empty());
    BOOST_TEST(hdAssets::findPackages((dir / "other" / "img.png").string()).empty());
}

BOOST_AUTO_TEST_CASE(DefaultChoice)
{
    using hdAssets::PackageInfo;
    const auto package = [](const std::string& id, bool isExperimental) {
        PackageInfo info;
        info.id = id;
        info.isExperimental = isExperimental;
        return info;
    };
    BOOST_TEST(!hdAssets::choosePackage({}, "oshd"));
    const std::vector<PackageInfo> packages = {package("a-exp", true), package("b", false), package("oshd", false),
                                               package("uhd-exp", true)};
    BOOST_TEST(hdAssets::choosePackage(packages, "uhd-exp") == 3u);
    // Unknown or no id: the default package
    BOOST_TEST(hdAssets::choosePackage(packages, "unknown") == 2u);
    BOOST_TEST(hdAssets::choosePackage(packages, "") == 2u);
    // Without it the first one that is not experimental, else the first one
    BOOST_TEST(hdAssets::choosePackage({package("a-exp", true), package("b", false)}, "") == 1u);
    BOOST_TEST(hdAssets::choosePackage({package("a-exp", true), package("c-exp", true)}, "unknown") == 0u);
    // A package with ground textures only is chosen only without texture packs
    PackageInfo ground = package("a-ground", false);
    ground.numGroundTextures = 1;
    BOOST_TEST(hdAssets::choosePackage({ground, package("b-exp", true)}, "a-ground") == 1u);
    BOOST_TEST(hdAssets::choosePackage({ground}, "") == 0u);
}

BOOST_AUTO_TEST_CASE(SwitchLoadsTheOtherPackage)
{
    if(!hdAssets::isPngSupported())
        return;
    // The experimental package has an HD version of otherarch only
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    addPackage("uhd", "otherarch", head("uhd-exp", "Experimental UHD", true));
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "unknown"));
    BOOST_TEST_REQUIRE(hdAssets::getActivePackage());
    BOOST_TEST(hdAssets::getActivePackage()->id == "oshd");
    RTTR_REQUIRE_LOG_CONTAINS_SOME("package uhd-exp \"Experimental UHD\" (experimental) with 1 entries", false);

    const auto archive = makeArchive(), other = makeArchive();
    const auto loadArchives = [&]() {
        hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
        hdAssets::onArchiveLoaded(ResourceId("otherarch"), *other);
    };
    loadArchives();
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite;
    sprite.add(&bmp);
    hdAssets::preload({&sprite});
    {
        const hdAssets::WorldScope world;
        BOOST_TEST(hdAssets::getTexture(sprite));
        BOOST_TEST(!hdAssets::getDirectTexture(getBitmap(*other)));
    }

    // HD hidden stays hidden
    hdAssets::setShown(false);
    BOOST_TEST(hdAssets::selectPackage("uhd-exp"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "uhd-exp");
    BOOST_TEST(!hdAssets::isShown());
    RTTR_REQUIRE_LOG_CONTAINS_SOME("switched to package uhd-exp", false);
    hdAssets::setShown(true);
    loadArchives();
    {
        // A graphic without HD version in the active package is the original, also if another package has one
        const hdAssets::WorldScope world;
        BOOST_TEST(!hdAssets::getTexture(sprite));
        BOOST_TEST(!hdAssets::getDirectTexture(bmp));
        BOOST_TEST(hdAssets::getDirectTexture(getBitmap(*other)));
    }

    // Unknown id: the active package stays
    BOOST_TEST(!hdAssets::selectPackage("unknown"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "uhd-exp");
    BOOST_TEST(hdAssets::getNumEntries() == 1u);
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(SwitchPreloadsTheSpritesAgain)
{
    if(!hdAssets::isPngSupported())
        return;
    addPackage("a", "testarch", head("oshd", "A", false));
    addPackage("b", "testarch", head("other", "B", false));
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), ""));
    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    auto& bmp = dynamic_cast<libsiedler2::baseArchivItem_Bitmap&>(*(*archive)[1]);
    glSmartBitmap sprite, resetSprite;
    sprite.add(&bmp);
    resetSprite.add(&bmp);
    hdAssets::preload({&sprite, &resetSprite});
    RTTR_REQUIRE_LOG_CONTAINS_SOME("1 layers match the loaded graphics, 2 textures", false);
    // The new package matches the archives loaded so far (none of the loader here)
    BOOST_TEST(hdAssets::selectPackage("other"));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("0 layers match the loaded graphics, 0 textures", false);
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    // A sprite reset since the preload is left out, also when it is filled again (the next preload names it)
    resetSprite.reset();
    resetSprite.add(&bmp);
    hdAssets::repeatPreload();
    RTTR_REQUIRE_LOG_CONTAINS_SOME("1 layers match the loaded graphics, 1 textures", false);
    sprite.reset();
}

BOOST_AUTO_TEST_CASE(NoPackageInTheFolder)
{
    bfs::create_directories(dir / "empty");
    BOOST_TEST(!hdAssets::loadPackages(dir.get().string(), ""));
    BOOST_TEST(!hdAssets::isLoaded());
    BOOST_TEST(!hdAssets::getActivePackage());
    BOOST_TEST(hdAssets::getTexturePacks().empty());
    BOOST_TEST(!hdAssets::getGroundPackage());
    BOOST_TEST(!hdAssets::loadPackages((dir / "missing").string(), "oshd", "boden-a"));
    BOOST_TEST(!hdAssets::isLoaded());
    BOOST_TEST(!hdAssets::getGroundPackage());
    // The only package has a description that cannot be read
    boost::nowide::ofstream((dir / "empty" / "hd.json").string()) << "{";
    BOOST_TEST(!hdAssets::loadPackages(dir.get().string(), "empty"));
    BOOST_TEST(!hdAssets::isLoaded());
    BOOST_TEST(hdAssets::getPackages().empty());
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(NothingStaysOfAPackageThatCannotBeLoaded)
{
    if(!hdAssets::isPngSupported())
        return;
    // The head can be read, an entry cannot
    addPackageWith("broken", "{\"archiv\": \"testarch\"}", head("broken", "Broken", false));
    addPackage("good", "testarch", head("good", "Good", true));
    addGroundPackage("boden-a", head("boden-a", "Ground A", false));
    BOOST_TEST(!hdAssets::loadPackages(dir.get().string(), "broken", "boden-a"));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("cannot load", false);
    BOOST_TEST(!hdAssets::isLoaded());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(hdAssets::getNumEntries() == 0u);
    BOOST_TEST(!hdAssets::getActivePackage());
    BOOST_TEST(!hdAssets::getGroundPackage());
    // The other package can still be chosen
    BOOST_TEST(hdAssets::selectPackage("good"));
    BOOST_TEST(hdAssets::isLoaded());
    BOOST_TEST_REQUIRE(hdAssets::getActivePackage());
    BOOST_TEST(hdAssets::getActivePackage()->id == "good");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(GroundIsChosenApartFromTheTexturePack)
{
    if(!hdAssets::isPngSupported())
        return;
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    addGroundPackage("boden-a", head("boden-a", "Ground A", false));
    addPackage("both", "testarch", head("both", "Both", false) + groundBlock());
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "boden-a"));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("package boden-a \"Ground A\" with 0 entries and 1 ground textures", false);
    // A package with ground textures only is no texture pack, one with both is both
    BOOST_TEST(getIds(hdAssets::getTexturePacks()) == (std::vector<std::string>{"both", "oshd"}),
               boost::test_tools::per_element());
    BOOST_TEST(getIds(hdAssets::getGroundPackages()) == (std::vector<std::string>{"boden-a", "both"}),
               boost::test_tools::per_element());
    BOOST_TEST(hdAssets::getActivePackage()->id == "oshd");
    BOOST_TEST(!hdAssets::selectPackage("boden-a"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "oshd");
    // The original ground by default
    BOOST_TEST(!hdAssets::getGroundPackage());

    BOOST_TEST(hdAssets::selectGroundPackage("boden-a"));
    BOOST_TEST_REQUIRE(hdAssets::getGroundPackage());
    BOOST_TEST(hdAssets::getGroundPackage()->dir == (dir / "boden-a").string());
    // The texture pack does not change the ground and the other way round
    BOOST_TEST(hdAssets::selectPackage("both"));
    BOOST_TEST(hdAssets::getGroundPackage()->id == "boden-a");
    BOOST_TEST(hdAssets::getActivePackage()->id == "both");
    // A package without ground textures keeps the choice
    BOOST_TEST(!hdAssets::selectGroundPackage("oshd"));
    BOOST_TEST(!hdAssets::selectGroundPackage("unknown"));
    BOOST_TEST(hdAssets::getGroundPackage()->id == "boden-a");
    BOOST_TEST(hdAssets::selectGroundPackage(""));
    BOOST_TEST(!hdAssets::getGroundPackage());

    // The ground of the settings when loading, an unknown one without the official ground package leaves the ground
    // original
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", "both"));
    BOOST_TEST(hdAssets::getGroundPackage()->id == "both");
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", "unknown"));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("no ground package unknown, using original", false);
    BOOST_TEST(!hdAssets::getGroundPackage());
}

BOOST_AUTO_TEST_CASE(GroundOfTheNewLookWithoutAChoice)
{
    if(!hdAssets::isPngSupported())
        return;
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    addGroundPackage("boden-a", head("boden-a", "Ground A", false));
    // Without the official ground package an empty choice is the original ground
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", ""));
    BOOST_TEST(!hdAssets::getGroundPackage());

    addGroundPackage(hdAssets::DEFAULT_GROUND_PACKAGE_ID,
                     head(hdAssets::DEFAULT_GROUND_PACKAGE_ID, "Official ground", false));
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", ""));
    BOOST_TEST_REQUIRE(hdAssets::getGroundPackage());
    BOOST_TEST(hdAssets::getGroundPackage()->id == hdAssets::DEFAULT_GROUND_PACKAGE_ID);
    // Another one when chosen, the original ground only when chosen as such
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", "boden-a"));
    BOOST_TEST(hdAssets::getGroundPackage()->id == "boden-a");
    // A choice of a package the folder does not have (renamed or removed) gets the official ground
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", "boden-old"));
    BOOST_TEST_REQUIRE(hdAssets::getGroundPackage());
    BOOST_TEST(hdAssets::getGroundPackage()->id == hdAssets::DEFAULT_GROUND_PACKAGE_ID);
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", hdAssets::ORIGINAL_GROUND_ID));
    BOOST_TEST(!hdAssets::getGroundPackage());
}

BOOST_AUTO_TEST_CASE(FolderWithGroundPackagesOnly)
{
    if(!hdAssets::isPngSupported())
        return;
    addGroundPackage("boden-b", head("boden-b", "Ground B", false));
    addGroundPackage("boden-a", head("boden-a", "Ground A", true));
    // One of them is loaded, so the HD key shows and hides the ground
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "", "boden-a"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "boden-b");
    BOOST_TEST(getIds(hdAssets::getTexturePacks()) == (std::vector<std::string>{"boden-a", "boden-b"}),
               boost::test_tools::per_element());
    BOOST_TEST(hdAssets::getGroundPackage()->id == "boden-a");
}

BOOST_AUTO_TEST_CASE(CraftedPackageIsLoadedWithEveryTexturePack)
{
    if(!hdAssets::isPngSupported())
        return;
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    addPackage("uhd", "otherarch", head("uhd-exp", "Experimental UHD", true));
    addPackage("models", "thirdarch", head("eigenbau", "Crafted", false) + craftedField());
    addPackage("models-probe", "testarch", head("eigenbau-probe", "Crafted probe", true) + craftedField());
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "uhd-exp"));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("package eigenbau \"Crafted\" (crafted) with 1 entries", false);
    // Crafted packages are no texture packs, the one with the default id is loaded
    BOOST_TEST(getIds(hdAssets::getTexturePacks()) == (std::vector<std::string>{"oshd", "uhd-exp"}),
               boost::test_tools::per_element());
    BOOST_TEST(hdAssets::getActivePackage()->id == "uhd-exp");
    BOOST_TEST_REQUIRE(hdAssets::getCraftedPackage());
    BOOST_TEST(hdAssets::getCraftedPackage()->id == "eigenbau");
    BOOST_TEST(!hdAssets::selectPackage("eigenbau"));
    BOOST_TEST(hdAssets::getNumEntries() == 2u);

    const auto archive = makeArchive(), other = makeArchive(), third = makeArchive();
    const auto loadArchives = [&]() {
        hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
        hdAssets::onArchiveLoaded(ResourceId("otherarch"), *other);
        hdAssets::onArchiveLoaded(ResourceId("thirdarch"), *third);
    };
    const auto getShown = [&]() {
        const hdAssets::WorldScope world;
        return std::array<bool, 3>{hdAssets::getDirectTexture(getBitmap(*archive)) != nullptr,
                                   hdAssets::getDirectTexture(getBitmap(*other)) != nullptr,
                                   hdAssets::getDirectTexture(getBitmap(*third)) != nullptr};
    };
    loadArchives();
    BOOST_TEST((getShown() == std::array<bool, 3>{false, true, true}));
    // The crafted graphics stay with another texture pack and are switched with HD
    BOOST_TEST(hdAssets::selectPackage("oshd"));
    loadArchives();
    BOOST_TEST(hdAssets::getCraftedPackage()->id == "eigenbau");
    BOOST_TEST((getShown() == std::array<bool, 3>{true, false, true}));
    hdAssets::setShown(false);
    BOOST_TEST((getShown() == std::array<bool, 3>{false, false, false}));
}

BOOST_AUTO_TEST_CASE(FolderWithCraftedPackageOnly)
{
    if(!hdAssets::isPngSupported())
        return;
    addPackage("models", "testarch", head("models", "Crafted", false) + craftedField());
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "oshd"));
    BOOST_TEST(!hdAssets::getActivePackage());
    BOOST_TEST(hdAssets::getTexturePacks().empty());
    BOOST_TEST_REQUIRE(hdAssets::getCraftedPackage());
    BOOST_TEST(hdAssets::getCraftedPackage()->id == "models");
    BOOST_TEST(hdAssets::getNumEntries() == 1u);
}

BOOST_AUTO_TEST_CASE(NothingIsShownWithoutTheNeededTexturePack)
{
    if(!hdAssets::isPngSupported())
        return;
    const auto load = [this] { return hdAssets::loadPackages(dir.get().string(), "broken", "boden-a", true); };
    const auto isNothingShown = [] {
        return !hdAssets::isLoaded() && !hdAssets::getCraftedPackage() && !hdAssets::getGroundPackage();
    };
    addPackage("models", "testarch", head("models", "Crafted", false) + craftedField());
    BOOST_TEST(!load());
    RTTR_REQUIRE_LOG_CONTAINS_SOME("no texture pack in", false);
    BOOST_TEST(isNothingShown());
    // Ground textures are no texture pack
    addGroundPackage("boden-a", head("boden-a", "Ground A", false));
    BOOST_TEST(!load());
    BOOST_TEST(isNothingShown());

    // A texture pack that cannot be loaded; another one chosen later brings the crafted graphics with it
    addPackageWith("broken", "{\"archiv\": \"testarch\"}", head("broken", "Broken", false));
    addPackage("good", "otherarch", head("good", "Good", true));
    BOOST_TEST(!load());
    BOOST_TEST(isNothingShown());
    BOOST_TEST(hdAssets::selectPackage("good"));
    BOOST_TEST_REQUIRE(hdAssets::getActivePackage());
    BOOST_TEST(hdAssets::getActivePackage()->id == "good");
    BOOST_TEST(hdAssets::getCraftedPackage());
    BOOST_TEST(hdAssets::getNumEntries() == 2u);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(CraftedPackageTakesAllVariantsOfItsGraphics)
{
    if(!hdAssets::isPngSupported())
        return;
    // The crafted package has variant 1 of testarch[1] only, the texture pack variant 0
    addPackageWith("models", withField(entry("testarch", 1, "img.png", 2), "variante", "1"),
                   head("eigenbau", "Crafted", false) + craftedField());
    addPackage("welt61", "testarch", head("oshd", "Open Source HD", false));
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), ""));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("1 entries of", false);
    BOOST_TEST(hdAssets::getNumEntries() == 1u);
    const auto archive = makeArchive();
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *archive);
    const hdAssets::WorldScope world;
    BOOST_TEST(!hdAssets::getDirectTexture(getBitmap(*archive)));
    const hdAssets::VariantScope scope(1);
    BOOST_TEST(hdAssets::getDirectTexture(getBitmap(*archive)));
}

BOOST_AUTO_TEST_CASE(BuildingComesFromOnePackage)
{
    if(!hdAssets::isPngSupported())
        return;
    // Graphics of the first building of a nation: image, shadow, construction site, its shadow, door
    constexpr unsigned image = 250, door = 254, nextImage = 255;
    // The crafted package has the door of the first building of the Romans (in summer and winter) and of an archive
    // that is no nation's; the texture pack the images of the first two buildings
    const auto entryAt = [](const std::string& archive, unsigned index) { return entry(archive, index, "img.png", 2); };
    addPackageWith("models", entryAt("rom_z", door) + ", " + entryAt("wrom_z", door) + ", " + entryAt("testarch", door),
                   head("eigenbau", "Crafted", false) + craftedField());
    addPackageWith("welt61",
                   entryAt("rom_z", image) + ", " + entryAt("rom_z", nextImage) + ", " + entryAt("wrom_z", image) + ", "
                     + entryAt("testarch", image),
                   head("oshd", "Open Source HD", false));
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), ""));
    const std::vector<unsigned> indices = {image, door, nextImage};
    const auto summer = makeArchiveWith(indices), winter = makeArchiveWith(indices), other = makeArchiveWith(indices);
    hdAssets::onArchiveLoaded(ResourceId("rom_z"), *summer);
    hdAssets::onArchiveLoaded(ResourceId("wrom_z"), *winter);
    hdAssets::onArchiveLoaded(ResourceId("testarch"), *other);
    const auto isHd = [](const libsiedler2::Archiv& archive, unsigned index) {
        const hdAssets::WorldScope world;
        return hdAssets::getDirectTexture(dynamic_cast<const libsiedler2::ArchivItem_BitmapBase&>(*archive[index]))
               != nullptr;
    };
    // No image of the texture pack with a door of the crafted package
    BOOST_TEST(!isHd(*summer, image));
    BOOST_TEST(isHd(*summer, door));
    BOOST_TEST(isHd(*summer, nextImage));
    BOOST_TEST(!isHd(*winter, image));
    BOOST_TEST(isHd(*winter, door));
    // Outside the archives of the nations every graphic is a unit
    BOOST_TEST(isHd(*other, image));
    BOOST_TEST(isHd(*other, door));
}

BOOST_AUTO_TEST_SUITE_END()
