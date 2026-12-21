// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/KeyEvent.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/ModKeys.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/terrain/HdGround.h"
#include "hd/HdAssets.h"
#include "mygettext/mygettext.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <array>
#include <clocale>
#include <string>

using K = graphicsMod::reg::Key;

namespace mk = graphicsMod::modKeys;

namespace {
KeyEvent key(KeyType kt, bool ctrl = false, bool shift = false, bool alt = false)
{
    KeyEvent ke(kt);
    ke.ctrl = ctrl;
    ke.shift = shift;
    ke.alt = alt;
    return ke;
}

struct English
{
    std::string prev;
    English() : prev(mygettext::setlocale(LC_ALL, nullptr)) { mygettext::setlocale(LC_ALL, "en_GB"); }
    ~English() { mygettext::setlocale(LC_ALL, prev.c_str()); }
};

/// A look package loaded (shaders are only compiled when the look is drawn or switched on by a key)
struct LookFixture
{
    English english;
    rttr::test::TmpFolder dir;
    bool loaded;
    LookFixture()
    {
        boost::nowide::ofstream(dir / "look.json")
          << R"({"format": "s2rtt-look", "version": 1, "name": "test", )"
          << R"("passes": [{"shader": "a.frag", "inputs": ["src"], "outputs": ["out"]}]})";
        boost::nowide::ofstream(dir / "a.frag") << "#version 120\nvoid main() {}\n";
        loaded = graphicsMod::worldLook::load(dir.get().string());
    }
    ~LookFixture()
    {
        graphicsMod::worldLook::unload();
        graphicsMod::worldLook::setPassesEnabled(true);
        graphicsMod::terrainSurface::setEnabled(true);
        graphicsMod::terrainSurface::setBlend(graphicsMod::terrainSurface::DEFAULT_BLEND);
        graphicsMod::waterSurface::setEnabled(true);
        // A first start with the package gives the recommended look (newLook::applyAtStart)
        for(const graphicsMod::reg::Recommendation& r : graphicsMod::reg::RECOMMENDED)
            graphicsMod::reg::set(r.key, graphicsMod::reg::entry(r.key).defaultValue);
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(ModKeysSuite)

BOOST_AUTO_TEST_CASE(KeysOfTheSettings)
{
    GraphicsModSettings settings;
    // Players switch the new look only as a whole: without the developer menu the shader and feature keys stay with
    // the game (F7 of the cheat mode)
    BOOST_TEST(!settings.devMenu);
    BOOST_TEST((mk::getAction(key(KeyType::F5), settings) == mk::Action::All));
    BOOST_TEST((mk::getAction(key(KeyType::F6), settings) == mk::Action::Hd));
    BOOST_TEST((mk::getAction(key(KeyType::F7), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::F4), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::F7, false, false, true), settings) == mk::Action::None));

    settings.devMenu = true;
    BOOST_TEST((mk::getAction(key(KeyType::F5), settings) == mk::Action::All));
    BOOST_TEST((mk::getAction(key(KeyType::F6), settings) == mk::Action::Hd));
    BOOST_TEST((mk::getAction(key(KeyType::F7), settings) == mk::Action::Shaders));
    BOOST_TEST((mk::getAction(key(KeyType::F4), settings) == mk::Action::Feature));
    for(KeyType kt : {KeyType::Invalid, KeyType::F1, KeyType::F2, KeyType::F3, KeyType::F8, KeyType::F12, KeyType::Char,
                      KeyType::Return})
        BOOST_TEST((mk::getAction(key(kt), settings) == mk::Action::None));
    // With Ctrl or Shift the keys stay with the game: Ctrl+Shift+F6 of the cheat mode
    BOOST_TEST((mk::getAction(key(KeyType::F6, true, true), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::F5, true), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::F4, false, true), settings) == mk::Action::None));
    // Alt is not checked (SDL reports it for every key on some X servers)
    BOOST_TEST((mk::getAction(key(KeyType::F7, false, false, true), settings) == mk::Action::Shaders));

    // Other keys, no key, same key twice: the first of all, HD, shaders, feature
    settings.allKey = KeyType::F1;
    settings.hdKey = KeyType::F4;
    settings.shaderKey = KeyType::Invalid;
    settings.featureKey = KeyType::F4;
    BOOST_TEST((mk::getAction(key(KeyType::F1), settings) == mk::Action::All));
    BOOST_TEST((mk::getAction(key(KeyType::F4), settings) == mk::Action::Hd));
    BOOST_TEST((mk::getAction(key(KeyType::F5), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::F7), settings) == mk::Action::None));
    BOOST_TEST((mk::getAction(key(KeyType::Invalid), settings) == mk::Action::None));
}

