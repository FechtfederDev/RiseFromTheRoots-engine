// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiPlayerOptions.h"
#include "Loader.h"
#include "Settings.h"
#include "controls/ctrlCheck.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "ogl/glFont.h"

namespace graphicsMod::uiPlayerOptions {

namespace {
    /// Width of a check box beside its text: the mark and the space around it and before the text
    constexpr unsigned MARK_WIDTH = 30;
} // namespace

const glFont* getNameFont(const std::string& name, const unsigned boxWidth)
{
    return NormalFont->getWidth(name) + MARK_WIDTH > boxWidth ? SmallFont : NormalFont;
}

CheckBoxes::CheckBoxes(Window* parent, const unsigned id, DrawPoint pos, const Extent& boxSize) : ctrlGroup(parent, id)
{
    for(unsigned i = 0; i < playerOptions::NUM_OPTIONS; ++i)
    {
        addBox(i, pos, boxSize);
        pos.y += boxSize.y + SPACING;
    }
    update();
}

void CheckBoxes::addBox(const unsigned index, const DrawPoint& pos, const Extent& size)
{
    const playerOptions::Option& option = playerOptions::getOptions()[index];
    const std::string name = playerOptions::getName(option);
    fonts_[index] = getNameFont(name, size.x);
    addCheckBox(index, pos, size, TextureColor::Grey, name, fonts_[index], !playerOptions::isAvailable(option))
      ->setTooltip(playerOptions::getTooltip(option));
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
    {
        const auto* box = getCtrl<ctrlCheck>(i);
        // The fonts of the two interfaces differ in width
        if(getNameFont(box->getText(), box->getSize().x) != fonts_[i])
        {
            const DrawPoint pos = box->getPos();
            const Extent size = box->getSize();
            deleteCtrl(i);
            addBox(i, pos, size);
        }
        getCtrl<ctrlCheck>(i)->setChecked(playerOptions::isOn(playerOptions::getOptions()[i]));
    }
}

} // namespace graphicsMod::uiPlayerOptions
