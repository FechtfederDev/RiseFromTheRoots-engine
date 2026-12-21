// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Fire.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include "graphicsMod/assetViewer/ShaderEffects.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/path.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <helpers/optional_io.h>
#include <string>
#include <utility>
#include <vector>

namespace av = graphicsMod::assetViewer;
namespace bfs = boost::filesystem;

namespace {
constexpr const char* ARCHIVE_A = "<RTTR_GAME>/DATA/MBOB/AFR_Z.LST";
constexpr const char* ARCHIVE_B = "<RTTR_DATA>/RTTR/assets/addons/x/WARES.LST";

/// Two archives; buildings of two peoples (one an animation of two images) and a ware of none
constexpr const char* CATALOG = R"({"version": 1,
    "kategorien": [{"id": "gebaeude", "titel": "Buildings"}, {"id": "ware", "titel": "Wares"}],
    "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST", "<RTTR_DATA>/RTTR/assets/addons/x/WARES.LST"],
    "gruppen": [
      {"id": "gebaeude/Romans/sommer/Mill", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 250], [0, 251]]},
      {"id": "gebaeude/Africans/sommer/Well", "kategorie": "gebaeude", "volk": "Africans", "bilder": [[0, 300]]},
      {"id": "ware/gruen/Beer", "kategorie": "ware", "volk": "", "bilder": [[1, 7]]}]})";

void writeFile(const bfs::path& path, const std::string& text)
{
    boost::nowide::ofstream(path.string()) << text;
}

std::string imageEntry(const std::string& archive, unsigned index, const std::string& extra = "")
{
    return R"({"datei": ")" + archive + R"(", "index": )" + std::to_string(index) + R"(, "bild": "bilder/)"
           + std::to_string(index) + R"(.png")" + extra + "}";
}

void writePackage(const bfs::path& dir, const std::vector<std::string>& entries)
{
    std::string list;
    for(const std::string& entry : entries)
        list += (list.empty() ? "" : ", ") + entry;
    writeFile(dir / av::PACKAGE_FILE, R"({"version": 1, "id": "test", "eintraege": [)" + list + "]}");
}

av::PackageImages makeImages(const std::vector<av::ImageId>& ids)
{
    av::PackageImages images;
    for(const av::ImageId& id : ids)
        images[id].method = id.first + std::to_string(id.second);
    return images;
}
} // namespace

BOOST_AUTO_TEST_SUITE(AssetIndexSuite)

BOOST_AUTO_TEST_CASE(CatalogListsTheImagesOfEachGroup)
{
    rttr::test::TmpFolder dir;
    writeFile(dir / av::CATALOG_FILE, CATALOG);
    const auto catalog = av::readCatalog(dir / av::CATALOG_FILE);
    BOOST_TEST_REQUIRE(catalog.has_value());
    BOOST_TEST_REQUIRE(catalog->categories.size() == 2u);
    BOOST_TEST(catalog->categories[1].id == "ware");
    BOOST_TEST(catalog->categories[1].title == "Wares");
    BOOST_TEST_REQUIRE(catalog->groups.size() == 3u);
    const av::Group& mill = catalog->groups[0];
    BOOST_TEST(mill.id == "gebaeude/Romans/sommer/Mill");
    BOOST_TEST(mill.people == "Romans");
    BOOST_TEST((mill.images == std::vector<av::ImageId>{{ARCHIVE_A, 250u}, {ARCHIVE_A, 251u}}));
    BOOST_TEST(catalog->groups[2].people.empty());
    BOOST_TEST((catalog->groups[2].images == std::vector<av::ImageId>{{ARCHIVE_B, 7u}}));
}

BOOST_AUTO_TEST_CASE(UnreadableCatalogGivesNone)
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!av::readCatalog(dir / av::CATALOG_FILE));
    RTTR_REQUIRE_LOG_CONTAINS("no catalog", false);
    // Image of an archive the catalog does not have
    writeFile(dir / av::CATALOG_FILE, R"({"version": 1, "kategorien": [], "archive": ["a"],
        "gruppen": [{"id": "x", "kategorie": "x", "bilder": [[1, 0]]}]})");
    BOOST_TEST(!av::readCatalog(dir / av::CATALOG_FILE));
    RTTR_REQUIRE_LOG_CONTAINS("out of range", false);
    writeFile(dir / av::CATALOG_FILE, R"({"version": 2, "kategorien": [], "archive": [], "gruppen": []})");
    BOOST_TEST(!av::readCatalog(dir / av::CATALOG_FILE));
    RTTR_REQUIRE_LOG_CONTAINS("unknown version", false);
}