// The HD key opens the console, with the developer menu (dev_menu) that menu, while the mod has something to switch
BOOST_AUTO_TEST_CASE(HdKeyOpensTheConsoleOrTheDeveloperMenu)
{
    using Window = mk::KeyWindow;
    GraphicsModSettings settings;
    BOOST_TEST(!settings.devMenu);
    for(const Window window : {Window::Console, Window::DeveloperMenu})
    {
        settings.devMenu = window == Window::DeveloperMenu;
        settings.hdKey = KeyType::F6;
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F6), settings, true) == window));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F6), settings, false) == Window::None));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F6, true), settings, true) == Window::None));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F6, false, true), settings, true) == Window::None));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F5), settings, true) == Window::None));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F7), settings, true) == Window::None));
        settings.hdKey = KeyType::F1;
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F1), settings, true) == window));
        BOOST_TEST((mk::getWindowOfHdKey(key(KeyType::F6), settings, true) == Window::None));
        // The key switches nothing
        BOOST_TEST(mk::onKey(key(KeyType::F1), settings).empty());
    }
}

BOOST_AUTO_TEST_CASE(AllKeyTarget)
{
    // Both on: off. Both off: on. Different: off first, the next press on.
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(true, true, true, true));
    BOOST_TEST(graphicsMod::newLook::getAllTarget(true, false, true, false));
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(true, true, true, false));
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(true, false, true, true));
    // Only loaded parts count
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(true, true, false, false));
    BOOST_TEST(graphicsMod::newLook::getAllTarget(true, false, false, true));
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(false, false, true, true));
    BOOST_TEST(graphicsMod::newLook::getAllTarget(false, true, true, false));
    // The overlay font counts as a part: shown alone it goes off, off alone it goes on
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(false, false, false, false, true, true));
    BOOST_TEST(graphicsMod::newLook::getAllTarget(false, false, false, false, true, false));
    BOOST_TEST(!graphicsMod::newLook::getAllTarget(true, false, true, false, true, true));
    BOOST_TEST(graphicsMod::newLook::getAllTarget(true, false, true, false, false, true));
}

BOOST_AUTO_TEST_CASE(FeatureNames)
{
    for(mk::Feature f :
        {mk::Feature::Terrain, mk::Feature::Water, mk::Feature::Blend, mk::Feature::Shore, mk::Feature::LookNet,
         mk::Feature::HdWorld, mk::Feature::HdUi, mk::Feature::Lava, mk::Feature::Swamp, mk::Feature::Toxic,
         mk::Feature::Deco, mk::Feature::Roads, mk::Feature::Detail, mk::Feature::Snow, mk::Feature::Smoke,
         mk::Feature::Fire, mk::Feature::OverlayFont})
    {
        const std::string name = mk::getFeatureName(f);
        BOOST_TEST_REQUIRE(mk::parseFeatureName(name).has_value(), name);
        BOOST_TEST((*mk::parseFeatureName(name) == f), name);
    }
    BOOST_TEST(mk::getFeatureName(mk::Feature::LookNet) == std::string("look_net"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Lava) == std::string("lava"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Deco) == std::string("deco"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Roads) == std::string("roads"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Detail) == std::string("detail"));
    // (the mountain look was removed in the refactor: its name is unknown, the key then has no target)
    BOOST_TEST(!mk::parseFeatureName("mountain").has_value());
    BOOST_TEST(mk::getFeatureName(mk::Feature::Snow) == std::string("snow"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Smoke) == std::string("smoke"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::Fire) == std::string("fire"));
    BOOST_TEST(mk::getFeatureName(mk::Feature::OverlayFont) == std::string("overlay_font"));
    BOOST_TEST(!mk::parseFeatureName("coast"));
    BOOST_TEST(!mk::parseFeatureName(""));
    // Default of the settings is a known feature
    BOOST_TEST(mk::parseFeatureName(GraphicsModSettings().featureKeyTarget).has_value());
}

