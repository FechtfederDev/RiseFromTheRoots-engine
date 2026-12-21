// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwGraphicsMod.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTextDeepening.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/MenuRows.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/colourbalance/ColourBalanceSlotRows.h"
#include "hd/HdPackages.h"
#include "helpers/format.hpp"
#include "helpers/toString.h"
#include "ingameWindows/iwGraphicsModConsole.h"
#include "ogl/glFont.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <memory>
#include <mygettext/mygettext.h>
#include <string>
#include <vector>

namespace landscapeChoice = graphicsMod::landscapeChoice;
namespace colourBalance = graphicsMod::colourBalance;
namespace menu = graphicsMod::menu;
namespace menuRows = graphicsMod::menuRows;
namespace switches = graphicsMod::switches;

namespace {
enum
{
    ID_grpGroups = 1,
    ID_btDefaults,
    ID_txtHint,
    ID_txtPackage,
    ID_cbPackage,
    ID_txtGround,
    ID_cbGround,
    ID_txtGroundHeldBack,
    ID_btConsole,
    ID_grpCategory = 10, // + group: the page of a group, the top group is the first page
    ID_txtRow = 100,     // + index of the item
    ID_grpRow = 1000,    // + index of the item, its buttons have the value of their stage as id
    ID_btGroup0 = 0,     // + group: the buttons of the groups
    ID_pgBalance = 2000, // + 4 * class + parameter: slider of the colour balance
    ID_txtBalanceName = 2100,
    ID_txtBalanceValue = 2200,
    ID_btBalanceSuggest = 2300,    // + class
    ID_btBalanceReset = 2310,      // + class
    ID_btBalanceClass = 2320,      // + class: opens and closes the sliders of the class
    ID_txtBalanceLandscape = 2330, // the landscape whose values the colour balance shows
    ID_btSliderToggle = 2400,      // + page: switch of a page of sliders
    ID_cbSliderPage = 2490,        // on every page of sliders: the choice of the page shown
    ID_balanceSlots = 2800,        // + colourBalance::SlotRows::NUM_IDS: the slots of the colour balance
    ID_pgSlider = 10000,           // + sliderIdStride * page + value: slider of a value
    ID_txtSliderName = 20000,      // + sliderIdStride * page + value
    ID_txtSliderValue = 30000      // + sliderIdStride * page + value
};

/// The ids of the controls of a page of sliders: a page may have any number of values up to this, the ids are not
/// stored
constexpr unsigned sliderIdStride = 100;
constexpr unsigned rowHeight = 25;
constexpr Extent balanceSliderSize(190, menuRows::CTRL_HEIGHT);
constexpr Extent balanceButtonSize(110, menuRows::CTRL_HEIGHT);
constexpr unsigned balanceValueWidth = 70;
constexpr unsigned balanceResetWidth = 30;
/// The names of the values of a class are indented by this
constexpr unsigned balanceNameIndent = 12;
constexpr unsigned ctrlHeight = menuRows::CTRL_HEIGHT;
constexpr int left = 15;
constexpr int top = 30;
constexpr Extent groupButtonSize(112, ctrlHeight);
constexpr int contentX = left + groupButtonSize.x + 12;
/// Room right of the names of the rows, at least
constexpr unsigned minLabelWidth = 120;
/// The window has room for at least this many numbered stage buttons in a row
constexpr unsigned minStageButtons = 5;
constexpr int right = left;
constexpr int screenMargin = 12;
/// Group shown first: the main switches of the menu, the graphics set and the ground textures
constexpr unsigned topGroup = 0;
/// Rows of the top group besides the items of the menu: the graphics set and the ground textures
constexpr unsigned numExtraTopRows = 2;
/// Class of the colour balance without its sliders shown
constexpr unsigned noClass = colourBalance::NUM_CLASSES;
/// Height of the opened list of a package choice
constexpr unsigned short packageListHeight = 150;
/// Height of the opened list of the pages of sliders
constexpr unsigned short sliderPageListHeight = 200;
/// In front of the name of an HD package in the list of graphics sets, the same in every language
constexpr const char* hdSetPrefix = "(HD) ";

/// Prototypes with values in units (not judged yet, so no items of the menu): a page per prototype after the colour
/// balance with its switch and a slider per value. One button of the groups shows them, a list on each page chooses
/// the prototype, so the list of the groups does not grow with them
struct SliderPage
{
    const char* title;
    graphicsMod::reg::Key toggle;
    std::vector<graphicsMod::reg::Key> values;
    std::vector<const char*> names;
};
const std::array<SliderPage, 11>& getSliderPages()
{
    // Built on the first call, so a failing allocation does not throw during the static initialization
    static const std::array<SliderPage, 11> pages = {{
      {gettext_noop("Mud bank"),
       graphicsMod::reg::Key::water_mud_bank,
       {{graphicsMod::reg::Key::water_mud_bank_width_px, graphicsMod::reg::Key::water_mud_bank_shade_percent,
         graphicsMod::reg::Key::water_mud_bank_rings, graphicsMod::reg::Key::water_mud_bank_ring_spacing_px,
         graphicsMod::reg::Key::water_mud_bank_lip_percent, graphicsMod::reg::Key::water_mud_bank_soft_px,
         graphicsMod::reg::Key::water_mud_bank_vary_percent}},
       {{gettext_noop("Bank width"), gettext_noop("Shading"), gettext_noop("Former levels"),
         gettext_noop("Level spacing"), gettext_noop("Lip"), gettext_noop("Softness"), gettext_noop("Variation")}}},
      {gettext_noop("Lava glow"),
       graphicsMod::reg::Key::lava_glow,
       {{graphicsMod::reg::Key::lava_glow_reach_nodes, graphicsMod::reg::Key::lava_glow_strength_percent,
         graphicsMod::reg::Key::lava_glow_flicker_percent, graphicsMod::reg::Key::lava_glow_period_s}},
       {{gettext_noop("Reach"), gettext_noop("Strength"), gettext_noop("Flicker depth"),
         gettext_noop("Flicker period")}}},
      {gettext_noop("Wind in the forests"),
       graphicsMod::reg::Key::wind_forest,
       {{graphicsMod::reg::Key::wind_forest_tilt_deg, graphicsMod::reg::Key::wind_forest_speed_nodes_s,
         graphicsMod::reg::Key::wind_forest_width_nodes, graphicsMod::reg::Key::wind_forest_recoil_percent,
         graphicsMod::reg::Key::wind_forest_brighten_percent, graphicsMod::reg::Key::wind_forest_gust_gap_s}},
       {{gettext_noop("Lean"), gettext_noop("Speed of the gusts"), gettext_noop("Width of a gust"),
         gettext_noop("Swing back"), gettext_noop("Lighter leaves"), gettext_noop("Gust gap")}}},
      {gettext_noop("Far zoom shadows"),
       graphicsMod::reg::Key::far_zoom_shadows,
       {{graphicsMod::reg::Key::far_zoom_shadows, graphicsMod::reg::Key::far_zoom_cast_shadow,
         graphicsMod::reg::Key::cast_shadow_receive_batch}},
       {{gettext_noop("Variant (0 all, 1 none, 2 cast shadows, 3 on the ground)"), gettext_noop("Darkness far out"),
         gettext_noop("Sorted at every zoom (0 off, 1 on)")}}},
      {gettext_noop("Far view military"),
       graphicsMod::reg::Key::far_view,
       {{graphicsMod::reg::Key::far_view_military_look, graphicsMod::reg::Key::far_view_aura_edge_px,
         graphicsMod::reg::Key::far_view_aura_fill_percent, graphicsMod::reg::Key::far_view_aura_flicker_percent,
         graphicsMod::reg::Key::far_view_aura_merge_percent}},
       {{gettext_noop("Look (0 tint, 1 lines, 2 aura)"), gettext_noop("Edge width"), gettext_noop("Inner fill"),
         gettext_noop("Flicker"), gettext_noop("Merge (0 maximum, 100 sum)")}}},
      {gettext_noop("Far view military plan"),
       graphicsMod::reg::Key::far_view_military_plan,
       {{graphicsMod::reg::Key::far_view_military_glow_percent, graphicsMod::reg::Key::far_view_military_band_percent,
         graphicsMod::reg::Key::far_view_military_troops_percent, graphicsMod::reg::Key::far_view_military_band_rim}},
       {{gettext_noop("Glow at full troops"), gettext_noop("Band of the catapults"),
         gettext_noop("Size of the symbols"), gettext_noop("Catapults as a rim (0 band, 1 rim)")}}},
      {gettext_noop("Far view map table"),
       graphicsMod::reg::Key::far_view_military_table,
       {{graphicsMod::reg::Key::far_view_military_rune_percent, graphicsMod::reg::Key::far_view_military_rune_slow_ms,
         graphicsMod::reg::Key::far_view_military_rune_fast_ms, graphicsMod::reg::Key::far_view_military_grid_percent,
         graphicsMod::reg::Key::far_view_military_grid_nodes,
         graphicsMod::reg::Key::far_view_military_grid_width_percent, graphicsMod::reg::Key::far_view_military_borders,
         graphicsMod::reg::Key::far_view_military_enemy_percent, graphicsMod::reg::Key::far_view_military_enemy_mark,
         graphicsMod::reg::Key::far_view_military_rune_nation, graphicsMod::reg::Key::far_view_military_rune_rise_px,
         graphicsMod::reg::Key::far_view_military_rune_motes,
         graphicsMod::reg::Key::far_view_military_enemy_soldier_percent}},
       {{gettext_noop("Circle"), gettext_noop("Loop of a single private"), gettext_noop("Loop at full troops"),
         gettext_noop("Grid"), gettext_noop("Nodes across a cell"), gettext_noop("Width of the lines"),
         gettext_noop("Own border strong, others dashed"), gettext_noop("Highlight of enemies seen"),
         gettext_noop("Mark of enemies (0 off, 1 on)"), gettext_noop("Ornament of the nations (0 off, 1 on)"),
         gettext_noop("Rise of the strong (px)"), gettext_noop("Motes of the strong"),
         gettext_noop("Light of enemy soldiers seen")}}},
      {gettext_noop("Far view blueprint"),
       graphicsMod::reg::Key::far_view,
       {{graphicsMod::reg::Key::far_view_blueprint_opacity_percent,
         graphicsMod::reg::Key::far_view_blueprint_outline_percent,
         graphicsMod::reg::Key::far_view_blueprint_outline_px, graphicsMod::reg::Key::far_view_blueprint_glow_percent,
         graphicsMod::reg::Key::far_view_blueprint_highlight_outline}},
       {{gettext_noop("Opacity of objects"), gettext_noop("Outline strength"), gettext_noop("Outline width"),
         gettext_noop("Gold"), gettext_noop("Outline of the highlighted (0 off, 1 on)")}}},
      {gettext_noop("Far view goods and roads"),
       graphicsMod::reg::Key::far_view_goods_plan,
       {{graphicsMod::reg::Key::far_view_goods, graphicsMod::reg::Key::far_view_goods_category,
         graphicsMod::reg::Key::far_view_goods_threads_percent, graphicsMod::reg::Key::far_view_goods_tint_percent}},
       {{gettext_noop("Good (key W)"), gettext_noop("Category (window of the goods)"), gettext_noop("Threads"),
         gettext_noop("Tint of the roles")}}},
      {gettext_noop("Stones at the shore"),
       graphicsMod::reg::Key::water_surf_stone,
       {{graphicsMod::reg::Key::water_surf_stone_percent, graphicsMod::reg::Key::water_surf_stone_reach_px,
         graphicsMod::reg::Key::water_surf_stone_spray_px, graphicsMod::reg::Key::water_surf_stone_grain_percent,
         graphicsMod::reg::Key::water_surf_stone_spray_percent,
         graphicsMod::reg::Key::water_surf_stone_border_percent}},
       {{gettext_noop("Strength"), gettext_noop("Foot radius"), gettext_noop("Spray reach"),
         gettext_noop("Spray share"), gettext_noop("Spray opacity"), gettext_noop("Border stones")}}},
      {gettext_noop("Far view workshops"),
       graphicsMod::reg::Key::far_view_economy_plan,
       {{graphicsMod::reg::Key::far_view_spot_radius, graphicsMod::reg::Key::far_view_opacity,
         graphicsMod::reg::Key::far_view_workshop_pulse_percent,
         graphicsMod::reg::Key::far_view_workshop_pulse_period_s, graphicsMod::reg::Key::far_view_workshop_area_percent,
         graphicsMod::reg::Key::far_view_workshop_look, graphicsMod::reg::Key::far_view_workshop_plinth_ornament,
         graphicsMod::reg::Key::far_view_workshop_plinth_px,
         graphicsMod::reg::Key::far_view_workshop_cause_below_percent,
         graphicsMod::reg::Key::far_view_workshop_cause_px, graphicsMod::reg::Key::far_view_workshop_chain_percent,
         graphicsMod::reg::Key::far_view_workshop_chain_pulse_percent,
         graphicsMod::reg::Key::far_view_workshop_chain_period_s,
         graphicsMod::reg::Key::far_view_workshop_chain_supply_links,
         graphicsMod::reg::Key::far_view_workshop_chain_consumer_links}},
       {{gettext_noop("Radius of the spots (nodes)"), gettext_noop("Opacity of the spots (tenths)"),
         gettext_noop("Pulse (percent)"), gettext_noop("Period of the pulse (s)"), gettext_noop("Work areas (percent)"),
         gettext_noop("Look of the productivity (0 to 3)"), gettext_noop("Ornament of the plate (0 gears, 1 ears)"),
         gettext_noop("Width of the plate (px)"), gettext_noop("Causes below (percent)"),
         gettext_noop("Size of the causes (px)"), gettext_noop("Chain (percent)"),
         gettext_noop("Pulse of the chain (percent)"), gettext_noop("Period of the chain (s)"),
         gettext_noop("Suppliers of the chain (links)"), gettext_noop("Consumers of the chain (links)")}}},
    }};
    return pages;
}

/// The page and the class of the colour balance shown last, kept for the next time the window opens
unsigned lastGroup = topGroup;
unsigned lastClass = 0;
/// The page of sliders shown last, shown again by the button of the prototypes
unsigned lastSliderPage = 0;

unsigned getGroupOf(const menu::Item& item)
{
    return menu::getGroupIndex(item.group);
}

/// Rows per group
std::vector<unsigned> countRows()
{
    std::vector<unsigned> rows(menu::getGroups().size(), 0u);
    for(const menu::Item& item : menu::getItems())
        ++rows[getGroupOf(item)];
    return rows;
}

/// Group of the colour balance: the one after the groups of the menu
unsigned getBalanceGroup()
{
    return static_cast<unsigned>(menu::getGroups().size());
}

/// Group of a page of sliders: the ones after the colour balance
unsigned getSliderGroup(const unsigned page)
{
    return getBalanceGroup() + 1 + page;
}

bool isSliderGroup(const unsigned group)
{
    return group > getBalanceGroup() && group <= getBalanceGroup() + getSliderPages().size();
}

/// Buttons in the list of the groups: the top group, the other groups with items, the colour balance and one for all
/// pages of sliders
unsigned countGroupButtons()
{
    const auto rows = countRows();
    unsigned buttons = 3;
    for(unsigned g = topGroup + 1; g < rows.size(); g++)
        buttons += rows[g] > 0 ? 1 : 0;
    return buttons;
}

/// The button of the groups that shows a group: the one of the prototypes for every page of sliders
unsigned getGroupButton(const unsigned group)
{
    return isSliderGroup(group) ? getSliderGroup(0) : group;
}

/// Rows of the page of a group: its items, with the colour balance the landscape, one per class, the sliders of the
/// opened one and the slots
unsigned getPageRows(const unsigned group, const unsigned openClass)
{
    if(group == getBalanceGroup())
        return 1 + colourBalance::NUM_CLASSES + (openClass < noClass ? colourBalance::NUM_PARAMS : 0)
               + colourBalance::SlotRows::NUM_ROWS;
    if(isSliderGroup(group))
        return static_cast<unsigned>(1 + getSliderPages()[group - getSliderGroup(0)].values.size());
    return countRows()[group] + (group == topGroup ? numExtraTopRows : 0);
}

/// Width of the names of the rows of a group
int getLabelWidth(const unsigned group)
{
    unsigned width = minLabelWidth;
    for(const menu::Item& item : menu::getItems())
    {
        if(getGroupOf(item) == group)
            width = std::max(width, NormalFont->getWidth(menu::getLabel(item)) + 12);
    }
    if(isSliderGroup(group))
    {
        for(const char* name : getSliderPages()[group - getSliderGroup(0)].names)
            width = std::max(width, NormalFont->getWidth(_(name)) + 24);
        // The list of the pages above the names: the widest title and the button of the list
        for(const SliderPage& page : getSliderPages())
            width = std::max(width, NormalFont->getWidth(_(page.title)) + ctrlHeight + 20);
    }
    // The names of the values of the colour balance are indented below their class
    if(group == getBalanceGroup())
    {
        for(unsigned p = 0; p < colourBalance::NUM_PARAMS; p++)
        {
            const std::string name = colourBalance::getParamName(static_cast<colourBalance::Param>(p));
            width = std::max(width, balanceNameIndent + NormalFont->getWidth(name) + 12);
        }
    }
    return static_cast<int>(width);
}

int getStagesX(const unsigned group)
{
    return contentX + getLabelWidth(group);
}

/// The window is as high as the group shown needs and as wide as its widest row
Extent getWindowSize(const unsigned group, const unsigned openClass)
{
    const unsigned rows = std::max(getPageRows(group, openClass), countGroupButtons());
    const unsigned bottom = top + rows * rowHeight + 8;
    // Room for the widest row of stage buttons (at least 5 numbered stages) or for the slider of the colour balance
    unsigned stagesWidth = minStageButtons * (menuRows::LEVEL_BUTTON_WIDTH + menuRows::BUTTON_SPACING);
    if(group == getBalanceGroup() || isSliderGroup(group))
        stagesWidth = std::max(stagesWidth, balanceSliderSize.x + 10 + balanceValueWidth);
    for(const menu::Item& item : menu::getItems())
    {
        if(getGroupOf(item) == group)
            stagesWidth = std::max(stagesWidth, menuRows::getStagesWidth(item));
    }
    return Extent(getStagesX(group) + stagesWidth + right, bottom + ctrlHeight + 12);
}

/// At the right edge of the screen, unless the user has put the window somewhere
DrawPoint getStartPos()
{
    const auto it = SETTINGS.windows.persistentSettings.find(CGI_GRAPHICS_MOD);
    if(it != SETTINGS.windows.persistentSettings.cend() && it->second.lastPos.isValid())
        return IngameWindow::posLastOrCenter;
    const Extent screen = VIDEODRIVER.getRenderSize();
    const Extent size = getWindowSize(lastGroup, lastClass);
    return DrawPoint(std::max(0, static_cast<int>(screen.x) - static_cast<int>(size.x) - screenMargin), screenMargin);
}

/// Name of a graphics set in the menu
std::string getSetLabel(const landscapeChoice::Entry& entry)
{
    if(entry.isOriginal())
        return _("Original");
    return entry.hdPackage ? hdSetPrefix + menuRows::getPackageLabel(*entry.hdPackage) : entry.packName;
}

int getBalanceMin(colourBalance::Param param)
{
    return graphicsMod::reg::entry(colourBalance::getKey(colourBalance::Class::Building, param)).minValue;
}

unsigned getBalanceMax(colourBalance::Param param)
{
    return static_cast<unsigned>(
      graphicsMod::reg::entry(colourBalance::getKey(colourBalance::Class::Building, param)).maxValue
      - getBalanceMin(param));
}

int getSliderMin(const graphicsMod::reg::Key key)
{
    return graphicsMod::reg::entry(key).minValue;
}

/// The value of a slider in the unit of its row of the register (its key ends in it, the units read the same in every
/// language)
std::string getSliderText(const graphicsMod::reg::Key key, const int value)
{
    const std::string name = graphicsMod::reg::entry(key).key;
    const auto endsWith = [&name](const std::string& unit) {
        return name.size() > unit.size() && name.compare(name.size() - unit.size(), unit.size(), unit) == 0;
    };
    if(endsWith("_px"))
        return helpers::toString(value) + " px";
    if(endsWith("_deg"))
        return helpers::toString(value) + " \u00b0";
    if(endsWith("_nodes_s"))
        return helpers::toString(value) + " " + _("nodes") + "/s";
    if(endsWith("_ms"))
        return helpers::toString(value) + " ms";
    if(endsWith("_percent"))
        return helpers::toString(value) + " %";
    if(endsWith("_s"))
        return helpers::toString(value) + " s";
    if(endsWith("_nodes"))
        return helpers::toString(value) + " " + _("nodes");
    return helpers::toString(value);
}

ctrlGroup& getPage(Window& wnd, unsigned group)
{
    return *wnd.getCtrl<ctrlGroup>(ID_grpCategory + group);
}

ctrlOptionGroup* getRowGroup(Window& wnd, unsigned index)
{
    return getPage(wnd, getGroupOf(menu::getItems()[index])).getCtrl<ctrlOptionGroup>(ID_grpRow + index);
}

ctrlText* getRowText(Window& wnd, unsigned index)
{
    return getPage(wnd, getGroupOf(menu::getItems()[index])).getCtrl<ctrlText>(ID_txtRow + index);
}

} // namespace

