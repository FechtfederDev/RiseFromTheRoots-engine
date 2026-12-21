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
#include "dskReturnToFuture.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/MenuRows.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/PlayerOptions.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/assetViewer/SetPreview.h"
#include "graphicsMod/ui/UiFooter.h"
#include "graphicsMod/ui/UiMenuTree.h"
#include "graphicsMod/ui/UiSettingsPage.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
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
namespace menuRows = graphicsMod::menuRows;
namespace options = graphicsMod::playerOptions;
namespace reg = graphicsMod::reg;
namespace settingsPage = graphicsMod::uiSettingsPage;

namespace {
enum
{
    /// The decoration of the compact layout below all controls
    ID_rootDecoration,
    ID_txtTitle,
    ID_grpContent,
    ID_txtHint,
    ID_btBack,
    ID_msgInterfaceOff,
    /// The compact layout, above all controls
    ID_compactPage = 1000
};
/// Controls inside the group of the content
enum
{
    ID_txtSet = 1,
    ID_cbSet,
    ID_txtPacksOn,
    ID_txtPacksOnNote,
    ID_grpPacksOn,
    ID_txtLandscape0 = 10,   // + landscape
    ID_cbLandscape0 = 20,    // + landscape
    ID_dpLandscapeOff0 = 30, // + landscape
    ID_grpPacks = 36,        // the switch of the texture packs and the landscapes with their terrain
    ID_dpPreview0 = 40,      // + slot of the preview
    ID_dpTerrain0 = 60,      // + landscape
    ID_txtOption0 = 100,     // + index of the option
    ID_grpOption0 = 200      // + index of the option
};

/// Layout in the units of the menus (800 x 600): the names of the rows on the left, their controls right of them
constexpr int CONTENT_TOP = 70;
constexpr int ROW_HEIGHT = 26;
constexpr int ROWS_LEFT = 110;
constexpr int CONTROLS_LEFT = 365;
constexpr int CONTENT_RIGHT = 690;
/// Space between the switches, the asset set and the texture packs
constexpr int PART_GAP = 10;
/// The buttons of the options end where the choices do, so that there is room for long names
constexpr int OPTION_CONTROLS_LEFT =
  CONTENT_RIGHT - static_cast<int>(2 * menuRows::ON_OFF_BUTTON_WIDTH + menuRows::BUTTON_SPACING);
constexpr Extent CHOICE_SIZE(CONTENT_RIGHT - CONTROLS_LEFT, menuRows::CTRL_HEIGHT);
/// Height of the opened list of a choice
constexpr unsigned short CHOICE_LIST_HEIGHT = 150;
constexpr int HINT_TOP = 534;
/// The preview below the asset set: five frames side by side over the width of the rows
constexpr int PREVIEW_GAP = 10;
constexpr unsigned PREVIEW_SLOTS = 5;
constexpr Extent PREVIEW_SIZE((CONTENT_RIGHT - ROWS_LEFT - (PREVIEW_SLOTS - 1) * PREVIEW_GAP) / PREVIEW_SLOTS, 100);
/// The choice of each landscape right of its name, the terrain beside it
constexpr int LANDSCAPE_LEFT = ROWS_LEFT + 110;
constexpr Extent LANDSCAPE_SIZE((CONTENT_RIGHT - LANDSCAPE_LEFT - PREVIEW_GAP) / 2, menuRows::CTRL_HEIGHT);
constexpr int TERRAIN_LEFT = LANDSCAPE_LEFT + static_cast<int>(LANDSCAPE_SIZE.x) + PREVIEW_GAP;
/// Free space between a frame and its pictures
constexpr int PREVIEW_INSET = 4;
/// Color of the mark of a graphic the set does not have, as in the asset viewer
constexpr unsigned MISSING_COLOR = 0xFFE05040;
/// The new look is the first of the options
constexpr unsigned NEW_LOOK_INDEX = 0;
/// Choices of a landscape before its packs: the original files
constexpr unsigned NUM_LANDSCAPE_SETS = 1;
/// In the compact layout: the preview of the asset set and the terrain of a landscape below their rows, in rows
constexpr float COMPACT_PREVIEW_ROWS = 2.3f;
/// In the compact layout: the list of the sets, wide enough for their names with a mark
constexpr float COMPACT_SET_WIDTH = 1.4f;
constexpr float COMPACT_TERRAIN_ROWS = 1.f;

/// Adds a name and its buttons for off and on (with the ids of a switch of the compact layout)
void addOnOffRow(Window& parent, const unsigned textId, const unsigned groupId, const int top, const int controlsLeft,
                 const std::string& name, const std::string& tooltip)
{
    parent.addText(textId, DrawPoint(ROWS_LEFT, top + 4), name, COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlOptionGroup* onOff = parent.addOptionGroup(groupId, GroupSelectType::Check);
    constexpr Extent size(menuRows::ON_OFF_BUTTON_WIDTH, menuRows::CTRL_HEIGHT);
    onOff->addTextButton(settingsPage::Switch::OFF_ID, DrawPoint(controlsLeft, top), size, TextureColor::Grey, _("Off"),
                         NormalFont, tooltip);
    onOff->addTextButton(settingsPage::Switch::ON_ID, DrawPoint(controlsLeft + size.x + menuRows::BUTTON_SPACING, top),
                         size, TextureColor::Green1, _("On"), NormalFont, tooltip);
}

void showOnOff(ctrlOptionGroup& onOff, const bool isOn)
{
    onOff.setSelection(isOn ? settingsPage::Switch::ON_ID : settingsPage::Switch::OFF_ID);
}

std::string getHint()
{
    const std::string& failedPack = choice::getFailedPack();
    return failedPack.empty() ? _("Acts at once, is saved") :
                                helpers::format(_("Texture pack %1% is damaged"), failedPack);
}

/// With the texture packs off the landscapes show the new look, the original files while it is off too
bool isNewLookOn()
{
    return SETTINGS.getGraphicsMod().get(reg::Key::new_look) != 0;
}

/// The ground package of the preview: its HD textures show the ground of the new look
const hdAssets::PackageInfo* getPreviewGround()
{
    return isNewLookOn() ? hdAssets::getGroundPackage() : nullptr;
}

/// Index of the saved choice of the landscape in its list: the original files, the packs
unsigned getLandscapeIndex(const std::string& name, const std::vector<std::string>& packs)
{
    const auto index = helpers::indexOf(packs, name);
    // Empty and a pack that is gone are the original files
    return index < 0 ? 0 : NUM_LANDSCAPE_SETS + static_cast<unsigned>(index);
}
} // namespace

dskModSettings::dskModSettings() : Desktop(LOADER.getImageN("setup013", 0))
{
    choice::findPacks();
    addText(ID_txtTitle, DrawPoint(400, 10), _("Mod settings"), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    addContent(*addGroup(ID_grpContent));
    addText(ID_txtHint, DrawPoint(ROWS_LEFT, HINT_TOP), getHint(), COLOR_GREY, FontStyle{}, NormalFont);
    addTextButton(ID_btBack, DrawPoint(300, 560), Extent(200, 22), TextureColor::Red1, _("Back"), NormalFont);
    updateRows();
    addCompactPage();
}

void dskModSettings::addCompactPage()
{
    using Kind = settingsPage::RowKind;
    using Symbol = graphicsMod::uiMenuTree::Symbol;
    auto& content = *getCtrl<ctrlGroup>(ID_grpContent);
    settingsPage::Tab tab{nullptr, Symbol::Sliders, &content, {}};
    // The switches in their sections on the left, the asset set and the texture packs on the right
    for(unsigned section = 0; section < options::NUM_SECTIONS; ++section)
        tab.columns[0].push_back({options::getSectionName(static_cast<options::Section>(section)), {}});
    for(unsigned i = 0; i < options::NUM_OPTIONS; ++i)
    {
        tab.columns[0][static_cast<unsigned>(options::getOptions()[i].section)].rows.push_back(settingsPage::Row{
          Kind::Switch, content.getCtrl<ctrlText>(ID_txtOption0 + i), {content.getCtrl<Window>(ID_grpOption0 + i)}});
    }

    settingsPage::Row set{Kind::Control, content.getCtrl<ctrlText>(ID_txtSet), {content.getCtrl<Window>(ID_cbSet)}};
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; ++slot)
        set.below.push_back(content.getCtrl<Window>(ID_dpPreview0 + slot));
    set.belowRows = COMPACT_PREVIEW_ROWS;
    set.controlWidth = COMPACT_SET_WIDTH;

    auto& packs = *content.getCtrl<ctrlGroup>(ID_grpPacks);
    settingsPage::Row packsOn{
      Kind::Switch, packs.getCtrl<ctrlText>(ID_txtPacksOn), {packs.getCtrl<Window>(ID_grpPacksOn)}};
    packsOn.note = packs.getCtrl<ctrlText>(ID_txtPacksOnNote);
    std::vector<settingsPage::Row> landscapes{packsOn};
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; ++landscape)
    {
        settingsPage::Row row{
          Kind::Control,
          packs.getCtrl<ctrlText>(ID_txtLandscape0 + landscape),
          {packs.getCtrl<Window>(ID_cbLandscape0 + landscape), packs.getCtrl<Window>(ID_dpLandscapeOff0 + landscape)}};
        row.below = {packs.getCtrl<Window>(ID_dpTerrain0 + landscape)};
        row.belowRows = COMPACT_TERRAIN_ROWS;
        landscapes.push_back(std::move(row));
    }
    tab.columns[1] = {settingsPage::Section{_("Asset set"), {std::move(set)}},
                      settingsPage::Section{_("Texture packs"), std::move(landscapes)}};
    std::vector<settingsPage::Tab> tabs;
    tabs.push_back(std::move(tab));
    auto* page = addCtrl(std::make_unique<settingsPage::Page>(
      this, ID_compactPage, *getCtrl<ctrlText>(ID_txtTitle), std::move(tabs),
      std::vector<settingsPage::BottomButton>{{getCtrl<Window>(ID_btBack), Symbol::Back}}, std::vector<Window*>{}));
    page->setHint(*getCtrl<ctrlText>(ID_txtHint));
    page->addDecoration(ID_rootDecoration, *background);
}