BOOST_AUTO_TEST_CASE(WithoutModKeysGoToTheGame)
{
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    GraphicsModSettings settings;
    for(KeyType kt : {KeyType::F4, KeyType::F5, KeyType::F6, KeyType::F7})
        BOOST_TEST(mk::onKey(key(kt), settings).empty());
}

BOOST_AUTO_TEST_CASE(NewLookSwitchWithoutPackages)
{
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    namespace nl = graphicsMod::newLook;
    // Nothing to show: no effect, original game
    BOOST_TEST(!nl::isAvailable());
    BOOST_TEST(!nl::isOn());
    BOOST_TEST(!nl::hasGraphics());
    BOOST_TEST(!nl::areGraphicsOn());
    nl::setOn(true);
    BOOST_TEST(!nl::isOn());
    GraphicsModSettings settings;
    BOOST_TEST(settings.get(K::new_look));
    nl::applyAtStart(settings);
    settings.set(K::new_look, 0);
    nl::applyAtStart(settings);
    BOOST_TEST(!nl::isOn());
}

// Without a package of the mod the first start and the defaults of the menu stay the original
BOOST_AUTO_TEST_CASE(RecommendedLookNeedsAPackage)
{
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    namespace nl = graphicsMod::newLook;
    GraphicsModSettings settings;
    BOOST_TEST_REQUIRE(!settings.hasSavedSwitches());
    nl::applyAtStart(settings);
    for(const auto& r : graphicsMod::reg::RECOMMENDED)
        BOOST_TEST(settings.get(r.key) == graphicsMod::reg::entry(r.key).defaultValue);
    settings.set(K::ui_theme, 1);
    nl::restoreDefaults(settings);
    for(const auto& r : graphicsMod::reg::RECOMMENDED)
    {
        BOOST_TEST(settings.get(r.key) == graphicsMod::reg::entry(r.key).defaultValue);
        BOOST_TEST(graphicsMod::reg::value(r.key) == graphicsMod::reg::entry(r.key).defaultValue);
    }
}

// A first start without a package saves the switches of the original, the first one with a package still gives the
// recommended look, but for what the player changed in between. Later starts leave the settings alone.
BOOST_FIXTURE_TEST_CASE(RecommendedLookComesWithTheFirstPackage, LookFixture)
{
    if(!loaded)
        return; // Built without RTTR_WORLD_LOOK
    namespace nl = graphicsMod::newLook;
    namespace reg = graphicsMod::reg;
    const auto saveAndLoad = [](const GraphicsModSettings& settings) {
        libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
        settings.save(section);
        GraphicsModSettings loadedSettings;
        loadedSettings.load(&section);
        return loadedSettings;
    };
    const reg::Recommendation* changed = nullptr;
    for(const reg::Recommendation& r : reg::RECOMMENDED)
    {
        const reg::Entry& entry = reg::entry(r.key);
        // (the colour world is always the one of the recommended look)
        if(!changed && r.key != K::look_mood && entry.maxValue - entry.minValue >= 2 && r.value != entry.defaultValue)
            changed = &r;
    }
    BOOST_TEST_REQUIRE(changed);
    const reg::Entry& changedEntry = reg::entry(changed->key);
    int chosen = changedEntry.minValue;
    while(chosen == changed->value || chosen == changedEntry.defaultValue)
        chosen++;

    graphicsMod::worldLook::unload();
    hdAssets::unload();
    GraphicsModSettings settings;
    nl::applyAtStart(settings);
    BOOST_TEST(settings.isRecommendedLookDue);
    settings = saveAndLoad(settings);
    BOOST_TEST(settings.hasSavedSwitches());
    nl::applyAtStart(settings);
    BOOST_TEST(settings.isRecommendedLookDue);
    BOOST_TEST(settings.get(K::ui_theme) == reg::entry(K::ui_theme).defaultValue);
    settings.set(changed->key, chosen);

    BOOST_TEST_REQUIRE(graphicsMod::worldLook::load(dir.get().string()));
    settings = saveAndLoad(settings);
    nl::applyAtStart(settings);
    BOOST_TEST(!settings.isRecommendedLookDue);
    for(const reg::Recommendation& r : reg::RECOMMENDED)
        BOOST_TEST(settings.get(r.key) == (&r == changed ? chosen : r.value), reg::entry(r.key).key);

    settings.set(K::ui_theme, 0);
    settings = saveAndLoad(settings);
    nl::applyAtStart(settings);
    BOOST_TEST(settings.get(K::ui_theme) == 0);
}

