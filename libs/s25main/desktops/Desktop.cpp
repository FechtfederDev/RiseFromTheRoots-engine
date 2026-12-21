// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Desktop.h"
#include "CaptureControl.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlText.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/ModKeys.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/ui/UiTheme.h"
#include "helpers/toString.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include <RescaleWindowProp.h>
#include <limits>

// Set to highest possible so it is drawn last
const unsigned Desktop::fpsDisplayId = std::numeric_limits<unsigned>::max();
constexpr DrawPoint fpsDisplayPos(800, 0);

Desktop::Desktop(glArchivItem_Bitmap* background)
    : Window(nullptr, 0, DrawPoint::all(0), VIDEODRIVER.getRenderSize()), background(background), lastFPS_(0)
{
    setScale(true);
    // The frame rate depends on the wall clock, the capture mode needs identical frames
    setFpsDisplay(!capture::isActive());
    // By default limit the maximum frame rate to 60 FPS - used for main menu
    if(SETTINGS.video.framerate < 0)
        VIDEODRIVER.setTargetFramerate(60);
    else
        VIDEODRIVER.setTargetFramerate(SETTINGS.video.framerate);
    updateFps(VIDEODRIVER.getFPS());
    graphicsMod::uiTheme::restartEntrance();
}

Desktop::~Desktop() = default;

void Desktop::drawImpl()
{
    unsigned curFPS = VIDEODRIVER.getFPS();
    if(curFPS != lastFPS_)
        updateFps(curFPS);

    if(background && !graphicsMod::uiTheme::drawDesktopBackground(getDrawRect(), *background))
        background->drawFull(getDrawRect());

    const graphicsMod::uiTheme::EntranceScope entrance;
    Window::drawImpl();
}

bool Desktop::msgKeyDown(const KeyEvent& ke)
{
    const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    if(graphicsMod::modKeys::opensMenu(ke, settings, graphicsMod::newLook::isAvailable()))
    {
        WINDOWMANAGER.toggleWindow(std::make_unique<iwGraphicsMod>());
        return true;
    }
    // Only the all key: the other keys of the mod act on the game world
    return graphicsMod::modKeys::getAction(ke, settings) == graphicsMod::modKeys::Action::All
           && !graphicsMod::modKeys::onKey(ke, settings).empty();
}

void Desktop::msgScreenResize(const ScreenResizeEvent& sr)
{
    Window::msgScreenResize(sr);
    // Resize to new screen size
    resize(sr.newSize);
    auto* fpsDisplay = getCtrl<ctrlText>(fpsDisplayId);
    if(fpsDisplay)
        fpsDisplay->setPos(scale(fpsDisplayPos));
}

void Desktop::setFpsDisplay(bool show)
{
    if(!show)
        deleteCtrl(fpsDisplayId);
    else if(!getCtrl<ctrlText>(fpsDisplayId) && SmallFont)
    {
        addText(fpsDisplayId, fpsDisplayPos, helpers::toString(lastFPS_) + " fps", COLOR_YELLOW, FontStyle::RIGHT,
                SmallFont);
    }
}

void Desktop::updateFps(unsigned newFps)
{
    auto* fpsDisplay = getCtrl<ctrlText>(fpsDisplayId);
    if(fpsDisplay)
        fpsDisplay->setText(helpers::toString(newFps) + " fps");
    lastFPS_ = newFps;
}
