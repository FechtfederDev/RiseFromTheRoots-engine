// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwGraphicsMod.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/MenuRows.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "hd/HdPackages.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwGraphicsModConsole.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <memory>
#include <mygettext/mygettext.h>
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
    ID_grpCategory = 10, // + group
    ID_txtRow = 100,     // + index of the item
    ID_grpRow = 1000,    // + index of the item, its buttons have the value of their stage as id
    ID_btGroup0 = 0,     // + group: the buttons of the groups
    ID_pgBalance = 2000, // + 4 * class + parameter: slider of the colour balance
    ID_txtBalanceName = 2100,
    ID_txtBalanceValue = 2200,
    ID_btBalanceSuggest = 2300, // + class
    ID_btBalanceReset = 2310    // + class
};

constexpr unsigned rowHeight = 25;
/// Rows of the colour balance: per class a row with its buttons and a slider for every parameter
constexpr unsigned balanceRows = colourBalance::NUM_CLASSES * (1 + colourBalance::NUM_PARAMS);
constexpr Extent balanceSliderSize(190, menuRows::CTRL_HEIGHT);
constexpr Extent balanceButtonSize(110, menuRows::CTRL_HEIGHT);
constexpr unsigned balanceResetWidth = 30;
constexpr unsigned ctrlHeight = menuRows::CTRL_HEIGHT;
constexpr int left = 15;
constexpr int top = 30;
constexpr Extent groupButtonSize(125, ctrlHeight);
constexpr int contentX = left + groupButtonSize.x + 12;
constexpr int stagesX = contentX + 235;
/// The window has room for at least this many numbered stage buttons in a row
constexpr unsigned minStageButtons = 5;
constexpr int right = left;
/// Group shown above the others (Neue Optik, Farbwelt)
constexpr unsigned topGroup = 0;
/// Rows of the top group besides the items of the menu: the graphics set and the ground textures
constexpr unsigned numExtraTopRows = 2;
/// Height of the opened list of a package choice
constexpr unsigned short packageListHeight = 150;
/// In front of the name of an HD package in the list of graphics sets, the same in every language
constexpr const char* hdSetPrefix = "(HD) ";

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

Extent getWindowSize()
{
    const auto rows = countRows();
    unsigned maxRows = 0, numGroups = 0;
    for(unsigned g = topGroup + 1; g < rows.size(); g++)
    {
        maxRows = std::max(maxRows, rows[g]);
        if(rows[g] > 0)
            numGroups++;
    }
    const unsigned contentTop = top + (rows[topGroup] + numExtraTopRows) * rowHeight + 10;
    // (the group of the colour balance comes after the groups of the menu)
    const unsigned bottom = contentTop + std::max({maxRows, numGroups + 1, balanceRows}) * rowHeight + 8;
    // Room for the widest row of stage buttons (at least 5 numbered stages)
    unsigned stagesWidth = minStageButtons * (menuRows::LEVEL_BUTTON_WIDTH + menuRows::BUTTON_SPACING);
    for(const menu::Item& item : menu::getItems())
        stagesWidth = std::max(stagesWidth, menuRows::getStagesWidth(item));
    return Extent(stagesX + stagesWidth + right, bottom + ctrlHeight + 12);
}

/// Name of a graphics set in the menu
std::string getSetLabel(const landscapeChoice::Entry& entry)
{
    if(entry.isOriginal())
        return _("Original");
    return entry.hdPackage ? hdSetPrefix + menuRows::getPackageLabel(*entry.hdPackage) : entry.packName;
}

/// Group of the colour balance: the one after the groups of the menu
unsigned getBalanceGroup()
{
    return static_cast<unsigned>(menu::getGroups().size());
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

ctrlOptionGroup* getRowGroup(Window& wnd, unsigned index)
{
    const menu::Item& item = menu::getItems()[index];
    if(getGroupOf(item) == topGroup)
        return wnd.getCtrl<ctrlOptionGroup>(ID_grpRow + index);
    return wnd.getCtrl<ctrlGroup>(ID_grpCategory + getGroupOf(item))->getCtrl<ctrlOptionGroup>(ID_grpRow + index);
}

ctrlText* getRowText(Window& wnd, unsigned index)
{
    const menu::Item& item = menu::getItems()[index];
    if(getGroupOf(item) == topGroup)
        return wnd.getCtrl<ctrlText>(ID_txtRow + index);
    return wnd.getCtrl<ctrlGroup>(ID_grpCategory + getGroupOf(item))->getCtrl<ctrlText>(ID_txtRow + index);
}

} // namespace

