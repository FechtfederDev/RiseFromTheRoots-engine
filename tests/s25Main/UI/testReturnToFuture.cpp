// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTextDeepening.h"
#include "desktops/dskAssetViewer.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskReturnToFuture.h"
#include "driver/KeyEvent.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include "graphicsMod/assetViewer/SetPreview.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameTypes/BuildingType.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GameConsts.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <mygettext/mygettext.h>
#include <string>
#include <utility>
#include <vector>

namespace av = graphicsMod::assetViewer;
namespace bfs = boost::filesystem;
namespace reg = graphicsMod::reg;

namespace {
/// Buildings of two peoples, the mill an animation of two images
constexpr const char* CATALOG = R"({"version": 1,
    "kategorien": [{"id": "gebaeude", "titel": "Buildings"}, {"id": "ware", "titel": "Wares"}],
    "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
    "gruppen": [
      {"id": "gebaeude/Romans/sommer/Mill", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 250], [0, 255]]},
      {"id": "gebaeude/Africans/sommer/Well", "kategorie": "gebaeude", "volk": "Africans", "bilder": [[0, 300]]},
      {"id": "ware/gruen/Beer", "kategorie": "ware", "volk": "", "bilder": [[0, 7]]}]})";

/// A texture pack with the first image of the mill and the well, the crafted package with the second image of the mill
/// (of another building in the archive: a building with a crafted image takes none of the package)
struct ViewerFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    bool isLoaded = false;

    ViewerFixture()
    {
        boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << CATALOG;
        addPackage("pack", R"("id": "oshd", "titel": "Open Source HD")", {250, 300});
        addPackage("crafted", R"("id": "eigenbau", "titel": "Crafted", "ebene": "eigenbau")", {255});
        isLoaded = hdAssets::loadPackages(dir.get().string(), "oshd");
        logAcc.clearLog();
    }
    ~ViewerFixture() { hdAssets::unload(); }

    void addPackage(const std::string& folder, const std::string& head, const std::vector<unsigned>& indices)
    {
        const bfs::path packageDir = dir / folder;
        bfs::create_directories(packageDir);
        boost::nowide::ofstream((packageDir / "hd.json").string())
          << R"({"version": 1, "name": "test", )" << head << R"(, "eintraege": []})";
        writeImages(packageDir, indices);
    }

    /// Give the crafted package these images, their model named "Crafted <index>"
    void setCraftedImages(const std::vector<unsigned>& indices) { writeImages(dir / "crafted", indices, "Crafted"); }

    /// A set only for viewing: its list of graphics without a description of a package
    void addViewingSet(const std::string& folder, const std::vector<unsigned>& indices)
    {
        bfs::create_directories(dir / folder);
        writeImages(dir / folder, indices);
    }

    void writeImages(const bfs::path& packageDir, const std::vector<unsigned>& indices,
                     const std::string& model = "Model")
    {
        std::string entries;
        for(const unsigned index : indices)
        {
            entries += (entries.empty() ? "" : ", ") + std::string(R"({"datei": "<RTTR_GAME>/DATA/MBOB/AFR_Z.LST", )")
                       + R"("index": )" + std::to_string(index) + R"(, "bild": "missing.png", "modell": ")" + model
                       + " " + std::to_string(index) + R"(", "seed": 7})";
        }
        boost::nowide::ofstream((packageDir / av::PACKAGE_FILE).string())
          << R"({"version": 1, "id": "x", "eintraege": [)" << entries << "]}";
    }
};

std::vector<std::string> getColumn(const ctrlTable& table, unsigned column)
{
    std::vector<std::string> texts;
    for(unsigned row = 0; row < table.getNumRows(); ++row)
        texts.push_back(table.getItemText(row, column));
    return texts;
}

/// The button with this text, nullptr if the desktop has none
ctrlTextButton* findButton(Window& desktop, const std::string& text)
{
    for(ctrlTextButton* button : desktop.getCtrls<ctrlTextButton>())
    {
        if(button->getText() == text)
            return button;
    }
    return nullptr;
}

/// The texts of the controls of this type
template<class T>
std::vector<std::string> getTexts(Window& desktop)
{
    std::vector<std::string> texts;
    for(const T* ctrl : desktop.getCtrls<T>())
        texts.push_back(ctrl->getText());
    return texts;
}

bool hasText(const std::vector<std::string>& texts, const std::string& text)
{
    return std::find(texts.begin(), texts.end(), text) != texts.end();
}

/// The text control with this text, nullptr if there is none
const ctrlText* findText(Window& desktop, const std::string& text)
{
    for(const ctrlText* ctrl : desktop.getCtrls<ctrlText>())
    {
        if(ctrl->getText() == text)
            return ctrl;
    }
    return nullptr;
}

/// The information of the asset viewer below the pictures, after what is known of the set
const ctrlMultiline& getInfo(Window& desktop)
{
    const auto multilines = desktop.getCtrls<ctrlMultiline>();
    BOOST_TEST_REQUIRE(multilines.size() == 2u);
    return *multilines.back();
}