dskModSettings::~dskModSettings() = default;

void dskModSettings::prefetchPreview()
{
    if(const hdAssets::PackageInfo* ground = getPreviewGround())
        av::SetPreview::prefetchGround(ground->dir);
}

void dskModSettings::addContent(Window& content)
{
    int top = CONTENT_TOP;
    for(unsigned i = 0; i < options::NUM_OPTIONS; i++)
    {
        const options::Option& option = options::getOptions()[i];
        addOnOffRow(content, ID_txtOption0 + i, ID_grpOption0 + i, top, OPTION_CONTROLS_LEFT, options::getName(option),
                    options::getTooltip(option));
        top += ROW_HEIGHT;
    }
    top += PART_GAP;

    content.addText(ID_txtSet, DrawPoint(ROWS_LEFT, top + 4), _("Asset set"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* sets = content.addComboBox(ID_cbSet, DrawPoint(CONTROLS_LEFT, top), CHOICE_SIZE, TextureColor::Grey,
                                             NormalFont, CHOICE_LIST_HEIGHT);
    for(const hdAssets::PackageInfo* package : hdAssets::getTexturePacks())
        sets->addItem(menuRows::getPackageLabel(*package));
    sets->addItem(_("Original"));
    top = addPreview(content, top + ROW_HEIGHT);

    addLandscapeRows(*content.addGroup(ID_grpPacks), top);
}

void dskModSettings::addLandscapeRows(Window& group, int top)
{
    addOnOffRow(group, ID_txtPacksOn, ID_grpPacksOn, top, CONTROLS_LEFT, _("Alternative texture pack"), "");
    // Beside the buttons, in the compact layout below the name
    constexpr int noteLeft = CONTROLS_LEFT + 2 * (menuRows::ON_OFF_BUTTON_WIDTH + menuRows::BUTTON_SPACING) + 6;
    group.addText(ID_txtPacksOnNote, DrawPoint(noteLeft, top + 6), _("(turns off the HD effects in that landscape)"),
                  COLOR_GREY, FontStyle{}, SmallFont);
    top += ROW_HEIGHT;

    world_ = std::make_unique<WorldDescription>();
    if(!GameDataLoader(*world_).load())
        world_.reset();
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        group.addText(ID_txtLandscape0 + landscape, DrawPoint(ROWS_LEFT, top + 4), choice::getLandscapeName(landscape),
                      COLOR_YELLOW, FontStyle{}, NormalFont);
        ctrlComboBox* packs = group.addComboBox(ID_cbLandscape0 + landscape, DrawPoint(LANDSCAPE_LEFT, top),
                                                LANDSCAPE_SIZE, TextureColor::Grey, NormalFont, CHOICE_LIST_HEIGHT);
        // Shown instead of the list while the texture packs are off: the new look or the original files
        group.addTextDeepening(ID_dpLandscapeOff0 + landscape, DrawPoint(LANDSCAPE_LEFT, top), LANDSCAPE_SIZE,
                               TextureColor::Grey, "", NormalFont, COLOR_GREY);
        packs->addItem(_("Original"));
        landscapePacks_.push_back(choice::getPacks(landscape));
        for(const std::string& name : landscapePacks_.back())
            packs->addItem(name);
        group.addTextDeepening(ID_dpTerrain0 + landscape, DrawPoint(TERRAIN_LEFT, top), LANDSCAPE_SIZE,
                               TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
        top += ROW_HEIGHT;
    }
}

int dskModSettings::addPreview(Window& content, const int top)
{
    preview_ = std::make_unique<av::SetPreview>(hdAssets::getFolder());
    static_assert(av::SetPreview::GROUPS.size() == PREVIEW_SLOTS, "A frame for each graphic of the preview");
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; slot++)
    {
        content.addTextDeepening(ID_dpPreview0 + slot,
                                 DrawPoint(ROWS_LEFT + static_cast<int>(slot * (PREVIEW_SIZE.x + PREVIEW_GAP)), top),
                                 PREVIEW_SIZE, TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
    }
    return top + PREVIEW_SIZE.y + PART_GAP;
}

void dskModSettings::updatePreview()
{
    // The asset set "Original" is the new look switched off: the pictures of the original
    const hdAssets::PackageInfo* shown = isNewLookOn() ? getShownSet() : nullptr;
    if(preview_->getShownSet() != (shown ? shown->id : std::string()))
    {
        const auto& packages = hdAssets::getPackages();
        const auto crafted =
          helpers::findIf(packages, [](const hdAssets::PackageInfo& package) { return package.isCrafted; });
        preview_->showSet(shown, !isNewLookOn() || crafted == packages.end() ? nullptr : &*crafted);
    }
    std::array<std::string, texturePacks::NUM_LANDSCAPES> names;
    for(unsigned landscape = 0; landscape < names.size(); landscape++)
        names[landscape] = choice::getChoice(SETTINGS.getGraphicsMod(), landscape);
    const hdAssets::PackageInfo* ground = getPreviewGround();
    if(world_)
        preview_->showLandscapes(*world_, names, ground ? ground->dir : std::string());
}

void dskModSettings::drawImpl()
{
    Desktop::drawImpl();
    const auto& content = *getCtrl<ctrlGroup>(ID_grpContent);
    const auto inset = static_cast<int>(scaleIf(Extent::all(PREVIEW_INSET)).x);
    const auto inner = [inset](const Window& frame) {
        const Rect rect = frame.getDrawRect();
        return Rect(rect.left + inset, rect.top + inset, rect.getSize().x - 2 * inset, rect.getSize().y - 2 * inset);
    };
    for(unsigned slot = 0; slot < PREVIEW_SLOTS; slot++)
    {
        preview_->drawGraphic(slot, inner(*content.getCtrl<Window>(ID_dpPreview0 + slot)),
                              isNewLookOn() ? MISSING_COLOR : 0u);
    }
    const auto& packs = *content.getCtrl<ctrlGroup>(ID_grpPacks);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
        preview_->drawTerrain(landscape, inner(*packs.getCtrl<Window>(ID_dpTerrain0 + landscape)));
}

void dskModSettings::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btBack:
            loadChosenSet();
            WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>());
            break;
        default: break;
    }
}

