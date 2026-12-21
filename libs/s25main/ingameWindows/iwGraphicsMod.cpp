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
#include "graphicsMod/NewLook.h"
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
    ID_btConsole,
    ID_btAllSettings,
    ID_txtPackage, // the choices of the packages on the overview
    ID_cbPackage,
    ID_txtGround,
    ID_cbGround,
    ID_txtGroundHeldBack,
    ID_grpCategory = 10, // + group: the page of a group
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
    ID_txtOverviewRow = 3000,      // + index in menu::getOverview()
    ID_grpOverviewRow = 3100,      // + index in menu::getOverview()
    ID_txtCheckRow = 3200,         // + index in menu::getPrototypesToCheck()
    ID_grpCheckRow = 3500,         // + index in menu::getPrototypesToCheck()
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
constexpr Extent groupButtonSize(140, ctrlHeight);
constexpr int contentX = left + groupButtonSize.x + 12;
/// Room right of the names of the rows, at least
constexpr unsigned minLabelWidth = 120;
/// The window has room for at least this many numbered stage buttons in a row
constexpr unsigned minStageButtons = 5;
constexpr int right = left;
constexpr int screenMargin = 12;
/// First group of the menu: the general settings
constexpr unsigned topGroup = 0;
/// The buttons of the groups of all settings below the first buttons are indented by this
constexpr int allSettingsIndent = 10;
constexpr Extent allSettingsButtonSize(groupButtonSize.x - allSettingsIndent, ctrlHeight);
/// Rows of the overview besides its items: the graphics set and the ground textures
constexpr unsigned numExtraOverviewRows = 2;
/// Buttons of the list of the groups always shown: the overview, the prototypes to check and the one that shows the
/// buttons of all settings
constexpr unsigned numFirstButtons = 3;
/// Class of the colour balance without its sliders shown
constexpr unsigned noClass = colourBalance::NUM_CLASSES;
/// Height of the opened list of a package choice
constexpr unsigned short packageListHeight = 150;
/// Height of the opened list of the pages of sliders
constexpr unsigned short sliderPageListHeight = 200;
/// In front of the name of an HD package in the list of graphics sets, the same in every language
constexpr const char* hdSetPrefix = "(HD) ";

/// The page and the class of the colour balance shown last, kept for the next time the window opens (noGroup: the
/// overview, its index is known only with the pages of values)
constexpr unsigned noGroup = ~0u;
unsigned lastGroup = noGroup;
/// The buttons of all settings are shown, kept for the next time the window opens
bool areAllSettingsShown = false;
unsigned lastClass = 0;
/// The page of sliders shown last, shown again by the button of the prototypes
unsigned lastSliderPage = 0;

unsigned getGroupOf(const menu::Item& item)
{
    return menu::getGroupIndex(item.group);
}

/// Rows per group: the items shown on the page of their group
std::vector<unsigned> countRows()
{
    std::vector<unsigned> rows(menu::getGroups().size(), 0u);
    for(const menu::Item& item : menu::getItems())
    {
        if(menu::isShownInGroup(item))
            ++rows[getGroupOf(item)];
    }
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
    return group > getBalanceGroup() && group <= getBalanceGroup() + menu::getValuePages().size();
}

/// Page of the overview and of the prototypes to check: the ones after the pages of values
unsigned getOverviewGroup()
{
    return getSliderGroup(static_cast<unsigned>(menu::getValuePages().size()));
}

unsigned getCheckGroup()
{
    return getOverviewGroup() + 1;
}

unsigned getLastGroup()
{
    return lastGroup == noGroup ? getOverviewGroup() : lastGroup;
}

/// Items on the page of the overview or of the prototypes to check, else nullptr
const std::vector<menu::Item>* getPageItems(const unsigned group)
{
    if(group == getOverviewGroup())
        return &menu::getOverview();
    if(group == getCheckGroup())
        return &menu::getPrototypesToCheck();
    return nullptr;
}

/// Buttons in the list of the groups: the first ones and, with all settings shown, the groups with items, the colour
/// balance and one for all pages of sliders
unsigned countGroupButtons()
{
    if(!areAllSettingsShown)
        return numFirstButtons;
    const auto rows = countRows();
    unsigned buttons = numFirstButtons + 2;
    for(unsigned g = topGroup; g < rows.size(); g++)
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
        return static_cast<unsigned>(1 + menu::getValuePages()[group - getSliderGroup(0)].values.size());
    if(group == getOverviewGroup())
        return static_cast<unsigned>(menu::getOverview().size()) + numExtraOverviewRows;
    if(group == getCheckGroup())
        return static_cast<unsigned>(menu::getPrototypesToCheck().size());
    return countRows()[group];
}

