// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/colourbalance/ColourBalanceSlots.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "helpers/format.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include "libsiedler2/libsiedler2.h"
#include <boost/filesystem/operations.hpp>
#include <memory>
#include <utility>

namespace graphicsMod::colourBalance {

namespace {
    /// Key of the time a slot was stored, per landscape (Landscape)
    constexpr std::array<const char*, NUM_LANDSCAPES> SAVED_AT_KEYS = {"saved", "saved_wasteland", "saved_winter"};

    Class getClass(const unsigned index) { return static_cast<Class>(index / NUM_PARAMS); }
    Param getParam(const unsigned index) { return static_cast<Param>(index % NUM_PARAMS); }
    const reg::Entry& getEntry(const Landscape landscape, const unsigned index)
    {
        return reg::entry(getKey(landscape, getClass(index), getParam(index)));
    }
    const char* getSavedAtKey(const Landscape landscape) { return SAVED_AT_KEYS[static_cast<unsigned>(landscape)]; }
    std::string getSectionName(const unsigned index) { return helpers::format("slot_%1%", index + 1); }

    /// Sets the values in the running game only
    void show(const Values& values)
    {
        for(unsigned i = 0; i < NUM_VALUES; i++)
            reg::set(getKey(getClass(i), getParam(i)), values[i]);
    }
} // namespace

Values getValues()
{
    Values values;
    for(unsigned i = 0; i < NUM_VALUES; i++)
        values[i] = getValue(getClass(i), getParam(i));
    return values;
}

void setValues(GraphicsModSettings& settings, const Values& values)
{
    for(unsigned i = 0; i < NUM_VALUES; i++)
        setValue(settings, getClass(i), getParam(i), values[i]);
}

Slots::Slots(boost::filesystem::path file, const Landscape landscape) : file_(std::move(file)), landscape_(landscape) {}

void Slots::load()
{
    slots_ = {};
    libsiedler2::Archiv sections;
    if(!boost::filesystem::exists(file_) || libsiedler2::load(file_, sections) != 0)
        return;
    for(unsigned s = 0; s < NUM_SLOTS; s++)
    {
        const auto* section = dynamic_cast<const libsiedler2::ArchivItem_Ini*>(sections.find(getSectionName(s)));
        if(!section)
            continue;
        Slot& slot = slots_[s];
        slot.isSet = section->find(getSavedAtKey(landscape_)) != nullptr;
        slot.savedAt = section->getValue(getSavedAtKey(landscape_), "");
        for(unsigned i = 0; i < NUM_VALUES; i++)
        {
            const reg::Entry& entry = getEntry(landscape_, i);
            slot.isSet |= section->find(entry.key) != nullptr;
            slot.values[i] = entry.clamp(section->getValue(entry.key, 0));
        }
        if(!slot.isSet)
            slot = Slot();
    }
}

bool Slots::save() const
{
    // Sections and keys the slots do not know stay as they are in the file
    libsiedler2::Archiv sections;
    if(boost::filesystem::exists(file_) && libsiedler2::load(file_, sections) != 0)
        sections.clear();
    for(unsigned s = 0; s < NUM_SLOTS; s++)
    {
        const Slot& slot = slots_[s];
        if(!slot.isSet)
            continue;
        auto* section = dynamic_cast<libsiedler2::ArchivItem_Ini*>(sections.find(getSectionName(s)));
        if(!section)
        {
            auto added = std::make_unique<libsiedler2::ArchivItem_Ini>(getSectionName(s));
            section = added.get();
            sections.push(std::move(added));
        }
        section->setValue(getSavedAtKey(landscape_), slot.savedAt);
        for(unsigned i = 0; i < NUM_VALUES; i++)
            section->setValue(getEntry(landscape_, i).key, slot.values[i]);
    }
    return libsiedler2::write(file_, sections) == 0;
}

const Slot& Slots::get(const unsigned index) const
{
    RTTR_Assert(index < NUM_SLOTS);
    return slots_[index];
}

void Slots::store(const unsigned index, const Values& values, const std::string& savedAt)
{
    RTTR_Assert(index < NUM_SLOTS);
    Slot& slot = slots_[index];
    slot.isSet = true;
    slot.savedAt = savedAt;
    for(unsigned i = 0; i < NUM_VALUES; i++)
        slot.values[i] = getEntry(landscape_, i).clamp(values[i]);
}

void Comparison::toggle(const Values& values)
{
    if(isActive())
    {
        end();
        return;
    }
    kept_ = getValues();
    show(values);
}

void Comparison::end()
{
    if(!isActive())
        return;
    show(*kept_);
    kept_.reset();
}

} // namespace graphicsMod::colourBalance