// With a package the first start and the defaults of the menu give the recommended look; saved switches stay
BOOST_FIXTURE_TEST_CASE(RecommendedLookWithAPackage, LookFixture)
{
    if(!loaded)
        return; // Built without RTTR_WORLD_LOOK
    namespace nl = graphicsMod::newLook;
    namespace reg = graphicsMod::reg;
    GraphicsModSettings firstStart;
    nl::applyAtStart(firstStart);
    for(const reg::Recommendation& r : reg::RECOMMENDED)
    {
        BOOST_TEST(firstStart.get(r.key) == r.value, reg::entry(r.key).key);
        // A switch with a function of its own (the colour world) acts only where its package has what it needs
        if(!graphicsMod::switches::find(reg::entry(r.key).key)->apply)
            BOOST_TEST(reg::value(r.key) == r.value, reg::entry(r.key).key);
    }
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    section.setValue(reg::entry(K::water_toxic).key, 3);
    GraphicsModSettings saved;
    saved.load(&section);
    nl::applyAtStart(saved);
    BOOST_TEST(saved.get(K::ui_theme) == reg::entry(K::ui_theme).defaultValue);
    BOOST_TEST(saved.get(K::shaders) == reg::entry(K::shaders).defaultValue);
    // The defaults of the menu: every saved switch to its value in the recommended look
    nl::restoreDefaults(saved);
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(e.saved)
            BOOST_TEST(saved.get(reg::keyOf(e)) == reg::recommendedValue(reg::keyOf(e)), e.key);
    }
}

BOOST_FIXTURE_TEST_CASE(NewLookSwitchSharesTheAllKey, LookFixture)
{
    if(!loaded)
        return; // Built without RTTR_WORLD_LOOK
    namespace nl = graphicsMod::newLook;
    BOOST_TEST_REQUIRE(nl::isAvailable());
    BOOST_TEST(nl::isOn());
    // new_look 0 saved: the graphics are hidden at start, the single switches are kept
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    section.setValue(graphicsMod::reg::entry(K::new_look).key, 0);
    GraphicsModSettings settings;
    settings.load(&section);
    nl::applyAtStart(settings);
    BOOST_TEST(!nl::areGraphicsOn());
    BOOST_TEST(!nl::isOn());
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    BOOST_TEST(graphicsMod::terrainSurface::isEnabled());
    // The all key switches on, the menu switch shows the same state
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings).rfind("All effects on", 0) == 0u);
    BOOST_TEST(nl::isOn());
    nl::setOn(false);
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings).rfind("All effects on", 0) == 0u);
    nl::setOn(true);
    BOOST_TEST(graphicsMod::worldLook::isShown());
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings) == "All effects off");
    BOOST_TEST(!nl::isOn());
}

// No light and no shaders on the original graphics: without the HD graphics the look needs nothing can switch it on
BOOST_FIXTURE_TEST_CASE(LookNeedsTheHdGraphics, LookFixture)
{
    namespace nl = graphicsMod::newLook;
    namespace look = graphicsMod::worldLook;
    static bool areHdGraphicsThere;
    areHdGraphicsThere = false;
    look::setNeeded([] { return areHdGraphicsThere; });
    // The shaders without a look package are on as in the recommended look
    look::setShadersWithoutPackage(true);
    look::setShown(true);
    GraphicsModSettings settings;
    settings.devMenu = true;
    BOOST_TEST(!look::isAvailable());
    BOOST_TEST(!look::isShown());
    BOOST_TEST(!nl::hasGraphics());
    for(const KeyType kt : {KeyType::F4, KeyType::F5, KeyType::F7})
        BOOST_TEST(mk::onKey(key(kt), settings).empty());
    nl::setOn(true);
    BOOST_TEST(!nl::areGraphicsOn());
    BOOST_TEST(!look::toggle());

    // A set loaded later brings it back
    areHdGraphicsThere = true;
    BOOST_TEST(look::isShown());
    look::setNeeded(nullptr);
    areHdGraphicsThere = false;
    BOOST_TEST(look::isShown());
    look::setShadersWithoutPackage(false);
    look::setShown(false);
}

