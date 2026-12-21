// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "UiMapGallery.h"
#include "UiPainter.h"
#include "UiSettingsPage.h"
#include "Window.h"
#include <boost/filesystem/path.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class ctrlImageButton;
class ctrlTable;
class ctrlText;
class IngameWindow;

/// The window to load a saved game (iwLoad) in the layout of the new menus: the table of the saved games at the left
/// and the preview of the map the chosen game was started on at the right, with its name and the facts of the game,
/// the button to load below it. The preview shows the map file of that name as the selection of maps shows it, never
/// the saved world, which may show things the player could not know yet. Without the map file a quiet place holder
/// with the name stands there. The controls stay the ones of RttR with their messages, only their places change.
namespace graphicsMod::uiLoadPage {

/// The layout is shown (see uiSettingsPage::isShown)
bool isShown();

/// A map file with the name and the number of players of its header
struct MapFile
{
    std::string path;
    std::string name;
    unsigned numPlayers;
};

/// Reads the headers of the map files; files that cannot be read are left out
std::vector<MapFile> readMapFiles(const std::vector<boost::filesystem::path>& files);
/// The name of a map as it is compared: lower case letters A-Z, white space and control characters (also the zero byte
/// of a short string) reduced to single spaces, none at the ends
std::string normalizeMapName(const std::string& name);
/// The file of the map a saved game was started on (a saved game keeps the name and the number of places, not the
/// file): the first one with the same name and the same number of players, else the first one with the same name,
/// nothing if there is none
std::optional<std::string> findMapFile(const std::vector<MapFile>& maps, const std::string& name, unsigned numPlayers);

/// The headers of all map files of the folders of the selection of maps, read once for the process (the window to load
/// and the lobby of a loaded game both look for a map)
const std::vector<MapFile>& getMapFiles(const std::function<std::vector<boost::filesystem::path>()>& listMapFiles);

/// The places of the parts in the content of the window, in units
class Geometry
{
public:
    /// visible: the screen; room: the largest content of the window; lineHeight: height of the text of the controls
    Geometry(const uiPainter::RectF& visible, const Extent& room, float lineHeight);

    const uiSettingsPage::Geometry& getPage() const { return page_; }
    Extent getContentSize() const;

    float getHeadingTop() const;
    uiPainter::RectF getTable() const;
    float getFolderMiddle() const;
    uiPainter::RectF getFileName() const;

    float getPreviewLeft() const;
    float getPreviewRight() const;
    /// Place of the picture of the map, the frame is drawn around it
    uiPainter::RectF getPreview() const;
    float getMapNameTop() const;
    float getMapNameSize() const;
    float getFactTop() const;
    float getFactHeight() const;
    uiPainter::RectF getLoadButton() const;

private:
    float getControlHeight() const;
    /// Height of the preview column without the picture
    float getColumnRest() const;

    float lineHeight_;
    uiSettingsPage::Geometry page_;
    float width_;
    float height_;
    float previewWidth_;
    float pictureHeight_;
};

/// Columns of the table of the saved games
struct Columns
{
    unsigned map;
    unsigned time;
    unsigned gameTime;
    /// Path of the saved game
    unsigned path;
};

/// The controls of the window the page places
struct Controls
{
    ctrlTable* table;
    /// Text of RttR with the folder of the saved games, the page draws it anew
    ctrlText* folder;
    Window* fileName;
    /// The button to load: the page draws a symbol and a text on it instead of its picture
    ctrlImageButton* load;
    Columns columns;
    /// Folders of the game and of the user, to show paths as the player knows them (uiMapPage::getShownPath)
    std::string gameFolder;
    std::string userFolder;
    /// All map files the selection of maps offers, read when the first saved game is chosen
    std::function<std::vector<boost::filesystem::path>()> listMapFiles;
};

/// Places the controls of the window, makes it larger and draws the headings, the preview and the facts. A control of
/// the window with an ID after all others, so that it is drawn above them.
class Page : public Window
{
public:
    /// contentOffset: the content of the window from its top left corner
    Page(IngameWindow& window, unsigned id, const Extent& contentOffset, Controls controls);
    ~Page() override;

    /// Puts the controls into the layout while it is shown, else back where they were made; follows the chosen saved
    /// game
    void msgPaintBefore() override;
    void restore();

    bool isPlaced() const { return isPlaced_; }
    Geometry getGeometry() const;
    /// The map file of the chosen saved game, nothing if none is chosen or its map was not found
    const std::optional<std::string>& getMapFile() const { return chosen_.mapFile; }

protected:
    void drawImpl() override;

private:
    void place();
    /// Reads the header of the chosen saved game and looks for its map file when the choice changed
    void follow();
    /// Top left corner of the content of the window on the screen
    PointF getContentOrigin() const;
    void drawPreview(const Geometry& geometry, const PointF& origin);

    IngameWindow& window_;
    Extent contentOffset_;
    Controls controls_;
    uiSettingsPage::Placements placements_;
    bool isPlaced_ = false;
    Extent placedScreen_;
    /// Size of the content of the window of RttR, to put it back
    Extent originalSize_;
    unsigned originalModulation_ = 0;

    struct Chosen
    {
        std::string savePath;
        unsigned numPlayers = 0;
        std::optional<std::string> mapFile;
    };
    Chosen chosen_;
    uiMapGallery::PictureCache pictures_;
};

} // namespace graphicsMod::uiLoadPage