iwGraphicsMod::iwGraphicsMod()
    : IngameWindow(CGI_GRAPHICS_MOD, getStartPos(), getWindowSize(lastGroup, lastClass),
                   _("Graphics mod (development)"), LOADER.getImageN("resource", 41)),
      shownGroup_(lastGroup), openClass_(lastClass), isSeeThrough_(false)
{
    landscapeChoice::findPacks();
    sets_ = landscapeChoice::getEntries();
    const auto& items = menu::getItems();
    const auto& groupNames = menu::getGroups();
    const auto rows = countRows();
    const int stagesX = getStagesX(topGroup);

    // Page of the top group: its items, the graphics set and the ground textures
    ctrlGroup* basics = addGroup(ID_grpCategory + topGroup);
    basics->setVisible(false);
    DrawPoint pos(contentX, top);
    for(unsigned i = 0; i < items.size(); i++)
    {
        if(getGroupOf(items[i]) != topGroup)
            continue;
        addRow(*basics, i, pos);
        pos.y += rowHeight;
    }
    const Extent packageChoiceSize(getWindowSize(topGroup, openClass_).x - right - stagesX, ctrlHeight);
    basics->addText(ID_txtPackage, pos + DrawPoint(0, 4), _("Graphics set"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* packages = basics->addComboBox(ID_cbPackage, DrawPoint(stagesX, pos.y), packageChoiceSize,
                                                 TextureColor::Grey, NormalFont, packageListHeight);
    for(const landscapeChoice::Entry& entry : sets_)
        packages->addItem(getSetLabel(entry));
    pos.y += rowHeight;
    basics->addText(ID_txtGround, pos + DrawPoint(0, 4), _("Ground textures"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* grounds = basics->addComboBox(ID_cbGround, DrawPoint(stagesX, pos.y), packageChoiceSize,
                                                TextureColor::Grey, NormalFont, packageListHeight);
    grounds->addItem(_("Original"));
    for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
        grounds->addItem(menuRows::getPackageLabel(*package));
    // Stands in for the list while the set of the landscape has no use for ground textures
    basics->addTextDeepening(ID_txtGroundHeldBack, DrawPoint(stagesX, pos.y), packageChoiceSize, TextureColor::Grey,
                             _("Original"), NormalFont, COLOR_GREY);

    // Groups on the left, the page of the one shown on the right
    ctrlOptionGroup* groups = addOptionGroup(ID_grpGroups, GroupSelectType::Check);
    std::vector<DrawPoint> rowPos(groupNames.size(), DrawPoint(contentX, top));
    DrawPoint groupPos(left, top);
    groups->addTextButton(ID_btGroup0 + topGroup, groupPos, groupButtonSize, TextureColor::Green2, _("Basics"),
                          NormalFont);
    groupPos.y += rowHeight;
    for(unsigned g = topGroup + 1; g < groupNames.size(); g++)
    {
        if(rows[g] == 0)
            continue;
        groups->addTextButton(ID_btGroup0 + g, groupPos, groupButtonSize, TextureColor::Green2,
                              menu::getGroupName(groupNames[g]), NormalFont);
        addGroup(ID_grpCategory + g)->setVisible(false);
        groupPos.y += rowHeight;
    }
    for(unsigned i = 0; i < items.size(); i++)
    {
        const unsigned g = getGroupOf(items[i]);
        if(g == topGroup)
            continue;
        addRow(getPage(*this, g), i, rowPos[g]);
        rowPos[g].y += rowHeight;
    }

    addColourBalance(groups, groupPos, DrawPoint(contentX, top));
    groupPos.y += rowHeight;
    addSliderPages(groups, groupPos);

    const int bottom = getSize().y - ctrlHeight - 12;
    addTextButton(ID_btDefaults, DrawPoint(left, bottom), groupButtonSize, TextureColor::Red1, _("Defaults"),
                  NormalFont, _("All saved switches to their default"));
    addTextButton(ID_btConsole, DrawPoint(contentX, bottom), groupButtonSize, TextureColor::Grey, _("Set switches..."),
                  NormalFont, _("Type key=value, also for switches without an item here. Saved in [graphics_mod]"));
    addText(ID_txtHint, DrawPoint(contentX + groupButtonSize.x + 10, bottom + 4), _("Acts at once, is saved"),
            COLOR_GREY, FontStyle{}, NormalFont);

    if(getCtrl<ctrlGroup>(ID_grpCategory + shownGroup_) == nullptr)
        shownGroup_ = topGroup;
    groups->setSelection(ID_btGroup0 + getGroupButton(shownGroup_));
    showGroup(shownGroup_);
    updateRows();
}

iwGraphicsMod::~iwGraphicsMod() = default;

void iwGraphicsMod::addColourBalance(ctrlOptionGroup* groups, const DrawPoint& buttonPos, DrawPoint pos)
{
    const unsigned group = getBalanceGroup();
    const int stagesX = getStagesX(group);
    groups->addTextButton(ID_btGroup0 + group, buttonPos, groupButtonSize, TextureColor::Green2, _("Colour balance"),
                          NormalFont);
    ctrlGroup* page = addGroup(ID_grpCategory + group);
    page->setVisible(false);
    // The values shown and set are those of the landscape of the game
    page->addText(ID_txtBalanceLandscape, pos,
                  helpers::format(_("Values of the landscape: %1%"),
                                  colourBalance::getLandscapeName(colourBalance::getLandscape())),
                  COLOR_YELLOW, FontStyle{}, NormalFont);
    for(unsigned c = 0; c < colourBalance::NUM_CLASSES; c++)
    {
        const auto cls = static_cast<colourBalance::Class>(c);
        // The position of the controls follows from the class opened (layoutBalance)
        page->addTextButton(ID_btBalanceClass + c, pos, Extent(stagesX - contentX - 4, ctrlHeight), TextureColor::Grey,
                            colourBalance::getClassName(cls), NormalFont, _("Show the sliders of the class"));
        page->addTextButton(ID_btBalanceSuggest + c, pos, balanceButtonSize, TextureColor::Green1, _("Measured start"),
                            NormalFont,
                            _("Values that bring the class to the measured target: a start for fine tuning"));
        page->addTextButton(ID_btBalanceReset + c, pos, Extent(balanceResetWidth, ctrlHeight), TextureColor::Red1, "0",
                            NormalFont, _("All four values of the class neutral"));
        for(unsigned p = 0; p < colourBalance::NUM_PARAMS; p++)
        {
            const auto param = static_cast<colourBalance::Param>(p);
            const unsigned index = c * colourBalance::NUM_PARAMS + p;
            page->addText(ID_txtBalanceName + 10 * c + 1 + p, pos, colourBalance::getParamName(param), COLOR_YELLOW,
                          FontStyle{}, NormalFont);
            page->addProgress(ID_pgBalance + index, pos, balanceSliderSize, TextureColor::Grey, 139, 138,
                              static_cast<unsigned short>(getBalanceMax(param)),
                              graphicsMod::reg::entry(colourBalance::getKey(cls, param)).key);
            page->addText(ID_txtBalanceValue + index, pos, "", COLOR_WHITE, FontStyle{}, NormalFont);
        }
    }
    slotRows_ = std::make_unique<colourBalance::SlotRows>(*page, ID_balanceSlots,
                                                          RTTRCONFIG.expandPath(colourBalance::SLOTS_FILE));
    layoutBalance();
}

void iwGraphicsMod::addSliderPages(ctrlOptionGroup* groups, const DrawPoint& buttonPos)
{
    groups->addTextButton(ID_btGroup0 + getSliderGroup(0), buttonPos, groupButtonSize, TextureColor::Green2,
                          _("Prototypes"), NormalFont);
    for(unsigned p = 0; p < getSliderPages().size(); p++)
    {
        const SliderPage& sp = getSliderPages()[p];
        RTTR_Assert(sp.values.size() <= sliderIdStride);
        const unsigned group = getSliderGroup(p);
        const int stagesX = getStagesX(group);
        ctrlGroup* page = addGroup(ID_grpCategory + group);
        page->setVisible(false);
        DrawPoint pos(contentX, top);
        ctrlComboBox* choice = page->addComboBox(ID_cbSliderPage, pos, Extent(getLabelWidth(group) - 8, ctrlHeight),
                                                 TextureColor::Grey, NormalFont, sliderPageListHeight);
        for(const SliderPage& other : getSliderPages())
            choice->addItem(_(other.title));
        choice->setSelection(p);
        page->addTextButton(ID_btSliderToggle + p, DrawPoint(stagesX, pos.y),
                            Extent(menuRows::ON_OFF_BUTTON_WIDTH, ctrlHeight), TextureColor::Grey, "", NormalFont,
                            graphicsMod::reg::entry(sp.toggle).key);
        for(unsigned v = 0; v < sp.values.size(); v++)
        {
            pos.y += rowHeight;
            const graphicsMod::reg::Entry& e = graphicsMod::reg::entry(sp.values[v]);
            page->addText(ID_txtSliderName + sliderIdStride * p + v, pos + DrawPoint(12, 4), _(sp.names[v]),
                          COLOR_YELLOW, FontStyle{}, NormalFont);
            page->addProgress(ID_pgSlider + sliderIdStride * p + v, DrawPoint(stagesX, pos.y), balanceSliderSize,
                              TextureColor::Grey, 139, 138, static_cast<unsigned short>(e.maxValue - e.minValue),
                              e.key);
            page->addText(ID_txtSliderValue + sliderIdStride * p + v,
                          DrawPoint(stagesX + balanceSliderSize.x + 10, pos.y + 4), "", COLOR_WHITE, FontStyle{},
                          NormalFont);
        }
    }
}

void iwGraphicsMod::updateSliderPages()
{
    for(unsigned p = 0; p < getSliderPages().size(); p++)
    {
        const SliderPage& sp = getSliderPages()[p];
        auto& page = getPage(*this, getSliderGroup(p));
        const bool isOn = graphicsMod::reg::value(sp.toggle) != 0;
        auto* toggle = page.getCtrl<ctrlTextButton>(ID_btSliderToggle + p);
        toggle->setText(isOn ? _("On") : _("Off"));
        toggle->setTexture(isOn ? TextureColor::Green1 : TextureColor::Grey);
        for(unsigned v = 0; v < sp.values.size(); v++)
        {
            const int value = graphicsMod::reg::value(sp.values[v]);
            page.getCtrl<ctrlProgress>(ID_pgSlider + sliderIdStride * p + v)
              ->setPosition(static_cast<unsigned short>(value - getSliderMin(sp.values[v])));
            auto* text = page.getCtrl<ctrlText>(ID_txtSliderValue + sliderIdStride * p + v);
            text->setText(getSliderText(sp.values[v], value));
            text->setTextColor(isOn ? COLOR_YELLOW : COLOR_GREY);
        }
    }
}

void iwGraphicsMod::setSliderValue(const graphicsMod::reg::Key key, const int value)
{
    const switches::Switch* sw = switches::find(graphicsMod::reg::entry(key).key);
    RTTR_Assert(sw);
    switches::set(*sw, SETTINGS.getGraphicsMod(), static_cast<unsigned>(value));
    SETTINGS.save();
    updateSliderPages();
}

void iwGraphicsMod::layoutBalance()
{
    const int stagesX = getStagesX(getBalanceGroup());
    auto& page = getPage(*this, getBalanceGroup());
    int y = top;
    page.getCtrl<Window>(ID_txtBalanceLandscape)->setPos(DrawPoint(contentX, y + 4));
    y += rowHeight;
    for(unsigned c = 0; c < colourBalance::NUM_CLASSES; c++)
    {
        const bool isOpen = c == openClass_;
        const auto cls = static_cast<colourBalance::Class>(c);
        auto* name = page.getCtrl<ctrlTextButton>(ID_btBalanceClass + c);
        name->setPos(DrawPoint(contentX, y));
        name->setText((isOpen ? "- " : "+ ") + colourBalance::getClassName(cls));
        page.getCtrl<Window>(ID_btBalanceSuggest + c)->setPos(DrawPoint(stagesX, y));
        page.getCtrl<Window>(ID_btBalanceReset + c)->setPos(DrawPoint(stagesX + balanceButtonSize.x + 4, y));
        y += rowHeight;
        for(unsigned p = 0; p < colourBalance::NUM_PARAMS; p++)
        {
            const unsigned index = c * colourBalance::NUM_PARAMS + p;
            page.getCtrl<Window>(ID_txtBalanceName + 10 * c + 1 + p)
              ->setPos(DrawPoint(contentX + static_cast<int>(balanceNameIndent), y + 4));
            page.getCtrl<Window>(ID_pgBalance + index)->setPos(DrawPoint(stagesX, y));
            page.getCtrl<Window>(ID_txtBalanceValue + index)
              ->setPos(DrawPoint(stagesX + balanceSliderSize.x + 10, y + 4));
            for(const unsigned id :
                {ID_txtBalanceName + 10 * c + 1 + p, ID_pgBalance + index, ID_txtBalanceValue + index})
                page.getCtrl<Window>(id)->setVisible(isOpen);
            if(isOpen)
                y += rowHeight;
        }
    }
    slotRows_->setPos(DrawPoint(contentX, y), stagesX, rowHeight);
}

void iwGraphicsMod::updateColourBalance()
{
    auto* page = getCtrl<ctrlGroup>(ID_grpCategory + getBalanceGroup());
    for(unsigned c = 0; c < colourBalance::NUM_CLASSES; c++)
    {
        for(unsigned p = 0; p < colourBalance::NUM_PARAMS; p++)
        {
            const auto param = static_cast<colourBalance::Param>(p);
            const unsigned index = c * colourBalance::NUM_PARAMS + p;
            const int value = colourBalance::getValue(static_cast<colourBalance::Class>(c), param);
            page->getCtrl<ctrlProgress>(ID_pgBalance + index)
              ->setPosition(static_cast<unsigned short>(value - getBalanceMin(param)));
            auto* text = page->getCtrl<ctrlText>(ID_txtBalanceValue + index);
            text->setText(colourBalance::getValueText(param, value));
            text->setTextColor(value == 0 ? COLOR_GREY : COLOR_YELLOW);
        }
    }
}

void iwGraphicsMod::msgGroupProgressChange(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned short position)
{
    if(ctrl_id >= ID_pgSlider && ctrl_id < ID_pgSlider + sliderIdStride * getSliderPages().size())
    {
        const unsigned p = (ctrl_id - ID_pgSlider) / sliderIdStride;
        const unsigned v = (ctrl_id - ID_pgSlider) % sliderIdStride;
        if(v < getSliderPages()[p].values.size())
        {
            const graphicsMod::reg::Key key = getSliderPages()[p].values[v];
            setSliderValue(key, getSliderMin(key) + position);
        }
        if(VIDEODRIVER.isLeftDown())
            setSeeThrough(true);
        return;
    }
    if(ctrl_id < ID_pgBalance || ctrl_id >= ID_pgBalance + colourBalance::NUM_CLASSES * colourBalance::NUM_PARAMS)
        return;
    slotRows_->endComparison();
    const unsigned index = ctrl_id - ID_pgBalance;
    const auto param = static_cast<colourBalance::Param>(index % colourBalance::NUM_PARAMS);
    colourBalance::setValue(SETTINGS.getGraphicsMod(),
                            static_cast<colourBalance::Class>(index / colourBalance::NUM_PARAMS), param,
                            getBalanceMin(param) + position);
    SETTINGS.save();
    updateColourBalance();
    // A slider pressed lets the world show through until the button is released
    if(VIDEODRIVER.isLeftDown())
        setSeeThrough(true);
}

void iwGraphicsMod::msgGroupButtonClick(unsigned /*group_id*/, const unsigned ctrl_id)
{
    if(ctrl_id >= ID_btSliderToggle && ctrl_id < ID_btSliderToggle + getSliderPages().size())
    {
        const graphicsMod::reg::Key toggle = getSliderPages()[ctrl_id - ID_btSliderToggle].toggle;
        setSliderValue(toggle, graphicsMod::reg::value(toggle) != 0 ? 0 : graphicsMod::reg::entry(toggle).onValue);
        return;
    }
    if(ctrl_id >= ID_btBalanceClass && ctrl_id < ID_btBalanceClass + colourBalance::NUM_CLASSES)
    {
        const unsigned cls = ctrl_id - ID_btBalanceClass;
        openClass_ = lastClass = (cls == openClass_ ? noClass : cls);
        layoutBalance();
        relayout();
        return;
    }
    if(slotRows_->isOwnId(ctrl_id))
    {
        slotRows_->click(ctrl_id, SETTINGS.getGraphicsMod());
        SETTINGS.save();
        updateColourBalance();
        return;
    }
    const bool isSuggest = ctrl_id >= ID_btBalanceSuggest && ctrl_id < ID_btBalanceSuggest + colourBalance::NUM_CLASSES;
    const bool isReset = ctrl_id >= ID_btBalanceReset && ctrl_id < ID_btBalanceReset + colourBalance::NUM_CLASSES;
    if(!isSuggest && !isReset)
        return;
    slotRows_->endComparison();
    const auto cls = static_cast<colourBalance::Class>(ctrl_id - (isSuggest ? ID_btBalanceSuggest : ID_btBalanceReset));
    if(isSuggest)
        colourBalance::setSuggestion(SETTINGS.getGraphicsMod(), cls);
    else
        colourBalance::reset(SETTINGS.getGraphicsMod(), cls);
    SETTINGS.save();
    updateColourBalance();
}

void iwGraphicsMod::addRow(Window& parent, unsigned index, const DrawPoint& pos)
{
    menuRows::addRow(parent, ID_txtRow + index, ID_grpRow + index, menu::getItems()[index], pos,
                     getStagesX(getGroupOf(menu::getItems()[index])));
}

void iwGraphicsMod::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_grpGroups)
    {
        const unsigned group = selection - ID_btGroup0;
        showGroup(isSliderGroup(group) ? getSliderGroup(lastSliderPage) : group);
    } else if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection);
}

void iwGraphicsMod::msgGroupOptionGroupChange(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection);
}

