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
#include "graphicsMod/ui/UiMenuTreeControls.h"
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
    ID_tmrDebugData,
    ID_tree
};

dskMainMenu::dskMainMenu()
{
    RTTR_Assert(dskMenuBase::ID_FIRST_FREE <= 3);

    using graphicsMod::uiMenuTree::Symbol;
    // The graphics mod shows a symbol left of each text when it draws the main menu as a tree
    const auto addButton = [this](unsigned id, int y, TextureColor tc, const std::string& text, Symbol symbol) {
        return addCtrl(std::make_unique<graphicsMod::uiMenuTree::SymbolButton>(
          this, id, scaleIf(DrawPoint(BUTTON_COLUMN_LEFT, y)), scaleIf(Extent(220, 22)), tc, text, NormalFont, symbol,
          y));
    };
    addButton(ID_btSingleplayer, 180, TextureColor::Green2, _("Singleplayer"), Symbol::Sprout);
    addButton(ID_btMultiplayer, 210, TextureColor::Green2, _("Multiplayer"), Symbol::People);
    addButton(ID_btOptions, 250, TextureColor::Green2, _("Options"), Symbol::Gear);
    // The graphics mod offers its workshop below the options, the buttons after it move down by one row
    const bool hasReturnToFuture = dskReturnToFuture::isOffered();
    const int rowShift = hasReturnToFuture ? 30 : 0;
    if(hasReturnToFuture)
        addButton(ID_btReturnToFuture, 280, TextureColor::Green2, graphicsMod::uiFooter::MOD_NAME, Symbol::Tree);
    addButton(ID_btIntro, 280 + rowShift, TextureColor::Green2, _("Intro"), Symbol::Play)->setEnabled(false);
    addButton(ID_btReadme, 310 + rowShift, TextureColor::Green2, _("Readme"), Symbol::Book);
    addButton(ID_btCredits, 340 + rowShift, TextureColor::Green2, _("Credits"), Symbol::Star);
    addButton(ID_btQuit, 390 + rowShift, TextureColor::Red1, _("Quit program"), Symbol::Door);

    SetButtonColumn(ID_btSingleplayer, hasReturnToFuture ? ID_btReturnToFuture : ID_btQuit);

    addImage(ID_logo, DrawPoint(20, 20), LOADER.getImageN("logo", 0));
    addCtrl(std::make_unique<graphicsMod::uiMenuTree::TreePicture>(this, ID_tree));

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

void dskMainMenu::msgPaintBefore()
{
    dskMenuBase::msgPaintBefore();
    // As a tree the graphics mod draws its own title in place of the logo and puts the buttons beside the trunk
    const bool isTreeShown = graphicsMod::uiMenuTree::isShown();
    if(isTreeShown)
    {
        const auto visible = graphicsMod::uiMenuTree::getVisible(getSize());
        for(const unsigned id : {ID_btSingleplayer, ID_btMultiplayer, ID_btOptions, ID_btReturnToFuture, ID_btIntro,
                                 ID_btReadme, ID_btCredits, ID_btQuit})
        {
            if(auto* button = getCtrl<graphicsMod::uiMenuTree::SymbolButton>(id))
                button->placeBesideTree(visible);
        }
    } else if(isTreeShown_)
        WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
    isTreeShown_ = isTreeShown;
    getCtrl<Window>(ID_logo)->setVisible(!isTreeShown);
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
