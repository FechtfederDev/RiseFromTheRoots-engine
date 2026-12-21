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
#include "controls/ctrlTextDeepening.h"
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
    ID_txtPacksOn,
    ID_txtPacksOnNote,
    ID_grpPacksOn,
    ID_txtGround,
    ID_cbGround,
    ID_txtLandscape0 = 10,   // + landscape
    ID_cbLandscape0 = 20,    // + landscape
    ID_dpLandscapeOff0 = 30, // + landscape
    ID_txtPreview = 35,
    ID_grpPacks = 36,   // the switch of the texture packs, the landscapes with their terrain and the ground
    ID_dpPreview0 = 40, // + slot of the preview
    ID_dpTerrain0 = 60, // + landscape
    ID_txtRow = 100,    // + index of the item in the tab
    ID_grpRow = 1000    // + index of the item in the tab, its buttons have the value of their stage as id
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
/// The preview below the graphics set: five frames side by side over the width of the rows
constexpr int PREVIEW_GAP = 10;
constexpr unsigned PREVIEW_SLOTS = 5;
constexpr Extent PREVIEW_SIZE((CONTENT_RIGHT - ROWS_LEFT - (PREVIEW_SLOTS - 1) * PREVIEW_GAP) / PREVIEW_SLOTS, 100);
/// The switch of the texture packs and the choice of each landscape with its terrain below it, right of the names
constexpr int LANDSCAPE_LEFT = ROWS_LEFT + 110;
constexpr Extent LANDSCAPE_SIZE(CONTENT_RIGHT - LANDSCAPE_LEFT, menuRows::CTRL_HEIGHT);
constexpr int TERRAIN_HEIGHT = 24;
/// Free space between a frame and its pictures
constexpr int PREVIEW_INSET = 4;
/// Color of the mark of a graphic the set does not have, as in the asset viewer
constexpr unsigned MISSING_COLOR = 0xFFE05040;
/// Tabs of a page for every player before those for development
constexpr unsigned NUM_PLAYER_TABS = 1;
/// Choices of a landscape before its packs: the original files
constexpr unsigned NUM_LANDSCAPE_SETS = 1;
std::string getHint()
{
    const std::string& failedPack = choice::getFailedPack();
    return failedPack.empty() ? _("Acts at once, is saved") :
                                helpers::format(_("Texture pack %1% is damaged"), failedPack);
}