void iwGraphicsMod::msgGroupComboSelectItem(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbPackage)
        selectSet(selection);
    else if(ctrl_id == ID_cbGround)
        selectGround(selection);
    else if(ctrl_id == ID_cbSliderPage && selection < getSliderPages().size())
        showGroup(getSliderGroup(selection));
}

void iwGraphicsMod::msgButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_btConsole)
    {
        WINDOWMANAGER.toggleWindow(std::make_unique<iwGraphicsModConsole>());
        return;
    }
    if(ctrl_id != ID_btDefaults)
        return;
    slotRows_->endComparison();
    switches::restoreDefaults(SETTINGS.getGraphicsMod());
    SETTINGS.save();
    updateRows();
}

bool iwGraphicsMod::msgLeftUp(const MouseCoords& mc)
{
    setSeeThrough(false);
    return IngameWindow::msgLeftUp(mc);
}

bool iwGraphicsMod::msgMouseMove(const MouseCoords& mc)
{
    // The button was released outside of the window
    if(isSeeThrough_ && !VIDEODRIVER.isLeftDown())
        setSeeThrough(false);
    return IngameWindow::msgMouseMove(mc);
}

void iwGraphicsMod::setSeeThrough(const bool seeThrough)
{
    isSeeThrough_ = seeThrough;
    setVisible(!seeThrough);
}