BOOST_FIXTURE_TEST_CASE(LookMoods, LookFixture)
{
    if(!loaded)
        return; // Built without RTTR_WORLD_LOOK
    // Without sub folders there are no moods: every mood shows the package
    BOOST_TEST(graphicsMod::worldLook::getNumMoods() == 0u);
    graphicsMod::worldLook::setMood(2);
    BOOST_TEST(graphicsMod::worldLook::getMood() == 0u);
    BOOST_TEST(graphicsMod::worldLook::getInfo().name == "test");
    // Moods mood1, mood2 (mood4 is not found: mood3 is missing)
    for(const char* sub : {"mood1", "mood2", "mood4"})
    {
        boost::filesystem::create_directories(dir / sub);
        boost::nowide::ofstream(dir / sub / "look.json")
          << R"({"format": "s2rtt-look", "version": 1, "name": "test-)" << sub << R"(", )"
          << R"("passes": [{"shader": "a.frag", "inputs": ["src"], "outputs": ["out"]}]})";
        boost::nowide::ofstream(dir / sub / "a.frag") << "#version 120\nvoid main() {}\n";
    }
    // The wanted mood (2) is kept across loading
    BOOST_TEST_REQUIRE(graphicsMod::worldLook::load(dir.get().string()));
    BOOST_TEST(graphicsMod::worldLook::getNumMoods() == 2u);
    BOOST_TEST(graphicsMod::worldLook::getMood() == 2u);
    BOOST_TEST(graphicsMod::worldLook::getInfo().name == "test-mood2");
    BOOST_TEST(graphicsMod::worldLook::getInfo().mood == 2u);
    graphicsMod::worldLook::setMood(1);
    BOOST_TEST(graphicsMod::worldLook::getInfo().name == "test-mood1");
    // More than the package has: the highest mood
    graphicsMod::worldLook::setMood(3);
    BOOST_TEST(graphicsMod::worldLook::getMood() == 2u);
    graphicsMod::worldLook::setMood(0);
    BOOST_TEST(graphicsMod::worldLook::getMood() == 0u);
    BOOST_TEST(graphicsMod::worldLook::getInfo().name == "test");
    BOOST_TEST(graphicsMod::worldLook::isShown());
}

