// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewFrame.h"
#include "CollisionDetection.h"
#include "RTTR_Assert.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlMinimap.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "ingameWindows/IngameWindow.h"
#include "gameData/MinimapConsts.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace graphicsMod::overview {

namespace {
    /// The edges of the square for the two sizes of the original (iwMinimap)
    constexpr unsigned SMALL_EDGE = 170, BIG_EDGE = 370;
    /// Along the frame this far from a lower corner both edges are grabbed
    constexpr int CORNER_PX = 24;
    /// The narrowest frame to grab, where the pictures of the border are thinner
    constexpr unsigned MIN_FRAME_PX = 6;
    /// The line along the edge under the mouse, in the gold of the frames, stronger while it is drawn
    constexpr unsigned LINE_PX = 2;
    constexpr unsigned HOVER_COLOR = 0xA0E8C060;
    constexpr unsigned DRAG_COLOR = 0xFFF2D49A;

    /// 0 for one of the two sizes of the original
    unsigned getKeptEdge() { return static_cast<unsigned>(reg::value(reg::Key::ui_minimap_edge_px)); }
    void keepEdge(const unsigned edge)
    {
        reg::set(reg::Key::ui_minimap_edge_px, static_cast<int>(edge));
        // (the settings file, for the next start of the game)
        SETTINGS.getGraphicsMod().set(reg::Key::ui_minimap_edge_px, static_cast<int>(edge));
    }
} // namespace

Grip getGrip(const Rect& window, const Extent& frame, const Position& mousePos)
{
    if(!isPointInRect(mousePos, window))
        return {};
    const auto frameX = static_cast<int>(std::max(frame.x, MIN_FRAME_PX));
    const auto frameY = static_cast<int>(std::max(frame.y, MIN_FRAME_PX));
    Grip grip;
    grip.isLeft = mousePos.x < window.left + frameX;
    grip.isRight = mousePos.x >= window.right - frameX;
    grip.isBottom = mousePos.y >= window.bottom - frameY;
    if(grip.isBottom)
    {
        grip.isLeft = mousePos.x < window.left + CORNER_PX;
        grip.isRight = mousePos.x >= window.right - CORNER_PX;
    } else if(grip.isAny())
        grip.isBottom = mousePos.y >= window.bottom - CORNER_PX;
    return grip;
}

unsigned limitEdge(const Measures& measures, const unsigned edge, const Extent& screen, const unsigned minEdge)
{
    RTTR_Assert(measures.aspect > 0.f);
    const float roomX = static_cast<float>(screen.x) - static_cast<float>(measures.border.x);
    const float roomY = static_cast<float>(screen.y) - static_cast<float>(measures.border.y + measures.belowPx);
    const float maxWidth = std::max(std::min(roomX, roomY * measures.aspect), 0.f);
    // (the larger side of the map fills the square, each reduced by its borders)
    const float maxEdge = std::max(maxWidth + static_cast<float>(measures.border.x),
                                   (maxWidth / measures.aspect) + static_cast<float>(measures.border.y));
    return std::max(std::min(edge, static_cast<unsigned>(maxEdge)), minEdge);
}

unsigned getEdge(const Measures& measures, const Grip& grip, const Extent& wanted, const Extent& screen,
                 const unsigned minEdge)
{
    RTTR_Assert(grip.isAny() && measures.aspect > 0.f);
    const float byWidth = static_cast<float>(wanted.x) - static_cast<float>(measures.border.x);
    const float byHeight =
      (static_cast<float>(wanted.y) - static_cast<float>(measures.border.y + measures.belowPx)) * measures.aspect;
    const bool hasSide = grip.isLeft || grip.isRight;
    // At a corner the mouse moves freely while the map keeps its shape: the mean of both follows it best
    const float width = hasSide && grip.isBottom ? (byWidth + byHeight) / 2.f : (hasSide ? byWidth : byHeight);
    const float edge = std::max(width + static_cast<float>(measures.border.x),
                                (width / measures.aspect) + static_cast<float>(measures.border.y));
    return limitEdge(measures, static_cast<unsigned>(std::lround(std::max(edge, 0.f))), screen, minEdge);
}

Frame::Frame(IngameWindow& window, const unsigned id, const ctrlMinimap& map, const float aspect,
             const unsigned minEdge)
    : Window(&window, id, DrawPoint(0, 0)), window_(window), map_(map), aspect_(aspect), minEdge_(minEdge),
      windowSize_(window.getFullSize()), screenSize_(VIDEODRIVER.getRenderSize())
{}

Extent Frame::getBorderStart() const
{
    return Extent(map_.getPos());
}

Extent Frame::getBorderEnd() const
{
    return window_.getFullSize() - window_.getIwSize() - getBorderStart();
}

Measures Frame::getMeasures() const
{
    return Measures{aspect_, window_.getFullSize() - window_.getIwSize(),
                    window_.getIwSize().y - map_.getCurMapSize().y};
}

