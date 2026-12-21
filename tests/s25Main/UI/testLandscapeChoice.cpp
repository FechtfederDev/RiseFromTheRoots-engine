// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTextDeepening.h"
#include "desktops/dskModSettings.h"
#include "driver/KeyEvent.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/ModKeys.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/PlayerOptions.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "resources/ResourceId.h"
#include "texturePacks/TexturePacks.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/PixelBufferPaletted.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace choice = graphicsMod::landscapeChoice;
namespace newLook = graphicsMod::newLook;
namespace uiTheme = graphicsMod::uiTheme;

namespace {
constexpr unsigned ATLAS_SIZE = 256;

std::unique_ptr<glArchivItem_Bitmap_Raw> makeImage()
{
    auto palette = std::make_unique<libsiedler2::ArchivItem_Palette>();
    libsiedler2::PixelBufferPaletted buffer(ATLAS_SIZE, ATLAS_SIZE, 1);
    auto image = std::make_unique<glArchivItem_Bitmap_Raw>();
    BOOST_TEST_REQUIRE(image->create(buffer, palette.get()) == 0);
    image->setPalette(std::move(palette));
    return image;
}

constexpr unsigned GREENLAND = 0;
constexpr unsigned WASTELAND = 1;
constexpr unsigned WINTER = 2;

struct LandscapeFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const bfs::path oldUser = RTTRCONFIG.expandPath("<RTTR_USERDATA>");
    const bfs::path oldGame = RTTRCONFIG.expandPath("<RTTR_GAME>");
    const std::unique_ptr<glArchivItem_Bitmap_Raw> original = makeImage();
    GraphicsModSettings settings;

    LandscapeFixture()
    {
        RTTRCONFIG.overridePathMapping("USERDATA", dir / "user");
        RTTRCONFIG.overridePathMapping("GAME", dir / "game");
        addPack("good", "TEX5.LBM");
        addPack("zweite", "TEX5.LBM");
        addPack("winterOnly", "TEX7.LBM");
        addPack("greenAndWinter", "TEX5.LBM");
        addPack("greenAndWinter", "TEX7.LBM");
        bfs::create_directories(dir / "user/textures/damaged");
        writeFile(dir / "user/textures/damaged/TEX5.LBM", "not an image");
        bfs::create_directories(dir / "user/textures/noFiles");
        bfs::create_directories(dir / "user/textures/hdpack");
        writeFile(dir / "user/textures/hdpack/hd.json", "{}");
        addPack("Original", "TEX5.LBM");

        const bfs::path hdDir = dir / "hd";
        bfs::create_directories(hdDir / "ground");
        writeFile(hdDir / "ground/hd.json", "{\"version\": 1, \"id\": \"ground\", \"eintraege\": [], "
                                            "\"boden\": [{\"terrain\": \"gl_meadow1\", \"datei\": \"ground.png\"}]}");
        bfs::create_directories(hdDir / "a");
        // Released: shown without the mark of an experiment
        writeFile(hdDir / "a/hd.json", "{\"version\": 1, \"id\": \"a\", \"titel\": \"Set A\", \"experimentell\": true, "
                                       "\"freigegeben\": true, \"eintraege\": []}");
        bfs::create_directories(hdDir / "b");
        writeFile(hdDir / "b/hd.json", "{\"version\": 1, \"id\": \"b\", \"titel\": \"Set B\", \"experimentell\": true, "
                                       "\"eintraege\": []}");
        BOOST_TEST_REQUIRE(hdAssets::loadPackages(hdDir.string(), "", ""));
        hdAssets::setShown(true);
        choice::findPacks();
        choice::enterGame(GREENLAND);
        choice::sync(settings);
    }
    ~LandscapeFixture()
    {
        settings = GraphicsModSettings();
        hdAssets::setShown(true);
        choice::useHdPackage(settings);
        choice::sync(settings);
        choice::leaveGame();
        hdAssets::unload();
        RTTRCONFIG.overridePathMapping("USERDATA", oldUser);
        RTTRCONFIG.overridePathMapping("GAME", oldGame);
        choice::findPacks();
    }

