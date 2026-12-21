// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include "graphicsMod/core/LoadProgress.h"
#include <optional>

class Desktop;
class glArchivItem_Bitmap;
namespace libsiedler2 {
class ArchivItem_BitmapBase;
}

/// The loading screen of a game in the style of the main menu as a tree (switch ui_loading_screen): the tree at the
/// left, the name of the map above the column and the steps of the loading in it, the picture of the loading screen of
/// RttR in a frame beside the column and a bar of the progress below both. The bar shows how much of the loading is
/// done (loadProgress): while a long step of the loading runs, the screen is drawn again from inside it now and then.
/// Display only: the steps of the loading and their order stay those of RttR. Without the tree the screen of RttR
/// stays.
namespace graphicsMod::uiLoadingScreen {

/// The switch is on, the main menu shows its tree and the picture of the loading screen has its HD graphic. Without the
/// new look, without HD graphics or without this picture in the HD package the screen of RttR stays.
bool isShown(const libsiedler2::ArchivItem_BitmapBase& picture);

/// The part of the loading done in whole per cent as the screen shows it: below 100 until the loading is done
int getPercent(const loadProgress::Tracker& tracker);

/// Places of the picture and the bar on the visible part of the desktop
struct Layout
{
    uiPainter::RectF picture;
    uiPainter::RectF bar;
};
/// room: room beside the column of buttons (uiMenuTree::getChronicleRoom), columnLeft: left edge of the column,
/// canvasScale: units of the desktop per pixel of the canvas of the tree, pictureAspect: width over height of the
/// picture. The picture keeps its aspect, the bar runs below it from the column to the right edge of the picture.
Layout getLayout(const uiPainter::RectF& room, float columnLeft, float canvasScale, float pictureAspect);

/// The loading screen of RttR (dskGameLoader) tells each step done in a line of text: the map was loaded, the chiefs
/// assembled, the textures loaded, the world put together, off we go. The part of the loading running while
/// numLinesDone lines show: the textures (from the archives on) after the second line, the world after the third one,
/// none before them.
std::optional<loadProgress::Part> getRunningPart(unsigned numLinesDone);
/// The game is loaded when the line of the world shows
bool isLoaded(unsigned numLinesDone);

/// For the hook of the background of a desktop (uiTheme::drawDesktopBackground), picture: its background. On the
/// loading screen of a game it follows the loading by the lines of its steps and the reports of the HD textures, draws
/// the desktop again from inside a long step and keeps the durations of the parts for the next loading. Whether the
/// picture has its HD graphic is decided when the loading begins, so the screen does not change when a step holds the
/// HD graphics back. Returns whether the new screen is shown on the desktop; then the texts of RttR are hidden.
bool follow(Desktop& desktop, const glArchivItem_Bitmap& picture);
/// The new loading screen on the ground of the menus: the tree, the steps, the picture in its frame and the bar
void draw(const Desktop& loader, const glArchivItem_Bitmap& picture);

} // namespace graphicsMod::uiLoadingScreen
