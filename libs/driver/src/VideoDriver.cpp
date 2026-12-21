// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/VideoDriver.h"
#include "commonDefines.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "helpers/mathFuncs.h"
#include <algorithm>
#include <stdexcept>

// Do not inline! That would break DLL compatibility:
// http://stackoverflow.com/questions/32444520/how-to-handle-destructors-in-dll-exported-interfaces
IVideoDriver::~IVideoDriver() = default;

namespace {
/// Smallest GUI the game supports: the frame of the game interface needs 640x480 (CustomBorderBuilder::buildBorder)
constexpr Extent minGuiSize(640, 480);
} // namespace

/**
 *  Konstruktor von @p VideoDriver.
 *
 *  @param[in] CallBack DriverCallback für Rückmeldungen.
 */
VideoDriver::VideoDriver(VideoDriverLoaderInterface* CallBack)
    : CallBack(CallBack), initialized(false), displayMode_(DisplayMode::Windowed), renderSize_(0, 0),
      scaledRenderSize_(0, 0), dpiScale_(1.f), guiScale_(100), autoGuiScale_(false), requestedGuiScale_(100)
{
    std::fill(keyboard.begin(), keyboard.end(), false);
}

Position VideoDriver::getMousePos() const
{
    return mouse_xy.pos;
}

/**
 *  Funktion zum Auslesen ob die Linke Maustaste gedrückt ist.
 *
 *  @return @p true bei Gedrückt, @p false bei Losgelassen
 */
bool VideoDriver::getMouseStateL() const
{
    return mouse_xy.ldown;
}

/**
 *  Funktion zum Auslesen ob die Rechte Maustaste gedrückt ist.
 *
 *  @return @p true bei Gedrückt, @p false bei Losgelassen
 */
bool VideoDriver::getMouseStateR() const
{
    return mouse_xy.rdown;
}

/**
 * Function to check if at least 1 finger is on screen.
 *
 *  @return @p true at least 1 finger, @p false when mouse used
 */
bool VideoDriver::isTouchEvent() const
{
    return mouse_xy.num_tfingers > 0;
}

VideoMode VideoDriver::findClosestVideoMode(const VideoMode mode) const
{
    std::vector<VideoMode> avModes = listVideoModes();
    if(avModes.empty())
        throw std::runtime_error("No supported video modes found!");
    unsigned minSizeDiff = std::numeric_limits<unsigned>::max();
    VideoMode best = avModes.front();
    for(const VideoMode& current : avModes)
    {
        const auto dw = absDiff(current.width, mode.width);
        const auto dh = absDiff(current.height, mode.height);
        unsigned sizeDiff = dw * dw + dh * dh;
        if(sizeDiff < minSizeDiff)
        {
            minSizeDiff = sizeDiff;
            best = current;
        }
    }
    return best;
}

void VideoDriver::setNewSize(VideoMode windowSize, Extent renderSize)
{
    windowSize_ = windowSize;
    renderSize_ = renderSize;

    const auto ratioXY = PointF(renderSize_) / PointF(windowSize_.width, windowSize_.height);
    dpiScale_ = (ratioXY.x + ratioXY.y) / 2.f; // use the average ratio of both axes

    guiScale_ = fitGuiScale(autoGuiScale_ ? getGuiScaleRange().recommendedPercent : requestedGuiScale_);

    scaledRenderSize_ = guiScale_.screenToView<Extent>(renderSize);
}

GuiScale VideoDriver::fitGuiScale(unsigned percent) const
{
    // A GUI scale chosen for a large screen (e.g. 250% for 4K) must not shrink the GUI of a small window below the
    // minimum, the game interface has no frame then. Only lowered where it would be too small, never below 100%.
    if(renderSize_.x == 0 || renderSize_.y == 0)
        return GuiScale(percent);
    while(percent > 100u)
    {
        const auto guiSize = GuiScale(percent).screenToView<Extent>(renderSize_);
        if(guiSize.x >= minGuiSize.x && guiSize.y >= minGuiSize.y)
            break;
        --percent;
    }
    return GuiScale(percent);
}

void VideoDriver::setGuiScalePercent(unsigned percent)
{
    autoGuiScale_ = (percent == 0);
    if(autoGuiScale_)
        percent = getGuiScaleRange().recommendedPercent;
    requestedGuiScale_ = percent;

    const GuiScale newGuiScale = fitGuiScale(percent);
    if(guiScale_.percent() == newGuiScale.percent())
        return;

    // translate current mouse position to screen space
    const auto screenPos = guiScale_.viewToScreen(mouse_xy.pos);

    guiScale_ = newGuiScale;
    scaledRenderSize_ = guiScale_.screenToView<Extent>(renderSize_);
    CallBack->windowResized();

    // move cursor to new position in view space
    // must happen after window resize event to avoid drawing spurious hover events
    mouse_xy.pos = guiScale_.screenToView(screenPos);
    CallBack->msgMouseMove(mouse_xy);
}

GuiScaleRange VideoDriver::getGuiScaleRange() const
{
    constexpr auto min = 100u;
    const auto recommended = std::max(min, helpers::iround<unsigned>(dpiScale_ * 100.f));
    const auto maxScaleXY = renderSize_ / PointF(800.f, 600.f);
    const auto maxScale = std::min(maxScaleXY.x, maxScaleXY.y);
    // if the window shrinks below its minimum size of 800x600, max can be smaller than recommended
    const auto max = std::max(helpers::iround<unsigned>(maxScale * 100.f), recommended);

    return GuiScaleRange{min, max, recommended};
}
