// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskModSettings.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "dskMainMenu.h"
#include "dskReturnToFuture.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/MenuRows.h"
#include "graphicsMod/assetViewer/SetPreview.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwGraphicsModConsole.h"
#include "ingameWindows/iwMsgbox.h"
#include "lua/GameDataLoader.h"
#include "texturePacks/TexturePacks.h"
#include "gameData/WorldDescription.h"
#include "s25util/colors.h"
#include <algorithm>
#include <memory>
#include <mygettext/mygettext.h>

namespace av = graphicsMod::assetViewer;
namespace choice = graphicsMod::landscapeChoice;
namespace menu = graphicsMod::menu;
namespace menuRows = graphicsMod::menuRows;
namespace reg = graphicsMod::reg;

namespace {
enum
{
    ID_txtTitle,
    ID_grpTabs,
    ID_txtDevelopment,
    ID_txtHint,
    ID_btDefaults,
    ID_btConsole,
    ID_btBack,
    ID_msgInterfaceOff,
    ID_grpTab0 = 100 // + index of the tab
};
/// Controls inside the group of a tab
enum
{
    ID_txtSet = 1,
    ID_cbSet,
    ID_txtGround,
    ID_cbGround,
    ID_txtPacks,
    ID_txtPacksHint,
    ID_txtLandscape0 = 10, // + landscape
    ID_cbLandscape0 = 20,  // + landscape
    ID_txtPreview = 30,
    ID_dpPreview0 = 40,  // + slot of the preview
    ID_txtTerrain0 = 50, // + landscape
    ID_dpTerrain0 = 60,  // + landscape
    ID_txtRow = 100,     // + index of the item in the tab
    ID_grpRow = 1000     // + index of the item in the tab, its buttons have the value of their stage as id
};

/// Layout in the units of the menus (800 x 600): the tabs on the left, the rows of the shown tab on the right
constexpr int TABS_LEFT = 20;
constexpr Extent TAB_BUTTON_SIZE(160, menuRows::CTRL_HEIGHT);
constexpr int CONTENT_TOP = 70;
constexpr int ROW_HEIGHT = 26;
constexpr int ROWS_LEFT = 200;
constexpr int STAGES_LEFT = 420;
constexpr int CONTENT_RIGHT = 780;
constexpr Extent CHOICE_SIZE(CONTENT_RIGHT - STAGES_LEFT, menuRows::CTRL_HEIGHT);
/// Height of the opened list of a choice
constexpr unsigned short CHOICE_LIST_HEIGHT = 150;
constexpr int TOOLS_TOP = 504;
constexpr int HINT_TOP = 534;
/// The preview below the choices: five frames side by side over the width of the rows, then a row of terrain each
/// landscape
constexpr int PREVIEW_GAP = 10;
constexpr unsigned PREVIEW_SLOTS = 5;
constexpr Extent PREVIEW_SIZE((CONTENT_RIGHT - ROWS_LEFT - (PREVIEW_SLOTS - 1) * PREVIEW_GAP) / PREVIEW_SLOTS, 100);
constexpr int TERRAIN_LEFT = ROWS_LEFT + 110;
constexpr int TERRAIN_HEIGHT = 24;
/// Free space between a frame and its pictures
constexpr int PREVIEW_INSET = 4;
/// Color of the mark of a graphic the set does not have, as in the asset viewer
constexpr unsigned MISSING_COLOR = 0xFFE05040;
/// Tabs of a page for every player before those for development
constexpr unsigned NUM_PLAYER_TABS = 1;
/// Choices of a landscape before its packs
constexpr unsigned NUM_LANDSCAPE_SETS = 2;
std::string getHint()
{
    const std::string& failedPack = choice::getFailedPack();
    return failedPack.empty() ? _("Acts at once, is saved") :
                                helpers::format(_("Texture pack %1% is damaged"), failedPack);
}

/// Index of the choice of the landscape in its list: the graphics set, the original files, the packs
unsigned getLandscapeIndex(const std::string& name, const std::vector<std::string>& packs)
{
    if(name == texturePacks::ORIGINAL_NAME)
        return 1;
    const auto index = helpers::indexOf(packs, name);
    // A pack that is gone leaves the graphics set
    return index < 0 ? 0 : NUM_LANDSCAPE_SETS + static_cast<unsigned>(index);
}
} // namespace

