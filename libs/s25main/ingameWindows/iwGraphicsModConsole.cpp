// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwGraphicsModConsole.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlScrollBar.h"
#include "driver/KeyEvent.h"
#include "graphicsMod/ConsoleHelp.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <limits>
#include <mygettext/mygettext.h>

namespace console = graphicsMod::switchConsole;

namespace {
enum
{
    ID_edLine,
    ID_txtHint,
    ID_txtLog
};

constexpr int border = 15;
constexpr int top = 30;
constexpr int spacing = 4;
constexpr Extent windowSize(640, 420);
constexpr unsigned lineHeight = 22;
/// Two lines
constexpr unsigned hintHeight = 36;

unsigned getColor(const console::Message& message)
{
    if(!message.ok)
        return COLOR_RED;
    return message.style == console::Style::Entry ? COLOR_WHITE : COLOR_YELLOW;
}

boost::filesystem::path historyFile()
{
    return RTTRCONFIG.expandPath("<RTTR_USERDATA>/GraphicsModConsole.history");
}

/// Lines entered before, kept when the window closes and in a file between runs. The console works without the file.
console::History& getHistory()
{
    static console::History history = [] {
        console::History loaded;
        loaded.load(historyFile());
        return loaded;
    }();
    return history;
}
} // namespace

iwGraphicsModConsole::iwGraphicsModConsole()
    : IngameWindow(CGI_GRAPHICS_MOD_CONSOLE, IngameWindow::posLastOrCenter, windowSize, _("Console"),
                   LOADER.getImageN("resource", 41), false, CloseBehavior::NoRightClick)
{
    const unsigned width = windowSize.x - (2 * border);
    // The answers, below them the line and its hint
    constexpr int hintTop = windowSize.y - border - hintHeight;
    constexpr int lineTop = hintTop - spacing - lineHeight;
    addMultiline(ID_txtLog, DrawPoint(border, top), Extent(width, lineTop - spacing - top), TextureColor::Grey,
                 NormalFont);
    ctrlEdit* edit = addEdit(ID_edLine, DrawPoint(border, lineTop), Extent(width, lineHeight), TextureColor::Grey,
                             NormalFont, 0, false, false, true);
    ctrlMultiline* hint = addMultiline(ID_txtHint, DrawPoint(border, hintTop), Extent(width, hintHeight),
                                       TextureColor::Invisible, NormalFont);
    hint->showBackground(false);
    hint->setScrollBarAllowed(false);
    addMessages(graphicsMod::consoleHelp::getCommands());
    edit->setFocus();
    setLine("");
}

bool iwGraphicsModConsole::msgKeyDown(const KeyEvent& ke)
{
    auto* edit = getCtrl<ctrlEdit>(ID_edLine);
    switch(ke.kt)
    {
        case KeyType::Tab:
        {
            if(edit->getText() != completedLine_)
            {
                completionBase_ = edit->getText();
                completionStep_ = 0;
            }
            const console::Completion completion = console::complete(completionBase_, completionStep_++);
            completedLine_ = completion.line;
            setLine(completion.line);
            return true;
        }
        case KeyType::Up: setLine(getHistory().older(edit->getText())); return true;
        case KeyType::Down: setLine(getHistory().newer(edit->getText())); return true;
        case KeyType::Char:
            // Pasted lines become words of one line
            if(ke.c == '\n' || ke.c == '\r')
                return edit->msgKeyDown(KeyEvent(U' '));
            return false;
        default: return false;
    }
}

void iwGraphicsModConsole::msgEditEnter(const unsigned ctrl_id)
{
    if(ctrl_id != ID_edLine)
        return;
    const std::string line = getCtrl<ctrlEdit>(ID_edLine)->getText();
    if(line.empty() && !session_.isAsking())
        return;
    const bool isAnswer = session_.isAsking();
    const console::Outcome outcome = session_.enter(line, SETTINGS.getGraphicsMod());
    auto* log = getCtrl<ctrlMultiline>(ID_txtLog);
    // A list is read from its start
    if(outcome.isHelp)
        log->clear();
    log->addString("> " + line, COLOR_GREY);
    addMessages(outcome.messages);
    // To the start of a list, else to the newest answer (the bar stops at its ends)
    constexpr int wholeLog = std::numeric_limits<unsigned short>::max();
    log->getCtrl<ctrlScrollBar>(0)->scroll(outcome.isHelp ? -wholeLog : wholeLog);
    if(outcome.settingsChanged)
        SETTINGS.save();
    if(!isAnswer)
    {
        getHistory().add(line);
        getHistory().save(historyFile());
    }
    setLine("");
}

void iwGraphicsModConsole::addMessages(const std::vector<console::Message>& messages)
{
    auto* log = getCtrl<ctrlMultiline>(ID_txtLog);
    for(const console::Message& message : messages)
        log->addString(message.text, getColor(message), false);
}

void iwGraphicsModConsole::msgEditChange(const unsigned ctrl_id)
{
    if(ctrl_id != ID_edLine)
        return;
    auto* hint = getCtrl<ctrlMultiline>(ID_txtHint);
    hint->clear();
    hint->addString(console::hint(getCtrl<ctrlEdit>(ID_edLine)->getText()), COLOR_GREY, false);
}

void iwGraphicsModConsole::setLine(const std::string& line)
{
    // Sets the hint too (msgEditChange)
    getCtrl<ctrlEdit>(ID_edLine)->setText(line);
}