BOOST_AUTO_TEST_CASE(PackageImagesKeepHowTheyWereMade)
{
    rttr::test::TmpFolder dir;
    writePackage(dir, {imageEntry(ARCHIVE_A, 250,
                                  R"(, "spieler": "bilder/250_spieler.png", "faktor": 4, "modell": "Qwen", )"
                                  R"("beschreibung": "a mill", "seed": 42, "verfahren": "comfyui", "quelle": "r:k1")"),
                       imageEntry(ARCHIVE_B, 7)});
    const auto images = av::readPackageImages(dir);
    BOOST_TEST_REQUIRE(images.has_value());
    BOOST_TEST_REQUIRE(images->size() == 2u);
    const av::PackageImage& mill = images->at(av::ImageId(ARCHIVE_A, 250u));
    BOOST_TEST(mill.picture == dir / "bilder/250.png");
    BOOST_TEST(mill.playerPicture == dir / "bilder/250_spieler.png");
    BOOST_TEST(mill.factor == 4u);
    BOOST_TEST(mill.model == "Qwen");
    BOOST_TEST(mill.description == "a mill");
    BOOST_TEST(mill.method == "comfyui");
    BOOST_TEST(mill.source == "r:k1");
    BOOST_TEST(mill.seed == 42u);
    // Without the optional fields: unknown, factor 1, no player color
    const av::PackageImage& beer = images->at(av::ImageId(ARCHIVE_B, 7u));
    BOOST_TEST(beer.playerPicture.empty());
    BOOST_TEST(beer.factor == 1u);
    BOOST_TEST(beer.model.empty());
    BOOST_TEST(!beer.seed);
}

BOOST_AUTO_TEST_CASE(PackageWithoutListGivesNone)
{
    rttr::test::TmpFolder dir;
    BOOST_TEST(!av::readPackageImages(dir));
    rttr::test::LogAccessor logAcc;
    writePackage(dir, {R"({"datei": "a", "bild": "b.png"})"});
    BOOST_TEST(!av::readPackageImages(dir));
    RTTR_REQUIRE_LOG_CONTAINS("no graphics of the package", false);
}

BOOST_AUTO_TEST_CASE(SetsKeepTheirOrderAndWhatIsKnownOfThem)
{
    rttr::test::TmpFolder dir;
    writeFile(dir / av::SETS_FILE, R"({"version": 1, "sets": [
        {"id": "probe", "titel": "Model X", "ordner": "sets/probe", "modell": "Model X 1.0", "lizenz": "Apache-2.0",
         "leistung": "16 GB VRAM", "status": "sample", "quelle": "run 7"},
        {"id": "oshd"}]})");
    const std::vector<av::SetInfo> sets = av::readSets(dir / av::SETS_FILE);
    BOOST_TEST_REQUIRE(sets.size() == 2u);
    const av::SetInfo& probe = sets[0];
    BOOST_TEST(probe.id == "probe");
    BOOST_TEST(probe.title == "Model X");
    BOOST_TEST(probe.folder == "sets/probe");
    BOOST_TEST(probe.model == "Model X 1.0");
    BOOST_TEST(probe.license == "Apache-2.0");
    BOOST_TEST(probe.performance == "16 GB VRAM");
    BOOST_TEST(probe.state == "sample");
    BOOST_TEST(probe.source == "run 7");
    // A package with nothing more known: its id as title, no folder of its own
    BOOST_TEST(sets[1].title == "oshd");
    BOOST_TEST(sets[1].folder.empty());
    BOOST_TEST(sets[1].model.empty());
}

BOOST_AUTO_TEST_CASE(SetsOutsideTheFolderOrTwiceAreLeftOut)
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(av::readSets(dir / av::SETS_FILE).empty());
    BOOST_TEST(logAcc.getLog().empty());
    writeFile(dir / av::SETS_FILE, R"({"version": 1, "sets": [
        {"id": "a", "ordner": "../a"}, {"id": "b", "ordner": "/b"},
        {"id": "c", "ordner": "sets/c"}, {"id": "c", "ordner": "sets/d"}]})");
    const std::vector<av::SetInfo> sets = av::readSets(dir / av::SETS_FILE);
    BOOST_TEST_REQUIRE(sets.size() == 1u);
    BOOST_TEST(sets[0].folder == "sets/c");
    RTTR_REQUIRE_LOG_CONTAINS_SOME("set c left out", false);
    writeFile(dir / av::SETS_FILE, R"({"version": 2, "sets": []})");
    BOOST_TEST(av::readSets(dir / av::SETS_FILE).empty());
    RTTR_REQUIRE_LOG_CONTAINS("unknown version", false);
}

