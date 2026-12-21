// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskMainMenu.h"
#include "CollisionDetection.h"
#include "GlobalVars.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlTimer.h"
#include "desktops/dskCredits.h"
#include "desktops/dskIntro.h"
#include "desktops/dskMultiPlayer.h"
#include "desktops/dskOptions.h"
#include "desktops/dskReturnToFuture.h"
#include "desktops/dskSinglePlayer.h"
#include "desktops/dskTest.h"
#include "graphicsMod/ModKeys.h"
#include "graphicsMod/ui/UiFooter.h"
#include "ingameWindows/iwMsgbox.h"
#include "ingameWindows/iwTextfile.h"

enum
{
    ID_btSingleplayer = dskMenuBase::ID_FIRST_FREE,
    ID_btMultiplayer,
    ID_btOptions,
    ID_btIntro,
    ID_btReadme,
    ID_btCredits,
    ID_btQuit,
    ID_btReturnToFuture,
    ID_logo,
    ID_tmrDebugData
};

dskMainMenu::dskMainMenu()
{
    RTTR_Assert(dskMenuBase::ID_FIRST_FREE <= 3);

    addTextButton(ID_btSingleplayer, DrawPoint(BUTTON_COLUMN_LEFT, 180), Extent(220, 22), TextureColor::Green2,
                  _("Singleplayer"), NormalFont);
    addTextButton(ID_btMultiplayer, DrawPoint(BUTTON_COLUMN_LEFT, 210), Extent(220, 22), TextureColor::Green2,
                  _("Multiplayer"), NormalFont);
    addTextButton(ID_btOptions, DrawPoint(BUTTON_COLUMN_LEFT, 250), Extent(220, 22), TextureColor::Green2, _("Options"),
                  NormalFont);
    // The graphics mod offers its workshop below the options, the buttons after it move down by one row
    const bool hasReturnToFuture = dskReturnToFuture::isOffered();
    const int rowShift = hasReturnToFuture ? 30 : 0;
    if(hasReturnToFuture)
    {
        addTextButton(ID_btReturnToFuture, DrawPoint(BUTTON_COLUMN_LEFT, 280), Extent(220, 22), TextureColor::Green2,
                      graphicsMod::uiFooter::MOD_NAME, NormalFont);
    }
    addTextButton(ID_btIntro, DrawPoint(BUTTON_COLUMN_LEFT, 280 + rowShift), Extent(220, 22), TextureColor::Green2,
                  _("Intro"), NormalFont)
      ->setEnabled(false);
    addTextButton(ID_btReadme, DrawPoint(BUTTON_COLUMN_LEFT, 310 + rowShift), Extent(220, 22), TextureColor::Green2,
                  _("Readme"), NormalFont);
    addTextButton(ID_btCredits, DrawPoint(BUTTON_COLUMN_LEFT, 340 + rowShift), Extent(220, 22), TextureColor::Green2,
                  _("Credits"), NormalFont);
    addTextButton(ID_btQuit, DrawPoint(BUTTON_COLUMN_LEFT, 390 + rowShift), Extent(220, 22), TextureColor::Red1,
                  _("Quit program"), NormalFont);

    SetButtonColumn(ID_btSingleplayer, hasReturnToFuture ? ID_btReturnToFuture : ID_btQuit);

    addImage(ID_logo, DrawPoint(20, 20), LOADER.getImageN("logo", 0));

    using namespace std::chrono_literals;
    if(SETTINGS.global.submitDebugData == SubmitDebugData::AskAtStart)
        addTimer(ID_tmrDebugData, 250ms);

    /*addText(20, DrawPoint(50, 450), _("Font Test"), COLOR_YELLOW, FontStyle::LEFT, SmallFont);
    addText(21, DrawPoint(50, 470), _("Font Test"), COLOR_YELLOW, FontStyle::LEFT, NormalFont);
    addText(22, DrawPoint(50, 490), _("Font Test"), COLOR_YELLOW, FontStyle::LEFT, LargeFont);*/
    //  !\"#$%&'()*+,-./0123456789:;<=>?@abcdefghijklmnopqrstuvwxyz\\_ABCDEFGHIJKLMNOPQRSTUVWXYZÇüéâäàåçêëèïîì©ÄÅôöòûùÖÜáíóúñ
}

void dskMainMenu::msgTimer(const unsigned ctrl_id)
{
    getCtrl<ctrlTimer>(ctrl_id)->stop();
    WINDOWMANAGER.show(std::make_unique<iwMsgbox>(
      _("Submit debug data?"),
      _("RttR now supports sending debug data. Would you like to help us improving this game by sending debug data?"),
      this, MsgboxButton::YesNo, MsgboxIcon::QuestionRed, 100));
}

bool dskMainMenu::msgKeyDown(const KeyEvent& ke)
{
    // The keys of the graphics mod may show or hide its workshop: the menu is made again at once
    const bool wasOffered = dskReturnToFuture::isOffered();
    bool isUsed = graphicsMod::modKeys::turnsInterfaceOn(ke, SETTINGS.getGraphicsMod());
    if(isUsed)
        SETTINGS.save();
    else
        isUsed = dskMenuBase::msgKeyDown(ke);
    if(dskReturnToFuture::isOffered() != wasOffered)
        WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
    return isUsed;
}

void dskMainMenu::msgMsgBoxResult(const unsigned msgbox_id, const MsgboxResult mbr)
{
    if(msgbox_id == 100)
    {
        if(mbr == MsgboxResult::Yes)
            SETTINGS.global.submitDebugData = SubmitDebugData::Yes;
        else
            SETTINGS.global.submitDebugData = SubmitDebugData::AlwaysAsk;

        SETTINGS.save();
    }
}

bool dskMainMenu::msgLeftUp(const MouseCoords& mc)
{
    auto* txtVersion = getCtrl<Window>(dskMenuBase::ID_txtVersion);
    if(mc.dbl_click && isPointInRect(mc.pos, txtVersion->getBoundaryRect()))
    {
        WINDOWMANAGER.switchTo(std::make_unique<dskTest>());
        return true;
    }
    return false;
}

void dskMainMenu::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btSingleplayer: // "Single Player"
            WINDOWMANAGER.switchTo(std::make_unique<dskSinglePlayer>());
            break;
        case ID_btMultiplayer: // "Multiplayer"
            WINDOWMANAGER.switchTo(std::make_unique<dskMultiPlayer>());
            break;
        case ID_btOptions: // "Options"
            WINDOWMANAGER.switchTo(std::make_unique<dskOptions>());
            break;
        case ID_btIntro: // "Intro"
            WINDOWMANAGER.switchTo(std::make_unique<dskIntro>());
            break;
        case ID_btCredits: // "Credits"
            WINDOWMANAGER.switchTo(std::make_unique<dskCredits>());
            break;
        case ID_btQuit: // "Quit"
            GLOBALVARS.notdone = false;
            break;
        case ID_btReadme: // "Readme"
            WINDOWMANAGER.toggleWindow(std::make_unique<iwTextfile>("readme.txt", _("Readme!")));
            break;
        case ID_btReturnToFuture: WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>()); break;
    }
}