/// What the asset viewer knows of the set
std::string getSetInfo(Window& desktop)
{
    const ctrlMultiline& setInfo = *desktop.getCtrls<ctrlMultiline>().front();
    return setInfo.getNumLines() == 0u ? "" : setInfo.getLine(0);
}

/// Click the button with this text on the desktop
void click(Window& desktop, const std::string& text)
{
    const ctrlTextButton* button = findButton(desktop, text);
    BOOST_TEST_REQUIRE(button);
    desktop.msgButtonClick(button->getID());
}

/// Show the desktop as the current one and return it
template<class T>
T& showDesktop(std::unique_ptr<T> desktop)
{
    T& shown = *desktop;
    WINDOWMANAGER.switchTo(std::move(desktop));
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == &shown);
    return shown;
}

/// Click the button with this text on the current desktop and return the desktop shown then
Desktop& clickButton(const std::string& text)
{
    Desktop* desktop = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(desktop);
    const ctrlTextButton* button = findButton(*desktop, text);
    BOOST_TEST_REQUIRE(button);
    static_cast<Window*>(desktop)->msgButtonClick(button->getID());
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop());
    return *WINDOWMANAGER.getCurrentDesktop();
}

/// The choice of the package and the position of the package with the given title in it
std::pair<ctrlComboBox*, unsigned> findPackage(Window& desktop, const std::string& title)
{
    for(ctrlComboBox* cb : desktop.getCtrls<ctrlComboBox>())
    {
        for(unsigned i = 0; i < cb->getNumItems(); ++i)
        {
            if(cb->getText(i) == title)
                return {cb, i};
        }
    }
    BOOST_FAIL("no choice of the package " + title);
    throw;
}

/// Choose the item with this text in its combo box as the user does
void chooseItem(Window& desktop, const std::string& text)
{
    const auto [comboBox, item] = findPackage(desktop, text);
    comboBox->setSelection(item);
    desktop.msgComboSelectItem(comboBox->getID(), item);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ReturnToFutureSuite, ViewerFixture)

BOOST_AUTO_TEST_CASE(OfferedOnlyWithTheTheme)
{
    const reg::Entry* theme = reg::find("ui_theme");
    BOOST_TEST_REQUIRE(theme);
    graphicsMod::uiTheme::setShown(true);
    reg::set(reg::keyOf(*theme), 0);
    BOOST_TEST(!dskAssetViewer::isOffered());
    BOOST_TEST(!dskReturnToFuture::isOffered());
    reg::set(reg::keyOf(*theme), 1);
    BOOST_TEST(dskAssetViewer::isOffered());
    BOOST_TEST(dskReturnToFuture::isOffered());
    graphicsMod::uiTheme::setShown(false);
    BOOST_TEST(!dskAssetViewer::isOffered());
    BOOST_TEST(!dskReturnToFuture::isOffered());
    graphicsMod::uiTheme::setShown(true);
    reg::set(reg::keyOf(*theme), theme->defaultValue);
}

