// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/overview/OverviewFile.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "hd/HdPng.h"
#include "uiHelper/groundPackage.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "rttr/test/LogAccessor.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace overview = graphicsMod::overview;
namespace reg = graphicsMod::reg;
using graphicsMod::uiPainter::RectF;
using uiHelper::GroundPackage;
using uiHelper::writeFile;

namespace {
overview::SceneSource makeSource()
{
    overview::SceneSource source;
    source.terrainNames = {"gl_meadow1", "gl_steppe", "gl_savannah"};
    source.scene.terrains.resize(source.terrainNames.size());
    return source;
}

struct FilePictureFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;
    const uiHelper::ShownGround shownGround;

    /// Maps of another altitude are other maps
    static std::unique_ptr<libsiedler2::ArchivItem_Map> makeMap(const uint8_t altitude)
    {
        auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
        header->setWidth(12);
        header->setHeight(8);
        header->setGfxSet(0);
        auto map = std::make_unique<libsiedler2::ArchivItem_Map>();
        map->init(std::move(header));
        auto& layer = map->getLayer(libsiedler2::MapLayer::Altitude);
        std::fill(layer.begin(), layer.end(), altitude);
        return map;
    }
    /// Whether the picture of the map had to be painted for this width
    static bool isPaintedFor(const uint8_t altitude, const float width)
    {
        overview::FilePicture picture;
        picture.setMap(makeMap(altitude).get());
        picture.prepare(RectF(0.f, 0.f, width, width));
        const bool isPainted = picture.isPainting();
        picture.update(true);
        BOOST_TEST(picture.isCovering());
        return isPainted;
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(OverviewFileSuite)

BOOST_AUTO_TEST_CASE(EachGroundTextureIsReadOnce)
{
    if(!hdAssets::isPngSupported())
        return;
    const std::atomic<bool> isCancelled{false};
    for(const bool isAhead : {false, true})
    {
        const GroundPackage package;
        overview::GroundTextures textures(package.ground.string());
        if(isAhead)
            textures.readAhead();
        overview::SceneSource first = makeSource();
        textures.addTo(first, isCancelled);
        BOOST_TEST_REQUIRE(!!first.scene.terrains[0].texture);
        // One that cannot be read and one that the package has not keep their colour
        BOOST_TEST(!first.scene.terrains[1].texture);
        BOOST_TEST(!first.scene.terrains[2].texture);
        BOOST_TEST(textures.takeMessages().size() == 1u);

        bfs::remove(package.ground / "meadow.png");
        overview::SceneSource second = makeSource();
        textures.addTo(second, isCancelled);
        BOOST_TEST(second.scene.terrains[0].texture == first.scene.terrains[0].texture);
        BOOST_TEST(textures.takeMessages().empty());
    }
}

BOOST_AUTO_TEST_CASE(EveryPictureFailsWithoutTheDescription)
{
    const GroundPackage package;
    writeFile(package.ground / "hd.json", "{");
    const std::atomic<bool> isCancelled{false};
    overview::GroundTextures textures(package.ground.string());
    textures.readAhead();
    for(unsigned i = 0; i < 2; ++i)
    {
        overview::SceneSource source = makeSource();
        BOOST_CHECK_THROW(textures.addTo(source, isCancelled), std::runtime_error);
    }
}

// Not the original map first and the picture later
BOOST_FIXTURE_TEST_CASE(ThePlaceOfThePictureIsCoveredFromTheStart, FilePictureFixture)
{
    if(!overview::isShown())
        return;
    overview::FilePicture picture;
    BOOST_TEST(!picture.isCovering());
    picture.setMap(makeMap(10).get());
    BOOST_TEST(picture.isCovering());
    picture.prepare(RectF(0.f, 0.f, 100.f, 80.f));
    BOOST_TEST(picture.isPainting());
    BOOST_TEST(picture.isCovering());
    picture.update(true);
    BOOST_TEST(!picture.isPainting());
    BOOST_TEST(picture.isCovering());
    reg::set(reg::Key::ui_minimap_picture, 0);
    BOOST_TEST(!picture.isCovering());
}

BOOST_FIXTURE_TEST_CASE(TheOriginalMapStaysIfThePictureFails, FilePictureFixture)
{
    if(!overview::isShown())
        return;
    // (the textures read before are shared)
    const bfs::path other = shownGround.package.dir / "other";
    bfs::create_directories(other);
    writeFile(other / "hd.json", R"({"version": 1, "id": "other", "eintraege": [], "boden": [
        {"terrain": "gl_meadow1", "datei": "meadow.png"}]})");
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(shownGround.package.dir.get().string(), "", "other"));
    writeFile(other / "hd.json", "{");
    overview::FilePicture picture;
    picture.setMap(makeMap(10).get());
    picture.prepare(RectF(0.f, 0.f, 100.f, 80.f));
    picture.update(true);
    BOOST_TEST(!picture.isCovering());
}

BOOST_FIXTURE_TEST_CASE(TheLastPicturesAreKept, FilePictureFixture)
{
    if(!overview::isShown())
        return;
    constexpr float SMALL = 100.f, LARGE = 2000.f;
    BOOST_TEST(isPaintedFor(10, SMALL));
    BOOST_TEST(!isPaintedFor(10, SMALL));
    // A wider one is painted anew and serves the smaller view as well
    BOOST_TEST(isPaintedFor(10, 3.f * SMALL));
    BOOST_TEST(!isPaintedFor(10, 2.f * SMALL));
    BOOST_TEST(isPaintedFor(11, SMALL));

    // A few of the largest ones take all the room
    for(const uint8_t altitude : {uint8_t(20), uint8_t(21), uint8_t(22), uint8_t(23), uint8_t(24)})
    {
        overview::FilePicture picture;
        picture.setMap(makeMap(altitude).get());
        picture.prepare(RectF(0.f, 0.f, LARGE, LARGE));
        BOOST_TEST(picture.isPainting());
    }
    BOOST_TEST(isPaintedFor(11, SMALL));
    overview::releaseFilePictures();
    BOOST_TEST(isPaintedFor(11, SMALL));
}

BOOST_AUTO_TEST_SUITE_END()