iwGraphicsMod::iwGraphicsMod()
    : IngameWindow(CGI_GRAPHICS_MOD, IngameWindow::posLastOrCenter, getWindowSize(), _("Graphics mod (development)"),
                   LOADER.getImageN("resource", 41)),
      shownGroup_(0)
{
    landscapeChoice::findPacks();
    sets_ = landscapeChoice::getEntries();
    const auto& items = menu::getItems();
    const auto& groupNames = menu::getGroups();
    const auto rows = countRows();

    // Items of the top group above the others
    DrawPoint pos(left, top);
    for(unsigned i = 0; i < items.size(); i++)
    {
        if(getGroupOf(items[i]) != topGroup)
            continue;
        addRow(*this, i, pos);
        pos.y += rowHeight;
    }
    const Extent packageChoiceSize(getSize().x - right - contentX, ctrlHeight);
    addText(ID_txtPackage, pos + DrawPoint(0, 4), _("Graphics set"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* packages = addComboBox(ID_cbPackage, DrawPoint(contentX, pos.y), packageChoiceSize,
                                         TextureColor::Grey, NormalFont, packageListHeight);
    for(const landscapeChoice::Entry& entry : sets_)
        packages->addItem(getSetLabel(entry));
    pos.y += rowHeight;
    addText(ID_txtGround, pos + DrawPoint(0, 4), _("Ground textures"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlComboBox* grounds = addComboBox(ID_cbGround, DrawPoint(contentX, pos.y), packageChoiceSize, TextureColor::Grey,
                                        NormalFont, packageListHeight);
    grounds->addItem(_("Original"));
    for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
        grounds->addItem(menuRows::getPackageLabel(*package));
    // Stands in for the list while the set of the landscape has no use for ground textures
    addTextDeepening(ID_txtGroundHeldBack, DrawPoint(contentX, pos.y), packageChoiceSize, TextureColor::Grey,
                     _("Original"), NormalFont, COLOR_GREY);
    pos.y += rowHeight;
    const int contentTop = pos.y + 10;

    // Groups on the left, their items on the right (one group shown)
    ctrlOptionGroup* groups = addOptionGroup(ID_grpGroups, GroupSelectType::Check);
    std::vector<DrawPoint> rowPos(groupNames.size());
    DrawPoint groupPos(left, contentTop);
    for(unsigned g = topGroup + 1; g < groupNames.size(); g++)
    {
        rowPos[g] = DrawPoint(contentX, contentTop);
        if(rows[g] == 0)
            continue;
        groups->addTextButton(ID_btGroup0 + g, groupPos, groupButtonSize, TextureColor::Green2,
                              menu::getGroupName(groupNames[g]), NormalFont);
        addGroup(ID_grpCategory + g)->setVisible(false);
        if(shownGroup_ == 0)
            shownGroup_ = g;
        groupPos.y += rowHeight;
    }
    for(unsigned i = 0; i < items.size(); i++)
    {
        const unsigned g = getGroupOf(items[i]);
        if(g == topGroup)
            continue;
        addRow(*getCtrl<ctrlGroup>(ID_grpCategory + g), i, rowPos[g]);
        rowPos[g].y += rowHeight;
    }

    addColourBalance(groups, groupPos, DrawPoint(contentX, contentTop));

    const int bottom = getSize().y - ctrlHeight - 12;
    addTextButton(ID_btDefaults, DrawPoint(left, bottom), groupButtonSize, TextureColor::Red1, _("Defaults"),
                  NormalFont, _("All saved switches to their default"));
    addTextButton(ID_btConsole, DrawPoint(contentX, bottom), groupButtonSize, TextureColor::Grey, _("Set switches..."),
                  NormalFont, _("Type key=value, also for switches without an item here. Saved in [graphics_mod]"));
    addText(ID_txtHint, DrawPoint(contentX + groupButtonSize.x + 10, bottom + 4), _("Acts at once, is saved"),
            COLOR_GREY, FontStyle{}, NormalFont);

    if(shownGroup_ != 0)
    {
        groups->setSelection(ID_btGroup0 + shownGroup_);
        showGroup(shownGroup_);
    }
    updateRows();
}

void iwGraphicsMod::addColourBalance(ctrlOptionGroup* groups, const DrawPoint& buttonPos, DrawPoint pos)
{
    const unsigned group = getBalanceGroup();
    groups->addTextButton(ID_btGroup0 + group, buttonPos, groupButtonSize, TextureColor::Green2, _("Colour balance"),
                          NormalFont);
    ctrlGroup* page = addGroup(ID_grpCategory + group);
    page->setVisible(false);
    for(unsigned c = 0; c < colourBalance::NUM_CLASSES; c++)
    {
        const auto cls = static_cast<colourBalance::Class>(c);
        page->addText(ID_txtBalanceName + 10 * c, pos + DrawPoint(0, 4), colourBalance::getClassName(cls), COLOR_YELLOW,
                      FontStyle{}, NormalFont);
        page->addTextButton(ID_btBalanceSuggest + c, DrawPoint(stagesX, pos.y), balanceButtonSize, TextureColor::Green1,
                            _("Measured start"), NormalFont,
                            _("Values that bring the class to the measured target: a start for fine tuning"));
        page->addTextButton(ID_btBalanceReset + c, DrawPoint(stagesX + balanceButtonSize.x + 4, pos.y),
                            Extent(balanceResetWidth, ctrlHeight), TextureColor::Red1, "0", NormalFont,
                            _("All four values of the class neutral"));
        pos.y += rowHeight;
        for(unsigned p = 0; p < colourBalance::NUM_PARAMS; p++)
        {
            const auto param = static_cast<colourBalance::Param>(p);
            const unsigned index = c * colourBalance::NUM_PARAMS + p;
            page->addText(ID_txtBalanceName + 10 * c + 1 + p, pos + DrawPoint(12, 4),
                          colourBalance::getParamName(param), COLOR_YELLOW, FontStyle{}, NormalFont);
            page->addProgress(ID_pgBalance + index, DrawPoint(stagesX, pos.y), balanceSliderSize, TextureColor::Grey,
                              139, 138, static_cast<unsigned short>(getBalanceMax(param)),
                              graphicsMod::reg::entry(colourBalance::getKey(cls, param)).key);
            page->addText(ID_txtBalanceValue + index, DrawPoint(stagesX + balanceSliderSize.x + 10, pos.y + 4), "",
                          COLOR_WHITE, FontStyle{}, NormalFont);
            pos.y += rowHeight;
        }
    }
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
    if(ctrl_id < ID_pgBalance || ctrl_id >= ID_pgBalance + colourBalance::NUM_CLASSES * colourBalance::NUM_PARAMS)
        return;
    const unsigned index = ctrl_id - ID_pgBalance;
    const auto param = static_cast<colourBalance::Param>(index % colourBalance::NUM_PARAMS);
    colourBalance::setValue(SETTINGS.getGraphicsMod(),
                            static_cast<colourBalance::Class>(index / colourBalance::NUM_PARAMS), param,
                            getBalanceMin(param) + position);
    SETTINGS.save();
    updateColourBalance();
}

void iwGraphicsMod::msgGroupButtonClick(unsigned /*group_id*/, const unsigned ctrl_id)
{
    const bool isSuggest = ctrl_id >= ID_btBalanceSuggest && ctrl_id < ID_btBalanceSuggest + colourBalance::NUM_CLASSES;
    const bool isReset = ctrl_id >= ID_btBalanceReset && ctrl_id < ID_btBalanceReset + colourBalance::NUM_CLASSES;
    if(!isSuggest && !isReset)
        return;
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
    menuRows::addRow(parent, ID_txtRow + index, ID_grpRow + index, menu::getItems()[index], pos, stagesX);
}

void iwGraphicsMod::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_grpGroups)
        showGroup(selection - ID_btGroup0);
    else if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection);
}

void iwGraphicsMod::msgGroupOptionGroupChange(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection);
}