dskModSettings::dskModSettings(const Page page) : Desktop(LOADER.getImageN("setup013", 0)), page_(page)
{
    choice::findPacks();
    addText(ID_txtTitle, DrawPoint(400, 10), page == Page::Graphics ? _("Graphics") : _("Game options"), COLOR_YELLOW,
            FontStyle::CENTER, LargeFont);
    addTabs();

    if(SETTINGS.getGraphicsMod().devMenu)
    {
        addTextButton(ID_btConsole, DrawPoint(TABS_LEFT, TOOLS_TOP), TAB_BUTTON_SIZE, TextureColor::Grey,
                      _("Set switches..."), NormalFont,
                      _("Type key=value, also for switches without an item here. Saved in [graphics_mod]"));
        addTextButton(ID_btDefaults, DrawPoint(TABS_LEFT, HINT_TOP - 4), TAB_BUTTON_SIZE, TextureColor::Red1,
                      _("Defaults"), NormalFont, _("All saved switches to their default"));
    }
    addText(ID_txtHint, DrawPoint(ROWS_LEFT, HINT_TOP), getHint(), COLOR_GREY, FontStyle{}, NormalFont);
    addTextButton(ID_btBack, DrawPoint(300, 560), Extent(200, 22), TextureColor::Red1, _("Back"), NormalFont);

    getCtrl<ctrlOptionGroup>(ID_grpTabs)->setSelection(0);
    showTab(0);
}

dskModSettings::~dskModSettings() = default;

bool dskModSettings::isOffered()
{
    return graphicsMod::uiTheme::isActive();
}

void dskModSettings::addGraphicsTabs()
{
    const menu::Item* newLook = menu::findItem(reg::Key::new_look);
    RTTR_Assert(newLook);
    tabs_.push_back(Tab{_("Graphics"), {newLook}, true});
    if(!SETTINGS.getGraphicsMod().devMenu)
        return;
    // A row of the players or of the game options is not repeated on a developer tab
    const auto isElsewhere = [newLook](const menu::Item& item) {
        const auto hasKeyOf = [&item](const menu::Item& other) {
            return helpers::containsIf(other.keys,
                                        [&item](reg::Key key) { return helpers::contains(item.keys, key); });
        };
        return hasKeyOf(*newLook) || helpers::containsIf(menu::getGameOptions(), hasKeyOf)
               || helpers::containsIf(menu::getZoomSettings(), hasKeyOf);
    };
    // The single switches of the look are for development only, by the groups of the developer menu
    const auto& groups = menu::getGroups();
    for(unsigned g = 0; g < groups.size(); g++)
    {
        Tab tab{g == 0 ? _("Map & colour") : menu::getGroupName(groups[g]), {}, false};
        for(const menu::Item& item : menu::getItems())
        {
            if(menu::getGroupIndex(item.group) == g && !isElsewhere(item))
                tab.items.push_back(&item);
        }
        if(!tab.items.empty())
            tabs_.push_back(std::move(tab));
    }
}

void dskModSettings::addGameOptionTabs()
{
    Tab options{_("Game options"), {}, false};
    for(const menu::Item& item : menu::getGameOptions())
        options.items.push_back(&item);
    tabs_.push_back(std::move(options));
    if(!SETTINGS.getGraphicsMod().devMenu)
        return;
    Tab zoom{_("Zoom settings"), {}, false};
    for(const menu::Item& item : menu::getZoomSettings())
        zoom.items.push_back(&item);
    tabs_.push_back(std::move(zoom));
}

