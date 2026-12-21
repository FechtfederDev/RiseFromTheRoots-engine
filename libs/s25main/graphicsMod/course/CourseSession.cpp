// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseSession.h"
#include "WindowManager.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/course/CourseRecorder.h"
#include "graphicsMod/course/CourseWindow.h"
#include "graphicsMod/ui/UiTheme.h"
#include "gameData/const_gui_ids.h"
#include "s25util/Log.h"
#include <memory>
#include <optional>

namespace graphicsMod::gameCourse {

namespace {
    struct Session
    {
        const GameWorldBase* world = nullptr;
        std::optional<Recorder> recorder;
    };
    Session session_;

    bool isEnabled() { return reg::value(reg::Key::victory_review) != 0 && uiTheme::isEnabled(); }

    /// The recorder of the running game, started now if the review was chosen during the game. Null without a game or
    /// if the review is not chosen: a record begun before stays untouched.
    Recorder* getRecorder()
    {
        if(!session_.world || !isEnabled())
            return nullptr;
        if(!session_.recorder)
            session_.recorder.emplace(*session_.world);
        return &*session_.recorder;
    }
} // namespace

void startGame(const GameWorldBase& world, const boost::filesystem::path& savegamePath)
{
    leaveGame();
    session_.world = &world;
    if(getRecorder() && !savegamePath.empty() && resumeCourse(getFilePath(savegamePath)))
        LOG.write("Course of the game: goes on with %1%\n") % getFilePath(savegamePath);
}

void leaveGame()
{
    session_.recorder.reset();
    session_.world = nullptr;
}

void onGameFrame()
{
    if(session_.recorder)
        session_.recorder->onGameFrame();
    else
        getRecorder();
}

void onGameSaved(const boost::filesystem::path& savegamePath)
{
    if(!getRecorder())
        return;
    const boost::filesystem::path filePath = getFilePath(savegamePath);
    if(!writeCourse(filePath))
        LOG.write("Course of the game: %1% cannot be written\n") % filePath;
}

bool writeCourse(const boost::filesystem::path& filePath)
{
    Recorder* const recorder = getRecorder();
    return recorder && saveFile(recorder->getCourse(), filePath);
}

bool resumeCourse(const boost::filesystem::path& filePath)
{
    Recorder* const recorder = getRecorder();
    Course older;
    return recorder && loadFile(older, filePath) && recorder->resume(std::move(older));
}

bool showVictory(const std::vector<unsigned>& winners)
{
    Recorder* const recorder = getRecorder();
    if(!recorder || !uiTheme::isActive())
        return false;
    WINDOWMANAGER.show(std::make_unique<CourseWindow>(*session_.world, recorder->getCourse(), winners));
    return true;
}

bool isReviewOpen()
{
    const auto* const window = dynamic_cast<const CourseWindow*>(WINDOWMANAGER.findNonModalWindow(CGI_VICTORY));
    return window && !window->isMinimized();
}

} // namespace graphicsMod::gameCourse