void dskModSettings::msgGroupOptionGroupChange(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    const bool isOn = selection == settingsPage::Switch::ON_ID;
    GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    if(ctrl_id == ID_grpPacksOn)
    {
        // A pack shows at the start of a game with the main switch on (the all key between it and the original files);
        // the page shows the new look off while the packs are on
        if(isOn && !isNewLookOn())
            setNewLook(true);
        choice::setTexturePackOn(isOn, settings);
    } else
    {
        if(ctrl_id < ID_grpOption0 || ctrl_id >= ID_grpOption0 + options::NUM_OPTIONS)
            return;
        const options::Option& option = options::getOptions()[ctrl_id - ID_grpOption0];
        if(option.key == reg::Key::ui_theme && !isOn && options::isOn(option))
        {
            // Told while the theme still shows: the original main menu has no button for the options of the mod
            WINDOWMANAGER.show(std::make_unique<iwMsgbox>(
              options::getName(option),
              helpers::format(_("Press %1% in the main menu to turn the new interface back on."),
                              GraphicsModSettings::getKeyName(settings.allKey)),
              this, MsgboxButton::OkCancel, MsgboxIcon::ExclamationGreen, ID_msgInterfaceOff));
            return;
        }
        if(option.key == reg::Key::new_look)
        {
            // The new look and the texture packs exclude each other, the choices of the landscapes stay
            choice::setTexturePackOn(false, settings);
            setNewLook(isOn);
        } else
            options::set(option, settings, isOn);
    }
    SETTINGS.save();
    updateRows();
}