void dskModSettings::addTabs()
{
    if(page_ == Page::Graphics)
        addGraphicsTabs();
    else
        addGameOptionTabs();
    ctrlOptionGroup* buttons = addOptionGroup(ID_grpTabs, GroupSelectType::Check);
    DrawPoint buttonPos(TABS_LEFT, CONTENT_TOP);
    for(unsigned i = 0; i < tabs_.size(); i++)
    {
        if(i == NUM_PLAYER_TABS)
        {
            addText(ID_txtDevelopment, buttonPos + DrawPoint(0, 8), _("Development"), COLOR_GREY, FontStyle{},
                    NormalFont);
            buttonPos.y += ROW_HEIGHT;
        }
        buttons->addTextButton(i, buttonPos, TAB_BUTTON_SIZE, TextureColor::Green2, tabs_[i].name, NormalFont);
        buttonPos.y += ROW_HEIGHT;

        ctrlGroup* group = addGroup(ID_grpTab0 + i);
        DrawPoint rowPos(ROWS_LEFT, CONTENT_TOP);
        for(unsigned row = 0; row < tabs_[i].items.size(); row++)
        {
            menuRows::addRow(*group, ID_txtRow + row, ID_grpRow + row, *tabs_[i].items[row], rowPos, STAGES_LEFT);
            rowPos.y += ROW_HEIGHT;
        }
        if(tabs_[i].hasPackages)
            addPackageRows(*group, rowPos.y);
    }
}

void dskModSettings::addPackageRows(Window& tab, int top)
{
    const auto addChoice = [&tab, &top](unsigned textId, unsigned comboId, const std::string& label) {
        tab.addText(textId, DrawPoint(ROWS_LEFT, top + 4), label, COLOR_YELLOW, FontStyle{}, NormalFont);
        ctrlComboBox* combo = tab.addComboBox(comboId, DrawPoint(STAGES_LEFT, top), CHOICE_SIZE, TextureColor::Grey,
                                              NormalFont, CHOICE_LIST_HEIGHT);
        top += ROW_HEIGHT;
        return combo;
    };
    ctrlComboBox* sets = addChoice(ID_txtSet, ID_cbSet, _("Graphics set"));
    for(const hdAssets::PackageInfo* package : hdAssets::getTexturePacks())
        sets->addItem(menuRows::getPackageLabel(*package));
    if(sets->getNumItems() == 0)
        sets->addItem(_("Original"));
    ctrlComboBox* grounds = addChoice(ID_txtGround, ID_cbGround, _("Ground textures"));
    grounds->addItem(_("Original"));
    for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
        grounds->addItem(menuRows::getPackageLabel(*package));

    top += ROW_HEIGHT / 2;
    tab.addText(ID_txtPacks, DrawPoint(ROWS_LEFT, top + 4), _("Texture packs"), COLOR_ORANGE, FontStyle{}, NormalFont);
    top += ROW_HEIGHT;
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        ctrlComboBox* packs =
          addChoice(ID_txtLandscape0 + landscape, ID_cbLandscape0 + landscape, choice::getLandscapeName(landscape));
        packs->addItem(_("Graphics set above"));
        packs->addItem(_("Original"));
        landscapePacks_.push_back(choice::getPacks(landscape));
        for(const std::string& name : landscapePacks_.back())
            packs->addItem(name);
    }
    tab.addText(ID_txtPacksHint, DrawPoint(ROWS_LEFT, top + 4),
                _("A pack or the original files show their landscape without the new look"), COLOR_GREY, FontStyle{},
                NormalFont);
    addPreview(tab, top + ROW_HEIGHT);
}

void dskModSettings::addPreview(Window& tab, int top)
{
    preview_ = std::make_unique<av::SetPreview>(hdAssets::getFolder());
    static_assert(av::SetPreview::GROUPS.size() == PREVIEW_SLOTS, "A frame for each graphic of the preview");
    tab.addText(ID_txtPreview, DrawPoint(ROWS_LEFT, top + 4), _("Preview of the graphics set"), COLOR_ORANGE,
                FontStyle{}, NormalFont);
    top += ROW_HEIGHT - 4;
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; slot++)
    {
        tab.addTextDeepening(ID_dpPreview0 + slot,
                             DrawPoint(ROWS_LEFT + static_cast<int>(slot * (PREVIEW_SIZE.x + PREVIEW_GAP)), top),
                             PREVIEW_SIZE, TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
    }
    top += PREVIEW_SIZE.y + 6;
    world_ = std::make_unique<WorldDescription>();
    if(!GameDataLoader(*world_).load())
        world_.reset();
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        tab.addText(ID_txtTerrain0 + landscape, DrawPoint(ROWS_LEFT, top + 5), choice::getLandscapeName(landscape),
                    COLOR_YELLOW, FontStyle{}, NormalFont);
        tab.addTextDeepening(ID_dpTerrain0 + landscape, DrawPoint(TERRAIN_LEFT, top),
                             Extent(CONTENT_RIGHT - TERRAIN_LEFT, TERRAIN_HEIGHT), TextureColor::Grey, "", NormalFont,
                             COLOR_YELLOW);
        top += TERRAIN_HEIGHT + 2;
    }
    updatePreview();
}

