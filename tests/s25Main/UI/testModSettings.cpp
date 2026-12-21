// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskModSettings.h"
#include "desktops/dskOptions.h"
#include "desktops/dskReturnToFuture.h"
#include "driver/KeyEvent.h"
#include "files.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/OverlayFont.h"
#include "graphicsMod/PlayerOptions.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SwitchConsole.h"
#include "graphicsMod/ui/UiPlayerOptions.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "ingameWindows/iwGraphicsModConsole.h"
#include "ingameWindows/iwMsgbox.h"
#include "ingameWindows/iwSettings.h"
#include "ogl/glFont.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/ArchivItem_Ini.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using K = graphicsMod::reg::Key;
namespace options = graphicsMod::playerOptions;
namespace reg = graphicsMod::reg;
namespace switches = graphicsMod::switches;

namespace {
/// The switches of the players in the order shown
const std::vector<std::string> OPTION_NAMES{"Assets & shaders",         "New GUI",
                                            "Additional views",         "Improved mailbox & notifications",
                                            "Extensive victory screen", "Upscaled building site symbols",
                                            "Alternative font",         "Power saving"};

/// Keeps the settings and the switches of the running game of a test
struct SettingsFixture : uiHelper::Fixture
{
    const GraphicsModSettings settingsBefore = SETTINGS.getGraphicsMod();
    std::vector<std::pair<K, unsigned>> valuesBefore;
    rttr::test::LogAccessor logAcc;