void dskModSettings::setNewLook(const bool isOn)
{
    options::set(options::getOptions()[NEW_LOOK_INDEX], SETTINGS.getGraphicsMod(), isOn);
}

void dskModSettings::msgMsgBoxResult(const unsigned msgbox_id, const MsgboxResult mbr)
{
    if(msgbox_id == ID_msgInterfaceOff && mbr == MsgboxResult::Ok)
    {
        const auto& all = options::getOptions();
        options::set(*helpers::findIf(all, [](const auto& option) { return option.key == reg::Key::ui_theme; }),
                     SETTINGS.getGraphicsMod(), false);
        SETTINGS.save();
    }
    updateRows();
}

void dskModSettings::msgGroupComboSelectItem(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbSet)
        selectSet(selection);
    else if(ctrl_id >= ID_cbLandscape0 && ctrl_id < ID_cbLandscape0 + texturePacks::NUM_LANDSCAPES)
        selectLandscape(ctrl_id - ID_cbLandscape0, selection);
    updateRows();
}

void dskModSettings::msgPaintBefore()
{
    Desktop::msgPaintBefore();
    updateRows();
    getCtrl<settingsPage::Page>(ID_compactPage)->place();
}

void dskModSettings::msgScreenResize(const ScreenResizeEvent& sr)
{
    // The desktop scales the places of RttR, the compact layout is made anew for the new size
    getCtrl<settingsPage::Page>(ID_compactPage)->restore();
    Desktop::msgScreenResize(sr);
}

