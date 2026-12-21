// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/colourbalance/ColourBalanceSlots.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <string>

namespace cb = graphicsMod::colourBalance;
namespace bfs = boost::filesystem;

namespace {
/// A value for every parameter of every class, all different and inside their ranges
constexpr cb::Values SOME_VALUES = {10, -5, -20, 7, 20, 12, -36, -15, 33, -30, 25, 3};
constexpr cb::Values OTHER_VALUES = {52, 0, -36, 0, 0, 0, 0, -15, 0, 10, 0, 0};

struct SlotsFixture
{
    GraphicsModSettings settings;
    rttr::test::TmpFolder dir;
    bfs::path file = dir.get() / "ColourBalanceSlots.ini";
    SlotsFixture() { cb::setValues(settings, {}); }
    ~SlotsFixture() { cb::setValues(settings, {}); }
};

/// Value of a key in a section of the file as a reader of INI files sees it, empty if missing
std::string readValue(const bfs::path& file, const std::string& section, const std::string& key)
{
    libsiedler2::Archiv sections;
    BOOST_TEST_REQUIRE(libsiedler2::load(file, sections) == 0);
    const auto* ini = dynamic_cast<const libsiedler2::ArchivItem_Ini*>(sections.find(section));
    return ini ? ini->getValue(key, "") : "";
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ColourBalanceSlotsSuite, SlotsFixture)

BOOST_AUTO_TEST_CASE(MissingFileHasNoSlotSet)
{
    cb::Slots slots(file);
    slots.load();
    for(unsigned s = 0; s < cb::NUM_SLOTS; s++)
        BOOST_TEST(!slots.get(s).isSet);
}

BOOST_AUTO_TEST_CASE(SetValuesSetsAllTwelveInSettingsAndGame)
{
    cb::setValues(settings, SOME_VALUES);
    for(unsigned i = 0; i < cb::NUM_VALUES; i++)
    {
        const auto cls = static_cast<cb::Class>(i / cb::NUM_PARAMS);
        const auto param = static_cast<cb::Param>(i % cb::NUM_PARAMS);
        BOOST_TEST(cb::getValue(cls, param) == SOME_VALUES[i]);
        BOOST_TEST(settings.get(cb::getKey(cls, param)) == SOME_VALUES[i]);
    }
    BOOST_TEST(cb::getValues() == SOME_VALUES);
}

BOOST_AUTO_TEST_CASE(StoredSlotsComeBackFromTheFile)
{
    {
        cb::Slots slots(file);
        slots.store(0, SOME_VALUES, "2026-11-21 17:05");
        slots.store(2, OTHER_VALUES, "2026-11-22 08:30");
        BOOST_TEST_REQUIRE(slots.save());
    }
    // The keys are those of the settings file
    BOOST_TEST(readValue(file, "slot_1", "colour_balance_building_shadow_percent") == "10");
    BOOST_TEST(readValue(file, "slot_3", "colour_balance_foliage_hue_degrees") == "-15");

    cb::Slots slots(file);
    slots.load();
    BOOST_TEST(slots.get(0).isSet);
    BOOST_TEST(slots.get(0).values == SOME_VALUES);
    BOOST_TEST(slots.get(0).savedAt == "2026-11-21 17:05");
    BOOST_TEST(!slots.get(1).isSet);
    BOOST_TEST(slots.get(2).isSet);
    BOOST_TEST(slots.get(2).values == OTHER_VALUES);
    BOOST_TEST(slots.get(2).savedAt == "2026-11-22 08:30");

    // Loading a slot sets every value
    cb::setValues(settings, slots.get(2).values);
    BOOST_TEST(cb::getValues() == OTHER_VALUES);
}

BOOST_AUTO_TEST_CASE(SlotWrittenByHandIsReadWithDefaultsAndClamped)
{
    {
        bfs::ofstream out(file);
        out << "[slot_2]\nsaved=by hand\ncolour_balance_building_shadow_percent=30\n"
               "colour_balance_ground_hue_degrees=99\n";
    }
    cb::Slots slots(file);
    slots.load();
    BOOST_TEST(!slots.get(0).isSet);
    const cb::Slot& slot = slots.get(1);
    BOOST_TEST_REQUIRE(slot.isSet);
    BOOST_TEST(slot.savedAt == "by hand");
    cb::Values expected{};
    expected[0] = 30;
    expected[cb::NUM_VALUES - 1] = 30; // ground hue at the end of its range
    BOOST_TEST(slot.values == expected);
}

BOOST_AUTO_TEST_CASE(ComparisonShowsOtherValuesWithoutSavingThem)
{
    cb::setValues(settings, SOME_VALUES);
    cb::Comparison comparison;
    comparison.end();
    BOOST_TEST(!comparison.isActive());
    comparison.toggle(OTHER_VALUES);
    BOOST_TEST(comparison.isActive());
    BOOST_TEST(cb::getValues() == OTHER_VALUES);
    BOOST_TEST(settings.get(cb::getKey(cb::Class::Building, cb::Param::Shadow)) == SOME_VALUES[0]);
    comparison.toggle(OTHER_VALUES);
    BOOST_TEST(!comparison.isActive());
    BOOST_TEST(cb::getValues() == SOME_VALUES);

    comparison.toggle(OTHER_VALUES);
    comparison.end();
    BOOST_TEST(cb::getValues() == SOME_VALUES);
}

BOOST_AUTO_TEST_CASE(StoringKeepsWhatTheSlotsDoNotKnow)
{
    {
        bfs::ofstream out(file);
        // Sections end at an empty line, as in the settings file
        out << "[slot_1]\nsaved=old\ncolour_balance_foliage_hue_degrees_wasteland=4\n\n[slot_3]\nsaved=x\n\n[later]\na="
               "1\n";
    }
    cb::Slots slots(file);
    slots.load();
    slots.store(0, SOME_VALUES, "new");
    BOOST_TEST_REQUIRE(slots.save());
    BOOST_TEST(readValue(file, "slot_1", "colour_balance_foliage_hue_degrees_wasteland") == "4");
    BOOST_TEST(readValue(file, "later", "a") == "1");
    cb::Slots reloaded(file);
    reloaded.load();
    BOOST_TEST(reloaded.get(0).values == SOME_VALUES);
    BOOST_TEST(reloaded.get(0).savedAt == "new");
    BOOST_TEST(reloaded.get(2).isSet);
}

BOOST_AUTO_TEST_SUITE_END()