    SettingsFixture()
    {
        for(const K key :
            {K::smooth_zoom_step, K::hold_zoom, K::ui_theme, K::far_view, K::construction_aid_hd, K::overlay_font_shown,
             K::power_saving, K::new_look, K::ui_post_cards, K::ui_post_window, K::victory_review})
            valuesBefore.emplace_back(key, *switches::getByKey(reg::entry(key).key));
    }
    ~SettingsFixture()
    {
        SETTINGS.getGraphicsMod() = settingsBefore;
        for(const auto& [key, value] : valuesBefore)
            switches::applyToGame(*switches::find(reg::entry(key).key), value);
        graphicsMod::uiTheme::setShown(true);
    }
};

/// The tabs: the buttons of the option group on the page itself
std::vector<std::string> getTabNames(Window& page)
{
    std::vector<std::string> names;
    for(const ctrlOptionGroup* tabs : page.getCtrls<ctrlOptionGroup>())
    {
        for(const ctrlTextButton* button : tabs->getCtrls<ctrlTextButton>())
            names.push_back(button->getText());
    }
    return names;
}

/// The check boxes of the options in the settings window of a game
std::vector<ctrlCheck*> getOptionBoxes(iwSettings& window)
{
    const auto groups = static_cast<Window&>(window).getCtrls<graphicsMod::uiPlayerOptions::CheckBoxes>();
    BOOST_TEST_REQUIRE(groups.size() == 1u);
    return groups.front()->getCtrls<ctrlCheck>();
}

/// The page itself has a text (its title)
bool hasText(Window& page, const std::string& text)
{
    const auto texts = page.getCtrls<ctrlText>();
    return std::any_of(texts.begin(), texts.end(), [&text](const ctrlText* t) { return t->getText() == text; });
}

/// The tab shown: its group
ctrlGroup& getShownTab(Window& page)
{
    for(ctrlGroup* group : page.getCtrls<ctrlGroup>())
    {
        if(!dynamic_cast<ctrlOptionGroup*>(group) && group->isVisible())
            return *group;
    }
    BOOST_FAIL("no tab shown");
    throw;
}

/// Names of the rows of the shown tab: the texts that have stage buttons
std::vector<std::string> getRowNames(Window& page)
{
    ctrlGroup& tab = getShownTab(page);
    const auto texts = tab.getCtrls<ctrlText>();
    const auto rows = tab.getCtrls<ctrlOptionGroup>();
    std::vector<std::string> names;
    // Rows are numbered after the other texts of the tab: the last texts belong to the rows
    for(unsigned i = 0; i < rows.size(); i++)
        names.push_back(texts[texts.size() - rows.size() + i]->getText());
    return names;
}

/// The stage buttons of the row with this name in the shown tab
ctrlOptionGroup& getRow(Window& page, const std::string& name)
{
    const auto names = getRowNames(page);
    const auto it = std::find(names.begin(), names.end(), name);
    BOOST_TEST_REQUIRE((it != names.end()));
    return *getShownTab(page).getCtrls<ctrlOptionGroup>()[it - names.begin()];
}

bool hasButton(Window& page, const std::string& text)
{
    const auto buttons = page.getCtrls<ctrlTextButton>();
    return std::any_of(buttons.begin(), buttons.end(),
                       [&text](const ctrlTextButton* button) { return button->getText() == text; });
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ReturnToFutureSuite, SettingsFixture)

BOOST_AUTO_TEST_CASE(MenuOpensTheSettingsAndBackReturns)
{
    graphicsMod::uiTheme::setShown(true);
    reg::set(K::ui_theme, 1);
    auto menu = std::make_unique<dskReturnToFuture>();
    // The page is drawn in the original look, the test has no files of the theme
    reg::set(K::ui_theme, 0);
    WINDOWMANAGER.switchTo(std::move(menu));
    WINDOWMANAGER.draw();
    Desktop* desktop = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(desktop);
    const auto buttons = desktop->getCtrls<ctrlTextButton>();
    const auto entry = std::find_if(buttons.begin(), buttons.end(),
                                    [](const ctrlTextButton* button) { return button->getText() == "Mod settings"; });
    BOOST_TEST_REQUIRE((entry != buttons.end()));
    BOOST_TEST((*entry)->getEnabled());
    static_cast<Window*>(desktop)->msgButtonClick((*entry)->getID());
    WINDOWMANAGER.draw();
    auto* page = dynamic_cast<dskModSettings*>(WINDOWMANAGER.getCurrentDesktop());
    BOOST_TEST_REQUIRE(page);
    // The page has the name of its entry as its title and no tabs
    BOOST_TEST(hasText(*page, "Mod settings"));
    BOOST_TEST(getTabNames(*page).empty());

    for(const ctrlTextButton* button : page->getCtrls<ctrlTextButton>())
    {
        if(button->getText() == "Back")
            static_cast<Window*>(page)->msgButtonClick(button->getID());
    }
    WINDOWMANAGER.draw();
    BOOST_TEST(dynamic_cast<dskReturnToFuture*>(WINDOWMANAGER.getCurrentDesktop()));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(OnePageHasTheSwitchesOfThePlayersInTheirOrder)
{
    // The developer menu has the single switches and the console, the page is the same with it
    for(const bool devMenu : {false, true})
    {
        SETTINGS.getGraphicsMod().devMenu = devMenu;
        dskModSettings page;
        BOOST_TEST(hasText(page, "Mod settings"));
        BOOST_TEST(getTabNames(page).empty());
        BOOST_TEST(getRowNames(page) == OPTION_NAMES, boost::test_tools::per_element());
        for(const std::string& row : getRowNames(page))
            BOOST_TEST(getRow(page, row).getCtrls<ctrlTextButton>().size() == 2u);
        BOOST_TEST(!hasButton(page, "Set switches..."));
        BOOST_TEST(!hasButton(page, "Defaults"));
    }
    // The finer settings of the zoom: the zoom keys are rows of the developer menu, the steps of the wheel zoom are set
    // in its console
    for(const graphicsMod::menu::Item& item : graphicsMod::menu::getZoomSettings())
    {
        const reg::Entry& entry = reg::entry(item.stageKey);
        if(graphicsMod::menu::findItem(item.stageKey))
            continue;
        BOOST_TEST(std::string(entry.key).rfind("smooth_zoom_", 0) == 0u, entry.key);
        const int before = SETTINGS.getGraphicsMod().get(item.stageKey);
        const int value = before == entry.maxValue ? entry.minValue : entry.maxValue;
        const auto set = [&entry](const int v) {
            return graphicsMod::switchConsole::run(std::string(entry.key) + "=" + std::to_string(v),
                                                   SETTINGS.getGraphicsMod());
        };
        BOOST_TEST(set(value).settingsChanged, entry.key);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(item.stageKey) == value, entry.key);
        set(before);
    }
}

BOOST_AUTO_TEST_CASE(EachSwitchActsAtOnceAndIsSaved)
{
    dskModSettings page;
    for(unsigned i = 0; i < options::NUM_OPTIONS; i++)
    {
        const options::Option& option = options::getOptions()[i];
        BOOST_TEST_CONTEXT(option.name)
        {
            // The hint of the interface has a test of its own
            if(option.key == K::ui_theme)
                continue;
            ctrlOptionGroup& row = getRow(page, OPTION_NAMES[i]);
            BOOST_TEST(row.getCtrl<ctrlTextButton>(1)->getText() == "On");
            for(const unsigned value : {1u, 0u, 1u})
            {
                row.setSelection(value, true);
                BOOST_TEST(SETTINGS.getGraphicsMod().get(option.key) == static_cast<int>(value));
                // Without a package and the font their switches have nothing to show
                if(options::isAvailable(option))
                    BOOST_TEST(*switches::getByKey(reg::entry(option.key).key) == value);
            }
            BOOST_TEST(options::isAvailable(option)
                       == (option.key != K::new_look && option.key != K::overlay_font_shown));
            // What the settings keep comes back from their file
            BOOST_TEST(reg::entry(option.key).saved);
        }
    }
    // A change elsewhere (key, developer menu, control channel) shows on the page
    for(const unsigned value : {0u, 1u})
    {
        switches::applyToGame(*switches::find("power_saving"), value);
        static_cast<Window&>(page).msgPaintBefore();
        BOOST_TEST(getRow(page, "Power saving").getSelection() == value);
    }
}

BOOST_AUTO_TEST_CASE(PartnersAreSwitchedTogether)
{
    const options::Option option{K::ui_post_cards, options::Section::Interface, "", "", {K::victory_review}};
    GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    for(const bool isOn : {false, true})
    {
        options::set(option, settings, isOn);
        BOOST_TEST(options::isOn(option) == isOn);
        for(const K key : {K::ui_post_cards, K::victory_review})
        {
            BOOST_TEST(settings.get(key) == (isOn ? 1 : 0));
            BOOST_TEST(reg::value(key) == (isOn ? 1 : 0));
        }
    }
    // One of them alone still can be switched off
    switches::applyToGame(*switches::find("ui_post_cards"), 0);
    BOOST_TEST(options::isOn(option));
    switches::applyToGame(*switches::find("victory_review"), 0);
    BOOST_TEST(!options::isOn(option));
}

BOOST_AUTO_TEST_CASE(TheMailboxSwitchesTheCardsAndTheWindow)
{
    GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    const auto& all = options::getOptions();
    const auto isMailbox = [](const options::Option& option) { return option.key == K::ui_post_cards; };
    const auto mailbox = std::find_if(all.begin(), all.end(), isMailbox);
    BOOST_TEST_REQUIRE((mailbox != all.end()));
    for(const int value : {0, 1})
    {
        options::set(*mailbox, settings, value != 0);
        BOOST_TEST(reg::value(K::ui_post_cards) == value);
        BOOST_TEST(reg::value(K::ui_post_window) == value);
    }
}

BOOST_AUTO_TEST_CASE(TooltipsNameNoKeyOfTheSettings)
{
    for(const options::Option& option : options::getOptions())
    {
        const std::string tooltip = options::getTooltip(option);
        BOOST_TEST(!tooltip.empty());
        BOOST_TEST(!boost::algorithm::contains(tooltip, reg::entry(option.key).key));
        BOOST_TEST(!boost::algorithm::contains(tooltip, "_"));
    }
}

BOOST_AUTO_TEST_CASE(OptionsOfRttRHaveNoSecondSwitchOfTheNewLookButTheWayToThePage)
{
    // The page lists the languages of the game
    LOADER.load(RTTRCONFIG.expandPath(s25::folders::assetsBase) / "languages.ini", nullptr);
    dskOptions optionsOfRttR;
    unsigned numButtons = 0;
    for(const ctrlGroup* group : static_cast<Window&>(optionsOfRttR).getCtrls<ctrlGroup>())
    {
        for(const ctrlText* text : group->getCtrls<ctrlText>())
            BOOST_TEST(!boost::algorithm::contains(text->getText(), "New look"));
        for(const ctrlTextButton* button : group->getCtrls<ctrlTextButton>())
            numButtons += button->getText() == "Mod options" ? 1u : 0u;
    }
    BOOST_TEST(numButtons == 1u);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(SettingsWindowOfAGameHasTheSameSwitches)
{
    iwSettings window;
    std::vector<ctrlCheck*> boxes;
    for(ctrlCheck* box : getOptionBoxes(window))
    {
        if(std::find(OPTION_NAMES.begin(), OPTION_NAMES.end(), box->getText()) != OPTION_NAMES.end())
            boxes.push_back(box);
    }
    BOOST_TEST_REQUIRE(boxes.size() == OPTION_NAMES.size());
    ctrlCheck& saving = *boxes.back();
    BOOST_TEST_REQUIRE(saving.getText() == "Power saving");
    for(const bool isOn : {true, false})
    {
        saving.getParent()->msgCheckboxChange(saving.getID(), isOn);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::power_saving) == (isOn ? 1 : 0));
        BOOST_TEST(reg::value(K::power_saving) == (isOn ? 1 : 0));
        static_cast<Window&>(window).msgPaintBefore();
        BOOST_TEST(saving.isChecked() == isOn);
    }
}