BOOST_AUTO_TEST_CASE(CraftedGraphicsComeBeforeThoseOfThePackage)
{
    const av::ImageId onlyPackage(ARCHIVE_A, 1u), both(ARCHIVE_A, 2u), onlyCrafted(ARCHIVE_A, 3u), none(ARCHIVE_A, 4u);
    const av::PackageImages package = makeImages({onlyPackage, both});
    const av::PackageImages crafted = makeImages({both, onlyCrafted});

    const av::PackageView view(package, false, &crafted);
    const av::PackageView::Shown converted = view.getImage(onlyPackage);
    BOOST_TEST((converted.status == av::Status::Converted));
    BOOST_TEST(converted.image == &package.at(onlyPackage));
    BOOST_TEST(!converted.packageImage);
    // The game shows the crafted graphic, the one of the package is there too
    const av::PackageView::Shown convertedCrafted = view.getImage(both);
    BOOST_TEST((convertedCrafted.status == av::Status::ConvertedCrafted));
    BOOST_TEST(convertedCrafted.image == &crafted.at(both));
    BOOST_TEST(convertedCrafted.packageImage == &package.at(both));
    const av::PackageView::Shown missingCrafted = view.getImage(onlyCrafted);
    BOOST_TEST((missingCrafted.status == av::Status::Crafted));
    BOOST_TEST(missingCrafted.image == &crafted.at(onlyCrafted));
    BOOST_TEST(!missingCrafted.packageImage);
    BOOST_TEST((view.getImage(none).status == av::Status::Missing));
    BOOST_TEST(!view.getImage(none).image);

    // The crafted package on its own has what it has crafted
    const av::PackageView craftedView(crafted, true, &crafted);
    BOOST_TEST((craftedView.getImage(both).status == av::Status::ConvertedCrafted));
    BOOST_TEST(craftedView.getImage(both).image == &crafted.at(both));
    BOOST_TEST((craftedView.getImage(onlyPackage).status == av::Status::Missing));
}

BOOST_AUTO_TEST_CASE(BuildingWithACraftedGraphicTakesNoneFromThePackage)
{
    // Building, shadow, construction site, its shadow and door of the first building of a people, then the next one
    constexpr unsigned firstBuilding = 250u, door = 254u, nextBuilding = 255u;
    const av::ImageId building(ARCHIVE_A, firstBuilding), craftedDoor(ARCHIVE_A, door), next(ARCHIVE_A, nextBuilding),
      otherArchive(ARCHIVE_B, firstBuilding);
    const av::PackageImages package = makeImages({building, next, otherArchive});
    const av::PackageImages crafted = makeImages({craftedDoor, av::ImageId(ARCHIVE_B, door)});

    const av::PackageView view(package, false, &crafted);
    BOOST_TEST((view.getImage(craftedDoor).status == av::Status::Crafted));
    BOOST_TEST((view.getImage(building).status == av::Status::Missing));
    BOOST_TEST(!view.getImage(building).image);
    BOOST_TEST((view.getImage(next).status == av::Status::Converted));
    // Only the archives of the peoples have buildings
    BOOST_TEST((view.getImage(otherArchive).status == av::Status::Converted));
}

BOOST_AUTO_TEST_CASE(GroupHasTheStatusItsImagesShare)
{
    const av::ImageId a(ARCHIVE_A, 1u), b(ARCHIVE_A, 2u), c(ARCHIVE_A, 3u), d(ARCHIVE_A, 4u);
    const av::PackageImages package = makeImages({a, b, d});
    const av::PackageImages crafted = makeImages({c, d});
    const av::PackageView view(package, false, &crafted);
    const auto statusOf = [&view](std::vector<av::ImageId> images) {
        return view.getStatus(av::Group{"g", "gebaeude", "", std::move(images)});
    };
    BOOST_TEST((statusOf({a, b}) == av::Status::Converted));
    BOOST_TEST((statusOf({c}) == av::Status::Crafted));
    BOOST_TEST((statusOf({d}) == av::Status::ConvertedCrafted));
    BOOST_TEST((statusOf({a, c}) == av::Status::Partly));
    BOOST_TEST((statusOf({c, d}) == av::Status::Partly));
    BOOST_TEST((statusOf({a, av::ImageId(ARCHIVE_B, 9u)}) == av::Status::Partly));
    BOOST_TEST((statusOf({av::ImageId(ARCHIVE_B, 9u)}) == av::Status::Missing));
    BOOST_TEST((statusOf({}) == av::Status::Missing));
}

