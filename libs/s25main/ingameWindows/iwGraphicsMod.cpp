// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwGraphicsMod.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/toString.h"
#include "ingameWindows/iwGraphicsModConsole.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <mygettext/mygettext.h>
#include <vector>

namespace landscapeChoice = graphicsMod::landscapeChoice;
namespace menu = graphicsMod::menu;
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
    ID_grpRow = 1000,    // + index of the item
    ID_btRowValue0 = 0,  // + value: the buttons of a row
    ID_btGroup0 = 0      // + group: the buttons of the groups
};

constexpr unsigned rowHeight = 25;
constexpr unsigned ctrlHeight = 22;
constexpr int left = 15;
constexpr int top = 30;
constexpr Extent groupButtonSize(125, ctrlHeight);
constexpr int contentX = left + groupButtonSize.x + 12;
constexpr int stagesX = contentX + 235;
constexpr unsigned levelButtonWidth = 28;
constexpr unsigned onOffButtonWidth = 46;
constexpr unsigned buttonSpacing = 2;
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

std::string getStageName(const menu::Item& item, unsigned value, bool inLong = false)
{
    if(item.kind == menu::Kind::OnOff || (value == 0 && item.kind == menu::Kind::Stages && !item.leads.empty()))
        return value ? _("On") : _("Off");
    const graphicsMod::switches::Switch* sw = graphicsMod::switches::find(graphicsMod::reg::entry(item.stageKey).key);
    if(sw && sw->stageName)
        return sw->stageName(value, inLong);
    return helpers::toString(value);
}

/// Width of the button of a stage: wide enough for its name
unsigned getStageButtonWidth(const menu::Item& item, unsigned value)
{
    const bool onOff = item.kind == menu::Kind::OnOff;
    return onOff || getStageName(item, value).size() > 2 ? onOffButtonWidth : levelButtonWidth;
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
    const unsigned bottom = contentTop + std::max(maxRows, numGroups) * rowHeight + 8;
    // Room for the widest row of stage buttons (at least 5 numbered stages)
    unsigned stagesWidth = minStageButtons * (levelButtonWidth + buttonSpacing);
    for(const menu::Item& item : menu::getItems())
    {
        unsigned rowWidth = 0;
        for(const unsigned value : menu::getStages(item))
            rowWidth += getStageButtonWidth(item, value) + buttonSpacing;
        stagesWidth = std::max(stagesWidth, rowWidth);
    }
    return Extent(stagesX + stagesWidth + right, bottom + ctrlHeight + 12);
}

std::string getStageTooltip(const menu::Item& item, unsigned value)
{
    std::string tooltip = menu::getLabel(item) + ": " + getStageName(item, value, true);
    // The keys of the settings file it sets (and the docs, the scenes and the control channel use)
    const int stageKeyValue = graphicsMod::reg::entry(item.stageKey).onValue;
    bool saved = false;
    for(const auto& row : menu::getRowValues(item, value, stageKeyValue))
    {
        const graphicsMod::reg::Entry& e = graphicsMod::reg::entry(row.first);
        tooltip += std::string("\n") + e.key + "=" + helpers::toString(row.second);
        saved = saved || e.saved;
    }
    if(!saved)
        tooltip += std::string("\n") + _("Like the key, not saved");
    return tooltip;
}

/// Name of an HD package in the menu
std::string getPackageLabel(const hdAssets::PackageInfo& package)
{
    return package.isExperimental ? helpers::format(_("%1% (experimental)"), package.title) : package.title;
}

/// Name of a graphics set in the menu
std::string getSetLabel(const landscapeChoice::Entry& entry)
{
    if(entry.isOriginal())
        return _("Original");
    return entry.hdPackage ? hdSetPrefix + getPackageLabel(*entry.hdPackage) : entry.packName;
}