    static void writeFile(const bfs::path& file, const std::string& text)
    {
        boost::nowide::ofstream stream(file, std::ios::binary);
        stream << text;
    }
    void addPack(const std::string& name, const std::string& fileName) const
    {
        const bfs::path packDir = dir / "user/textures" / name;
        bfs::create_directories(packDir);
        libsiedler2::Archiv archive;
        archive.push(makeImage());
        BOOST_TEST_REQUIRE(libsiedler2::write(packDir / fileName, archive) == 0);
    }
    static std::string getName(const choice::Entry& entry)
    {
        if(entry.hdPackage)
            return entry.hdPackage->id;
        return entry.isOriginal() ? "<original>" : entry.packName;
    }
    static std::vector<std::string> getNames()
    {
        std::vector<std::string> names;
        for(const choice::Entry& entry : choice::getEntries())
            names.push_back(getName(entry));
        return names;
    }
    static choice::Entry findEntry(const std::string& name)
    {
        const auto entries = choice::getEntries();
        const auto it = std::find_if(entries.begin(), entries.end(),
                                     [&name](const choice::Entry& entry) { return getName(entry) == name; });
        BOOST_TEST_REQUIRE((it != entries.end()));
        return *it;
    }
    void selectEntry(const std::string& name) { BOOST_TEST_REQUIRE(choice::select(findEntry(name), settings)); }
    /// Choice for the game on the landscape: as after a restart on a map of it
    void startGameOn(const unsigned landscape)
    {
        choice::leaveGame();
        choice::enterGame(landscape);
        choice::sync(settings);
    }
    bool isPackAtlasShown() const { return &texturePacks::getAtlas(ResourceId("tex5"), *original) != original.get(); }
    std::string getCurrent() const
    {
        const auto entries = choice::getEntries();
        return getName(entries[choice::getCurrent(entries, settings)]);
    }
    std::string getChoices() const
    {
        return settings.texturePacks[GREENLAND] + "|" + settings.texturePacks[WASTELAND] + "|"
               + settings.texturePacks[WINTER];
    }
};

/// The shown tab of a page (tab true) or the group of the landscapes in a tab: the group that is no option group
const ctrlGroup* findGroup(const Window& parent, const bool tab)
{
    const ctrlGroup* found = nullptr;
    for(const ctrlGroup* group : parent.getCtrls<ctrlGroup>())
    {
        if(!dynamic_cast<const ctrlOptionGroup*>(group) && (!tab || group->isVisible()))
            found = group;
    }
    return found;
}

/// Texts of the locked choices of the landscapes that are shown
std::vector<std::string> getLockedTexts(const ctrlGroup& landscapes)
{
    std::vector<std::string> texts;
    for(const ctrlTextDeepening* field : landscapes.getCtrls<ctrlTextDeepening>())
    {
        if(field->isVisible() && !field->getText().empty())
            texts.push_back(field->getText());
    }
    return texts;
}

