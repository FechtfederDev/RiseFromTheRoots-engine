// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "texturePacks/ObjectOverride.h"
#include "texturePacks/TexturePacks.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
using libsiedler2::Archiv;
using libsiedler2::ArchivItem;
using texturePacks::ObjectOverride;

namespace {
/// An index the dummy map graphics of the loader have an image for
constexpr unsigned MAP_INDEX = 20;
/// An LST file starts with a magic number and the number of its entries
constexpr std::ptrdiff_t LST_MAGIC_SIZE = 2;
constexpr std::ptrdiff_t LST_HEADER_SIZE = LST_MAGIC_SIZE + 4;

std::unique_ptr<glArchivItem_Bitmap_Raw> makeBitmap(const unsigned size = 2)
{
    auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
    libsiedler2::PixelBufferBGRA buffer(size, size);
    BOOST_TEST_REQUIRE(bmp->create(buffer) == 0);
    return bmp;
}

Archiv makeArchive(const size_t numEntries)
{
    Archiv archive;
    archive.alloc(numEntries);
    return archive;
}

struct OverrideFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    ObjectOverride objects;

    OverrideFixture() { LOADER.loadDummyMapFiles(); }
    ~OverrideFixture()
    {
        texturePacks::deactivate();
        texturePacks::syncObjects();
    }