void dskModSettings::updatePreview()
{
    if(!preview_)
        return;
    const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
    if(preview_->getShownSet() != (active ? active->id : std::string()))
    {
        const auto& packages = hdAssets::getPackages();
        const auto crafted =
          helpers::findIf(packages, [](const hdAssets::PackageInfo& package) { return package.isCrafted; });
        preview_->showSet(active, crafted == packages.end() ? nullptr : &*crafted);
    }
    const auto& packs = SETTINGS.getGraphicsMod().texturePacks;
    std::array<std::string, texturePacks::NUM_LANDSCAPES> names;
    std::copy_n(packs.begin(), names.size(), names.begin());
    if(world_ && preview_->getShownLandscapes() != names)
        preview_->showLandscapes(*world_, names);
}

void dskModSettings::drawImpl()
{
    Desktop::drawImpl();
    if(!preview_ || !tabs_[shownTab_].hasPackages)
        return;
    const auto& tab = *getCtrl<ctrlGroup>(ID_grpTab0 + shownTab_);
    const auto inset = static_cast<int>(scaleIf(Extent::all(PREVIEW_INSET)).x);
    const auto inner = [inset](const Window& frame) {
        const Rect rect = frame.getDrawRect();
        return Rect(rect.left + inset, rect.top + inset, rect.getSize().x - 2 * inset, rect.getSize().y - 2 * inset);
    };
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; slot++)
        preview_->drawGraphic(slot, inner(*tab.getCtrl<Window>(ID_dpPreview0 + slot)), MISSING_COLOR);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
        preview_->drawTerrain(landscape, inner(*tab.getCtrl<Window>(ID_dpTerrain0 + landscape)));
}

void dskModSettings::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btBack: WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>()); break;
        case ID_btConsole: WINDOWMANAGER.toggleWindow(std::make_unique<iwGraphicsModConsole>()); break;
        case ID_btDefaults:
            graphicsMod::switches::restoreDefaults(SETTINGS.getGraphicsMod());
            SETTINGS.save();
            updateRows();
            break;
        default: break;
    }
}

void dskModSettings::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_grpTabs)
        showTab(selection);
}

void dskModSettings::msgGroupOptionGroupChange(const unsigned group_id, const unsigned ctrl_id,
                                               const unsigned selection)
{
    const unsigned tab = group_id - ID_grpTab0;
    if(tab >= tabs_.size() || ctrl_id < ID_grpRow || ctrl_id >= ID_grpRow + tabs_[tab].items.size())
        return;
    const menu::Item& item = *tabs_[tab].items[ctrl_id - ID_grpRow];
    if(item.stageKey == reg::Key::ui_theme && selection == 0 && menu::getCurrent(item) != 0)
    {
        // Told while the theme still shows: the original main menu has no way back but the key
        WINDOWMANAGER.show(
          std::make_unique<iwMsgbox>(_("New interface"),
                                     helpers::format(_("Press %1% in the main menu to turn the new interface back on."),
                                                     GraphicsModSettings::getKeyName(SETTINGS.getGraphicsMod().allKey)),
                                     this, MsgboxButton::OkCancel, MsgboxIcon::ExclamationGreen, ID_msgInterfaceOff));
        return;
    }
    menuRows::choose(item, selection);
    updateRows();
}

void dskModSettings::msgMsgBoxResult(const unsigned msgbox_id, const MsgboxResult mbr)
{
    if(msgbox_id != ID_msgInterfaceOff || mbr != MsgboxResult::Ok)
        return;
    const auto& options = menu::getGameOptions();
    const auto theme = std::find_if(options.begin(), options.end(),
                                    [](const menu::Item& item) { return item.stageKey == reg::Key::ui_theme; });
    RTTR_Assert(theme != options.end());
    menuRows::choose(*theme, 0);
    // The workshop is not offered without the theme
    WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
}