BOOST_AUTO_TEST_CASE(MainMenuOffersTheWorkshopOnlyWithTheTheme)
{
    const reg::Entry* theme = reg::find("ui_theme");
    BOOST_TEST_REQUIRE(theme);
    graphicsMod::uiTheme::setShown(true);
    reg::set(reg::keyOf(*theme), 0);
    const std::vector<std::string> buttons{"Options", "Intro", "Readme", "Credits", "Quit program"};
    std::vector<int> originalTops;
    {
        dskMainMenu original;
        BOOST_TEST(!findButton(original, "Return to the Future"));
        for(const std::string& text : buttons)
        {
            BOOST_TEST_REQUIRE(findButton(original, text));
            originalTops.push_back(findButton(original, text)->getPos().y);
        }
    }

    reg::set(reg::keyOf(*theme), 1);
    auto themedMenu = std::make_unique<dskMainMenu>();
    // The pages are drawn in the original look, the test has no files of the theme
    reg::set(reg::keyOf(*theme), 0);
    auto& menu = showDesktop(std::move(themedMenu));
    const ctrlTextButton* workshopButton = findButton(menu, "Return to the Future");
    BOOST_TEST_REQUIRE(workshopButton);
    // Right below the options, the buttons after it one row further down in the same order
    BOOST_TEST(workshopButton->getPos().x == findButton(menu, "Options")->getPos().x);
    BOOST_TEST(findButton(menu, "Options")->getPos().y == originalTops[0]);
    BOOST_TEST(workshopButton->getPos().y == originalTops[1]);
    const int rowHeight = originalTops[2] - originalTops[1];
    for(unsigned i = 1; i < buttons.size(); ++i)
        BOOST_TEST(findButton(menu, buttons[i])->getPos().y == originalTops[i] + rowHeight);

    BOOST_TEST(dynamic_cast<dskReturnToFuture*>(&clickButton("Return to the Future")));
    BOOST_TEST(dynamic_cast<dskMainMenu*>(&clickButton("Back")));
    reg::set(reg::keyOf(*theme), theme->defaultValue);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(MenuOpensTheViewerAndBackReturns)
{
    const reg::Entry* theme = reg::find("ui_theme");
    BOOST_TEST_REQUIRE(theme);
    graphicsMod::uiTheme::setShown(true);
    reg::set(reg::keyOf(*theme), 1);
    auto themedMenu = std::make_unique<dskReturnToFuture>();
    // The pages are drawn in the original look, the test has no files of the theme
    reg::set(reg::keyOf(*theme), 0);
    showDesktop(std::move(themedMenu));
    BOOST_TEST_REQUIRE(findButton(*WINDOWMANAGER.getCurrentDesktop(), "Asset viewer"));
    BOOST_TEST(findButton(*WINDOWMANAGER.getCurrentDesktop(), "Asset viewer")->getEnabled());

    BOOST_TEST(dynamic_cast<dskAssetViewer*>(&clickButton("Asset viewer")));
    BOOST_TEST(dynamic_cast<dskReturnToFuture*>(&clickButton("Back")));
    BOOST_TEST(dynamic_cast<dskMainMenu*>(&clickButton("Back")));
    reg::set(reg::keyOf(*theme), theme->defaultValue);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(MenuDisablesAPageThatIsNotOffered)
{
    const reg::Entry* theme = reg::find("ui_theme");
    BOOST_TEST_REQUIRE(theme);
    reg::set(reg::keyOf(*theme), 0);
    dskReturnToFuture menu;
    BOOST_TEST_REQUIRE(findButton(menu, "Asset viewer"));
    BOOST_TEST(!findButton(menu, "Asset viewer")->getEnabled());
    reg::set(reg::keyOf(*theme), theme->defaultValue);
}

BOOST_AUTO_TEST_CASE(ListMarksWhatTheChosenPackageHas)
{
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    const auto tables = desktop.getCtrls<ctrlTable>();
    BOOST_TEST_REQUIRE(tables.size() == 1u);
    const ctrlTable& table = *tables.front();
    // First category, all peoples: the mill has one converted and one crafted image
    BOOST_TEST((getColumn(table, 1) == std::vector<std::string>{"Romans/sommer/Mill", "Africans/sommer/Well"}));
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"partly", "converted"}));

    // The first image of the selected mill with what is known of it
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 4u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill, AFR_Z.LST 250");
    BOOST_TEST(info.getLine(1) == "Status: converted");
    BOOST_TEST(info.getLine(2) == "Model: Model 250");
    BOOST_TEST(info.getLine(3) == "Seed: 7");

    // The crafted package alone
    const auto [packages, crafted] = findPackage(desktop, "Crafted");
    BOOST_TEST_REQUIRE(packages->getNumItems() == 2u);
    static_cast<Window&>(desktop).msgComboSelectItem(packages->getID(), crafted);
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"partly", "missing"}));
    BOOST_TEST(info.getLine(1) == "Status: missing");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(EachSetShowsOnlyItsOwnGraphics)
{
    addViewingSet("sets/probe", {300});
    boost::nowide::ofstream((dir / av::SETS_FILE).string()) << R"({"version": 1, "sets": [
        {"id": "probe", "titel": "Model X", "ordner": "sets/probe", "modell": "Model X 1.0", "lizenz": "Apache-2.0",
         "leistung": "16 GB VRAM", "status": "sample"},
        {"id": "oshd", "titel": "RealVisXL", "modell": "RealVisXL V5.0"}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    // The listed sets in their order, then the package the list does not name; the package of the game is marked
    const auto [sets, probe] = findPackage(desktop, "Model X");
    BOOST_TEST_REQUIRE(sets->getNumItems() == 3u);
    BOOST_TEST(probe == 0u);
    BOOST_TEST(sets->getText(1) == "RealVisXL (in the game)");
    BOOST_TEST(sets->getText(2) == "Crafted");
    BOOST_TEST((sets->getSelection() == 1u));
    BOOST_TEST(getSetInfo(desktop) == "Model: RealVisXL V5.0");

    // The set for viewing has the well but not the mill; the crafted graphics do not stand in for it
    static_cast<Window&>(desktop).msgComboSelectItem(sets->getID(), probe);
    const std::string details = "Model: Model X 1.0 | License: Apache-2.0 | Needs: 16 GB VRAM | State: sample";
    BOOST_TEST(getSetInfo(desktop) == details + " | only for viewing");
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"missing", "converted"}));
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(1) == "Status: missing");
    BOOST_TEST(hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));

    table.setSelection(1u);
    BOOST_TEST(info.getLine(1) == "Status: converted");
    BOOST_TEST(info.getLine(2) == "Model: Model 300");
    BOOST_TEST(!hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(BuildingOpensItsPartsBelowIt)
{
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "gebaeude", "titel": "Buildings"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "gebaeude/Romans/sommer/Mill/fertig", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 250]]},
          {"id": "gebaeude/Romans/sommer/Mill/rohbau", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 255]]},
          {"id": "gebaeude/Romans/sommer/Mill/tuer", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 252]]},
          {"id": "gebaeude/Africans/sommer/Well/fertig", "kategorie": "gebaeude", "volk": "Africans",
           "bilder": [[0, 300]]},
          {"id": "gebaeude/Africans/sommer/Well/rohbau", "kategorie": "gebaeude", "volk": "Africans",
           "bilder": [[0, 301]]},
          {"id": "gebaeude/gruen/Truppenfahne", "kategorie": "gebaeude", "volk": "", "bilder": [[0, 400]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const ctrlMultiline& info = getInfo(desktop);
    const auto clickRow = [&desktop, &table](const unsigned row) {
        table.setSelection(row);
        static_cast<Window&>(desktop).msgTableLeftButton(table.getID(), table.getSelection());
    };
    using Texts = std::vector<std::string>;
    const std::string mill = "Romans - Mill";
    const std::string well = "Africans - Well";
    const std::string flag = "gruen/Truppenfahne";

    // Each building once, with the status of the finished one
    BOOST_TEST((getColumn(table, 0) == Texts{"+", "+", ""}));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, well, flag}));
    BOOST_TEST((getColumn(table, 2) == Texts{"converted", "converted", "missing"}));

    // A click on the building opens its parts below it, a part shows its image
    clickRow(0);
    BOOST_TEST((getColumn(table, 0) == Texts{"-", "", "", "+", ""}));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, "   Under construction", "   Door", well, flag}));
    BOOST_TEST((getColumn(table, 2) == Texts{"converted", "missing - RttF", "missing", "converted", "missing"}));
    clickRow(1);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill/rohbau, AFR_Z.LST 255");
    BOOST_TEST(info.getLine(1) == "Status: missing - RttF");
    BOOST_TEST(table.getNumRows() == 5u);

    // Choosing the building leaves it open, a click on it again closes it
    clickRow(0);
    BOOST_TEST(table.getNumRows() == 5u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill/fertig, AFR_Z.LST 250");
    clickRow(0);
    BOOST_TEST((getColumn(table, 1) == Texts{mill, well, flag}));
    BOOST_TEST((table.getSelection() == 0u));

    // Opening another building closes the first one
    clickRow(0);
    clickRow(3);
    BOOST_TEST((getColumn(table, 0) == Texts{"+", "-", "", ""}));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, well, "   Under construction", flag}));
    BOOST_TEST((table.getSelection() == 1u));
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Africans/sommer/Well/fertig, AFR_Z.LST 300");

    // Sorted, the parts still follow their building and the shown one stays chosen
    table.sortRows(1, TableSortDir::Ascending);
    table.setSelection(table.getSelection());
    BOOST_TEST((getColumn(table, 1) == Texts{well, "   Under construction", flag, mill}));
    BOOST_TEST((table.getSelection() == 0u));
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Africans/sommer/Well/fertig, AFR_Z.LST 300");
    BOOST_TEST(table.getSortColumn() == 1);

    // Another set keeps the chosen part and its building open
    clickRow(1);
    const auto [sets, crafted] = findPackage(desktop, "Crafted");
    static_cast<Window&>(desktop).msgComboSelectItem(sets->getID(), crafted);
    BOOST_TEST((getColumn(table, 1) == Texts{mill, well, "   Under construction", flag}));
    BOOST_TEST((table.getSelection() == 2u));
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Africans/sommer/Well/rohbau, AFR_Z.LST 301");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(BuildingShowsItsWinterAndTheStatesWhoseWinterLooksDifferent)
{
    // The construction of the winter is the same image as that of the summer, the door another one
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "gebaeude", "titel": "Buildings"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "gebaeude/Romans/sommer/Tannery/fertig", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 250]]},
          {"id": "gebaeude/Romans/sommer/Tannery/rohbau", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 251]]},
          {"id": "gebaeude/Romans/sommer/Tannery/tuer", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 252]]},
          {"id": "gebaeude/Romans/winter/Tannery/fertig", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 260]]},
          {"id": "gebaeude/Romans/winter/Tannery/rohbau", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 251]]},
          {"id": "gebaeude/Romans/winter/Tannery/tuer", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 262]]},
          {"id": "gebaeude/Romans/winter/DonkeyBreeder/fertig", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 270]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    using Texts = std::vector<std::string>;
    // One entry per people and building, named as in the game (the catalog names the donkey breeding otherwise)
    const std::string donkeys = std::string("Romans - ") + _(BUILDING_NAMES[BuildingType::DonkeyBreeder]);
    BOOST_TEST(getColumn(table, 1) == (Texts{"Romans - Tannery", donkeys}), boost::test_tools::per_element());
    table.setSelection(0u);
    static_cast<Window&>(desktop).msgTableLeftButton(table.getID(), table.getSelection());
    BOOST_TEST(
      getColumn(table, 1)
        == (Texts{"Romans - Tannery", "   Winter", "   Under construction", "   Door", "   Door (winter)", donkeys}),
      boost::test_tools::per_element());
    // The summer is the entry itself, the winter its first part
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Tannery/fertig, AFR_Z.LST 250");
    table.setSelection(1u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/winter/Tannery/fertig, AFR_Z.LST 260");
    table.setSelection(4u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/winter/Tannery/tuer, AFR_Z.LST 262");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(SearchKeepsTheEntriesWhoseNameOrPartHasTheText)
{
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "gebaeude", "titel": "Buildings"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "gebaeude/Romans/sommer/Tannery/fertig", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 250]]},
          {"id": "gebaeude/Romans/sommer/Tannery/tuer", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 252]]},
          {"id": "gebaeude/Africans/sommer/Well/fertig", "kategorie": "gebaeude", "volk": "Africans",
           "bilder": [[0, 300]]},
          {"id": "gebaeude/gruen/Truppenfahne", "kategorie": "gebaeude", "volk": "", "bilder": [[0, 400]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const auto edits = desktop.getCtrls<ctrlEdit>();
    BOOST_TEST_REQUIRE(edits.size() == 1u);
    ctrlEdit& search = *edits.front();
    const auto searchFor = [&desktop, &search](const std::string& text) {
        search.setText(text);
        static_cast<Window&>(desktop).msgEditChange(search.getID());
    };
    using Texts = std::vector<std::string>;
    const std::string tannery = "Romans - Tannery";
    const std::string well = "Africans - Well";
    const std::string flag = "gruen/Truppenfahne";
    BOOST_TEST((getColumn(table, 1) == Texts{tannery, well, flag}));

    // In the shown name, without the case
    searchFor("tANN");
    BOOST_TEST((getColumn(table, 1) == Texts{tannery}));
    BOOST_TEST((table.getSelection() == 0u));
    searchFor("romans");
    BOOST_TEST((getColumn(table, 1) == Texts{tannery}));
    // A building stays if a part has the text
    searchFor("Door");
    BOOST_TEST((getColumn(table, 1) == Texts{tannery}));
    searchFor("fahne");
    BOOST_TEST((getColumn(table, 1) == Texts{flag}));
    searchFor("nothing like it");
    BOOST_TEST(table.getNumRows() == 0u);
    searchFor("");
    BOOST_TEST((getColumn(table, 1) == Texts{tannery, well, flag}));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(LeftAndRightCloseAndOpenABuildingLikeAFolder)
{
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "gebaeude", "titel": "Buildings"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "gebaeude/Romans/sommer/Mill/fertig", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 250]]},
          {"id": "gebaeude/Romans/sommer/Mill/rohbau", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 251]]},
          {"id": "gebaeude/Romans/sommer/Mill/tuer", "kategorie": "gebaeude", "volk": "Romans", "bilder": [[0, 252]]},
          {"id": "gebaeude/gruen/Truppenfahne", "kategorie": "gebaeude", "volk": "", "bilder": [[0, 400]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    Window& window = desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const ctrlMultiline& info = getInfo(desktop);
    using Texts = std::vector<std::string>;
    const std::string mill = "Romans - Mill";
    const std::string flag = "gruen/Truppenfahne";
    BOOST_TEST((table.getSelection() == 0u));

    // Right opens the chosen building, again it does nothing
    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Right)));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, "   Under construction", "   Door", flag}));
    window.msgKeyDown(KeyEvent(KeyType::Right));
    BOOST_TEST(table.getNumRows() == 4u);
    // Down to a part (the table moves the selection), right there does nothing
    static_cast<Window&>(table).msgKeyDown(KeyEvent(KeyType::Down));
    static_cast<Window&>(table).msgKeyDown(KeyEvent(KeyType::Down));
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill/tuer, AFR_Z.LST 252");
    BOOST_TEST(!window.msgKeyDown(KeyEvent(KeyType::Right)));
    BOOST_TEST((table.getSelection() == 2u));
    // Left on a part goes to its building and closes it
    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Left)));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, flag}));
    BOOST_TEST((table.getSelection() == 0u));
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill/fertig, AFR_Z.LST 250");
    // Left on the open building closes it
    window.msgKeyDown(KeyEvent(KeyType::Right));
    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Left)));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, flag}));
    // An entry without parts: neither key does something
    table.setSelection(1u);
    BOOST_TEST(!window.msgKeyDown(KeyEvent(KeyType::Right)));
    BOOST_TEST(!window.msgKeyDown(KeyEvent(KeyType::Left)));
    BOOST_TEST((getColumn(table, 1) == Texts{mill, flag}));
    // While the search has the focus the keys move in its text
    table.setSelection(0u);
    desktop.getCtrls<ctrlEdit>().front()->setFocus();
    BOOST_TEST(!window.msgKeyDown(KeyEvent(KeyType::Right)));
    BOOST_TEST(table.getNumRows() == 2u);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(AnimationPlaysAndAClickOnItAgainOpensItsImages)
{
    // The package has the first and the last image of the animation
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "effekt", "titel": "Effects"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "effekt/gruen/Feuer", "kategorie": "effekt", "volk": "", "art": "animation",
           "bilder": [[0, 250], [0, 251], [0, 300]]},
          {"id": "effekt/gruen/Rest", "kategorie": "effekt", "volk": "", "bilder": [[0, 7]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    MockupVideoDriver& video = *uiHelper::getVideoDriver();
    auto& desktop = showDesktop(std::make_unique<dskAssetViewer>());
    Window& window = desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const ctrlMultiline& info = getInfo(desktop);
    const auto clickRow = [&window, &table](const unsigned row) {
        table.setSelection(row);
        window.msgTableLeftButton(table.getID(), table.getSelection());
    };
    // Time until the next image: the animation shows eight images in a unit of the animations of the game
    const auto nextImage = [&video]() {
        video.tickCount_ += ANIMATION_UNIT.count() / 8 + 1;
        WINDOWMANAGER.draw();
    };
    // The number of the shown image below the pictures
    const auto isShown = [&desktop](const std::string& text) { return findText(desktop, text) != nullptr; };
    using Texts = std::vector<std::string>;
    const std::string fire = "gruen/Feuer";

    // The animation is one entry, its status that of its images
    BOOST_TEST((getColumn(table, 0) == Texts{"+", ""}));
    BOOST_TEST((getColumn(table, 1) == Texts{fire, "gruen/Rest"}));
    BOOST_TEST((getColumn(table, 2) == Texts{"partly", "missing"}));

    // Chosen, it plays: both pictures go through its images in turn
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(0) == "Graphic: effekt/gruen/Feuer, animation of 3 images");
    BOOST_TEST(info.getLine(1) == "Status: partly");
    BOOST_TEST(isShown("Animation: image 1 of 3"));
    nextImage();
    BOOST_TEST(isShown("Animation: image 2 of 3"));
    nextImage();
    BOOST_TEST(isShown("Animation: image 3 of 3"));
    nextImage();
    BOOST_TEST(isShown("Animation: image 1 of 3"));

    // A click on another entry and on the animation shows it, a click on it again opens its images with their status
    clickRow(1);
    clickRow(0);
    BOOST_TEST(table.getNumRows() == 2u);
    BOOST_TEST(isShown("Animation: image 1 of 3"));
    clickRow(0);
    BOOST_TEST((getColumn(table, 0) == Texts{"-", "", "", "", ""}));
    BOOST_TEST(
      (getColumn(table, 1) == Texts{fire, "   Image 1 of 3", "   Image 2 of 3", "   Image 3 of 3", "gruen/Rest"}));
    BOOST_TEST((getColumn(table, 2) == Texts{"partly", "converted", "missing", "converted", "missing"}));

    // An image of it shows still
    clickRow(2);
    BOOST_TEST(info.getLine(0) == "Graphic: effekt/gruen/Feuer, AFR_Z.LST 251");
    BOOST_TEST(info.getLine(1) == "Status: missing");
    BOOST_TEST(isShown("Image 2 of 3"));
    nextImage();
    BOOST_TEST(isShown("Image 2 of 3"));
    BOOST_TEST(hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));

    // Left goes back to the animation, which plays again, and closes it; right opens it
    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Left)));
    BOOST_TEST((getColumn(table, 1) == Texts{fire, "gruen/Rest"}));
    BOOST_TEST((table.getSelection() == 0u));
    BOOST_TEST(isShown("Animation: image 1 of 3"));
    BOOST_TEST(window.msgKeyDown(KeyEvent(KeyType::Right)));
    BOOST_TEST(table.getNumRows() == 5u);

    // The buttons stop it at the shown image and go on from there
    nextImage();
    BOOST_TEST(isShown("Animation: image 2 of 3"));
    click(desktop, ">");
    BOOST_TEST(isShown("Image 3 of 3"));
    nextImage();
    BOOST_TEST(isShown("Image 3 of 3"));
    BOOST_TEST(info.getLine(0) == "Graphic: effekt/gruen/Feuer, AFR_Z.LST 300");

    // The search finds no entry by the names of the images
    auto* search = desktop.getCtrls<ctrlEdit>().front();
    search->setText("Image");
    window.msgEditChange(search->getID());
    BOOST_TEST(table.getNumRows() == 0u);
    WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>());
    WINDOWMANAGER.draw();
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(AnimationDrawnByAShaderPlaysTheOriginalWithTheText)
{
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "effekt", "titel": "Effects"}],
        "archive": ["<RTTR_GAME>/DATA/MAP_0_Z.LST"],
        "gruppen": [{"id": "effekt/gruen/Rauch/1", "kategorie": "effekt", "volk": "", "art": "animation",
                     "bilder": [[0, 700], [0, 701]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    const unsigned smokeLevel = graphicsMod::smoke::getLevel();
    graphicsMod::smoke::setLevel(graphicsMod::smoke::MAX_LEVEL);
    MockupVideoDriver& video = *uiHelper::getVideoDriver();
    auto& desktop = showDesktop(std::make_unique<dskAssetViewer>());
    const ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"RttF (shader)"}));
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(1) == "Status: RttF (shader)");
    BOOST_TEST(hasText(getTexts<ctrlTextDeepening>(desktop), "Shown by a shader of RttF"));
    BOOST_TEST(findText(desktop, "Animation: image 1 of 2"));
    video.tickCount_ += ANIMATION_UNIT.count() / 8 + 1;
    WINDOWMANAGER.draw();
    BOOST_TEST(findText(desktop, "Animation: image 2 of 2"));
    BOOST_TEST(hasText(getTexts<ctrlTextDeepening>(desktop), "Shown by a shader of RttF"));
    graphicsMod::smoke::setLevel(smokeLevel);
    WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>());
    WINDOWMANAGER.draw();
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(ConvertedShowsTheVersionOfTheSet)
{
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const ctrlMultiline& info = getInfo(desktop);
    table.setSelection(1u);
    BOOST_TEST(table.getItemText(1u, 2) == "converted");
    BOOST_TEST_REQUIRE(info.getNumLines() >= 3u);
    BOOST_TEST(info.getLine(1) == "Status: converted");
    BOOST_TEST(info.getLine(2) == "Model: Model 300");
    const ctrlText* title = findText(desktop, "Open Source HD");
    BOOST_TEST_REQUIRE(title);
    BOOST_TEST(title->getTextColor() == COLOR_YELLOW);
    BOOST_TEST(!findText(desktop, "RttF"));
    BOOST_TEST(!hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(ConvertedButCraftedShowsTheCraftedVersionAndTheOtherWithTheButtons)
{
    setCraftedImages({255, 300});
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    const ctrlMultiline& info = getInfo(desktop);
    table.setSelection(1u);
    BOOST_TEST(table.getItemText(1u, 2) == "converted - RttF");
    // The version the game shows, in the color of the crafted graphics
    BOOST_TEST_REQUIRE(info.getNumLines() >= 4u);
    BOOST_TEST(info.getLine(1) == "Status: converted - RttF");
    BOOST_TEST(info.getLine(3) == "Model: Crafted 300");
    const ctrlText* title = findText(desktop, "RttF");
    BOOST_TEST_REQUIRE(title);
    BOOST_TEST(title->getTextColor() != COLOR_YELLOW);
    // The next one is that of the set, then the crafted one again (the only image), back the same
    click(desktop, ">");
    BOOST_TEST(info.getLine(3) == "Model: Model 300");
    BOOST_TEST(!findText(desktop, "RttF"));
    BOOST_TEST(findText(desktop, "Open Source HD"));
    click(desktop, ">");
    BOOST_TEST(info.getLine(3) == "Model: Crafted 300");
    click(desktop, "<");
    BOOST_TEST(info.getLine(3) == "Model: Model 300");
    BOOST_TEST(info.getLine(1) == "Status: converted - RttF");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(MissingButCraftedShowsTheCraftedVersionNotCrossedOut)
{
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    const ctrlMultiline& info = getInfo(desktop);
    // The second image of the mill
    click(desktop, ">");
    BOOST_TEST_REQUIRE(info.getNumLines() >= 3u);
    BOOST_TEST(info.getLine(0) == "Graphic: gebaeude/Romans/sommer/Mill, AFR_Z.LST 255");
    BOOST_TEST(info.getLine(1) == "Status: missing - RttF");
    BOOST_TEST(info.getLine(2) == "Model: Model 255");
    const ctrlText* title = findText(desktop, "RttF");
    BOOST_TEST_REQUIRE(title);
    BOOST_TEST(title->getTextColor() != COLOR_YELLOW);
    BOOST_TEST(!hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(MissingCrossesOutTheVersion)
{
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    chooseItem(desktop, "Wares");
    const ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"missing"}));
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(1) == "Status: missing");
    BOOST_TEST(hasText(getTexts<ctrlTextDeepening>(desktop), "not converted"));
    BOOST_TEST(findText(desktop, "Open Source HD"));
    BOOST_TEST(!findText(desktop, "RttF"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(SmokeDrawnByAShaderShowsRttFWithoutCrossingOut)
{
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "effekt", "titel": "Effects"}],
        "archive": ["<RTTR_GAME>/DATA/MAP_0_Z.LST"],
        "gruppen": [{"id": "effekt/gruen/Rauch/1", "kategorie": "effekt", "volk": "", "bilder": [[0, 700]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    const unsigned smokeLevel = graphicsMod::smoke::getLevel();
    graphicsMod::smoke::setLevel(graphicsMod::smoke::MAX_LEVEL);
    dskAssetViewer desktop;
    const ctrlTable& table = *desktop.getCtrls<ctrlTable>().front();
    BOOST_TEST((getColumn(table, 2) == std::vector<std::string>{"RttF (shader)"}));
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 2u);
    BOOST_TEST(info.getLine(1) == "Status: RttF (shader)");
    const ctrlText* title = findText(desktop, "RttF");
    BOOST_TEST_REQUIRE(title);
    BOOST_TEST(title->getTextColor() != COLOR_YELLOW);
    const auto fields = getTexts<ctrlTextDeepening>(desktop);
    BOOST_TEST(hasText(fields, "Shown by a shader of RttF"));
    BOOST_TEST(!hasText(fields, "not converted"));
    BOOST_TEST(findText(desktop, "Effects 0/1 (+1 RttF)"));
    graphicsMod::smoke::setLevel(smokeLevel);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(CoverageCountsTheImagesOfEachCategoryForTheChosenSet)
{
    BOOST_TEST_REQUIRE(isLoaded);
    dskAssetViewer desktop;
    // The set has the first image of the mill and the well, the crafted graphics the second image of the mill
    const ctrlText* buildings = findText(desktop, "Buildings 2/3 (+1 RttF)");
    BOOST_TEST_REQUIRE(buildings);
    BOOST_TEST(buildings->getTextColor() == COLOR_ORANGE);
    const ctrlText* wares = findText(desktop, "Wares 0/1");
    BOOST_TEST_REQUIRE(wares);
    BOOST_TEST(wares->getTextColor() == COLOR_WHITE);

    // Counted again for another set, the chosen category marked
    const auto [sets, crafted] = findPackage(desktop, "Crafted");
    static_cast<Window&>(desktop).msgComboSelectItem(sets->getID(), crafted);
    BOOST_TEST(findText(desktop, "Buildings 1/3 (+1 RttF)"));
    chooseItem(desktop, "Wares");
    BOOST_TEST(wares->getTextColor() == COLOR_ORANGE);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(PreviewShowsAFewGraphicsOfTheSetTheOriginalWhereItHasNone)
{
    // The first building is in the package, the second among the crafted graphics, the others are not in the catalog
    boost::nowide::ofstream((dir / av::CATALOG_FILE).string()) << R"({"version": 1,
        "kategorien": [{"id": "gebaeude", "titel": "Buildings"}],
        "archive": ["<RTTR_GAME>/DATA/MBOB/AFR_Z.LST"],
        "gruppen": [
          {"id": "gebaeude/Romans/sommer/Sawmill/fertig", "kategorie": "gebaeude", "volk": "Romans",
           "bilder": [[0, 250]]},
          {"id": "gebaeude/Vikings/sommer/Headquarters/fertig", "kategorie": "gebaeude", "volk": "Vikings",
           "bilder": [[0, 255]]}]})";
    BOOST_TEST_REQUIRE(isLoaded);
    const auto& packages = hdAssets::getPackages();
    const auto findId = [&packages](const std::string& id) {
        const auto it = std::find_if(packages.begin(), packages.end(),
                                     [&id](const hdAssets::PackageInfo& package) { return package.id == id; });
        BOOST_TEST_REQUIRE((it != packages.end()));
        return &*it;
    };
    const hdAssets::PackageInfo* set = findId("oshd");
    const hdAssets::PackageInfo* crafted = findId("eigenbau");
    av::SetPreview preview(dir.get().string());
    BOOST_TEST(!preview.getShownSet());

    preview.showSet(set, crafted);
    BOOST_TEST(*preview.getShownSet() == "oshd");
    BOOST_TEST(!preview.isMissing(0));
    BOOST_TEST(!preview.isMissing(1));
    for(unsigned slot = 2; slot < av::SetPreview::GROUPS.size(); ++slot)
        BOOST_TEST(preview.isMissing(slot));
    // Without the crafted graphics the second building is missing, without a set everything
    preview.showSet(set, nullptr);
    BOOST_TEST(preview.isMissing(1));
    preview.showSet(nullptr, nullptr);
    BOOST_TEST(*preview.getShownSet() == "");
    BOOST_TEST(preview.isMissing(0));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(WithoutCatalogTheListIsEmpty)
{
    bfs::remove(dir / av::CATALOG_FILE);
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(dir.get().string(), "oshd"));
    dskAssetViewer desktop;
    BOOST_TEST(desktop.getCtrls<ctrlTable>().front()->getNumRows() == 0u);
    const ctrlMultiline& info = getInfo(desktop);
    BOOST_TEST_REQUIRE(info.getNumLines() >= 1u);
    BOOST_TEST(info.getLine(0) == "No list of the graphics: install the HD packages again.");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_SUITE_END()