/// Id of the page of the overview of the developer menu, which holds the lists: after the groups of the menu, the
/// colour balance and the pages of values
unsigned getOverviewPage()
{
    constexpr unsigned idPage = 10;
    return idPage
           + static_cast<unsigned>(graphicsMod::menu::getGroups().size() + 1
                                   + graphicsMod::menu::getValuePages().size());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(LandscapeChoice, LandscapeFixture)

BOOST_AUTO_TEST_CASE(EntriesAreOriginalThenPacksOfTheLandscapeThenHdPackages)
{
    // The folder with the description of an HD package is not listed, the one called like the original files neither,
    // the one without any file is damaged and stays, and the package with nothing but ground textures is no set
    const std::vector<std::string> onGreenland{"<original>", "damaged", "good", "greenAndWinter",
                                               "noFiles",    "zweite",  "a",    "b"};
    BOOST_TEST(getNames() == onGreenland, boost::test_tools::per_element());
    BOOST_TEST(getCurrent() == "a");

    startGameOn(WINTER);
    const std::vector<std::string> onWinter{"<original>", "greenAndWinter", "noFiles", "winterOnly", "a", "b"};
    BOOST_TEST(getNames() == onWinter, boost::test_tools::per_element());

    startGameOn(WASTELAND);
    const std::vector<std::string> onWasteland{"<original>", "noFiles", "a", "b"};
    BOOST_TEST(getNames() == onWasteland, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(HdSetsAllLandscapesPackOnlyItsOwnOriginalAll)
{
    selectEntry("good");
    BOOST_TEST(getChoices() == "good||");
    selectEntry("greenAndWinter");
    BOOST_TEST(getChoices() == "greenAndWinter||greenAndWinter");
    selectEntry("good");
    BOOST_TEST(getChoices() == "good||greenAndWinter");

    selectEntry("<original>");
    BOOST_TEST(getChoices() == "original|original|original");
    BOOST_TEST(settings.hdPackageId.empty());
    selectEntry("good");
    BOOST_TEST(getChoices() == "good|original|original");

    selectEntry("b");
    BOOST_TEST(getChoices() == "||");
    BOOST_TEST(settings.hdPackageId == "b");
    BOOST_TEST(hdAssets::getActivePackage()->id == "b");
}

BOOST_AUTO_TEST_CASE(EachLandscapeShowsItsChoiceAtTheStartOfAGame)
{
    selectEntry("a");
    selectEntry("good");
    choice::sync(settings);
    BOOST_TEST(texturePacks::getActive()->name == "good");
    BOOST_TEST(getCurrent() == "good");
    BOOST_TEST(!hdAssets::isShown());

    // With the texture packs on, a landscape without a choice shows the original files
    startGameOn(WINTER);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(getCurrent() == "<original>");
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(choice::isHeldBack(settings));

    startGameOn(GREENLAND);
    BOOST_TEST(texturePacks::getActive()->name == "good");
    BOOST_TEST(choice::isHeldBack(settings));
    BOOST_TEST(getChoices() == "good||");
}

BOOST_AUTO_TEST_CASE(PackForAnotherLandscapeLeavesTheGameWithoutAPack)
{
    selectEntry("a");
    BOOST_TEST_REQUIRE(choice::selectPack("winterOnly", settings));
    BOOST_TEST(getChoices() == "||winterOnly");
    BOOST_TEST(settings.isTexturePackOn);
    choice::sync(settings);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(getCurrent() == "<original>");
}

BOOST_AUTO_TEST_CASE(SwitchOffShowsTheHdPackageEverywhereAndKeepsTheChoices)
{
    selectEntry("good");
    BOOST_TEST_REQUIRE(choice::selectFor(WASTELAND, texturePacks::ORIGINAL_NAME, settings));
    choice::sync(settings);
    BOOST_TEST(isPackAtlasShown());

    choice::setTexturePackOn(false, settings);
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(!choice::isHeldBack(settings));
    BOOST_TEST(getChoices() == "good|original|");
    for(const unsigned landscape : {GREENLAND, WASTELAND, WINTER})
        BOOST_TEST(choice::getChoice(settings, landscape).empty());

    choice::setTexturePackOn(true, settings);
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(choice::getChoice(settings, GREENLAND) == "good");
    BOOST_TEST(choice::getChoice(settings, WASTELAND) == "original");
    BOOST_TEST(choice::getChoice(settings, WINTER) == "original");
}

// Settings from before the switch: off, the HD package everywhere; on, a saved pack is back and an empty choice (the
// HD package before) is the original files
BOOST_AUTO_TEST_CASE(SettingsWithoutTheSwitchAreOffAndOnBringsTheSavedPacksBack)
{
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    section.setValue("texture_pack_green", "");
    section.setValue("texture_pack_waste", "original");
    section.setValue("texture_pack_winter", "winterOnly");
    settings.load(&section);
    BOOST_TEST(!settings.isTexturePackOn);
    for(const unsigned landscape : {GREENLAND, WASTELAND, WINTER})
        BOOST_TEST(choice::getChoice(settings, landscape).empty());
    startGameOn(WINTER);
    BOOST_TEST(getCurrent() == "a");
    BOOST_TEST(hdAssets::isShown());

    choice::setTexturePackOn(true, settings);
    BOOST_TEST(choice::getChoice(settings, GREENLAND) == "original");
    BOOST_TEST(choice::getChoice(settings, WASTELAND) == "original");
    BOOST_TEST(choice::getChoice(settings, WINTER) == "winterOnly");
    choice::sync(settings);
    BOOST_TEST(getCurrent() == "winterOnly");

    libsiedler2::ArchivItem_Ini saved(GraphicsModSettings::SECTION_NAME);
    settings.save(saved);
    BOOST_TEST(saved.getValue("texture_pack_on") == "1");
    BOOST_TEST(saved.getValue("texture_pack_green").empty());
}

BOOST_AUTO_TEST_CASE(OriginalShowsNothingOfTheNewLookAndKeepsTheValues)
{
    selectEntry("a");
    BOOST_TEST_REQUIRE(hdAssets::selectGroundPackage("ground"));
    settings.hdGroundPackageId = "ground";
    selectEntry("<original>");
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(getCurrent() == "<original>");
    BOOST_TEST(choice::isHeldBack(settings));
    BOOST_TEST(!choice::isPackChosen(settings));
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!newLook::isOn());
    BOOST_TEST(settings.hdPackageId == "a");
    BOOST_TEST(settings.hdGroundPackageId == "ground");

    choice::useHdPackage(settings);
    choice::sync(settings);
    BOOST_TEST(getCurrent() == "a");
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(hdAssets::getGroundPackage());
}

BOOST_AUTO_TEST_CASE(PackHoldsTheHdGroundBackAndTheTerrainIsMadeAgainOnce)
{
    BOOST_TEST_REQUIRE(hdAssets::selectGroundPackage("ground"));
    BOOST_TEST(!choice::sync(settings));

    selectEntry("good");
    BOOST_TEST(getCurrent() == "good");
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
    // The choice of the ground stays for the time after the pack
    BOOST_TEST(hdAssets::getGroundPackage());

    selectEntry("zweite");
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(texturePacks::getActive()->name == "zweite");

    selectEntry("a");
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(hdAssets::getGroundPackage());
}

BOOST_DATA_TEST_CASE(SwitchesOfTheNewLookKeepTheirValuesWhileHeldBack, boost::unit_test::data::make({false, true}),
                     shownBefore)
{
    hdAssets::setShown(shownBefore);
    graphicsMod::worldLook::setShown(shownBefore);

    selectEntry("good");
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!graphicsMod::worldLook::isShown());

    choice::useHdPackage(settings);
    choice::sync(settings);
    BOOST_TEST(hdAssets::isShown() == shownBefore);
    graphicsMod::worldLook::setShown(false);
}

BOOST_AUTO_TEST_CASE(AllKeySwitchesBetweenPackAndOriginalWithoutTheNewLook)
{
    selectEntry("good");
    BOOST_TEST(choice::sync(settings));

    BOOST_TEST(!choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(!hdAssets::isShown());
    // The choice stays
    BOOST_TEST(getChoices() == "good||");
    BOOST_TEST(getCurrent() == "good");

    BOOST_TEST(choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(AllKeyTakesTheThemeOfTheInterfaceWithThePackToTheOriginal)
{
    const graphicsMod::reg::Entry* const themeEntry = graphicsMod::reg::find("ui_theme");
    if(!themeEntry)
        return; // Register without the theme
    // The theme chosen for the test only
    struct ThemeChosen
    {
        graphicsMod::reg::Key key;
        explicit ThemeChosen(graphicsMod::reg::Key themeKey) : key(themeKey)
        {
            graphicsMod::reg::set(key, 1);
            uiTheme::setShown(true);
        }
        ~ThemeChosen()
        {
            graphicsMod::reg::set(key, 0);
            uiTheme::setShown(true);
        }
    } const themeChosen(graphicsMod::reg::keyOf(*themeEntry));
    const KeyEvent allKey(KeyType::F5);

    selectEntry("good");
    choice::sync(settings);
    BOOST_TEST(uiTheme::isActive());
    graphicsMod::modKeys::onKey(allKey, settings);
    choice::sync(settings);
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(!uiTheme::isActive());
    graphicsMod::modKeys::onKey(allKey, settings);
    choice::sync(settings);
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(uiTheme::isActive());

    // The original files of the landscape: the key switches the interface alone
    selectEntry("<original>");
    choice::sync(settings);
    graphicsMod::modKeys::onKey(allKey, settings);
    BOOST_TEST(!uiTheme::isActive());
    BOOST_TEST(uiTheme::isEnabled());
    graphicsMod::modKeys::onKey(allKey, settings);
    BOOST_TEST(uiTheme::isActive());
}

BOOST_AUTO_TEST_CASE(MainSwitchOffShowsTheOriginalUntilTheKeyOrTheMenuSaysOtherwise)
{
    settings.set(graphicsMod::reg::Key::new_look, 0);
    settings.isTexturePackOn = true;
    settings.texturePacks[GREENLAND] = "good";
    choice::sync(settings);
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());

    choice::useHdPackage(settings);
    choice::sync(settings);
    selectEntry("good");
    choice::sync(settings);
    BOOST_TEST(isPackAtlasShown());
}

BOOST_AUTO_TEST_CASE(SavedPackIsShownAndHoldsTheNewLookBack)
{
    settings.isTexturePackOn = true;
    settings.texturePacks[GREENLAND] = "good";
    BOOST_TEST_REQUIRE(hdAssets::selectGroundPackage("ground"));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!hdAssets::isActive());
    BOOST_TEST(!newLook::isOn());
    BOOST_TEST(hdAssets::getGroundPackage());
}

BOOST_AUTO_TEST_CASE(LeavingTheGameEndsTheHoldUntilTheNextGame)
{
    settings.isTexturePackOn = true;
    settings.texturePacks[GREENLAND] = "good";
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
    choice::leaveGame();
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(!choice::getLandscape());
    choice::enterGame(GREENLAND);
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(DamagedPackKeepsTheChoiceAndIsReported)
{
    selectEntry("a");
    selectEntry("zweite");
    BOOST_TEST(!choice::select(findEntry("damaged"), settings));
    BOOST_TEST(choice::getFailedPack() == "damaged");
    BOOST_TEST(getChoices() == "zweite||");
    BOOST_TEST(getCurrent() == "zweite");

    BOOST_TEST(choice::select(findEntry("good"), settings));
    BOOST_TEST(choice::getFailedPack().empty());

    BOOST_TEST(!choice::select(findEntry("noFiles"), settings));
    BOOST_TEST(choice::getFailedPack() == "noFiles");
    BOOST_TEST(getChoices() == "good||");
}

BOOST_AUTO_TEST_CASE(SavedDamagedPackIsTriedOnceAndTheHdPackageApplies)
{
    settings.isTexturePackOn = true;
    settings.texturePacks[GREENLAND] = "damaged";
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(choice::getFailedPack() == "damaged");
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(getCurrent() == "a");
    BOOST_TEST(hdAssets::isShown());
    logAcc.clearLog();
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(logAcc.getLog(false).empty());
    BOOST_TEST(getChoices() == "damaged||");
}

BOOST_AUTO_TEST_CASE(ChosenPackThatIsGoneOrHasNoFilesForTheLandscapeLeavesTheHdPackageAndStaysSaved)
{
    for(const std::string name : {"gone", "hdpack", "winterOnly"})
    {
        BOOST_TEST_CONTEXT(name)
        {
            settings.isTexturePackOn = true;
            settings.texturePacks[GREENLAND] = name;
            BOOST_TEST(!choice::sync(settings));
            BOOST_TEST(choice::getFailedPack().empty());
            BOOST_TEST(!texturePacks::getActive());
            BOOST_TEST(getCurrent() == "a");
            BOOST_TEST(hdAssets::isShown());
            BOOST_TEST(settings.texturePacks[GREENLAND] == name);
        }
    }
}

BOOST_AUTO_TEST_CASE(FolderDeletedBetweenGamesLeavesTheHdPackage)
{
    selectEntry("good");
    choice::sync(settings);
    BOOST_TEST_REQUIRE(texturePacks::getActive());
    bfs::remove_all(dir / "user/textures/good");
    startGameOn(GREENLAND);
    BOOST_TEST(!texturePacks::getActive());
    BOOST_TEST(choice::getFailedPack().empty());
    BOOST_TEST(getCurrent() == "a");
    BOOST_TEST(settings.texturePacks[GREENLAND] == "good");
}

BOOST_AUTO_TEST_CASE(HdPackageChosenWhilePackIsShownBindsToTheOriginalGraphics)
{
    constexpr unsigned mapIndex = 20;
    LOADER.loadDummyMapFiles();
    const glArchivItem_Bitmap* const originalBmp = LOADER.getMapImage(mapIndex);
    BOOST_TEST_REQUIRE(originalBmp);

    const bfs::path packDir = dir / "user/textures/objects";
    bfs::create_directories(packDir);
    libsiedler2::Archiv packArchive;
    packArchive.alloc(mapIndex + 1);
    auto packBmp = std::make_unique<glArchivItem_Bitmap_Raw>();
    libsiedler2::PixelBufferBGRA buffer(originalBmp->getWidth() + 1, originalBmp->getHeight());
    BOOST_TEST_REQUIRE(packBmp->create(buffer) == 0);
    packArchive.set(mapIndex, std::move(packBmp));
    BOOST_TEST_REQUIRE(libsiedler2::write(packDir / "MAP_0_Z.LST", packArchive, LOADER.getPaletteN("pal5")) == 0);
    choice::findPacks();

    // Two packages with one layer for the graphic of the original files
    const std::string entry = "{\"archiv\": \"map_0_z\", \"index\": " + std::to_string(mapIndex)
                              + ", \"faktor\": 2, \"nx\": " + std::to_string(originalBmp->getNx())
                              + ", \"ny\": " + std::to_string(originalBmp->getNy()) + ", \"groesse\": ["
                              + std::to_string(originalBmp->getWidth()) + ", "
                              + std::to_string(originalBmp->getHeight()) + "], \"ebenen\": {\"bild\": \"img.png\"}}";
    const bfs::path hdDir = dir / "hdObjects";
    for(const std::string id : {"first", "second"})
    {
        bfs::create_directories(hdDir / id);
        writeFile(hdDir / id / "img.png", "");
        writeFile(hdDir / id / "hd.json", "{\"version\": 1, \"id\": \"" + id + "\", \"eintraege\": [" + entry + "]}");
    }
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(hdDir.string(), "first"));
    hdAssets::setShown(true);
    BOOST_TEST_REQUIRE(hdAssets::getNumResolved() == 1u);

    selectEntry("objects");
    choice::sync(settings);
    const glArchivItem_Bitmap* const shownBmp = LOADER.getMapImage(mapIndex);
    BOOST_TEST(shownBmp != originalBmp);

    BOOST_TEST_REQUIRE(choice::selectHdPackage("second"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "second");
    // The layer found its graphic, the pack is shown as before, and the main switch waits for the way back
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    BOOST_TEST(LOADER.getMapImage(mapIndex) == shownBmp);
    BOOST_TEST(!hdAssets::isShown());

    choice::useHdPackage(settings);
    choice::sync(settings);
    BOOST_TEST(LOADER.getMapImage(mapIndex) == originalBmp);
    BOOST_TEST(hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(MenuListsTheSetsAndSavesTheChoice)
{
    GraphicsModSettings& saved = SETTINGS.getGraphicsMod();
    const GraphicsModSettings before = saved;
    saved = GraphicsModSettings();
    {
        iwGraphicsMod window;
        // (the lists lie on the page of the overview)
        const auto lists = window.getCtrl<ctrlGroup>(getOverviewPage())->getCtrls<ctrlComboBox>();
        BOOST_TEST_REQUIRE(lists.size() == 2u);
        const ctrlComboBox& sets = *lists[0];
        const ctrlComboBox& grounds = *lists[1];
        const std::vector<std::string> labels{"Original", "damaged", "good",       "greenAndWinter",
                                              "noFiles",  "zweite",  "(HD) Set A", "(HD) Set B (experimental)"};
        BOOST_TEST_REQUIRE(sets.getNumItems() == labels.size());
        for(unsigned i = 0; i < labels.size(); i++)
            BOOST_TEST(sets.getText(i) == labels[i]);
        BOOST_TEST(sets.getSelection().value_or(99u) == 6u);
        // Only the original and the packages with ground textures
        BOOST_TEST_REQUIRE(grounds.getNumItems() == 2u);
        BOOST_TEST(grounds.getText(0) == "Original");
        BOOST_TEST(grounds.getText(1) == "ground");
        BOOST_TEST(grounds.isVisible());

        const auto hasHint = [&window]() {
            const auto texts = window.getCtrls<ctrlText>();
            return std::any_of(texts.begin(), texts.end(), [](const ctrlText* text) {
                return text->getText() == "Texture pack damaged is damaged";
            });
        };
        BOOST_TEST(!hasHint());
        window.msgGroupComboSelectItem(getOverviewPage(), sets.getID(), 1);
        BOOST_TEST(hasHint());
        BOOST_TEST(saved.texturePacks[GREENLAND].empty());
        BOOST_TEST(sets.getSelection().value_or(99u) == 6u);

        window.msgGroupComboSelectItem(getOverviewPage(), sets.getID(), 2);
        BOOST_TEST(!hasHint());
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(sets.getSelection().value_or(99u) == 2u);
        // The set has no use for ground textures: the list is greyed out
        BOOST_TEST(!grounds.isVisible());

        window.msgGroupComboSelectItem(getOverviewPage(), sets.getID(), 0);
        BOOST_TEST(saved.texturePacks[WINTER] == "original");
        BOOST_TEST(sets.getSelection().value_or(99u) == 0u);
        BOOST_TEST(!grounds.isVisible());

        window.msgGroupComboSelectItem(getOverviewPage(), sets.getID(), 7);
        BOOST_TEST(saved.hdPackageId == "b");
        BOOST_TEST(saved.texturePacks[GREENLAND].empty());
        BOOST_TEST(sets.getSelection().value_or(99u) == 7u);
        BOOST_TEST(grounds.isVisible());
    }
    saved = before;
}

BOOST_AUTO_TEST_CASE(MenusWithoutASetKeepTheSavedChoice)
{
    hdAssets::unload();
    BOOST_TEST_REQUIRE(!hdAssets::loadPackages((dir / "missing").string(), "b", "ground"));
    GraphicsModSettings& saved = SETTINGS.getGraphicsMod();
    const GraphicsModSettings before = saved;
    saved = GraphicsModSettings();
    saved.hdPackage = "missing";
    saved.hdPackageId = "b";
    saved.hdGroundPackageId = "ground";
    {
        // The only set is the original one, shown as chosen
        dskModSettings page;
        const ctrlGroup* tab = findGroup(page, true);
        BOOST_TEST_REQUIRE(tab);
        const ctrlComboBox& sets = *tab->getCtrls<ctrlComboBox>().front();
        BOOST_TEST_REQUIRE(sets.getNumItems() == 1u);
        BOOST_TEST(sets.getText(0) == "Original");
        BOOST_TEST(sets.getSelection().value_or(99u) == 0u);
        static_cast<Window&>(page).msgPaintBefore();
        static_cast<Window&>(page).draw();
    }
    {
        iwGraphicsMod window;
        const auto lists = window.getCtrl<ctrlGroup>(getOverviewPage())->getCtrls<ctrlComboBox>();
        BOOST_TEST_REQUIRE(lists.size() == 2u);
        BOOST_TEST(lists[0]->getSelection().value_or(99u) == 0u);
        BOOST_TEST(lists[1]->getNumItems() == 1u);
        static_cast<Window&>(window).draw();
    }
    BOOST_TEST(saved.hdPackage == "missing");
    BOOST_TEST(saved.hdPackageId == "b");
    BOOST_TEST(saved.hdGroundPackageId == "ground");
    BOOST_TEST(saved.get(graphicsMod::reg::Key::new_look) == 1);
    saved = before;
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(MenuListHidesThePacksWithoutTheLandscapeOfTheGame)
{
    startGameOn(WINTER);
    iwGraphicsMod window;
    const ctrlComboBox& sets = *window.getCtrl<ctrlGroup>(getOverviewPage())->getCtrls<ctrlComboBox>()[0];
    const std::vector<std::string> labels{"Original",   "greenAndWinter", "noFiles",
                                          "winterOnly", "(HD) Set A",     "(HD) Set B (experimental)"};
    BOOST_TEST_REQUIRE(sets.getNumItems() == labels.size());
    for(unsigned i = 0; i < labels.size(); i++)
        BOOST_TEST(sets.getText(i) == labels[i]);
}

BOOST_AUTO_TEST_CASE(SettingsPageChoosesTheSetOfEachLandscape)
{
    GraphicsModSettings& saved = SETTINGS.getGraphicsMod();
    const GraphicsModSettings before = saved;
    saved = GraphicsModSettings();
    {
        dskModSettings page;
        Window& base = page;
        const ctrlGroup* tab = findGroup(base, true);
        BOOST_TEST_REQUIRE(tab);
        // The graphics set in the tab, the landscapes in their own group
        const ctrlGroup* landscapes = findGroup(*tab, false);
        BOOST_TEST_REQUIRE(landscapes);
        auto lists = tab->getCtrls<ctrlComboBox>();
        for(const ctrlComboBox* list : landscapes->getCtrls<ctrlComboBox>())
            lists.push_back(list);
        BOOST_TEST_REQUIRE(lists.size() == 4u);
        const auto getLabels = [](const ctrlComboBox& list) {
            std::vector<std::string> labels;
            for(unsigned i = 0; i < list.getNumItems(); i++)
                labels.push_back(list.getText(i));
            return labels;
        };
        // The HD packages and the original, then each landscape with the original files and the packs that have files
        // for it; no choice of the ground textures for the players
        BOOST_TEST(getLabels(*lists[0]) == (std::vector<std::string>{"Set A", "Set B (experimental)", "Original"}),
                   boost::test_tools::per_element());
        BOOST_TEST(getLabels(*lists[1])
                     == (std::vector<std::string>{"Original", "damaged", "good", "greenAndWinter", "zweite"}),
                   boost::test_tools::per_element());
        BOOST_TEST(getLabels(*lists[2]) == (std::vector<std::string>{"Original"}), boost::test_tools::per_element());
        BOOST_TEST(getLabels(*lists[3]) == (std::vector<std::string>{"Original", "greenAndWinter", "winterOnly"}),
                   boost::test_tools::per_element());

        // Off: the choices of the landscapes are locked as the new look
        const auto switches = landscapes->getCtrls<ctrlOptionGroup>();
        BOOST_TEST_REQUIRE(switches.size() == 1u);
        const auto onOff = switches.begin();
        BOOST_TEST((*onOff)->getCtrl<ctrlTextButton>(1)->getText() == "On");
        BOOST_TEST((*onOff)->getSelection() == 0u);
        for(unsigned i = 1; i < lists.size(); i++)
            BOOST_TEST(!lists[i]->isVisible());
        BOOST_TEST(getLockedTexts(*landscapes) == (std::vector<std::string>(3, "Rise from the Roots")),
                   boost::test_tools::per_element());
        base.msgGroupOptionGroupChange(tab->getID(), (*onOff)->getID(), 1);
        BOOST_TEST(saved.isTexturePackOn);
        for(unsigned i = 1; i < lists.size(); i++)
        {
            BOOST_TEST(lists[i]->isVisible());
            BOOST_TEST(lists[i]->getSelection().value_or(99u) == 0u);
        }

        // A pack only for its landscape, the others stay
        base.msgGroupComboSelectItem(tab->getID(), lists[3]->getID(), 1);
        BOOST_TEST(saved.texturePacks[WINTER] == "greenAndWinter");
        BOOST_TEST(saved.texturePacks[GREENLAND].empty());
        base.msgGroupComboSelectItem(tab->getID(), lists[1]->getID(), 2);
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(lists[1]->getSelection().value_or(99u) == 2u);
        // A damaged pack keeps the choice and is reported
        base.msgGroupComboSelectItem(tab->getID(), lists[1]->getID(), 1);
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(choice::getFailedPack() == "damaged");
        base.msgGroupComboSelectItem(tab->getID(), lists[2]->getID(), 0);
        BOOST_TEST(saved.texturePacks[WASTELAND] == "original");
        BOOST_TEST(choice::getFailedPack().empty());

        // Off again keeps the choices, the HD package leaves them too
        base.msgGroupOptionGroupChange(tab->getID(), (*onOff)->getID(), 0);
        BOOST_TEST(!saved.isTexturePackOn);
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(!lists[1]->isVisible());
        base.msgGroupComboSelectItem(tab->getID(), lists[0]->getID(), 1);
        BOOST_TEST(saved.hdPackageId == "b");
        // The set is loaded when the page is left, the list shows it at once
        BOOST_TEST(hdAssets::getActivePackage()->id == "a");
        BOOST_TEST(lists[0]->getSelection().value_or(99u) == 1u);
        BOOST_TEST(saved.texturePacks[WASTELAND] == "original");
        BOOST_TEST(saved.texturePacks[WINTER] == "greenAndWinter");
        base.msgGroupOptionGroupChange(tab->getID(), (*onOff)->getID(), 1);
        base.msgPaintBefore();
        BOOST_TEST(lists[0]->getSelection().value_or(99u) == 1u);
        BOOST_TEST(lists[1]->getSelection().value_or(99u) == 2u);
        BOOST_TEST(lists[2]->getSelection().value_or(99u) == 0u);
        BOOST_TEST(lists[3]->getSelection().value_or(99u) == 1u);
        for(const ctrlTextButton* button : base.getCtrls<ctrlTextButton>())
        {
            if(button->getText() == "Back")
                base.msgButtonClick(button->getID());
        }
        BOOST_TEST(hdAssets::getActivePackage()->id == "b");
    }
    saved = before;
}

BOOST_AUTO_TEST_CASE(SettingsPageNewLookAndTexturePacksExcludeEachOther)
{
    GraphicsModSettings& saved = SETTINGS.getGraphicsMod();
    const GraphicsModSettings before = saved;
    const bool wasThemeShown = uiTheme::isShown();
    saved = GraphicsModSettings();
    saved.set(graphicsMod::reg::Key::new_look, 1);
    saved.texturePacks[GREENLAND] = "good";
    // The ground follows the new look: no choice of it on the page, not even for development
    saved.devMenu = true;
    {
        dskModSettings page;
        Window& base = page;
        const ctrlGroup* tab = findGroup(base, true);
        BOOST_TEST_REQUIRE(tab);
        const ctrlGroup* landscapes = findGroup(*tab, false);
        BOOST_TEST_REQUIRE(landscapes);
        const auto rows = tab->getCtrls<ctrlOptionGroup>();
        BOOST_TEST_REQUIRE(rows.size() == graphicsMod::playerOptions::NUM_OPTIONS);
        const ctrlOptionGroup& newLook = *rows.front();
        const ctrlOptionGroup& packsOn = *landscapes->getCtrls<ctrlOptionGroup>().front();
        BOOST_TEST(landscapes->getCtrls<ctrlComboBox>().size() == 3u);
        const auto click = [&](const ctrlGroup& group, const ctrlOptionGroup& buttons, unsigned selection) {
            base.msgGroupOptionGroupChange(group.getID(), buttons.getID(), selection);
            base.msgPaintBefore();
        };
        const auto getNewLook = [&saved]() { return saved.get(graphicsMod::reg::Key::new_look); };

        // The packs on: the new look shows off, the main switch stays on (theme, the pack at the start of a game)
        click(*tab, packsOn, 1);
        BOOST_TEST(saved.isTexturePackOn);
        BOOST_TEST(getNewLook() == 1);
        BOOST_TEST(newLook.getSelection() == 0u);
        BOOST_TEST(getLockedTexts(*landscapes).empty());
        // The new look on: the packs go off, the landscapes are locked as the new look and keep their choices
        click(*tab, newLook, 1);
        BOOST_TEST(!saved.isTexturePackOn);
        BOOST_TEST(getNewLook() == 1);
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(getLockedTexts(*landscapes) == (std::vector<std::string>(3, "Rise from the Roots")),
                   boost::test_tools::per_element());
        // The new look off while the packs are on: both off, the original everywhere
        click(*tab, packsOn, 1);
        click(*tab, newLook, 0);
        BOOST_TEST(!saved.isTexturePackOn);
        BOOST_TEST(getNewLook() == 0);
        BOOST_TEST(saved.texturePacks[GREENLAND] == "good");
        BOOST_TEST(getLockedTexts(*landscapes) == (std::vector<std::string>(3, "Original")),
                   boost::test_tools::per_element());
        // The packs on again turn the main switch on
        click(*tab, packsOn, 1);
        BOOST_TEST(saved.isTexturePackOn);
        BOOST_TEST(getNewLook() == 1);
        BOOST_TEST(newLook.getSelection() == 0u);
        click(*tab, packsOn, 0);

        // The asset set "Original", the last one, is the new look off; the set stays for switching on again
        const ctrlComboBox& sets = *tab->getCtrls<ctrlComboBox>().front();
        const std::string setBefore = saved.hdPackageId;
        base.msgGroupComboSelectItem(tab->getID(), sets.getID(), sets.getNumItems() - 1);
        BOOST_TEST(getNewLook() == 0);
        BOOST_TEST(newLook.getSelection() == 0u);
        BOOST_TEST(saved.hdPackageId == setBefore);
        BOOST_TEST(sets.getSelection().value_or(99u) == sets.getNumItems() - 1);
        // A set turns it on again
        base.msgGroupComboSelectItem(tab->getID(), sets.getID(), 0);
        BOOST_TEST(getNewLook() == 1);
        BOOST_TEST(newLook.getSelection() == 1u);
        BOOST_TEST(sets.getSelection().value_or(99u) == 0u);
    }
    saved = before;
    uiTheme::setShown(wasThemeShown);
}

BOOST_AUTO_TEST_SUITE_END()
