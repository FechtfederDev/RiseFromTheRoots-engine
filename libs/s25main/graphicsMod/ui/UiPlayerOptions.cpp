// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiPlayerOptions.h"
#include "Loader.h"
#include "Settings.h"
#include "controls/ctrlCheck.h"
#include "graphicsMod/GraphicsModSettings.h"

namespace graphicsMod::uiPlayerOptions {

CheckBoxes::CheckBoxes(Window* parent, const unsigned id, DrawPoint pos, const Extent& boxSize) : ctrlGroup(parent, id)
{
    for(unsigned i = 0; i < playerOptions::NUM_OPTIONS; ++i)
    {
        const playerOptions::Option& option = playerOptions::getOptions()[i];
        addCheckBox(i, pos, boxSize, TextureColor::Grey, playerOptions::getName(option), NormalFont,
                    !playerOptions::isAvailable(option))
          ->setTooltip(playerOptions::getTooltip(option));
        pos.y += boxSize.y + SPACING;
    }
    update();
}

void CheckBoxes::msgCheckboxChange(const unsigned ctrl_id, const bool checked)
{
    playerOptions::set(playerOptions::getOptions()[ctrl_id], SETTINGS.getGraphicsMod(), checked);
    SETTINGS.save();
}

void CheckBoxes::msgPaintBefore()
{
    ctrlGroup::msgPaintBefore();
    update();
}

void CheckBoxes::update()
{
    // The keys of the graphics mod change them too
    for(unsigned i = 0; i < playerOptions::NUM_OPTIONS; ++i)
        getCtrl<ctrlCheck>(i)->setChecked(playerOptions::isOn(playerOptions::getOptions()[i]));
}

} // namespace graphicsMod::uiPlayerOptions
