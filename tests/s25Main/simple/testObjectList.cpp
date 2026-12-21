// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ObjectList.h"
#include <boost/test/unit_test.hpp>
#include <array>

namespace ol = graphicsMod::objectList;

namespace {
ol::Key makeKey(unsigned gf = 7)
{
    ol::Key key;
    static const int view = 0;
    key.view = &view;
    key.offset = DrawPoint(10, 20);
    key.firstPt = Position(-1, -2);
    key.lastPt = Position(30, 40);
    key.size = Extent(800, 600);
    key.zoom = 1.f;
    key.gf = gf;
    return key;
}

/// A sprite of 4 vertices: vertex i at (base + i, base - i), texture coordinate (i / 4, 1 - i / 4)
struct Sprite
{
    std::array<GLfloat, 8> vertices{}, texCoords{};
    graphicsMod::frame::SpriteArrays arrays;
    graphicsMod::frame::SpriteTexture texture;
    explicit Sprite(float base, unsigned tex)
    {
        for(unsigned i = 0; i < 4; i++)
        {
            vertices[i * 2] = base + static_cast<float>(i);
            vertices[i * 2 + 1] = base - static_cast<float>(i);
            texCoords[i * 2] = static_cast<float>(i) / 4.f;
            texCoords[i * 2 + 1] = 1.f - static_cast<float>(i) / 4.f;
        }
        arrays.vertices = vertices.data();
        arrays.texCoords = texCoords.data();
        texture.texture = tex;
    }
    void add() const { ol::addSprite(texture, 4, 0, false, &arrays); }
};
} // namespace

BOOST_AUTO_TEST_SUITE(ObjectListSuite)

BOOST_AUTO_TEST_CASE(RecordsOnlyOnRequest)
{
    const Sprite sprite(1.f, 5);
    ol::beginImage(makeKey());
    BOOST_TEST(!ol::isRecording());
    ol::endImage();
    BOOST_TEST(!ol::isUsable(makeKey()));

    ol::request();
    ol::beginImage(makeKey());
    BOOST_TEST(ol::isRecording());
    sprite.add();
    ol::endImage();
    BOOST_TEST(!ol::isRecording());
    BOOST_TEST(ol::isUsable(makeKey()));
    // Another frame of the game or another camera: not usable
    BOOST_TEST(!ol::isUsable(makeKey(8)));
    // The next image without a request ends it
    ol::beginImage(makeKey());
    ol::endImage();
    BOOST_TEST(!ol::isUsable(makeKey()));
}

BOOST_AUTO_TEST_CASE(KeepsScopesSpritesAndArrays)
{
    const Sprite a(1.f, 5), b(100.f, 6);
    ol::request();
    ol::beginImage(makeKey());
    {
        const ol::Scope stone(ol::Kind::Stone, nullptr, nullptr, nullptr, MapPoint(2, 3), DrawPoint(4, 5), 1.5f);
        a.add();
    }
    {
        const captureMask::ScopedLayer layer(captureMask::Layer::Tree);
        const ol::Scope node(ol::Kind::Node, nullptr, nullptr, nullptr, MapPoint(1, 1), DrawPoint(7, 8));
        b.add();
    }
    ol::endImage();
    BOOST_TEST_REQUIRE(ol::isUsable(makeKey()));
    const auto& e = ol::entries();
    BOOST_TEST_REQUIRE(e.size() == 6u);
    BOOST_TEST((e[0].kind == ol::Kind::Stone));
    BOOST_TEST((e[0].pt == MapPoint(2, 3)));
    BOOST_TEST(e[0].altitude == 1.5f);
    BOOST_TEST((e[1].kind == ol::Kind::Sprite));
    BOOST_TEST((e[2].kind == ol::Kind::End));
    BOOST_TEST((e[3].kind == ol::Kind::Node));
    BOOST_TEST((e[4].kind == ol::Kind::Sprite));
    BOOST_TEST((e[4].layer == captureMask::Layer::Tree));
    BOOST_TEST(e[4].texture == 6u);
    BOOST_TEST((e[5].kind == ol::Kind::End));
    const GLfloat* data = ol::data(e[4]);
    for(unsigned i = 0; i < 8; i++)
    {
        BOOST_TEST(data[i] == b.vertices[i]);
        BOOST_TEST(data[8 + i] == b.texCoords[i]);
    }
    BOOST_TEST(ol::data(e[1])[0] == 1.f);
}

BOOST_AUTO_TEST_CASE(DropsEmptyScopes)
{
    const Sprite a(1.f, 5);
    ol::request();
    ol::beginImage(makeKey());
    {
        // A figure drawing nothing: nothing for the mask pass
        const ol::Scope figure(ol::Kind::Figure, nullptr, nullptr, nullptr, MapPoint(1, 2), DrawPoint(0, 0));
    }
    {
        const ol::Scope node(ol::Kind::Node, nullptr, nullptr, nullptr, MapPoint(1, 1), DrawPoint(7, 8));
        a.add();
    }
    ol::endImage();
    BOOST_TEST_REQUIRE(ol::isUsable(makeKey()));
    const auto& e = ol::entries();
    BOOST_TEST_REQUIRE(e.size() == 3u);
    BOOST_TEST((e[0].kind == ol::Kind::Node));
    BOOST_TEST((e[2].kind == ol::Kind::End));
}

