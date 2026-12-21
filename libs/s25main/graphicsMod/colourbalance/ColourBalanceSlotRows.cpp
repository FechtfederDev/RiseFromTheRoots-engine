// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/colourbalance/ColourBalanceSlotRows.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "graphicsMod/MenuRows.h"
#include "helpers/format.hpp"
#include "s25util/Log.h"
#include "s25util/MyTime.h"
#include "s25util/colors.h"
#include <mygettext/mygettext.h>
#include <utility>

namespace graphicsMod::colourBalance {

namespace {
    /// Offsets of the controls from the first id: per slot its name, the buttons and the time it was stored, then the
    /// row of the comparison
    constexpr unsigned NAME = 0;
    constexpr unsigned STORE = NAME + NUM_SLOTS;
    constexpr unsigned LOAD = STORE + NUM_SLOTS;
    constexpr unsigned SAVED_AT = LOAD + NUM_SLOTS;
    constexpr unsigned COMPARE_NAME = SAVED_AT + NUM_SLOTS;
    constexpr unsigned COMPARE = COMPARE_NAME + 1;
    constexpr unsigned COMPARE_STATE = COMPARE + 1;
    static_assert(COMPARE_STATE + 1 == SlotRows::NUM_IDS);

    constexpr Extent buttonSize(70, menuRows::CTRL_HEIGHT);
    constexpr unsigned buttonSpacing = 4;
    constexpr Extent compareButtonSize(2 * buttonSize.x + buttonSpacing, menuRows::CTRL_HEIGHT);
    /// The texts sit lower than the buttons, so that they are centred on them
    constexpr int textOffsetY = 4;
    /// Format of s25util::Time::formatTime for the time a slot was stored
    constexpr const char* SAVED_AT_FORMAT = "%Y-%m-%d %H:%i";
} // namespace

SlotRows::SlotRows(Window& parent, const unsigned firstId, boost::filesystem::path file)
    : parent_(parent), firstId_(firstId), slots_(std::move(file), getLandscape())
{
    slots_.load();
    const DrawPoint pos(0, 0);
    for(unsigned s = 0; s < NUM_SLOTS; s++)
    {
        parent_.addText(firstId_ + NAME + s, pos, helpers::format(_("Slot %1%"), s + 1), COLOR_YELLOW, FontStyle{},
                        NormalFont);
        parent_.addTextButton(firstId_ + STORE + s, pos, buttonSize, TextureColor::Green1, _("Store"), NormalFont,
                              _("Keep the twelve values of the colour balance in this slot"));
        parent_.addTextButton(firstId_ + LOAD + s, pos, buttonSize, TextureColor::Grey, _("Recall"), NormalFont,
                              _("Set the twelve values of this slot: acts at once, is saved"));
        parent_.addText(firstId_ + SAVED_AT + s, pos, "", COLOR_GREY, FontStyle{}, NormalFont);
    }
    parent_.addText(firstId_ + COMPARE_NAME, pos, _("Compare"), COLOR_YELLOW, FontStyle{}, NormalFont);
    parent_.addTextButton(firstId_ + COMPARE, pos, compareButtonSize, TextureColor::Grey, "", NormalFont,
                          _("Switches between the current values and those of slot 1, nothing is saved"));
    parent_.addText(firstId_ + COMPARE_STATE, pos, "", COLOR_YELLOW, FontStyle{}, NormalFont);
    update();
}

SlotRows::~SlotRows()
{
    endComparison();
}

void SlotRows::setPos(const DrawPoint& pos, const int buttonsX, const unsigned rowHeight)
{
    const int loadX = buttonsX + static_cast<int>(buttonSize.x + buttonSpacing);
    const int textX = loadX + static_cast<int>(buttonSize.x + buttonSpacing * 2);
    int y = pos.y;
    for(unsigned s = 0; s < NUM_SLOTS; s++)
    {
        parent_.getCtrl<Window>(firstId_ + NAME + s)->setPos(DrawPoint(pos.x, y + textOffsetY));
        parent_.getCtrl<Window>(firstId_ + STORE + s)->setPos(DrawPoint(buttonsX, y));
        parent_.getCtrl<Window>(firstId_ + LOAD + s)->setPos(DrawPoint(loadX, y));
        parent_.getCtrl<Window>(firstId_ + SAVED_AT + s)->setPos(DrawPoint(textX, y + textOffsetY));
        y += static_cast<int>(rowHeight);
    }
    parent_.getCtrl<Window>(firstId_ + COMPARE_NAME)->setPos(DrawPoint(pos.x, y + textOffsetY));
    parent_.getCtrl<Window>(firstId_ + COMPARE)->setPos(DrawPoint(buttonsX, y));
    parent_.getCtrl<Window>(firstId_ + COMPARE_STATE)->setPos(DrawPoint(textX, y + textOffsetY));
}

void SlotRows::click(const unsigned ctrlId, GraphicsModSettings& settings)
{
    RTTR_Assert(isOwnId(ctrlId));
    const unsigned offset = ctrlId - firstId_;
    if(offset == COMPARE)
    {
        if(slots_.get(COMPARED_SLOT).isSet)
            comparison_.toggle(slots_.get(COMPARED_SLOT).values);
    } else if(offset >= STORE && offset < STORE + NUM_SLOTS)
    {
        endComparison();
        slots_.store(offset - STORE, getValues(), s25util::Time::formatTime(SAVED_AT_FORMAT));
        if(!slots_.save())
            LOG.write("Could not write the slots of the colour balance\n");
    } else if(offset >= LOAD && offset < LOAD + NUM_SLOTS)
    {
        endComparison();
        const Slot& slot = slots_.get(offset - LOAD);
        if(slot.isSet)
            setValues(settings, slot.values);
    }
    update();
}

void SlotRows::endComparison()
{
    comparison_.end();
    update();
}

void SlotRows::update()
{
    for(unsigned s = 0; s < NUM_SLOTS; s++)
    {
        const Slot& slot = slots_.get(s);
        parent_.getCtrl<ctrlButton>(firstId_ + LOAD + s)->setEnabled(slot.isSet);
        auto* savedAt = parent_.getCtrl<ctrlText>(firstId_ + SAVED_AT + s);
        savedAt->setText(slot.isSet ? slot.savedAt : _("empty"));
        savedAt->setTextColor(slot.isSet ? COLOR_WHITE : COLOR_GREY);
    }
    auto* compare = parent_.getCtrl<ctrlTextButton>(firstId_ + COMPARE);
    compare->setEnabled(slots_.get(COMPARED_SLOT).isSet);
    compare->setText(isComparing() ? _("Show current") : _("Show slot 1"));
    parent_.getCtrl<ctrlText>(firstId_ + COMPARE_STATE)->setText(isComparing() ? _("slot 1 shown") : "");
}

} // namespace graphicsMod::colourBalance