/// Items with a row on the page of a group
std::vector<menu::Item> getItemsOf(const unsigned group)
{
    if(const auto* items = getPageItems(group))
        return *items;
    std::vector<menu::Item> items;
    for(const menu::Item& item : menu::getItems())
    {
        if(getGroupOf(item) == group && menu::isShownInGroup(item))
            items.push_back(item);
    }
    return items;
}

/// Width of the names of the rows of a group
int getLabelWidth(const unsigned group)
{
    unsigned width = minLabelWidth;
    for(const menu::Item& item : getItemsOf(group))
        width = std::max(width, NormalFont->getWidth(menu::getLabel(item)) + 12);
    if(isSliderGroup(group))
    {
        for(const char* name : menu::getValuePages()[group - getSliderGroup(0)].names)
            width = std::max(width, NormalFont->getWidth(_(name)) + 24);
        // The list of the pages above the names: the widest title and the button of the list
        for(const menu::ValuePage& page : menu::getValuePages())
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
    for(const menu::Item& item : getItemsOf(group))
        stagesWidth = std::max(stagesWidth, menuRows::getStagesWidth(item));
    return Extent(getStagesX(group) + stagesWidth + right, bottom + ctrlHeight + 12);
}

/// At the right edge of the screen, unless the user has put the window somewhere
DrawPoint getStartPos()
{
    const auto it = SETTINGS.windows.persistentSettings.find(CGI_GRAPHICS_MOD);
    if(it != SETTINGS.windows.persistentSettings.cend() && it->second.lastPos.isValid())
        return IngameWindow::posLastOrCenter;
    const Extent screen = VIDEODRIVER.getRenderSize();
    const Extent size = getWindowSize(getLastGroup(), lastClass);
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
    : IngameWindow(CGI_GRAPHICS_MOD, getStartPos(), getWindowSize(getLastGroup(), lastClass),
                   _("Graphics mod (development)"), LOADER.getImageN("resource", 41)),
      shownGroup_(getLastGroup()), openClass_(lastClass), isSeeThrough_(false)
{
    landscapeChoice::findPacks();
    sets_ = landscapeChoice::getEntries();
    const auto& items = menu::getItems();
    const auto& groupNames = menu::getGroups();
    const auto rows = countRows();

    addOverview();
    addCheckList();

    // The overview and the prototypes to check on the left, below them the button that shows the groups of all
    // settings; the page of the one shown on the right
    ctrlOptionGroup* groups = addOptionGroup(ID_grpGroups, GroupSelectType::Check);
    DrawPoint groupPos(left, top);
    groups->addTextButton(ID_btGroup0 + getOverviewGroup(), groupPos, groupButtonSize, TextureColor::Green2,
                          _("Overview"), NormalFont);
    groupPos.y += rowHeight;
    groups->addTextButton(ID_btGroup0 + getCheckGroup(), groupPos, groupButtonSize, TextureColor::Green2,
                          _("Prototypes to check"), NormalFont, _("The prototypes, the newest first"));
    groupPos.y += rowHeight;
    addTextButton(ID_btAllSettings, groupPos, groupButtonSize, TextureColor::Grey, "", NormalFont,
                  _("Shows or hides the groups of all settings"));
    groupPos += DrawPoint(allSettingsIndent, rowHeight);
    std::vector<DrawPoint> rowPos(groupNames.size(), DrawPoint(contentX, top));
    for(unsigned g = topGroup; g < groupNames.size(); g++)
    {
        if(rows[g] == 0)
            continue;
        groups->addTextButton(ID_btGroup0 + g, groupPos, allSettingsButtonSize, TextureColor::Green2,
                              menu::getGroupName(groupNames[g]), NormalFont);
        addGroup(ID_grpCategory + g)->setVisible(false);
        groupPos.y += rowHeight;
    }
    for(unsigned i = 0; i < items.size(); i++)
    {
        if(!menu::isShownInGroup(items[i]))
            continue;
        const unsigned g = getGroupOf(items[i]);
        addRow(getPage(*this, g), i, rowPos[g]);
        rowPos[g].y += rowHeight;
    }

    addColourBalance(groups, groupPos, DrawPoint(contentX, top));
    groupPos.y += rowHeight;
    addSliderPages(groups, groupPos);

    const int bottom = getSize().y - ctrlHeight - 12;
    addTextButton(ID_btDefaults, DrawPoint(left, bottom), groupButtonSize, TextureColor::Red1, _("Defaults"),
                  NormalFont,
                  _("All saved switches to the recommended look (without a package of the mod: the original)"));
    addTextButton(ID_btConsole, DrawPoint(contentX, bottom), groupButtonSize, TextureColor::Grey, _("Set switches..."),
                  NormalFont, _("Type key=value, also for switches without an item here. Saved in [graphics_mod]"));
    addText(ID_txtHint, DrawPoint(contentX + groupButtonSize.x + 10, bottom + 4), _("Acts at once, is saved"),
            COLOR_GREY, FontStyle{}, NormalFont);

    if(getCtrl<ctrlGroup>(ID_grpCategory + shownGroup_) == nullptr)
        shownGroup_ = getOverviewGroup();
    // A page of all settings shown last shows their groups again
    showAllSettings(areAllSettingsShown || getPageItems(shownGroup_) == nullptr);
    groups->setSelection(ID_btGroup0 + getGroupButton(shownGroup_));
    showGroup(shownGroup_);
    updateRows();
}

iwGraphicsMod::~iwGraphicsMod() = default;

void iwGraphicsMod::addOverview()
{
    const unsigned group = getOverviewGroup();
    const int stagesX = getStagesX(group);
    ctrlGroup* page = addGroup(ID_grpCategory + group);
    page->setVisible(false);
    DrawPoint pos(contentX, top);
    const auto& items = menu::getOverview();
    for(unsigned i = 0; i < items.size(); i++)
    {
        menuRows::addRow(*page, ID_txtOverviewRow + i, ID_grpOverviewRow + i, items[i], pos, stagesX);
        pos.y += rowHeight;
    }
    const Extent packageChoiceSize(getWindowSize(group, openClass_).x - right - stagesX, ctrlHeight);
    page->addText(ID_txtPackage, pos + DrawPoint(0, 4), _("Graphics set"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* packages = page->addComboBox(ID_cbPackage, DrawPoint(stagesX, pos.y), packageChoiceSize,
                                               TextureColor::Grey, NormalFont, packageListHeight);
    for(const landscapeChoice::Entry& entry : sets_)
        packages->addItem(getSetLabel(entry));
    pos.y += rowHeight;
    page->addText(ID_txtGround, pos + DrawPoint(0, 4), _("Ground textures"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* grounds = page->addComboBox(ID_cbGround, DrawPoint(stagesX, pos.y), packageChoiceSize,
                                              TextureColor::Grey, NormalFont, packageListHeight);
    grounds->addItem(_("Original"));
    for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
        grounds->addItem(menuRows::getPackageLabel(*package));
    // Stands in for the list while the set of the landscape has no use for ground textures
    page->addTextDeepening(ID_txtGroundHeldBack, DrawPoint(stagesX, pos.y), packageChoiceSize, TextureColor::Grey,
                           _("Original"), NormalFont, COLOR_GREY);
}

void iwGraphicsMod::addCheckList()
{
    const unsigned group = getCheckGroup();
    const int stagesX = getStagesX(group);
    ctrlGroup* page = addGroup(ID_grpCategory + group);
    page->setVisible(false);
    DrawPoint pos(contentX, top);
    const auto& items = menu::getPrototypesToCheck();
    RTTR_Assert(items.size() <= ID_grpCheckRow - ID_txtCheckRow);
    for(unsigned i = 0; i < items.size(); i++)
    {
        menuRows::addRow(*page, ID_txtCheckRow + i, ID_grpCheckRow + i, items[i], pos, stagesX);
        pos.y += rowHeight;
    }
}

void iwGraphicsMod::showAllSettings(const bool shown)
{
    areAllSettingsShown = shown;
    for(ctrlButton* button : getCtrl<ctrlOptionGroup>(ID_grpGroups)->getCtrls<ctrlButton>())
    {
        const unsigned group = button->getID() - ID_btGroup0;
        button->setVisible(shown || getPageItems(group) != nullptr);
    }
    getCtrl<ctrlTextButton>(ID_btAllSettings)->setText((shown ? "- " : "+ ") + std::string(_("All settings")));
    // Every saved switch to its default only where all of them are shown
    getCtrl<Window>(ID_btDefaults)->setVisible(shown);
}

void iwGraphicsMod::addColourBalance(ctrlOptionGroup* groups, const DrawPoint& buttonPos, DrawPoint pos)
{
    const unsigned group = getBalanceGroup();
    const int stagesX = getStagesX(group);
    groups->addTextButton(ID_btGroup0 + group, buttonPos, allSettingsButtonSize, TextureColor::Green2,
                          _("Colour balance"), NormalFont);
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
    groups->addTextButton(ID_btGroup0 + getSliderGroup(0), buttonPos, allSettingsButtonSize, TextureColor::Green2,
                          _("Fine values"), NormalFont, _("Values in units of the prototypes and features"));
    for(unsigned p = 0; p < menu::getValuePages().size(); p++)
    {
        const menu::ValuePage& sp = menu::getValuePages()[p];
        RTTR_Assert(sp.values.size() <= sliderIdStride);
        const unsigned group = getSliderGroup(p);
        const int stagesX = getStagesX(group);
        ctrlGroup* page = addGroup(ID_grpCategory + group);
        page->setVisible(false);
        DrawPoint pos(contentX, top);
        ctrlComboBox* choice = page->addComboBox(ID_cbSliderPage, pos, Extent(getLabelWidth(group) - 8, ctrlHeight),
                                                 TextureColor::Grey, NormalFont, sliderPageListHeight);
        for(const menu::ValuePage& other : menu::getValuePages())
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
    for(unsigned p = 0; p < menu::getValuePages().size(); p++)
    {
        const menu::ValuePage& sp = menu::getValuePages()[p];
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
    if(ctrl_id >= ID_pgSlider && ctrl_id < ID_pgSlider + sliderIdStride * menu::getValuePages().size())
    {
        const unsigned p = (ctrl_id - ID_pgSlider) / sliderIdStride;
        const unsigned v = (ctrl_id - ID_pgSlider) % sliderIdStride;
        if(v < menu::getValuePages()[p].values.size())
        {
            const graphicsMod::reg::Key key = menu::getValuePages()[p].values[v];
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
    if(ctrl_id >= ID_btSliderToggle && ctrl_id < ID_btSliderToggle + menu::getValuePages().size())
    {
        const graphicsMod::reg::Key toggle = menu::getValuePages()[ctrl_id - ID_btSliderToggle].toggle;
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
    const auto& overview = menu::getOverview();
    const auto& prototypes = menu::getPrototypesToCheck();
    if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection);
    else if(ctrl_id >= ID_grpOverviewRow && ctrl_id < ID_grpOverviewRow + overview.size())
        choose(overview[ctrl_id - ID_grpOverviewRow], selection);
    else if(ctrl_id >= ID_grpCheckRow && ctrl_id < ID_grpCheckRow + prototypes.size())
        choose(prototypes[ctrl_id - ID_grpCheckRow], selection);
}

void iwGraphicsMod::msgGroupComboSelectItem(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbPackage)
        selectSet(selection);
    else if(ctrl_id == ID_cbGround)
        selectGround(selection);
    else if(ctrl_id == ID_cbSliderPage && selection < menu::getValuePages().size())
        showGroup(getSliderGroup(selection));
}

void iwGraphicsMod::msgButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_btConsole)
    {
        WINDOWMANAGER.toggleWindow(std::make_unique<iwGraphicsModConsole>());
        return;
    }
    if(ctrl_id == ID_btAllSettings)
    {
        showAllSettings(!areAllSettingsShown);
        // Hidden with a page of them shown: back to the overview
        if(!areAllSettingsShown && getPageItems(shownGroup_) == nullptr)
        {
            getCtrl<ctrlOptionGroup>(ID_grpGroups)->setSelection(ID_btGroup0 + getOverviewGroup());
            showGroup(getOverviewGroup());
        } else
            relayout();
        return;
    }
    if(ctrl_id != ID_btDefaults)
        return;
    slotRows_->endComparison();
    graphicsMod::newLook::restoreDefaults(SETTINGS.getGraphicsMod());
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
    choose(menu::getItems()[index], value);
}

void iwGraphicsMod::choose(const menu::Item& item, const unsigned value)
{
    menuRows::choose(item, value);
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
    for(unsigned g = topGroup; g <= getCheckGroup(); g++)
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
    if(const auto* pageItems = getPageItems(shownGroup_))
    {
        const bool isOverview = shownGroup_ == getOverviewGroup();
        auto& page = getPage(*this, shownGroup_);
        for(unsigned i = 0; i < pageItems->size(); i++)
        {
            menuRows::updateRow(*page.getCtrl<ctrlText>((isOverview ? ID_txtOverviewRow : ID_txtCheckRow) + i),
                                *page.getCtrl<ctrlOptionGroup>((isOverview ? ID_grpOverviewRow : ID_grpCheckRow) + i),
                                (*pageItems)[i]);
        }
    }
    const auto& items = menu::getItems();
    for(unsigned i = 0; i < items.size(); i++)
    {
        if(getGroupOf(items[i]) == shownGroup_ && menu::isShownInGroup(items[i]))
            menuRows::updateRow(*getRowText(*this, i), *getRowGroup(*this, i), items[i]);
    }
    updatePackageRows();
    updateColourBalance();
    updateSliderPages();
}

void iwGraphicsMod::updatePackageRows()
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    auto& basics = getPage(*this, getOverviewGroup());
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