// Colour world 4: the original light, the grass of the greenland drawn closer to the colors of the original
BOOST_FIXTURE_TEST_CASE(LookMoodGrassCloser, LookFixture)
{
    namespace wl = graphicsMod::worldLook;
    const std::array<const char*, 7> grass = {"gl_meadow1", "gl_meadow2",  "gl_meadow3",       "gl_meadowFlowers",
                                              "gl_steppe",  "gl_savannah", "gl_mountainMeadow"};
    // Sand, swamp and rock of the greenland and the ground of the other landscapes
    const std::array<const char*, 6> others = {"gl_desert1",  "gl_swamp",   "gl_mountain1",
                                               "wl_pasture1", "wl_lSteppe", "ww_tundra1"};
    wl::setMood(wl::MOOD_ORIGINAL);
    for(const char* terrain : grass)
        BOOST_TEST(wl::getGroundColorMatch(terrain) == 0.f);
    wl::setMood(wl::MOOD_GRASS_CLOSER);
    for(const char* terrain : grass)
        BOOST_TEST(wl::getGroundColorMatch(terrain) == 0.64f);
    for(const char* terrain : others)
        BOOST_TEST(wl::getGroundColorMatch(terrain) == 0.f);
    // The steppe and the savannah show the grass of the meadow on sand, the flower meadow with flowers: only that grass
    // moves, as far as the meadow's
    using graphicsMod::hdGround::GrassMix;
    BOOST_TEST((wl::getGrassMix("gl_steppe") == GrassMix::OnSand));
    BOOST_TEST((wl::getGrassMix("gl_savannah") == GrassMix::OnSand));
    BOOST_TEST((wl::getGrassMix("gl_meadowFlowers") == GrassMix::WithFlowers));
    BOOST_TEST(std::string(wl::MIXED_GRASS_TERRAIN) == "gl_meadow1");
    for(const char* terrain :
        {"gl_meadow1", "gl_meadow2", "gl_mountainMeadow", "gl_desert1", "wl_lSteppe", "wl_flowerPasture"})
        BOOST_TEST((wl::getGrassMix(terrain) == GrassMix::None));
    if(loaded)
    {
        for(const char* sub : {"mood1", "mood2", "mood3"})
        {
            boost::filesystem::create_directories(dir / sub);
            boost::nowide::ofstream(dir / sub / "look.json")
              << R"({"format": "s2rtt-look", "version": 1, "name": "test-)" << sub << R"(", )"
              << R"("passes": [{"shader": "a.frag", "inputs": ["src"], "outputs": ["out"]}]})";
            boost::nowide::ofstream(dir / sub / "a.frag") << "#version 120\nvoid main() {}\n";
        }
        // The light of the mood Original, not the highest mood of the package
        BOOST_TEST_REQUIRE(wl::load(dir.get().string()));
        BOOST_TEST(wl::getInfo().name == "test-mood2");
        BOOST_TEST(wl::getInfo().mood == wl::MOOD_ORIGINAL);
        BOOST_TEST(wl::getMood() == wl::MOOD_GRASS_CLOSER);
        wl::setMood(wl::MOOD_ORIGINAL);
        BOOST_TEST(wl::getMood() == wl::MOOD_ORIGINAL);
        BOOST_TEST(wl::getInfo().name == "test-mood2");
    }
    wl::setMood(0);
    BOOST_TEST(wl::getGroundColorMatch("gl_meadow1") == 0.f);
}

// Colour world 4: the switch look_grass_match sets how far the grass moves towards the original, in percent
BOOST_FIXTURE_TEST_CASE(LookGrassMatch, LookFixture)
{
    namespace wl = graphicsMod::worldLook;
    namespace reg = graphicsMod::reg;
    wl::setMood(wl::MOOD_GRASS_CLOSER);
    const reg::Key key = reg::Key::look_grass_match;
    const int prev = reg::value(key);
    BOOST_TEST(reg::entry(key).defaultValue == 64);
    // The ground drawn: HD texture with this mean color, the original texture with that one
    graphicsMod::hdGround::Tile tile;
    tile.meanColor = {{0.3f, 0.6f, 0.2f}};
    const std::array<float, 3> original = {{0.4f, 0.5f, 0.1f}};
    const auto drawnMean = [&](const char* terrain) {
        const auto tint = graphicsMod::hdGround::getTint(tile, original, wl::getGroundColorMatch(terrain));
        return std::array<float, 3>{
          {tile.meanColor[0] * tint[0], tile.meanColor[1] * tint[1], tile.meanColor[2] * tint[2]}};
    };
    // 0: the grass as with the colour world Original
    reg::set(key, 0);
    BOOST_TEST(drawnMean("gl_meadow1") == tile.meanColor);
    // 100: the mean color of the original
    reg::set(key, 100);
    for(unsigned c = 0; c < 3; c++)
        BOOST_TEST(drawnMean("gl_steppe")[c] == original[c], boost::test_tools::tolerance(1e-5f));
    // 50: half way
    reg::set(key, 50);
    BOOST_TEST(wl::getGroundColorMatch("gl_meadow2") == 0.5f);
    for(unsigned c = 0; c < 3; c++)
    {
        BOOST_TEST(drawnMean("gl_savannah")[c] == 0.5f * (tile.meanColor[c] + original[c]),
                   boost::test_tools::tolerance(1e-5f));
    }
    // Only the grass of the greenland and only with this mood
    reg::set(key, 100);
    BOOST_TEST(wl::getGroundColorMatch("gl_desert1") == 0.f);
    wl::setMood(wl::MOOD_ORIGINAL);
    BOOST_TEST(wl::getGroundColorMatch("gl_meadow1") == 0.f);
    reg::set(key, prev);
    wl::setMood(0);
}