/// Value of the item with the defaults of the register
unsigned getDefault(const menu::Item& item)
{
    return menu::getValue(item, [](graphicsMod::reg::Key key) { return graphicsMod::reg::entry(key).defaultValue; });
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

/// Selects the item of a choice, none for a negative index
void showChoice(ctrlComboBox& choice, const std::ptrdiff_t index)
{
    if(index >= 0 && choice.getSelection() != static_cast<unsigned>(index))
        choice.setSelection(static_cast<unsigned>(index));
}

/// Checks the button of the stage
void showStage(ctrlOptionGroup& stages, const unsigned value)
{
    // The control channel and the scenes may set a stage the menu does not show: then no button is checked
    auto* button = stages.getCtrl<ctrlButton>(ID_btRowValue0 + value);
    if(!button)
    {
        for(ctrlButton* other : stages.getCtrls<ctrlButton>())
            other->setChecked(false);
    } else if(!button->getCheck())
        stages.setSelection(ID_btRowValue0 + value);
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
        grounds->addItem(getPackageLabel(*package));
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

void iwGraphicsMod::addRow(Window& parent, unsigned index, const DrawPoint& pos)
{
    const menu::Item& item = menu::getItems()[index];
    parent.addText(ID_txtRow + index, pos + DrawPoint(0, 4), menu::getLabel(item),
                   menu::isAvailable(item) ? COLOR_YELLOW : COLOR_GREY, FontStyle{}, NormalFont);
    ctrlOptionGroup* stages = parent.addOptionGroup(ID_grpRow + index, GroupSelectType::Check);
    DrawPoint btPos(stagesX, pos.y);
    const unsigned defaultValue = getDefault(item);
    // The stages of the item, labelled with their value (the stage key in the settings, scenes and docs)
    for(const unsigned value : menu::getStages(item))
    {
        const unsigned width = getStageButtonWidth(item, value);
        // The default stage is green, so it is visible without a tooltip (touch screens)
        stages->addTextButton(ID_btRowValue0 + value, btPos, Extent(width, ctrlHeight),
                              value == defaultValue ? TextureColor::Green1 : TextureColor::Grey,
                              getStageName(item, value), NormalFont, getStageTooltip(item, value));
        btPos.x += width + buttonSpacing;
    }
    showStage(*stages, menu::getCurrent(item));
}

void iwGraphicsMod::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_grpGroups)
        showGroup(selection - ID_btGroup0);
    else if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection - ID_btRowValue0);
}

void iwGraphicsMod::msgGroupOptionGroupChange(unsigned /*group_id*/, const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id >= ID_grpRow && ctrl_id < ID_grpRow + menu::getItems().size())
        setItem(ctrl_id - ID_grpRow, selection - ID_btRowValue0);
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
    const menu::Item& item = menu::getItems()[index];
    menu::set(item, SETTINGS.getGraphicsMod(), value);
    if(std::any_of(item.keys.begin(), item.keys.end(),
                   [](graphicsMod::reg::Key key) { return graphicsMod::reg::entry(key).saved; }))
        SETTINGS.save();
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
    const auto groundPackages = hdAssets::getGroundPackages();
    const std::string id = index > 0 && index <= groundPackages.size() ? groundPackages[index - 1]->id : std::string();
    if(hdAssets::selectGroundPackage(id))
    {
        SETTINGS.getGraphicsMod().hdGroundPackageId = id;
        SETTINGS.save();
    }
    updatePackageRows();
}

void iwGraphicsMod::showGroup(const unsigned group)
{
    shownGroup_ = group;
    for(unsigned g = topGroup + 1; g < menu::getGroups().size(); g++)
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
        showStage(*getRowGroup(*this, i), menu::getCurrent(items[i]));
        getRowText(*this, i)->setTextColor(menu::isAvailable(items[i]) ? COLOR_YELLOW : COLOR_GREY);
    }
    updatePackageRows();
}

void iwGraphicsMod::updatePackageRows()
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    showChoice(*getCtrl<ctrlComboBox>(ID_cbPackage), landscapeChoice::getCurrent(sets_, settings));
    // Something to choose from only with two sets or more
    getCtrl<ctrlText>(ID_txtPackage)->setTextColor(sets_.size() > 1 ? COLOR_YELLOW : COLOR_GREY);

    const auto groundPackages = hdAssets::getGroundPackages();
    const hdAssets::PackageInfo* ground = hdAssets::getGroundPackage();
    auto* grounds = getCtrl<ctrlComboBox>(ID_cbGround);
    showChoice(*grounds, ground ? helpers::indexOf(groundPackages, ground) + 1 : 0);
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