/// Index of the saved choice of the landscape in its list: the original files, the packs
unsigned getLandscapeIndex(const std::string& name, const std::vector<std::string>& packs)
{
    const auto index = helpers::indexOf(packs, name);
    // Empty and a pack that is gone are the original files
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
    tab.addText(ID_txtSet, DrawPoint(ROWS_LEFT, top + 4), _("Graphics set"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* sets = tab.addComboBox(ID_cbSet, DrawPoint(STAGES_LEFT, top), CHOICE_SIZE, TextureColor::Grey,
                                         NormalFont, CHOICE_LIST_HEIGHT);
    for(const hdAssets::PackageInfo* package : hdAssets::getTexturePacks())
        sets->addItem(menuRows::getPackageLabel(*package));
    if(sets->getNumItems() == 0)
        sets->addItem(_("Original"));
    top = addPreview(tab, top + ROW_HEIGHT);

    Window& packsGroup = *tab.addGroup(ID_grpPacks);
    addLandscapeRows(packsGroup, top);
    updatePreview();
}

void dskModSettings::addLandscapeRows(Window& group, int top)
{
    group.addText(ID_txtPacksOn, DrawPoint(ROWS_LEFT, top + 1), _("Alternative texture pack"), COLOR_YELLOW,
                  FontStyle{}, NormalFont);
    group.addText(ID_txtPacksOnNote, DrawPoint(ROWS_LEFT, top + 16), _("(turns off the HD effects in that landscape)"),
                  COLOR_GREY, FontStyle{}, SmallFont);
    ctrlOptionGroup* onOff = group.addOptionGroup(ID_grpPacksOn, GroupSelectType::Check);
    const Extent onOffSize(menuRows::ON_OFF_BUTTON_WIDTH, menuRows::CTRL_HEIGHT);
    // Where the switch of the new look is, the note beside it needs the room
    onOff->addTextButton(0, DrawPoint(STAGES_LEFT, top), onOffSize, TextureColor::Green1, _("Off"), NormalFont);
    onOff->addTextButton(1, DrawPoint(STAGES_LEFT + onOffSize.x + menuRows::BUTTON_SPACING, top), onOffSize,
                         TextureColor::Grey, _("On"), NormalFont);
    top += ROW_HEIGHT + 10;

    world_ = std::make_unique<WorldDescription>();
    if(!GameDataLoader(*world_).load())
        world_.reset();
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        group.addText(ID_txtLandscape0 + landscape, DrawPoint(ROWS_LEFT, top + 4), choice::getLandscapeName(landscape),
                      COLOR_YELLOW, FontStyle{}, NormalFont);
        ctrlComboBox* packs = group.addComboBox(ID_cbLandscape0 + landscape, DrawPoint(LANDSCAPE_LEFT, top),
                                                LANDSCAPE_SIZE, TextureColor::Grey, NormalFont, CHOICE_LIST_HEIGHT);
        // Shown instead of the list while the texture packs are off: the choice that is back when they are on
        group.addTextDeepening(ID_dpLandscapeOff0 + landscape, DrawPoint(LANDSCAPE_LEFT, top), LANDSCAPE_SIZE,
                               TextureColor::Grey, "", NormalFont, COLOR_GREY);
        packs->addItem(_("Original"));
        landscapePacks_.push_back(choice::getPacks(landscape));
        for(const std::string& name : landscapePacks_.back())
            packs->addItem(name);
        top += LANDSCAPE_SIZE.y + 2;
        group.addTextDeepening(ID_dpTerrain0 + landscape, DrawPoint(LANDSCAPE_LEFT, top),
                               Extent(LANDSCAPE_SIZE.x, TERRAIN_HEIGHT), TextureColor::Grey, "", NormalFont,
                               COLOR_YELLOW);
        top += TERRAIN_HEIGHT + 8;
    }
    // The ground textures belong to the graphics of the mod, a choice only for development
    if(SETTINGS.getGraphicsMod().devMenu)
    {
        group.addText(ID_txtGround, DrawPoint(ROWS_LEFT, top + 4), _("Ground textures"), COLOR_YELLOW, FontStyle{},
                      NormalFont);
        ctrlComboBox* grounds = group.addComboBox(ID_cbGround, DrawPoint(LANDSCAPE_LEFT, top), LANDSCAPE_SIZE,
                                                  TextureColor::Grey, NormalFont, CHOICE_LIST_HEIGHT);
        grounds->addItem(_("Original"));
        for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
            grounds->addItem(menuRows::getPackageLabel(*package));
    }
}

int dskModSettings::addPreview(Window& tab, int top)
{
    preview_ = std::make_unique<av::SetPreview>(hdAssets::getFolder());
    static_assert(av::SetPreview::GROUPS.size() == PREVIEW_SLOTS, "A frame for each graphic of the preview");
    tab.addText(ID_txtPreview, DrawPoint(ROWS_LEFT, top + 4), _("Preview of the graphics set"), COLOR_YELLOW,
                FontStyle{}, NormalFont);
    top += ROW_HEIGHT - 4;
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; slot++)
    {
        tab.addTextDeepening(ID_dpPreview0 + slot,
                             DrawPoint(ROWS_LEFT + static_cast<int>(slot * (PREVIEW_SIZE.x + PREVIEW_GAP)), top),
                             PREVIEW_SIZE, TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
    }
    return top + PREVIEW_SIZE.y + 10;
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
    std::array<std::string, texturePacks::NUM_LANDSCAPES> names;
    for(unsigned landscape = 0; landscape < names.size(); landscape++)
        names[landscape] = choice::getChoice(SETTINGS.getGraphicsMod(), landscape);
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
    const auto& packs = *tab.getCtrl<ctrlGroup>(ID_grpPacks);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
        preview_->drawTerrain(landscape, inner(*packs.getCtrl<Window>(ID_dpTerrain0 + landscape)));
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
    if(ctrl_id == ID_grpPacksOn)
    {
        choice::setTexturePackOn(selection == 1, SETTINGS.getGraphicsMod());
        SETTINGS.save();
        updateRows();
        return;
    }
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
    std::string name = texturePacks::ORIGINAL_NAME;
    if(index >= NUM_LANDSCAPE_SETS && index - NUM_LANDSCAPE_SETS < packs.size())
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
    updateLandscapeRows(*tab.getCtrl<ctrlGroup>(ID_grpPacks));
    const auto packages = hdAssets::getTexturePacks();
    const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
    menuRows::showChoice(*tab.getCtrl<ctrlComboBox>(ID_cbSet), active ? helpers::indexOf(packages, active) : 0);
    tab.getCtrl<ctrlText>(ID_txtSet)->setTextColor(packages.size() > 1 ? COLOR_YELLOW : COLOR_GREY);
}

void dskModSettings::updateLandscapeRows(Window& group)
{
    if(auto* grounds = group.getCtrl<ctrlComboBox>(ID_cbGround))
        menuRows::showChoice(*grounds, menuRows::getGroundIndex());
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    const bool isOn = settings.isTexturePackOn;
    group.getCtrl<ctrlOptionGroup>(ID_grpPacksOn)->setSelection(isOn ? 1 : 0);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        const std::vector<std::string>& packs = landscapePacks_[landscape];
        auto& list = *group.getCtrl<ctrlComboBox>(ID_cbLandscape0 + landscape);
        menuRows::showChoice(list, getLandscapeIndex(settings.texturePacks[landscape], packs));
        list.setVisible(isOn);
        auto& locked = *group.getCtrl<ctrlTextDeepening>(ID_dpLandscapeOff0 + landscape);
        locked.setVisible(!isOn);
        locked.setText(list.getText(list.getSelection().value_or(0)));
        group.getCtrl<ctrlText>(ID_txtLandscape0 + landscape)->setTextColor(isOn ? COLOR_YELLOW : COLOR_GREY);
    }
}