void iwGraphicsMod::msgPaintBefore()
{
    IngameWindow::msgPaintBefore();
    updateRows();
}

void iwGraphicsMod::setItem(const unsigned index, const unsigned value)
{
    menuRows::choose(menu::getItems()[index], value);
    updateRows();
}

void iwGraphicsMod::selectSet(const unsigned index)
{
    if(index < sets_.size() && landscapeChoice::select(sets_[index], SETTINGS.getGraphicsMod()))
        SETTINGS.save();
    updatePackageRows();
}

void iwGraphicsMod::selectGround(const unsigned index)
{
    if(menuRows::selectGround(index, SETTINGS.getGraphicsMod()))
        SETTINGS.save();
    updatePackageRows();
}

void iwGraphicsMod::showGroup(const unsigned group)
{
    shownGroup_ = lastGroup = group;
    if(isSliderGroup(group))
        lastSliderPage = group - getSliderGroup(0);
    for(unsigned g = topGroup; g <= getSliderGroup(static_cast<unsigned>(getSliderPages().size()) - 1); g++)
    {
        if(auto* grp = getCtrl<ctrlGroup>(ID_grpCategory + g))
            grp->setVisible(g == group);
    }
    relayout();
}

void iwGraphicsMod::relayout()
{
    // The right edge stays where it is
    const int rightEdge = getPos().x + static_cast<int>(getSize().x);
    resize(getWindowSize(shownGroup_, openClass_));
    if(getPos().x + static_cast<int>(getSize().x) != rightEdge)
        setPos(DrawPoint(std::max(0, rightEdge - static_cast<int>(getSize().x)), getPos().y));
    const int bottom = getSize().y - ctrlHeight - 12;
    getCtrl<Window>(ID_btDefaults)->setPos(DrawPoint(left, bottom));
    getCtrl<Window>(ID_btConsole)->setPos(DrawPoint(contentX, bottom));
    getCtrl<Window>(ID_txtHint)->setPos(DrawPoint(contentX + groupButtonSize.x + 10, bottom + 4));
    // Keep the window on the screen when it grows
    const DrawPoint pos = getPos();
    const int maxY = static_cast<int>(VIDEODRIVER.getRenderSize().y) - static_cast<int>(getSize().y);
    if(pos.y > maxY)
        setPos(DrawPoint(pos.x, std::max(0, maxY)));
}