void dskModSettings::msgGroupComboSelectItem(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbSet)
        selectSet(selection);
    else if(ctrl_id == ID_cbGround)
    {
        if(menuRows::selectGround(selection, SETTINGS.getGraphicsMod()))
            SETTINGS.save();
    } else if(ctrl_id >= ID_cbLandscape0 && ctrl_id < ID_cbLandscape0 + texturePacks::NUM_LANDSCAPES)
        selectLandscape(ctrl_id - ID_cbLandscape0, selection);
    updateRows();
}

void dskModSettings::msgPaintBefore()
{
    Desktop::msgPaintBefore();
    updateRows();
}

void dskModSettings::showTab(const unsigned index)
{
    RTTR_Assert(index < tabs_.size());
    shownTab_ = index;
    for(unsigned i = 0; i < tabs_.size(); i++)
        getCtrl<ctrlGroup>(ID_grpTab0 + i)->setVisible(i == index);
    updateRows();
}

void dskModSettings::selectSet(const unsigned index)
{
    const auto packages = hdAssets::getTexturePacks();
    if(index < packages.size() && choice::selectHdPackage(packages[index]->id))
    {
        SETTINGS.getGraphicsMod().hdPackageId = packages[index]->id;
        SETTINGS.save();
    }
}

void dskModSettings::selectLandscape(const unsigned landscape, const unsigned index)
{
    RTTR_Assert(landscape < landscapePacks_.size());
    const std::vector<std::string>& packs = landscapePacks_[landscape];
    std::string name;
    if(index == 1)
        name = texturePacks::ORIGINAL_NAME;
    else if(index >= NUM_LANDSCAPE_SETS && index - NUM_LANDSCAPE_SETS < packs.size())
        name = packs[index - NUM_LANDSCAPE_SETS];
    if(choice::selectFor(landscape, name, SETTINGS.getGraphicsMod()))
        SETTINGS.save();
}

void dskModSettings::updateRows()
{
    auto& tab = *getCtrl<ctrlGroup>(ID_grpTab0 + shownTab_);
    const auto& items = tabs_[shownTab_].items;
    for(unsigned row = 0; row < items.size(); row++)
    {
        menuRows::updateRow(*tab.getCtrl<ctrlText>(ID_txtRow + row), *tab.getCtrl<ctrlOptionGroup>(ID_grpRow + row),
                            *items[row]);
    }
    if(tabs_[shownTab_].hasPackages)
    {
        updatePackageRows(tab);
        updatePreview();
    }
    auto* hint = getCtrl<ctrlText>(ID_txtHint);
    hint->setText(getHint());
    hint->setTextColor(choice::getFailedPack().empty() ? COLOR_GREY : COLOR_RED);
}

void dskModSettings::updatePackageRows(Window& tab)
{
    const auto packages = hdAssets::getTexturePacks();
    const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
    menuRows::showChoice(*tab.getCtrl<ctrlComboBox>(ID_cbSet), active ? helpers::indexOf(packages, active) : 0);
    tab.getCtrl<ctrlText>(ID_txtSet)->setTextColor(packages.size() > 1 ? COLOR_YELLOW : COLOR_GREY);
    menuRows::showChoice(*tab.getCtrl<ctrlComboBox>(ID_cbGround), menuRows::getGroundIndex());
    tab.getCtrl<ctrlText>(ID_txtGround)
      ->setTextColor(hdAssets::getGroundPackages().empty() ? COLOR_GREY : COLOR_YELLOW);
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        const std::vector<std::string>& packs = landscapePacks_[landscape];
        menuRows::showChoice(*tab.getCtrl<ctrlComboBox>(ID_cbLandscape0 + landscape),
                             getLandscapeIndex(settings.texturePacks[landscape], packs));
        tab.getCtrl<ctrlText>(ID_txtLandscape0 + landscape)->setTextColor(packs.empty() ? COLOR_GREY : COLOR_YELLOW);
    }
}
