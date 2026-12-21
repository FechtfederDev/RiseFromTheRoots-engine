// Copyright (C) 2005 - 2022 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "PointOutput.h"
#include "graphicsMod/ObjectHook.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noTree.h"
#include "gameData/MapConsts.h"
#include "rttr/test/random.hpp"
#include <glad/glad.h>
#include <boost/test/unit_test.hpp>
#include <stdexcept>

BOOST_AUTO_TEST_SUITE(GameWorldViewTests)

namespace {
using EmptyWorldFixture1P = WorldFixture<CreateEmptyWorld, 1>;

// GL state calls of captureMask::end and of the draws of the mask pass, not provided by the dummy renderer of the tests
void APIENTRY noTexEnvi(GLenum, GLenum, GLint) {}
void APIENTRY noTexEnvf(GLenum, GLenum, GLfloat) {}
void APIENTRY noTexEnvfv(GLenum, GLenum, const GLfloat*) {}
void APIENTRY noColorMask(GLboolean, GLboolean, GLboolean, GLboolean) {}
void APIENTRY noAlphaFunc(GLenum, GLfloat) {}
void APIENTRY noEnable(GLenum) {}
void APIENTRY noDisable(GLenum) {}

void stubMaskGl()
{
    if(glTexEnvi)
        return;
    glTexEnvi = noTexEnvi;
    glTexEnvf = noTexEnvf;
    glTexEnvfv = noTexEnvfv;
    glColorMask = noColorMask;
    glAlphaFunc = noAlphaFunc;
    glEnable = noEnable;
    glDisable = noDisable;
}

unsigned numDrawArrays = 0;
void APIENTRY countDrawArrays(GLenum, GLint, GLsizei)
{
    numDrawArrays++;
}

/// Number of draws of a surface batch of the mask pass with one run, left by an exception if isThrown
unsigned drawSurfaceBatch(const bool isThrown)
{
    const auto prevDrawArrays = glDrawArrays;
    glDrawArrays = countDrawArrays;
    numDrawArrays = 0;
    try
    {
        captureMask::SurfaceBatch batch(GL_TRIANGLES);
        batch.add(0, 3);
        if(isThrown)
            throw std::runtime_error("fault in drawing");
    } catch(const std::runtime_error&)
    {}
    glDrawArrays = prevDrawArrays;
    return numDrawArrays;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(HasCorrectDrawCoords, EmptyWorldFixture1P)
{
    uiHelper::initGUITests(); // Required for GameWorldView

    GameWorldViewer gwv(0, world);
    const auto viewSize = rttr::test::randomPoint<Extent>(100, 1000);
    GameWorldView view(gwv, Position(0, 0), viewSize);
    BOOST_TEST(view.getPos() == Position(0, 0));
    BOOST_TEST(view.getSize() == viewSize);
    BOOST_TEST(view.getFirstPt() == Position(-1, -1));
    BOOST_TEST(view.getLastPt().x > static_cast<int>(viewSize.x / TR_W));
    BOOST_TEST(view.getLastPt().y > static_cast<int>(viewSize.y / TR_H));

    const auto origFirstPt = view.getFirstPt();
    const auto origLastPt = view.getLastPt();
    auto newOffset = rttr::test::randomPoint<DrawPoint>(100, 200);
    BOOST_TEST_REQUIRE(view.getOffset() == DrawPoint(0, 0));
    view.moveTo(newOffset);
    BOOST_TEST_REQUIRE(view.getOffset() == newOffset);
    const auto offsetFirstPt = view.getFirstPt();
    const auto offsetLastPt = view.getLastPt();
    BOOST_TEST(offsetFirstPt.x > origFirstPt.x);
    BOOST_TEST(offsetFirstPt.y > origFirstPt.y);
    BOOST_TEST(offsetLastPt.x > origLastPt.x);
    BOOST_TEST(offsetLastPt.y > origLastPt.y);
    // Relative move
    {
        const auto offset = rttr::test::randomPoint<Position>(-100, 70); // Smallish max offset to not exceed map size
        view.moveBy(offset);
        BOOST_TEST_REQUIRE(view.getOffset() == newOffset + offset);
    }

    // Don't move if moved by multiples of total size
    {
        const DrawPoint drawSize(world.getSize() * DrawPoint(TR_W, TR_H));
        // Absolute
        view.moveTo(newOffset + drawSize);
        BOOST_TEST_REQUIRE(view.getOffset() == newOffset);
        // Relative +-
        view.moveBy(drawSize);
        BOOST_TEST_REQUIRE(view.getOffset() == newOffset);
        view.moveBy(drawSize);
        BOOST_TEST_REQUIRE(view.getOffset() == newOffset);
        // Absolute by multiples of the size
        const auto offset = rttr::test::randomPoint<Position>(1, 10);
        view.moveTo(newOffset + (drawSize * rttr::test::randomPoint<Position>(2, 5)) + offset);
        BOOST_TEST_REQUIRE(view.getOffset() == newOffset + offset);
    }

    // Move back to start restores first/last points
    view.moveTo({0, 0});
    BOOST_TEST_REQUIRE(view.getOffset() == DrawPoint(0, 0));
    BOOST_TEST(view.getFirstPt() == origFirstPt);
    BOOST_TEST(view.getLastPt() == origLastPt);
    // Relative move also updates first/last point
    view.moveBy(newOffset);
    BOOST_TEST_REQUIRE(view.getOffset() == newOffset);
    BOOST_TEST(view.getFirstPt() == offsetFirstPt);
    BOOST_TEST(view.getLastPt() == offsetLastPt);
}

BOOST_FIXTURE_TEST_CASE(GetsCorrectMaxHeight, EmptyWorldFixture1P)
{
    uiHelper::initGUITests(); // Required for GameWorldView

    GameWorldViewer gwv(0, world);
    const auto viewSize = rttr::test::randomPoint<Extent>(100, 1000);
    GameWorldView view(gwv, Position(0, 0), viewSize);
    BOOST_TEST(gwv.getMaxNodeAltitude() == world.getNode(MapPoint(0, 0)).altitude); // All same height

    {
        EmptyWorldFixture1P world2;
        const auto newMaxHeight = world2.world.getNodeWriteable(MapPoint(0, 0)).altitude *= 2;
        GameWorldViewer gwv2(0, world2.world);
        BOOST_TEST(gwv2.getMaxNodeAltitude() == newMaxHeight);
        GameWorldView view2(gwv2, Position(0, 0), viewSize);
        BOOST_TEST(view2.getFirstPt() == view.getFirstPt());
        BOOST_TEST(view2.getLastPt().x == view.getLastPt().x);
        BOOST_TEST(view2.getLastPt().y > view.getLastPt().y); // Should have increased due to higher altitude

        // React on height changes, at least after moves
        world.changeAltitude(MapPoint(0, 0), newMaxHeight);
        view.moveBy(DrawPoint(0, 0)); // no-op move
        BOOST_TEST(gwv.getMaxNodeAltitude() == newMaxHeight);
        BOOST_TEST(view.getFirstPt() == view2.getFirstPt());
        BOOST_TEST(view.getLastPt() == view2.getLastPt());
    }
}

BOOST_FIXTURE_TEST_CASE(TreesCountOnceWithMaskPass, EmptyWorldFixture1P)
{
    // The mask pass of the graphics mod (world look, capture mode) draws the objects a second time, between
    // objectHook::beginObjects and endObjects. The trees drawn there must not count for the bird sounds (display only,
    // nothing audible may change).
    uiHelper::initGUITests();
    GameWorldViewer gwv(0, world);
    const GameWorldView view(gwv, Position(0, 0), Extent(200, 200));
    const MapPoint pt(3, 4);
    world.setNO(pt, new noTree(pt, 0, 3));
    noBase& tree = *world.getNode(pt).obj;

    noTree::resetDrawCounter();
    tree.draw(DrawPoint(10, 10));
    BOOST_TEST(noTree::queryDrawCounter() == 1u);

    stubMaskGl();
    captureMask::begin({});
    graphicsMod::objectHook::beginObjects(view);
    tree.draw(DrawPoint(10, 10));
    graphicsMod::objectHook::endObjects();
    captureMask::end();
    BOOST_TEST(noTree::queryDrawCounter() == 1u);

    tree.draw(DrawPoint(10, 10));
    BOOST_TEST(noTree::queryDrawCounter() == 2u);
}

BOOST_AUTO_TEST_CASE(SurfaceBatchLeftByExceptionDrawsNothing)
{
    // The runs of the mask pass are drawn at the end of the batch, but not while an exception leaves it (the crash
    // handler of the game after a fault in drawing)
    stubMaskGl();
    captureMask::begin({});
    BOOST_TEST(drawSurfaceBatch(false) == 1u);
    BOOST_TEST(drawSurfaceBatch(true) == 0u);
    captureMask::end();
}

BOOST_AUTO_TEST_SUITE_END()
