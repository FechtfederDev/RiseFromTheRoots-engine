// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SwitchNotice.h"
#include <rttr/test/LocaleResetter.hpp>
#include <boost/test/unit_test.hpp>
#include <string>

BOOST_AUTO_TEST_SUITE(SwitchNoticeSuite)

// The texts in English; the German ones come from the catalog (locale/testGraphicsModTranslations.cpp)
BOOST_AUTO_TEST_CASE(Texts)
{
    namespace sn = graphicsMod::switchNotice;
    const rttr::test::LocaleResetter english("en_GB");
    BOOST_TEST(sn::hdText(false) == "HD textures off");
    BOOST_TEST(sn::lookText(true, "") == "Shaders on");
    BOOST_TEST(sn::lookText(true, "the shaders need GLSL 330, the driver has 0 (GL_VERSION '2.1')")
               == "Shaders not available: the shaders need GLSL 330, the driver has 0");
    // Off is off, whatever the reason
    BOOST_TEST(sn::lookText(false, "broken") == "Shaders off");
    BOOST_TEST(sn::allText(false, "") == "All effects off");
    BOOST_TEST(sn::allText(true, "broken") == "All effects on, Shaders not available: broken");
    BOOST_TEST(sn::switchText("Coast", false) == "Coast off");
    const std::string longReason(100, 'x');
    BOOST_TEST(sn::lookText(true, longReason).size() == std::string("Shaders not available: ").size() + 60u);
}

BOOST_AUTO_TEST_SUITE_END()