// The players have no choice of the colour world: the start sets the one of the recommended look, the developer menu
// keeps what is saved
BOOST_FIXTURE_TEST_CASE(StartSetsTheRecommendedColourWorldOfThePlayers, LookFixture)
{
    const int recommended = graphicsMod::reg::recommendedValue(K::look_mood);
    const auto loadAtStart = [](const int mood, const bool devMenu) {
        libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
        section.setValue(graphicsMod::reg::entry(K::look_mood).key, mood);
        GraphicsModSettings settings;
        settings.load(&section);
        settings.devMenu = devMenu;
        graphicsMod::newLook::applyAtStart(settings);
        return settings.get(K::look_mood);
    };
    if(loaded)
    {
        for(const int mood : {0, 1, 2, recommended})
        {
            BOOST_TEST(loadAtStart(mood, false) == recommended);
            BOOST_TEST(loadAtStart(mood, true) == mood);
        }
    }
    // Without a package there is no colour world to correct
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    BOOST_TEST(loadAtStart(2, false) == 2);
}

BOOST_FIXTURE_TEST_CASE(KeysWithLookPackage, LookFixture)
{
    if(!loaded)
        return; // Built without RTTR_WORLD_LOOK
    BOOST_TEST_REQUIRE(graphicsMod::worldLook::isShown());
    GraphicsModSettings settings;
    // Without the developer menu the shader and feature keys switch nothing
    BOOST_TEST(mk::onKey(key(KeyType::F7), settings).empty());
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings).empty());
    BOOST_TEST(graphicsMod::worldLook::isShown());
    settings.devMenu = true;
    // No HD package: the HD key goes to the game (cheat mode)
    BOOST_TEST(mk::onKey(key(KeyType::F6), settings).empty());

    if(graphicsMod::terrainSurface::isAvailable())
    {
        // Feature key, default: the coast (soft beaches and edge of the water)
        BOOST_TEST_REQUIRE(graphicsMod::terrainSurface::getBlend() == graphicsMod::terrainSurface::BLEND_COAST);
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Coast off");
        BOOST_TEST(graphicsMod::terrainSurface::getBlend() == graphicsMod::terrainSurface::BLEND_COAST - 1);
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Coast on");
        BOOST_TEST(graphicsMod::terrainSurface::getBlend() == graphicsMod::terrainSurface::BLEND_COAST);

        settings.featureKeyTarget = "blend";
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Soft transitions off");
        BOOST_TEST(graphicsMod::terrainSurface::getBlend() == 0u);
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Soft transitions on");
        BOOST_TEST(graphicsMod::terrainSurface::getBlend() == graphicsMod::terrainSurface::BLEND_COAST);

        settings.featureKeyTarget = "terrain";
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Terrain shader off");
        BOOST_TEST(!graphicsMod::terrainSurface::isEnabled());
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Terrain shader on");
        BOOST_TEST(graphicsMod::terrainSurface::isEnabled());
    }
    if(graphicsMod::waterSurface::isAvailable())
    {
        settings.featureKeyTarget = "water";
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Water shader off");
        BOOST_TEST(!graphicsMod::waterSurface::isEnabled());
        mk::onKey(key(KeyType::F4), settings);
        BOOST_TEST(graphicsMod::waterSurface::isEnabled());
    }
    settings.featureKeyTarget = "look_net";
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Light and color off");
    BOOST_TEST(!graphicsMod::worldLook::arePassesEnabled());
    BOOST_TEST(graphicsMod::worldLook::isShown());
    mk::onKey(key(KeyType::F4), settings);
    BOOST_TEST(graphicsMod::worldLook::arePassesEnabled());

    // Features of the HD graphics need an HD package, unknown features do nothing
    settings.featureKeyTarget = "hd_world";
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings).empty());
    settings.featureKeyTarget = "coast";
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings).empty());

    // All key: the shaders are on, so all go off
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings) == "All effects off");
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    // A feature switched while the shaders are off says why it is not visible
    settings.featureKeyTarget = "look_net";
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Light and color off (Shaders off)");
    graphicsMod::worldLook::setPassesEnabled(true);
    // Shader key with Ctrl: the game gets it
    BOOST_TEST(mk::onKey(key(KeyType::F7, true), settings).empty());
    BOOST_TEST(!graphicsMod::worldLook::isShown());
}

