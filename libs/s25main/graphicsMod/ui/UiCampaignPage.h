// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "UiPainter.h"
#include "UiSettingsPage.h"
#include "Window.h"
#include "helpers/EnumArray.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

class ctrlMultiline;
class ctrlTable;
class ctrlText;
class glArchivItem_Bitmap;

/// The selection of campaigns (dskCampaignSelection) in the compact layout of the interface theme: the campaigns as
/// a list with pictures at the left, at the right the chosen campaign with its picture, its diary and its missions
/// in two columns with roman numerals, below the buttons. The campaigns and missions are chosen in one step, the
/// mission is started from here. The controls stay the ones of RttR, only their places change.
namespace graphicsMod::uiCampaignPage {

/// The compact layout is shown (see uiSettingsPage::isShown)
bool isShown();

/// A roman numeral of a mission ("I" for 1), the number itself for 0 and above 3999
std::string toRoman(unsigned number);

/// Buttons below the page
enum class Button
{
    Back,
    Start
};
constexpr auto maxEnumValue(Button)
{
    return Button::Start;
}

/// A mission of the chosen campaign as the list shows it
struct Mission
{
    std::string name;
    /// Name of the file of the map
    std::string file;
};

/// The places of the parts of the page in units of the desktop
class Geometry
{
public:
    Geometry(const uiPainter::RectF& visible, float lineHeight);

    const uiSettingsPage::Geometry& getPage() const { return page_; }
    float getScale() const { return page_.getScale(); }
    float getContentLeft() const;
    float getContentRight() const;
    float getSectionTop() const;

    float getListRight() const;
    /// Height of an entry of the list and the distance between two
    float getEntryHeight() const;
    float getEntryPitch() const;
    /// Number of entries of the list that fit above the buttons
    unsigned getVisibleEntries() const;
    /// The entry at the position (0 is the first shown one)
    uiPainter::RectF getEntry(unsigned position) const;
    /// The picture of a campaign in its entry
    uiPainter::RectF getThumbnail(unsigned position) const;

    float getRightLeft() const;
    uiPainter::RectF getTitle() const;
    uiPainter::RectF getMeta() const;
    uiPainter::RectF getPicture() const;
    uiPainter::RectF getDiary() const;
    float getMissionsTop() const;
    /// The row of a mission of count missions in two columns, filled column by column
    uiPainter::RectF getMission(unsigned index, unsigned count) const;
    uiPainter::RectF getButton(Button button) const;
    float getBottom() const;

private:
    float getButtonHeight() const;
    float lineHeight_;
    uiSettingsPage::Geometry page_;
};

struct Controls
{
    /// Texts of RttR (title, name of the chosen campaign), the page draws them anew
    ctrlText* title;
    ctrlText* campaignName;
    ctrlTable* table;
    ctrlMultiline* description;
    helpers::EnumArray<Window*, Button> buttons;
    /// The picture of the campaign at index of the table, nullptr without one
    std::function<const glArchivItem_Bitmap*(unsigned)> getImage;
    /// The missions of the chosen campaign
    std::function<std::vector<Mission>()> getMissions;
    /// The map of the world the chosen campaign shows instead of its picture, nullptr without one
    std::function<Window*()> getMapSelection;
    /// A mission was chosen twice quickly
    std::function<void(unsigned)> startMission;
};

/// Places the controls of the selection and draws the title, the list, the headings and the missions. A control of the
/// desktop with an ID after all others, so that it is drawn above them and gets the clicks first.
class Page : public Window
{
public:
    Page(Window* parent, unsigned id, Controls controls);

    /// Puts the controls into the compact layout while it is shown, else back where they were made. Before each frame.
    void place();
    /// Puts every control back where it was made, before the desktop scales them to a new size
    void restore();
    void addDecoration(unsigned id, const glArchivItem_Bitmap& background);

    bool isPlaced() const { return isPlaced_; }
    Geometry getGeometry() const;
    /// The mission chosen in the list of the chosen campaign
    std::optional<unsigned> getChosenMission() const;
    void chooseMission(unsigned index) { chosenMission_ = index; }
    /// Where the map of the world or the picture is drawn, in pixels
    uiPainter::RectF getPictureRect() const;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;

protected:
    void drawImpl() override;

private:
    unsigned getNumCampaigns() const;
    /// The chosen campaign, none while no row of the table is chosen
    std::optional<unsigned> getSelection() const;
    std::optional<unsigned> getEntryAt(const Position& pos) const;
    std::optional<unsigned> getMissionAt(const Position& pos) const;
    void showSelection();
    void drawList(const Geometry& geometry) const;
    void drawCampaign(const Geometry& geometry) const;
    void drawMissions(const Geometry& geometry) const;

    Controls controls_;
    uiSettingsPage::Placements placements_;
    bool isPlaced_ = false;
    Extent placedSize_;
    unsigned firstEntry_ = 0;
    /// The selection of the table the chosen mission belongs to
    std::optional<unsigned> missionsOf_;
    unsigned chosenMission_ = 0;
    Position mouse_{-1, -1};
    std::vector<Mission> missions_;
};

} // namespace graphicsMod::uiCampaignPage