// The font of the buildings is loaded at the start of the program, so the main menu can switch it too. The choice made
// in one of the two places is shown in the other one, in the same run and after the next start.
BOOST_AUTO_TEST_CASE(ANameTooLongForItsCheckBoxGetsTheSmallFont)
{
    using graphicsMod::uiPlayerOptions::getNameFont;
    const std::string name = OPTION_NAMES[3];
    BOOST_TEST(getNameFont(name, 2 * NormalFont->getWidth(name)) == NormalFont);
    BOOST_TEST(getNameFont(name, NormalFont->getWidth(name)) == SmallFont);
}

BOOST_AUTO_TEST_CASE(FontChosenInTheMenuIsTheOneOfTheGameAndTheOtherWayRound)
{
    const rttr::test::TmpFolder fontFolder;
    boost::nowide::ofstream(fontFolder / "overlay_font.txt") << "overlayfont 1\nsize 11 atlas a.rgba 1 1 line 17\n";
    boost::nowide::ofstream(fontFolder / "a.rgba", std::ios::binary) << std::string(4, ' ');
    const auto start = [&fontFolder] {
        libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
        SETTINGS.getGraphicsMod().save(section);
        SETTINGS.getGraphicsMod() = GraphicsModSettings();
        SETTINGS.getGraphicsMod().load(&section);
        BOOST_TEST_REQUIRE(graphicsMod::overlayFont::load(fontFolder.get().string()));
        switches::applyAtStart(SETTINGS.getGraphicsMod());
        graphicsMod::newLook::applyAtStart(SETTINGS.getGraphicsMod());
    };
    const auto isShownInMenu = [] {
        dskModSettings page;
        ctrlOptionGroup& row = getRow(page, "Alternative font");
        BOOST_TEST(row.getCtrl<ctrlTextButton>(0)->getEnabled());
        BOOST_TEST(row.getCtrl<ctrlTextButton>(1)->getEnabled());
        return row.getSelection() == 1u;
    };
    const auto getBox = [](iwSettings& window) -> ctrlCheck& {
        const auto boxes = getOptionBoxes(window);
        return **std::find_if(boxes.begin(), boxes.end(),
                              [](const ctrlCheck* box) { return box->getText() == "Alternative font"; });
    };
    const auto isShownInGame = [&getBox] {
        iwSettings window;
        BOOST_TEST(!getBox(window).isReadOnly());
        return getBox(window).isChecked();
    };

    start();
    for(const bool isOn : {false, true, false})
    {
        {
            dskModSettings page;
            getRow(page, "Alternative font").setSelection(isOn ? 1u : 0u, true);
        }
        BOOST_TEST(isShownInGame() == isOn);
        start();
        BOOST_TEST(isShownInGame() == isOn);
        BOOST_TEST(isShownInMenu() == isOn);
        BOOST_TEST(graphicsMod::overlayFont::isActive() == isOn);

        {
            iwSettings window;
            ctrlCheck& box = getBox(window);
            box.getParent()->msgCheckboxChange(box.getID(), !isOn);
        }
        BOOST_TEST(isShownInMenu() == !isOn);
        start();
        BOOST_TEST(isShownInMenu() == !isOn);
        BOOST_TEST(isShownInGame() == !isOn);
        BOOST_TEST(graphicsMod::overlayFont::isActive() == !isOn);
    }
    graphicsMod::overlayFont::load(""); // Without the font again
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(TurningTheInterfaceOffTellsTheWayBackFirst)
{
    graphicsMod::uiTheme::setShown(true);
    switches::set(*switches::find("ui_theme"), SETTINGS.getGraphicsMod(), 1);
    auto shown = std::make_unique<dskModSettings>();
    dskModSettings& page = *shown;
    WINDOWMANAGER.switchTo(std::move(shown));
    // The pages are drawn in the original look, the test has no files of the theme
    const auto draw = [] {
        graphicsMod::uiTheme::setShown(false);
        WINDOWMANAGER.draw();
        graphicsMod::uiTheme::setShown(true);
    };
    draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == &page);
    // One switch for the players, on and off
    BOOST_TEST(getRow(page, "New GUI").getCtrl<ctrlTextButton>(0)->getText() == "Off");
    getRow(page, "New GUI").setSelection(0, true);
    // Still on while the hint is shown
    BOOST_TEST(*switches::getByKey("ui_theme") == 1u);
    auto* hint = dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(hint);
    BOOST_TEST(hint->getTitle() == "New GUI");
    // The buttons of a box are OK and Cancel in this order
    const auto clickHint = [](iwMsgbox& box, const unsigned index) {
        const auto buttons = box.getCtrls<ctrlButton>();
        BOOST_TEST_REQUIRE(buttons.size() == 2u);
        static_cast<Window&>(box).msgButtonClick(buttons[index]->getID());
    };
    clickHint(*hint, 1);
    draw();
    BOOST_TEST(*switches::getByKey("ui_theme") == 1u);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 1);
    BOOST_TEST(!dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow()));
    // The row shows the interface on again
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "New GUI").getSelection() == 1u);

    getRow(page, "New GUI").setSelection(0, true);
    hint = dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(hint);
    clickHint(*hint, 0);
    draw();
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 0);
    BOOST_TEST(*switches::getByKey("ui_theme") == 0u);
    // The page stays: the interface can be turned on again at once
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == &page);
    getRow(page, "New GUI").setSelection(1, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 1);
    BOOST_TEST(*switches::getByKey("ui_theme") == 1u);
    BOOST_TEST(graphicsMod::uiTheme::isShown());
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(HdKeyOpensAndClosesTheConsoleOrTheDeveloperMenu)
{
    graphicsMod::uiTheme::setShown(true);
    // The theme chosen: the mod has something to switch
    reg::set(K::ui_theme, 1);
    auto shown = std::make_unique<dskMainMenu>();
    Window& menu = *shown;
    WINDOWMANAGER.switchTo(std::move(shown));
    graphicsMod::uiTheme::setShown(false);
    WINDOWMANAGER.draw();
    const KeyEvent hdKey(KeyType::F6);
    for(const bool devMenu : {false, true})
    {
        SETTINGS.getGraphicsMod().devMenu = devMenu;
        BOOST_TEST(menu.msgKeyDown(hdKey));
        IngameWindow* window = WINDOWMANAGER.getTopMostWindow();
        BOOST_TEST_REQUIRE(window);
        BOOST_TEST((dynamic_cast<iwGraphicsMod*>(window) != nullptr) == devMenu);
        BOOST_TEST((dynamic_cast<iwGraphicsModConsole*>(window) != nullptr) == !devMenu);
        BOOST_TEST(menu.msgKeyDown(hdKey));
        WINDOWMANAGER.draw();
        BOOST_TEST(!WINDOWMANAGER.getTopMostWindow());
    }
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(ConsoleShowsItsAnswersAboveTheLine)
{
    iwGraphicsModConsole window;
    Window& base = window;
    const auto texts = base.getCtrls<ctrlMultiline>();
    ctrlEdit& line = *base.getCtrls<ctrlEdit>().front();
    ctrlMultiline& log = **std::max_element(
      texts.begin(), texts.end(), [](const auto* a, const auto* b) { return a->getSize().y < b->getSize().y; });
    BOOST_TEST(log.getPos().y + static_cast<int>(log.getSize().y) <= line.getPos().y);
    // It opens with the commands, the way back to the factory settings first
    BOOST_TEST_REQUIRE(log.getNumLines() == 2u);
    BOOST_TEST(log.getLine(1).rfind("reset graphics", 0) == 0u);
    const auto enter = [&](const std::string& text) {
        line.setText(text);
        base.msgEditEnter(line.getID());
    };
    enter("power_saving=1");
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::power_saving) == 1);
    BOOST_TEST(log.getNumLines() == 4u);
    enter("help power");
    // A list replaces what was there before
    BOOST_TEST(log.getLine(0) == "> help power");
    BOOST_TEST(log.getLine(2).rfind("power_saving = 1", 0) == 0u);
    BOOST_TEST(line.getText().empty());
}

