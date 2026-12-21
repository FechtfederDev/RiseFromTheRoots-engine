// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrConfig.h"
#include "files.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SwitchNotice.h"
#include "languages.h"
#include "mygettext/readCatalog.h"
#include <rttr/test/LocaleResetter.hpp>
#include <boost/test/unit_test.hpp>
#include <map>
#include <string>

namespace reg = graphicsMod::reg;

BOOST_AUTO_TEST_SUITE(GraphicsModTranslations)

// The menu of the graphics mod is shown in the language of the game: every text of the register is in the German
// catalog (graphicsMod/languages/rttr-de.po, merged into the catalogs of the game)
BOOST_AUTO_TEST_CASE(RegisterTextsHaveAGermanTranslation)
{
    const std::map<std::string, std::string> catalog =
      mygettext::readCatalog((RTTRCONFIG.expandPath(s25::folders::languages) / "rttr-de.mo").string(), "UTF-8");
    BOOST_TEST_REQUIRE(!catalog.empty());
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        for(const char* text : {e.group, e.subgroup, e.menuItem, e.text})
            BOOST_TEST((*text == '\0' || catalog.count(text) == 1u), text);
    }
    for(const std::string& group : graphicsMod::menu::getGroups())
        BOOST_TEST(catalog.count(group) == 1u, group);
}

// Texts of RttR its own catalog leaves open (graphicsMod/languages/rttr): an entry that is only a guess (fuzzy) or
// missing in the template does not hide them, a translation there wins
BOOST_AUTO_TEST_CASE(OpenTextsOfRttRHaveAGermanTranslation)
{
    const std::map<std::string, std::string> catalog =
      mygettext::readCatalog((RTTRCONFIG.expandPath(s25::folders::languages) / "rttr-de.mo").string(), "UTF-8");
    const auto translate = [&catalog](const std::string& text) {
        const auto it = catalog.find(text);
        return it == catalog.end() ? std::string() : it->second;
    };
    BOOST_TEST(translate("Tannery") == "Gerberei");
    BOOST_TEST(translate("Skinner") == "Abdecker");
    BOOST_TEST(translate("Show building radius") == "Reichweite der Geb\xC3\xA4ude anzeigen");
    BOOST_TEST(translate("Options") == "Einstellungen");
}

BOOST_AUTO_TEST_CASE(NoticesInGerman)
{
    namespace sn = graphicsMod::switchNotice;
    const rttr::test::LocaleResetter resetter("C");
    LANGUAGES.setLanguage("de");
    BOOST_TEST(sn::hdText(true) == "HD-Texturen aktiv");
    BOOST_TEST(sn::lookText(false, "") == "Shader inaktiv");
    BOOST_TEST(sn::allText(false, "") == "Alle Effekte inaktiv");
    BOOST_TEST(sn::switchText("Wasser", true) == "Wasser aktiv");
}

// Who misses the graphics reads in the own language where they belong
BOOST_AUTO_TEST_CASE(NoticeOfMissingGraphicsInGerman)
{
    const std::map<std::string, std::string> catalog =
      mygettext::readCatalog((RTTRCONFIG.expandPath(s25::folders::languages) / "rttr-de.mo").string(), "UTF-8");
    for(const char* text :
        {"Graphics not found",
         "The new graphics of %1% were not found. %1% needs them: without them the game runs as Return to the Roots, "
         "without the functions of the mod.",
         "The new graphics of %1% are missing or incomplete. %1% needs them: without them the game runs as Return to "
         "the Roots, without the functions of the mod.",
         "The graphics are missing: please run the setup", "They belong in this folder:",
         "Please run the setup (%1%). It converts the graphics and puts them there. Then start the game again."})
        BOOST_TEST(catalog.count(text) == 1u, text);
}

BOOST_AUTO_TEST_SUITE_END()