BOOST_AUTO_TEST_CASE(CatalogTellsWhichGroupsAreAnimations)
{
    rttr::test::TmpFolder dir;
    writeFile(dir / av::CATALOG_FILE, R"({"version": 1, "kategorien": [{"id": "effekt", "titel": "Effects"}],
        "archive": ["<RTTR_GAME>/DATA/MAP_0_Z.LST"],
        "gruppen": [
          {"id": "effekt/gruen/Feuer", "kategorie": "effekt", "art": "animation", "bilder": [[0, 740], [0, 741]]},
          {"id": "granit/gruen/0", "kategorie": "effekt", "art": "stufen", "bilder": [[0, 516], [0, 517]]},
          {"id": "effekt/gruen/Alt", "kategorie": "effekt", "bilder": [[0, 750], [0, 751]]}]})");
    const auto catalog = av::readCatalog(dir / av::CATALOG_FILE);
    BOOST_TEST_REQUIRE(catalog.has_value());
    BOOST_TEST_REQUIRE(catalog->groups.size() == 3u);
    BOOST_TEST(catalog->groups[0].isAnimation);
    // Stages are no animation, a catalog without the kind has none
    BOOST_TEST(!catalog->groups[1].isAnimation);
    BOOST_TEST(!catalog->groups[2].isAnimation);
}

BOOST_AUTO_TEST_CASE(ShaderOfAnImageComesBeforeTheStatusOfTheOthers)
{
    const av::ImageId shader(ARCHIVE_A, 1u), converted(ARCHIVE_A, 2u), missing(ARCHIVE_A, 3u);
    const av::PackageImages package = makeImages({converted});
    const av::PackageView view(package, false, nullptr, [&shader](const av::ImageId& id) { return id == shader; });
    const auto statusOf = [&view](std::vector<av::ImageId> images) {
        return view.getStatus(av::Group{"g", "effekt", "", std::move(images)});
    };
    BOOST_TEST((statusOf({converted, shader, missing}) == av::Status::Shader));
    BOOST_TEST((statusOf({converted, missing}) == av::Status::Partly));
    BOOST_TEST((statusOf({missing, missing}) == av::Status::Missing));
}

BOOST_AUTO_TEST_CASE(CoverageCountsEachImageOfACategoryOnce)
{
    const av::ImageId a(ARCHIVE_A, 1u), b(ARCHIVE_A, 2u), c(ARCHIVE_A, 3u), d(ARCHIVE_A, 4u), e(ARCHIVE_A, 5u);
    av::Catalog catalog;
    catalog.categories = {{"gebaeude", "Buildings"}, {"ware", "Wares"}, {"leer", "Empty"}};
    // The image a is in two groups of the buildings and in the wares
    catalog.groups = {{"gebaeude/1", "gebaeude", "Romans", {a, b}},
                      {"gebaeude/2", "gebaeude", "Vikings", {a, c, d}},
                      {"ware/1", "ware", "", {a, e}}};
    const av::PackageImages package = makeImages({a, b, d});
    const av::PackageImages crafted = makeImages({c, d});
    const std::vector<av::Coverage> coverage = av::getCoverage(catalog, av::PackageView(package, false, &crafted));
    BOOST_TEST_REQUIRE(coverage.size() == 3u);
    // The set has a, b and d (that crafted too), c is only crafted
    BOOST_TEST(coverage[0].numImages == 4u);
    BOOST_TEST(coverage[0].numConverted == 3u);
    BOOST_TEST(coverage[0].numCrafted == 2u);
    BOOST_TEST(coverage[1].numImages == 2u);
    BOOST_TEST(coverage[1].numConverted == 1u);
    BOOST_TEST(coverage[1].numCrafted == 0u);
    BOOST_TEST(coverage[2].numImages == 0u);
}