BOOST_AUTO_TEST_CASE(AllKeyInTheMainMenuTurnsTheInterfaceOnAndMakesTheMenuAgain)
{
    graphicsMod::uiTheme::setShown(true);
    switches::applyToGame(*switches::find("ui_theme"), 0);
    SETTINGS.getGraphicsMod().set(K::ui_theme, 0);
    auto shown = std::make_unique<dskMainMenu>();
    Desktop* original = shown.get();
    WINDOWMANAGER.switchTo(std::move(shown));
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == original);
    BOOST_TEST(!hasButton(*original, "Mod options"));

    // Another key changes nothing
    static_cast<Window*>(original)->msgKeyDown(KeyEvent(KeyType::F8));
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 0);

    BOOST_TEST(static_cast<Window*>(original)->msgKeyDown(KeyEvent(KeyType::F5)));
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 1);
    BOOST_TEST(graphicsMod::uiTheme::isActive());
    // The pages are drawn in the original look, the test has no files of the theme
    graphicsMod::uiTheme::setShown(false);
    WINDOWMANAGER.draw();
    Desktop* menu = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(dynamic_cast<dskMainMenu*>(menu));
    BOOST_TEST(menu != original);
    BOOST_TEST(hasButton(*menu, "Mod options"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_SUITE_END()