void iwGraphicsMod::msgComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbPackage)
        selectSet(selection);
    else if(ctrl_id == ID_cbGround)
        selectGround(selection);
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
    switches::restoreDefaults(SETTINGS.getGraphicsMod());
    SETTINGS.save();
    updateRows();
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
    shownGroup_ = group;
    for(unsigned g = topGroup + 1; g <= getBalanceGroup(); g++)
    {
        if(auto* grp = getCtrl<ctrlGroup>(ID_grpCategory + g))
            grp->setVisible(g == group);
    }
}

void iwGraphicsMod::updateRows()
{
    const auto& items = menu::getItems();
    for(unsigned i = 0; i < items.size(); i++)
    {
        const unsigned g = getGroupOf(items[i]);
        if(g != topGroup && g != shownGroup_)
            continue;
        menuRows::updateRow(*getRowText(*this, i), *getRowGroup(*this, i), items[i]);
    }
    updatePackageRows();
    updateColourBalance();
}

void iwGraphicsMod::updatePackageRows()
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    menuRows::showChoice(*getCtrl<ctrlComboBox>(ID_cbPackage), landscapeChoice::getCurrent(sets_, settings));
    // Something to choose from only with two sets or more
    getCtrl<ctrlText>(ID_txtPackage)->setTextColor(sets_.size() > 1 ? COLOR_YELLOW : COLOR_GREY);

    const auto groundPackages = hdAssets::getGroundPackages();
    auto* grounds = getCtrl<ctrlComboBox>(ID_cbGround);
    menuRows::showChoice(*grounds, menuRows::getGroundIndex());
    const bool isGroundUsable = !landscapeChoice::isHeldBack(settings);
    grounds->setVisible(isGroundUsable);
    auto* groundHeldBack = getCtrl<ctrlTextDeepening>(ID_txtGroundHeldBack);
    groundHeldBack->setVisible(!isGroundUsable);
    groundHeldBack->setText(grounds->getSelectedText().value_or(""));
    getCtrl<ctrlText>(ID_txtGround)
      ->setTextColor(isGroundUsable && !groundPackages.empty() ? COLOR_YELLOW : COLOR_GREY);
    auto* hint = getCtrl<ctrlText>(ID_txtHint);
    const std::string& failedPack = landscapeChoice::getFailedPack();
    hint->setText(failedPack.empty() ? _("Acts at once, is saved") :
                                       helpers::format(_("Texture pack %1% is damaged"), failedPack));
    hint->setTextColor(failedPack.empty() ? COLOR_GREY : COLOR_RED);
}