BOOST_AUTO_TEST_CASE(ShaderComesBeforeEveryGraphicAndCountsAsCrafted)
{
    const av::ImageId shaderInSet(ARCHIVE_A, 1u), shaderCrafted(ARCHIVE_A, 2u), shaderOnly(ARCHIVE_A, 3u),
      graphic(ARCHIVE_A, 4u);
    const av::PackageImages package = makeImages({shaderInSet, graphic});
    const av::PackageImages crafted = makeImages({shaderCrafted});
    const auto isDrawnByShader = [&](const av::ImageId& id) {
        return id == shaderInSet || id == shaderCrafted || id == shaderOnly;
    };
    const av::PackageView view(package, false, &crafted, isDrawnByShader);
    // The game draws them with the shader, the graphic of the set stays to be shown beside it
    const av::PackageView::Shown inSet = view.getImage(shaderInSet);
    BOOST_TEST((inSet.status == av::Status::Shader));
    BOOST_TEST(!inSet.image);
    BOOST_TEST(inSet.packageImage == &package.at(shaderInSet));
    BOOST_TEST((view.getImage(shaderCrafted).status == av::Status::Shader));
    BOOST_TEST(!view.getImage(shaderCrafted).packageImage);
    BOOST_TEST((view.getImage(shaderOnly).status == av::Status::Shader));
    BOOST_TEST((view.getImage(graphic).status == av::Status::Converted));
    BOOST_TEST(
      (av::PackageView(crafted, true, &crafted, isDrawnByShader).getImage(shaderCrafted).status == av::Status::Shader));
    // Without a test every image is a graphic
    BOOST_TEST((av::PackageView(package, false, &crafted).getImage(shaderOnly).status == av::Status::Missing));

    av::Catalog catalog;
    catalog.categories = {{"effekt", "Effects"}};
    catalog.groups = {{"effekt/1", "effekt", "", {shaderInSet, shaderCrafted, shaderOnly, graphic}}};
    const std::vector<av::Coverage> coverage = av::getCoverage(catalog, view);
    BOOST_TEST_REQUIRE(coverage.size() == 1u);
    BOOST_TEST(coverage[0].numImages == 4u);
    // The set has the graphic and one drawn by the shader, the shader draws three
    BOOST_TEST(coverage[0].numConverted == 2u);
    BOOST_TEST(coverage[0].numCrafted == 3u);
}