void Frame::resizeWindow(const unsigned edge)
{
    window_.resize(Extent::all(edge));
    windowSize_ = window_.getFullSize();
}

void Frame::applyKeptEdge()
{
    if(getKeptEdge() > 0u)
        resizeWindow(limitEdge(getMeasures(), getKeptEdge(), VIDEODRIVER.getRenderSize(), minEdge_));
}

Grip Frame::getGripAt(const Position& mousePos) const
{
    // (the buttons of the title bar lie above the edges at the sides)
    if(window_.isMinimized() || mousePos.y < window_.getDrawRect().top + static_cast<int>(getBorderStart().y))
        return {};
    return getGrip(window_.getDrawRect(), getBorderEnd(), mousePos);
}

void Frame::msgPaintBefore()
{
    Window::msgPaintBefore();
    if(window_.getFullSize() != windowSize_)
    {
        // The button of the window gave it a size of the original
        keepEdge(0);
        windowSize_ = window_.getFullSize();
    }
    if(VIDEODRIVER.getRenderSize() != screenSize_ && !window_.isMinimized())
    {
        screenSize_ = VIDEODRIVER.getRenderSize();
        applyKeptEdge();
    }
}

bool Frame::msgLeftDown(const MouseCoords& mc)
{
    const Grip grip = getGripAt(mc.pos);
    if(!grip.isAny())
        return false;
    const Extent screen = VIDEODRIVER.getRenderSize();
    const Rect window = window_.getDrawRect();
    drag_ = Drag{grip, window, mc.pos, window.bottom >= static_cast<int>(screen.y)};
    // The map would move to the place under the mouse
    window_.lockRegion(this, Rect(Position(0, 0), screen));
    return true;
}

bool Frame::msgLeftUp(const MouseCoords& /*mc*/)
{
    if(!drag_)
        return false;
    release();
    return true;
}

void Frame::release()
{
    if(!drag_)
        return;
    drag_.reset();
    window_.freeRegion(this);
}

bool Frame::msgMouseMove(const MouseCoords& mc)
{
    if(!drag_)
        return false;
    const Rect& start = drag_->window;
    const Grip grip = drag_->grip;
    const Position delta = mc.pos - drag_->mousePos;
    const Position wanted = Position(start.getSize()) + Position(grip.isLeft ? -delta.x : delta.x, delta.y);
    const unsigned edge =
      getEdge(getMeasures(), grip, Extent(elMax(wanted, Position::all(0))), VIDEODRIVER.getRenderSize(), minEdge_);
    keepEdge(edge);
    resizeWindow(edge);
    // The edges not grabbed stay
    const Position size(window_.getSize());
    window_.setPos(DrawPoint(grip.isLeft ? start.right - size.x : start.left,
                             drag_->isAtBottom && !grip.isBottom ? start.bottom - size.y : start.top));
    return true;
}

void Frame::drawImpl()
{
    const Position mousePos = VIDEODRIVER.getMousePos();
    const bool isHovered = !VIDEODRIVER.isLeftDown() && WINDOWMANAGER.findWindowAtPos(mousePos) == &window_;
    const Grip grip = drag_ ? drag_->grip : (isHovered ? getGripAt(mousePos) : Grip{});
    if(!grip.isAny())
        return;
    const unsigned color = drag_ ? DRAG_COLOR : HOVER_COLOR;
    const Rect window = window_.getDrawRect();
    const int top = window.top + static_cast<int>(getBorderStart().y);
    const Extent side(LINE_PX, static_cast<unsigned>(window.bottom - top) - (grip.isBottom ? LINE_PX : 0u));
    if(grip.isLeft)
        drawRectangle(Rect(Position(window.left, top), side), color);
    if(grip.isRight)
        drawRectangle(Rect(Position(window.right - static_cast<int>(LINE_PX), top), side), color);
    if(grip.isBottom)
    {
        const Position pos(window.left, window.bottom - static_cast<int>(LINE_PX));
        drawRectangle(Rect(pos, Extent(window.getSize().x, LINE_PX)), color);
    }
}

bool isFrameShown()
{
    return reg::value(reg::Key::ui_minimap_resize) != 0 && newLook::isOn();
}

void syncFrame(IngameWindow& window, const unsigned id, const ctrlMinimap& map, const MapExtent& mapSize)
{
    auto* const frame = window.getCtrl<Frame>(id);
    if(isFrameShown() == (frame != nullptr))
        return;
    if(frame)
    {
        frame->release();
        window.deleteCtrl(id);
        if(getKeptEdge() > 0u)
            window.resize(Extent::all(SETTINGS.ingame.minimapExtended ? BIG_EDGE : SMALL_EDGE));
        return;
    }
    const float aspect = static_cast<float>(mapSize.x * MINIMAP_SCALE_X) / static_cast<float>(mapSize.y);
    window.addCtrl(std::make_unique<Frame>(window, id, map, aspect, SMALL_EDGE))->applyKeptEdge();
}

} // namespace graphicsMod::overview