void iwGraphicsMod::updateRows()
{
    const auto& items = menu::getItems();
    for(unsigned i = 0; i < items.size(); i++)
    {
        if(getGroupOf(items[i]) == shownGroup_)
            menuRows::updateRow(*getRowText(*this, i), *getRowGroup(*this, i), items[i]);
    }
    updatePackageRows();
    updateColourBalance();
    updateSliderPages();
}

void iwGraphicsMod::updatePackageRows()
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    auto& basics = getPage(*this, topGroup);
    menuRows::showChoice(*basics.getCtrl<ctrlComboBox>(ID_cbPackage), landscapeChoice::getCurrent(sets_, settings));
    // Something to choose from only with two sets or more
    basics.getCtrl<ctrlText>(ID_txtPackage)->setTextColor(sets_.size() > 1 ? COLOR_YELLOW : COLOR_GREY);

    const auto groundPackages = hdAssets::getGroundPackages();
    auto* grounds = basics.getCtrl<ctrlComboBox>(ID_cbGround);
    menuRows::showChoice(*grounds, menuRows::getGroundIndex());
    const bool isGroundUsable = !landscapeChoice::isHeldBack(settings);
    grounds->setVisible(isGroundUsable);
    auto* groundHeldBack = basics.getCtrl<ctrlTextDeepening>(ID_txtGroundHeldBack);
    groundHeldBack->setVisible(!isGroundUsable);
    groundHeldBack->setText(grounds->getSelectedText().value_or(""));
    basics.getCtrl<ctrlText>(ID_txtGround)
      ->setTextColor(isGroundUsable && !groundPackages.empty() ? COLOR_YELLOW : COLOR_GREY);
    auto* hint = getCtrl<ctrlText>(ID_txtHint);
    const std::string& failedPack = landscapeChoice::getFailedPack();
    hint->setText(failedPack.empty() ? _("Acts at once, is saved") :
                                       helpers::format(_("Texture pack %1% is damaged"), failedPack));
    hint->setTextColor(failedPack.empty() ? COLOR_GREY : COLOR_RED);
}