BOOST_AUTO_TEST_CASE(RedrawsObjectsDrawingOtherThings)
{
    const Sprite a(1.f, 5);
    ol::request();
    ol::beginImage(makeKey());
    {
        // Smoke from a shader: drawn again, its sprites are not kept
        const ol::Scope node(ol::Kind::Node, nullptr, nullptr, nullptr, MapPoint(1, 1), DrawPoint(7, 8), 0.f, true);
        BOOST_TEST(!ol::isRecording());
        a.add();
    }
    {
        // Text in a figure (armor): the figure is drawn again, its sprites so far are dropped
        const ol::Scope figure(ol::Kind::Figure, nullptr, nullptr, nullptr, MapPoint(2, 2), DrawPoint(9, 9));
        a.add();
        ol::addOtherDraw();
        BOOST_TEST(!ol::isRecording());
        a.add();
    }
    BOOST_TEST(ol::isRecording());
    a.add();
    ol::endImage();
    BOOST_TEST_REQUIRE(ol::isUsable(makeKey()));
    const auto& e = ol::entries();
    BOOST_TEST_REQUIRE(e.size() == 3u);
    BOOST_TEST((e[0].kind == ol::Kind::Redraw));
    BOOST_TEST((e[0].scope == ol::Kind::Node));
    BOOST_TEST((e[1].kind == ol::Kind::Redraw));
    BOOST_TEST((e[1].scope == ol::Kind::Figure));
    BOOST_TEST((e[2].kind == ol::Kind::Sprite));
    BOOST_TEST(e[2].data == 0u);
}

BOOST_AUTO_TEST_CASE(ScopesAroundARedrawHoldIt)
{
    using ol::Kind;
    const Sprite a(1.f, 5);
    ol::request();
    ol::beginImage(makeKey());
    {
        // All its sprites listed
        const ol::Scope node(Kind::Node, nullptr, nullptr, nullptr, MapPoint(1, 1), DrawPoint(7, 8));
        a.add();
    }
    {
        // A figure in it drawing differently in the mask pass
        const ol::Scope node(Kind::Node, nullptr, nullptr, nullptr, MapPoint(2, 1), DrawPoint(7, 8));
        a.add();
        const ol::Scope figure(Kind::Figure, nullptr, nullptr, nullptr, MapPoint(2, 1), DrawPoint(7, 8), 0.f, true);
    }
    {
        // Text two scopes deep
        const ol::Scope node(Kind::Node, nullptr, nullptr, nullptr, MapPoint(3, 1), DrawPoint(7, 8));
        const ol::Scope figure(Kind::Figure, nullptr, nullptr, nullptr, MapPoint(3, 1), DrawPoint(7, 8));
        a.add();
        const ol::Scope inner(Kind::Figure, nullptr, nullptr, nullptr, MapPoint(3, 1), DrawPoint(7, 8));
        ol::addOtherDraw();
    }
    ol::endImage();
    BOOST_TEST_REQUIRE(ol::isUsable(makeKey()));
    const auto& e = ol::entries();
    BOOST_TEST_REQUIRE(e.size() == 13u);
    BOOST_TEST((e[0].kind == Kind::Node));
    BOOST_TEST(!e[0].holdsRedraw);
    BOOST_TEST((e[3].kind == Kind::Node));
    BOOST_TEST(e[3].holdsRedraw);
    BOOST_TEST((e[5].kind == Kind::Redraw));
    BOOST_TEST((e[7].kind == Kind::Node));
    BOOST_TEST(e[7].holdsRedraw);
    BOOST_TEST((e[8].kind == Kind::Figure));
    BOOST_TEST(e[8].holdsRedraw);
    BOOST_TEST((e[10].kind == Kind::Redraw));
}

BOOST_AUTO_TEST_CASE(OtherDrawsOutsideObjectsStopTheList)
{
    const Sprite a(1.f, 5);
    // Outside of an object
    ol::request();
    ol::beginImage(makeKey());
    a.add();
    ol::addOtherDraw();
    BOOST_TEST(!ol::isRecording());
    ol::endImage();
    BOOST_TEST(!ol::isUsable(makeKey()));
    // In a boundary stone (drawn by the view, not by an object)
    ol::request();
    ol::beginImage(makeKey());
    {
        const ol::Scope stone(ol::Kind::Stone, nullptr, nullptr, nullptr, MapPoint(2, 3), DrawPoint(4, 5), 1.5f);
        ol::addOtherDraw();
    }
    ol::endImage();
    BOOST_TEST(!ol::isUsable(makeKey()));
    // A sprite without arrays
    ol::request();
    ol::beginImage(makeKey());
    ol::addSprite(a.texture, 4, 0, false, nullptr);
    ol::endImage();
    BOOST_TEST(!ol::isUsable(makeKey()));
}

BOOST_AUTO_TEST_SUITE_END()
