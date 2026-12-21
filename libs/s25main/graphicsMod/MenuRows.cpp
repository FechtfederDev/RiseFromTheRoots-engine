// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MenuRows.h"
#include "GraphicsModMenu.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "Loader.h"
#include "Settings.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/toString.h"
#include "s25util/colors.h"
#include <algorithm>
#include <mygettext/mygettext.h>

namespace graphicsMod::menuRows {

namespace {
    /// Value of the item with the defaults of the register
    unsigned getDefaultStage(const menu::Item& item)
    {
        return menu::getValue(item, [](reg::Key key) { return reg::entry(key).defaultValue; });
    }

    std::string getStageTooltip(const menu::Item& item, unsigned value)
    {
        std::string tooltip = menu::getLabel(item) + ": " + getStageName(item, value, true);
        // The keys of the settings file it sets (and the docs, the scenes and the control channel use)
        const int stageKeyValue = reg::entry(item.stageKey).onValue;
        bool saved = false;
        for(const auto& row : menu::getRowValues(item, value, stageKeyValue))
        {
            const reg::Entry& e = reg::entry(row.first);
            tooltip += std::string("\n") + e.key + "=" + helpers::toString(row.second);
            saved = saved || e.saved;
        }
        if(!saved)
            tooltip += std::string("\n") + _("Like the key, not saved");
        return tooltip;
    }

    /// Checks the button of the stage
    void showStage(ctrlOptionGroup& stages, const unsigned value)
    {
        // The control channel and the scenes may set a stage the menu does not show: then no button is checked
        auto* button = stages.getCtrl<ctrlButton>(value);
        if(!button)
        {
            for(ctrlButton* other : stages.getCtrls<ctrlButton>())
                other->setChecked(false);
        } else if(!button->getCheck())
            stages.setSelection(value);
    }
} // namespace

std::string getStageName(const menu::Item& item, unsigned value, bool inLong)
{
    if(item.kind == menu::Kind::OnOff || (value == 0 && item.kind == menu::Kind::Stages && !item.leads.empty()))
        return value ? _("On") : _("Off");
    const switches::Switch* sw = switches::find(reg::entry(item.stageKey).key);
    if(sw && sw->stageName)
        return sw->stageName(value, inLong);
    return helpers::toString(value);
}

unsigned getStageButtonWidth(const menu::Item& item, unsigned value)
{
    const bool onOff = item.kind == menu::Kind::OnOff;
    return onOff || getStageName(item, value).size() > 2 ? ON_OFF_BUTTON_WIDTH : LEVEL_BUTTON_WIDTH;
}

unsigned getStagesWidth(const menu::Item& item)
{
    unsigned width = 0;
    for(const unsigned value : menu::getStages(item))
        width += getStageButtonWidth(item, value) + BUTTON_SPACING;
    return width;
}

std::string getPackageLabel(const hdAssets::PackageInfo& package)
{
    return package.isExperimental ? helpers::format(_("%1% (experimental)"), package.title) : package.title;
}

void addRow(Window& parent, const unsigned textId, const unsigned groupId, const menu::Item& item, const DrawPoint& pos,
            const int stagesX)
{
    parent.addText(textId, pos + DrawPoint(0, 4), menu::getLabel(item),
                   menu::isAvailable(item) ? COLOR_YELLOW : COLOR_GREY, FontStyle{}, NormalFont);
    ctrlOptionGroup* stages = parent.addOptionGroup(groupId, GroupSelectType::Check);
    DrawPoint btPos(stagesX, pos.y);
    const unsigned defaultValue = getDefaultStage(item);
    // The stages of the item, labelled with their value (the stage key in the settings, scenes and docs); the button
    // of a stage has its value as id
    for(const unsigned value : menu::getStages(item))
    {
        const unsigned width = getStageButtonWidth(item, value);
        // The default stage is green, so it is visible without a tooltip (touch screens)
        stages->addTextButton(value, btPos, Extent(width, CTRL_HEIGHT),
                              value == defaultValue ? TextureColor::Green1 : TextureColor::Grey,
                              getStageName(item, value), NormalFont, getStageTooltip(item, value));
        btPos.x += width + BUTTON_SPACING;
    }
    showStage(*stages, menu::getCurrent(item));
}

void updateRow(ctrlText& name, ctrlOptionGroup& stages, const menu::Item& item)
{
    showStage(stages, menu::getCurrent(item));
    name.setTextColor(menu::isAvailable(item) ? COLOR_YELLOW : COLOR_GREY);
}

void choose(const menu::Item& item, const unsigned value)
{
    menu::set(item, SETTINGS.getGraphicsMod(), value);
    if(std::any_of(item.keys.begin(), item.keys.end(), [](reg::Key key) { return reg::entry(key).saved; }))
        SETTINGS.save();
}

void showChoice(ctrlComboBox& choice, const std::ptrdiff_t index)
{
    if(index >= 0 && choice.getSelection() != static_cast<unsigned>(index))
        choice.setSelection(static_cast<unsigned>(index));
}

bool selectGround(const unsigned index, GraphicsModSettings& settings)
{
    const auto groundPackages = hdAssets::getGroundPackages();
    const std::string id = index > 0 && index <= groundPackages.size() ? groundPackages[index - 1]->id : std::string();
    if(!hdAssets::selectGroundPackage(id))
        return false;
    // (an empty choice is the ground of the new look)
    settings.hdGroundPackageId = id.empty() ? hdAssets::ORIGINAL_GROUND_ID : id;
    return true;
}

std::ptrdiff_t getGroundIndex()
{
    const hdAssets::PackageInfo* ground = hdAssets::getGroundPackage();
    return ground ? helpers::indexOf(hdAssets::getGroundPackages(), ground) + 1 : 0;
}

} // namespace graphicsMod::menuRows