namespace {
/// Keeps the levels of the smoke and the fire and sets them back after the test
struct EffectLevels
{
    const unsigned smokeLevel = graphicsMod::smoke::getLevel(), fireLevel = graphicsMod::fire::getLevel();
    ~EffectLevels()
    {
        graphicsMod::smoke::setLevel(smokeLevel);
        graphicsMod::fire::setLevel(fireLevel);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(SmokeAndFireOfTheLandscapesAreDrawnByShadersWhileTheirSwitchIsOn, EffectLevels)
{
    namespace smoke = graphicsMod::smoke;
    namespace fire = graphicsMod::fire;
    const std::string greenland = "<RTTR_GAME>/DATA/MAP_0_Z.LST", winter = "<RTTR_GAME>/DATA/MAP_2_Z.LST";
    const av::ImageId firstSmoke(greenland, smoke::SMOKE_SPRITE + smoke::SMOKE_FRAMES),
      lastSmoke(winter, smoke::SMOKE_SPRITE + (smoke::NUM_SMOKE_TYPES + 1) * smoke::SMOKE_FRAMES - 1),
      smokeOfNoBuilding(greenland, smoke::SMOKE_SPRITE), afterSmoke(greenland, lastSmoke.second + 1),
      firstFire(greenland, fire::FIRE_SPRITE),
      lastFireSmoke(winter, fire::FIRE_SMOKE_SPRITE + 2 * fire::MASK_FRAMES - 1),
      afterFire(greenland, fire::FIRE_SPRITE + 2 * fire::MASK_FRAMES),
      otherArchive(ARCHIVE_A, smoke::SMOKE_SPRITE + smoke::SMOKE_FRAMES);

    smoke::setLevel(2);
    fire::setLevel(2);
    BOOST_TEST(av::isDrawnByShader(firstSmoke));
    BOOST_TEST(av::isDrawnByShader(lastSmoke));
    BOOST_TEST(!av::isDrawnByShader(smokeOfNoBuilding));
    BOOST_TEST(!av::isDrawnByShader(afterSmoke));
    BOOST_TEST(av::isDrawnByShader(firstFire));
    BOOST_TEST(av::isDrawnByShader(lastFireSmoke));
    BOOST_TEST(!av::isDrawnByShader(afterFire));
    BOOST_TEST(!av::isDrawnByShader(otherArchive));

    // Switched off, or the fire as the sprites of the original
    smoke::setLevel(0);
    fire::setLevel(fire::MAX_LEVEL);
    BOOST_TEST(!av::isDrawnByShader(firstSmoke));
    BOOST_TEST(!av::isDrawnByShader(firstFire));
    BOOST_TEST(!av::isDrawnByShader(lastFireSmoke));
}

BOOST_AUTO_TEST_CASE(GroupsAreFilteredByCategoryAndPeople)
{
    rttr::test::TmpFolder dir;
    writeFile(dir / av::CATALOG_FILE, CATALOG);
    const auto catalog = av::readCatalog(dir / av::CATALOG_FILE);
    BOOST_TEST_REQUIRE(catalog.has_value());
    BOOST_TEST(av::filterGroups(*catalog, "gebaeude", std::nullopt).size() == 2u);
    const auto africans = av::filterGroups(*catalog, "gebaeude", std::string("Africans"));
    BOOST_TEST_REQUIRE(africans.size() == 1u);
    BOOST_TEST(africans[0]->id == "gebaeude/Africans/sommer/Well");
    BOOST_TEST(av::filterGroups(*catalog, "ware", std::string("Romans")).empty());
    BOOST_TEST((av::getPeople(*catalog, "gebaeude") == std::vector<std::string>{"Africans", "Romans"}));
    BOOST_TEST(av::getPeople(*catalog, "ware").empty());
}

BOOST_AUTO_TEST_CASE(FinishedBuildingHasItsOtherStatesAsParts)
{
    const std::vector<av::Group> groups{{"gebaeude/Africans/sommer/Well/rohbau", "gebaeude", "Africans", {}},
                                        {"gebaeude/Romans/sommer/Mill/fertig", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/sommer/Mill/rohbau", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/sommer/Mill/tuer", "gebaeude", "Romans", {}},
                                        {"gebaeude/Africans/sommer/Well/fertig", "gebaeude", "Africans", {}},
                                        {"gebaeude/Romans/sommer/Harbor/feuer", "gebaeude", "Romans", {}},
                                        {"gebaeude/Truppenfahne", "gebaeude", "", {}}};
    std::vector<const av::Group*> pointers;
    for(const av::Group& group : groups)
        pointers.push_back(&group);
    const std::vector<av::ListEntry> entries =
      av::makeEntries(pointers, [](const av::Group&, const av::Group&) { return false; });
    // In the order of the finished buildings and the other groups, a part before its building included
    BOOST_TEST_REQUIRE(entries.size() == 4u);
    BOOST_TEST(entries[0].id == "gebaeude/Romans/Mill");
    BOOST_TEST(entries[0].group == &groups[1]);
    BOOST_TEST(entries[0].people == "Romans");
    BOOST_TEST(entries[0].building == "Mill");
    BOOST_TEST_REQUIRE(entries[0].parts.size() == 2u);
    BOOST_TEST(entries[0].parts[0].group == &groups[2]);
    BOOST_TEST(entries[0].parts[0].state == "rohbau");
    BOOST_TEST(!entries[0].parts[0].isWinter);
    BOOST_TEST(entries[0].parts[1].group == &groups[3]);
    BOOST_TEST(entries[1].id == "gebaeude/Africans/Well");
    BOOST_TEST_REQUIRE(entries[1].parts.size() == 1u);
    BOOST_TEST(entries[1].parts[0].group == &groups[0]);
    // A state without a finished building stays an entry of its own
    BOOST_TEST(entries[2].id == "gebaeude/Romans/sommer/Harbor/feuer");
    BOOST_TEST(entries[2].parts.empty());
    BOOST_TEST(entries[2].building.empty());
    BOOST_TEST(entries[3].group == &groups[6]);
    BOOST_TEST(av::getState(groups[2]) == "rohbau");
    BOOST_TEST(av::getState(av::Group{"gebaeude", "gebaeude", "", {}}) == "gebaeude");
}

BOOST_AUTO_TEST_CASE(GroupOfSeveralImagesHasThemAsParts)
{
    const av::ImageId a(ARCHIVE_A, 1u), b(ARCHIVE_A, 2u), c(ARCHIVE_A, 3u);
    const std::vector<av::Group> groups{{"effekt/gruen/Feuer", "effekt", "", {a, b, c}, true},
                                        {"effekt/gruen/Einzeln", "effekt", "", {a}, false},
                                        {"gebaeude/Romans/sommer/Harbor/fertig", "gebaeude", "Romans", {a}, false},
                                        {"gebaeude/Romans/sommer/Harbor/feuer", "gebaeude", "Romans", {b, c}, true}};
    std::vector<const av::Group*> pointers;
    for(const av::Group& group : groups)
        pointers.push_back(&group);
    const std::vector<av::ListEntry> entries =
      av::makeEntries(pointers, [](const av::Group&, const av::Group&) { return false; });
    BOOST_TEST_REQUIRE(entries.size() == 3u);
    // Each image of the group is a part, in its order
    BOOST_TEST_REQUIRE(entries[0].parts.size() == 3u);
    for(unsigned i = 0; i < 3u; ++i)
    {
        BOOST_TEST(entries[0].parts[i].group == &groups[0]);
        BOOST_TEST(entries[0].parts[i].imageIdx == i);
    }
    BOOST_TEST(entries[1].parts.empty());
    // An animation that is a part of a building stays one part of it
    BOOST_TEST_REQUIRE(entries[2].parts.size() == 1u);
    BOOST_TEST(entries[2].parts[0].group == &groups[3]);
    BOOST_TEST(!entries[2].parts[0].imageIdx);
}

BOOST_AUTO_TEST_CASE(BuildingIsOneEntryForBothSeasonsTheWinterOnlyWhereItLooksDifferent)
{
    const std::vector<av::Group> groups{{"gebaeude/Romans/sommer/Mill/fertig", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/sommer/Mill/rohbau", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/sommer/Mill/tuer", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/sommer/Mill/steht", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Mill/fertig", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Mill/rohbau", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Mill/tuer", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Mill/steht", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Well/fertig", "gebaeude", "Romans", {}},
                                        {"gebaeude/Romans/winter/Well/rohbau", "gebaeude", "Romans", {}}};
    std::vector<const av::Group*> pointers;
    for(const av::Group& group : groups)
        pointers.push_back(&group);
    // The construction and the mill standing still look the same in both seasons, the doors not
    std::vector<std::pair<std::string, std::string>> compared;
    const std::vector<av::ListEntry> entries =
      av::makeEntries(pointers, [&compared](const av::Group& group, const av::Group& other) {
          compared.emplace_back(group.id, other.id);
          return av::getState(group) != "tuer";
      });
    BOOST_TEST_REQUIRE(entries.size() == 2u);
    const av::ListEntry& mill = entries[0];
    BOOST_TEST(mill.id == "gebaeude/Romans/Mill");
    // The entry shows the summer, its parts the winter, then each state with its winter if that differs
    BOOST_TEST(mill.group == &groups[0]);
    const std::vector<std::pair<const av::Group*, bool>> expected{
      {&groups[4], true}, {&groups[1], false}, {&groups[2], false}, {&groups[6], true}, {&groups[3], false}};
    BOOST_TEST_REQUIRE(mill.parts.size() == expected.size());
    for(unsigned i = 0; i < expected.size(); ++i)
    {
        BOOST_TEST(mill.parts[i].group == expected[i].first);
        BOOST_TEST(mill.parts[i].isWinter == expected[i].second);
    }
    BOOST_TEST(mill.parts[0].state == av::FINISHED_STATE);
    // Only a state of both seasons is compared, summer with winter
    BOOST_TEST(compared.size() == 3u);
    BOOST_TEST(compared[0].first == groups[1].id);
    BOOST_TEST(compared[0].second == groups[5].id);
    // A building only of the winter shows it, its parts are no winter of another season
    const av::ListEntry& well = entries[1];
    BOOST_TEST(well.group == &groups[8]);
    BOOST_TEST_REQUIRE(well.parts.size() == 1u);
    BOOST_TEST(well.parts[0].group == &groups[9]);
    BOOST_TEST(!well.parts[0].isWinter);
}

BOOST_AUTO_TEST_SUITE_END()