    static std::vector<char> writeArchive(const bfs::path& file, const unsigned index)
    {
        bfs::create_directories(file.parent_path());
        Archiv archive = makeArchive(index + 1);
        archive.set(index, makeBitmap());
        BOOST_TEST_REQUIRE(libsiedler2::write(file, archive, LOADER.getPaletteN("pal5")) == 0);
        boost::nowide::ifstream stream(file, std::ios::binary);
        return std::vector<char>((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    }
    static void writeBytes(const bfs::path& file, const std::vector<char>& bytes)
    {
        boost::nowide::ofstream stream(file, std::ios::binary);
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    Archiv* read(const bfs::path& file) { return objects.read(file, LOADER.getPaletteN("pal5")); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(ObjectOverrides, OverrideFixture)

BOOST_AUTO_TEST_CASE(EntriesReplacePerIndexAndComeBackUnchanged)
{
    Archiv target = makeArchive(3);
    target.set(0, makeBitmap());
    target.set(1, makeBitmap());
    Archiv entries = makeArchive(4);
    entries.set(1, makeBitmap());
    entries.set(3, makeBitmap());
    const ArchivItem* const kept = target[0];
    const ArchivItem* const replaced = target[1];
    const ArchivItem* const newEntry1 = entries[1];
    const ArchivItem* const newEntry3 = entries[3];

    BOOST_TEST(objects.apply(target, &entries));
    BOOST_TEST(objects.getNumShown() == 2u);
    BOOST_TEST(target[0] == kept);
    BOOST_TEST(target[1] == newEntry1);
    BOOST_TEST(!target[2]);
    // More than the original has
    BOOST_TEST_REQUIRE(target.size() == 4u);
    BOOST_TEST(target[3] == newEntry3);

    // Nothing new to do
    BOOST_TEST(!objects.apply(target, &entries));

    BOOST_TEST(objects.apply(target, nullptr));
    BOOST_TEST(objects.getNumShown() == 0u);
    BOOST_TEST(target[0] == kept);
    BOOST_TEST(target[1] == replaced);
    BOOST_TEST(!target[3]);
    BOOST_TEST(entries[1] == newEntry1);
    BOOST_TEST(entries[3] == newEntry3);
    BOOST_TEST(!objects.apply(target, nullptr));

    // And again, the images are the same objects as before
    BOOST_TEST(objects.apply(target, &entries));
    BOOST_TEST(target[1] == newEntry1);
    objects.restore();
    BOOST_TEST(target[1] == replaced);
}

BOOST_AUTO_TEST_CASE(OtherArchiveTakesThePlaceOfTheFirst)
{
    Archiv target = makeArchive(1);
    target.set(0, makeBitmap());
    const ArchivItem* const original = target[0];
    Archiv first = makeArchive(1);
    first.set(0, makeBitmap());
    Archiv second = makeArchive(1);
    second.set(0, makeBitmap());
    const ArchivItem* const secondEntry = second[0];

    BOOST_TEST(objects.apply(target, &first));
    BOOST_TEST(objects.apply(target, &second));
    BOOST_TEST(target[0] == secondEntry);
    BOOST_TEST(first[0] != original);
    objects.restore();
    BOOST_TEST(target[0] == original);
}

BOOST_AUTO_TEST_CASE(EntryOfAnotherKindIsLeftOut)
{
    Archiv target = makeArchive(2);
    target.set(0, std::make_unique<glArchivItem_Bitmap_Player>());
    target.set(1, makeBitmap());
    Archiv entries = makeArchive(3);
    entries.set(0, makeBitmap());
    entries.set(1, std::make_unique<glArchivItem_Bitmap_Player>());
    entries.set(2, std::make_unique<libsiedler2::ArchivItem_Palette>());
    const ArchivItem* const player = target[0];
    const ArchivItem* const plain = target[1];

    BOOST_TEST(objects.apply(target, &entries));
    BOOST_TEST(objects.getNumShown() == 0u);
    BOOST_TEST(target[0] == player);
    BOOST_TEST(target[1] == plain);
    BOOST_TEST(!target[2]);
}

BOOST_AUTO_TEST_CASE(FileIsReadOnceAndAgainWhenChanged)
{
    const bfs::path file = dir / "MAP_0_Z.LST";
    writeArchive(file, MAP_INDEX);
    Archiv* const archive = read(file);
    BOOST_TEST_REQUIRE(archive);
    BOOST_TEST_REQUIRE(archive->get(MAP_INDEX));
    BOOST_TEST(read(file) == archive);

    const ArchivItem* const entry = archive->get(MAP_INDEX);
    bfs::last_write_time(file, bfs::last_write_time(file) + 10);
    Archiv* const changed = read(file);
    BOOST_TEST(changed != archive);
    // Windows can still hold images of the old one
    BOOST_TEST(archive->get(MAP_INDEX) == entry);
}

BOOST_AUTO_TEST_CASE(DamagedFilesAreNotUsed)
{
    const bfs::path file = dir / "MAP_0_Z.LST";
    const std::vector<char> good = writeArchive(file, MAP_INDEX);

    BOOST_TEST(!read(dir / "missing.lst"));
    std::vector<char> empty;
    std::vector<char> randomData(4096);
    uint32_t state = 12345;
    for(char& byte : randomData)
    {
        state = state * 1103515245u + 12345u;
        byte = static_cast<char>(state >> 16);
    }
    std::vector<char> randomBody(good.begin(), good.begin() + LST_HEADER_SIZE);
    randomBody.insert(randomBody.end(), randomData.begin(), randomData.end());
    std::vector<char> cutOff(good.begin(), good.end() - static_cast<std::ptrdiff_t>(good.size() / 8));
    std::vector<char> noEntries(good.begin(), good.begin() + LST_HEADER_SIZE);
    std::fill(noEntries.begin() + LST_MAGIC_SIZE, noEntries.end(), 0);

    unsigned numFile = 0;
    for(const std::vector<char>* bytes : {&empty, &randomData, &randomBody, &cutOff, &noEntries})
    {
        const bfs::path damaged = dir / ("damaged" + std::to_string(numFile++) + ".lst");
        writeBytes(damaged, *bytes);
        BOOST_TEST_CONTEXT(damaged) { BOOST_TEST(!read(damaged)); }
    }
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(PackReplacesTheMapEntriesOfItsLandscapeOnly)
{
    const ArchivItem* const original = LOADER.getMapImage(MAP_INDEX);
    BOOST_TEST_REQUIRE(LOADER.isMapFile(ResourceId("map_0_z")));
    BOOST_TEST(!LOADER.isMapFile(ResourceId("map_1_z")));

    writeArchive(dir / "packs/other/MAP_1_Z.LST", MAP_INDEX);
    writeArchive(dir / "packs/this/MAP_0_Z(Name).LST", MAP_INDEX);
    const auto packs = texturePacks::findPacks({dir / "packs"});
    BOOST_TEST_REQUIRE(packs.size() == 2u);

    BOOST_TEST_REQUIRE(texturePacks::activate(packs[0]));
    BOOST_TEST(!texturePacks::syncObjects());
    BOOST_TEST(LOADER.getMapImage(MAP_INDEX) == original);

    BOOST_TEST_REQUIRE(texturePacks::activate(packs[1]));
    BOOST_TEST(texturePacks::syncObjects());
    BOOST_TEST(!texturePacks::syncObjects());
    BOOST_TEST(LOADER.getMapImage(MAP_INDEX) != original);
    BOOST_TEST(LOADER.getMapOverride().getNumShown() == 1u);

    texturePacks::deactivate();
    BOOST_TEST(texturePacks::syncObjects());
    BOOST_TEST(LOADER.getMapImage(MAP_INDEX) == original);
}

BOOST_AUTO_TEST_CASE(PackWithDamagedObjectsKeepsTheOriginal)
{
    const ArchivItem* const original = LOADER.getMapImage(MAP_INDEX);
    bfs::create_directories(dir / "packs/damaged");
    writeBytes(dir / "packs/damaged/MAP_0_Z.LST", {1, 2, 3, 4, 5});
    BOOST_TEST(!texturePacks::activate(texturePacks::findPacks({dir / "packs"})[0]));
    RTTR_REQUIRE_LOG_CONTAINS_SOME("MAP_0_Z.LST", false);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(!texturePacks::syncObjects());
    BOOST_TEST(LOADER.getMapImage(MAP_INDEX) == original);
}

BOOST_AUTO_TEST_SUITE_END()