void dskModSettings::selectSet(const unsigned index)
{
    const auto packages = hdAssets::getTexturePacks();
    if(index >= packages.size())
    {
        // "Original", the last entry: the new look off, the set stays for switching on again
        if(isNewLookOn())
        {
            setNewLook(false);
            SETTINGS.save();
        }
        return;
    }
    if(!isNewLookOn())
        setNewLook(true);
    const hdAssets::PackageInfo* const before = getShownSet();
    // Loading a package takes a moment and the menus show nothing of it: it is loaded when the page is left
    chosenSet_ = packages[index] == hdAssets::getActivePackage() ? nullptr : packages[index];
    SETTINGS.getGraphicsMod().hdPackageId = packages[index]->id;
    // The wall light goes back to the default of the set (free to change afterwards)
    if(packages[index] != before)
        graphicsMod::wallLight::setPercent(SETTINGS.getGraphicsMod(),
                                           static_cast<unsigned>(packages[index]->wallLightPercent));
    SETTINGS.save();
}

const hdAssets::PackageInfo* dskModSettings::getShownSet() const
{
    return chosenSet_ ? chosenSet_ : hdAssets::getActivePackage();
}

void dskModSettings::loadChosenSet()
{
    if(!chosenSet_)
        return;
    const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
    // A package that cannot be read leaves the one loaded before
    if(!choice::selectHdPackage(chosenSet_->id) && active)
    {
        SETTINGS.getGraphicsMod().hdPackageId = active->id;
        SETTINGS.save();
    }
    chosenSet_ = nullptr;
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
    auto& content = *getCtrl<ctrlGroup>(ID_grpContent);
    const bool arePacksOn = SETTINGS.getGraphicsMod().isTexturePackOn;
    for(unsigned i = 0; i < options::NUM_OPTIONS; i++)
    {
        const options::Option& option = options::getOptions()[i];
        // The texture packs hold the new look back: it shows off while they are on
        const bool isHeldBack = option.key == reg::Key::new_look && arePacksOn;
        showOnOff(*content.getCtrl<ctrlOptionGroup>(ID_grpOption0 + i), options::isOn(option) && !isHeldBack);
        content.getCtrl<ctrlText>(ID_txtOption0 + i)
          ->setTextColor(options::isAvailable(option) ? COLOR_YELLOW : COLOR_GREY);
    }

    const auto packages = hdAssets::getTexturePacks();
    const hdAssets::PackageInfo* shown = getShownSet();
    menuRows::showChoice(*content.getCtrl<ctrlComboBox>(ID_cbSet), shown && isNewLookOn() ?
                                                                     helpers::indexOf(packages, shown) :
                                                                     static_cast<std::ptrdiff_t>(packages.size()));
    updateLandscapeRows(*content.getCtrl<ctrlGroup>(ID_grpPacks));
    updatePreview();

    auto* hint = getCtrl<ctrlText>(ID_txtHint);
    hint->setText(getHint());
    hint->setTextColor(choice::getFailedPack().empty() ? COLOR_GREY : COLOR_RED);
}

void dskModSettings::updateLandscapeRows(Window& group)
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    const bool isOn = settings.isTexturePackOn;
    showOnOff(*group.getCtrl<ctrlOptionGroup>(ID_grpPacksOn), isOn);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; landscape++)
    {
        const std::vector<std::string>& packs = landscapePacks_[landscape];
        auto& list = *group.getCtrl<ctrlComboBox>(ID_cbLandscape0 + landscape);
        menuRows::showChoice(list, getLandscapeIndex(settings.texturePacks[landscape], packs));
        list.setVisible(isOn);
        auto& locked = *group.getCtrl<ctrlTextDeepening>(ID_dpLandscapeOff0 + landscape);
        locked.setVisible(!isOn);
        locked.setText(isNewLookOn() ? graphicsMod::uiFooter::MOD_NAME : _("Original"));
        group.getCtrl<ctrlText>(ID_txtLandscape0 + landscape)->setTextColor(isOn ? COLOR_YELLOW : COLOR_GREY);
    }
}