BOOST_AUTO_TEST_CASE(ShadersWithoutPackage)
{
    English english;
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    GraphicsModSettings settings;
    settings.devMenu = true;
    // Default: without package nothing to show, the keys go to the game
    graphicsMod::worldLook::setShown(true);
    BOOST_TEST(!graphicsMod::worldLook::isAvailable());
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    BOOST_TEST(mk::onKey(key(KeyType::F7), settings).empty());

    // Switched on (--shaders): the shader key switches the shaders of the world, their features work
    graphicsMod::worldLook::setShadersWithoutPackage(true);
    BOOST_TEST(graphicsMod::worldLook::isAvailable());
    BOOST_TEST(!graphicsMod::worldLook::isLoaded());
    BOOST_TEST(graphicsMod::worldLook::isShown());
    BOOST_TEST(!graphicsMod::worldLook::getInfo().package);
    BOOST_TEST(!mk::onKey(key(KeyType::F7), settings).empty());
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    BOOST_TEST(!mk::onKey(key(KeyType::F7), settings).empty());
    BOOST_TEST(graphicsMod::worldLook::isShown());
    if(graphicsMod::waterSurface::isAvailable())
    {
        settings.featureKeyTarget = "water";
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Water shader off");
        mk::onKey(key(KeyType::F4), settings);
        BOOST_TEST(graphicsMod::waterSurface::isEnabled());
    }
    // No passes without package: the light and color feature has nothing to switch
    settings.featureKeyTarget = "look_net";
    BOOST_TEST(mk::onKey(key(KeyType::F4), settings).empty());
    // All key: the shaders go off (no HD package)
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings) == "All effects off");
    BOOST_TEST(!graphicsMod::worldLook::isShown());

    graphicsMod::worldLook::setShadersWithoutPackage(false);
    graphicsMod::worldLook::setShown(true);
    BOOST_TEST(!graphicsMod::worldLook::isShown());
}

// Players get one switch for the whole new look (the all key): without the developer menu F7 and F4 go on to the game
// and leave the shaders and their features as they are
BOOST_AUTO_TEST_CASE(ShaderAndFeatureKeysOnlyWithTheDeveloperMenu)
{
    English english;
    graphicsMod::worldLook::unload();
    hdAssets::unload();
    graphicsMod::worldLook::setShown(true);
    graphicsMod::worldLook::setShadersWithoutPackage(true);
    BOOST_TEST_REQUIRE(graphicsMod::worldLook::isShown());
    GraphicsModSettings settings;
    settings.featureKeyTarget = "water";
    const bool isWaterThere = graphicsMod::waterSurface::isAvailable();
    for(const KeyType kt : {KeyType::F7, KeyType::F4})
    {
        BOOST_TEST_CONTEXT(GraphicsModSettings::getKeyName(kt))
        {
            BOOST_TEST(mk::onKey(key(kt), settings).empty());
            BOOST_TEST(graphicsMod::worldLook::isShown());
            BOOST_TEST(graphicsMod::waterSurface::isEnabled() == isWaterThere);
        }
    }
    // With the developer menu the shader key switches the shaders alone, the feature key a single feature
    settings.devMenu = true;
    BOOST_TEST(!mk::onKey(key(KeyType::F7), settings).empty());
    BOOST_TEST(!graphicsMod::worldLook::isShown());
    BOOST_TEST(!mk::onKey(key(KeyType::F7), settings).empty());
    BOOST_TEST(graphicsMod::worldLook::isShown());
    if(isWaterThere)
    {
        BOOST_TEST(mk::onKey(key(KeyType::F4), settings) == "Water shader off");
        BOOST_TEST(!graphicsMod::waterSurface::isEnabled());
        mk::onKey(key(KeyType::F4), settings);
        BOOST_TEST(graphicsMod::waterSurface::isEnabled());
    }

    // The all key is the switch of the players
    settings.devMenu = false;
    BOOST_TEST(mk::onKey(key(KeyType::F5), settings) == "All effects off");
    BOOST_TEST(!graphicsMod::worldLook::isShown());

    graphicsMod::worldLook::setShadersWithoutPackage(false);
    graphicsMod::worldLook::setShown(true);
}

BOOST_AUTO_TEST_SUITE_END()
