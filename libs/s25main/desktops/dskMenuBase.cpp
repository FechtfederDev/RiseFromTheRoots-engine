// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskMenuBase.h"
#include "Loader.h"
#include "RTTR_Version.h"
#include "RescaleWindowProp.h"
#include "controls/ctrlText.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "graphicsMod/ui/UiFooter.h"
#include "graphicsMod/ui/UiMenuTreeControls.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"
#include <array>
#include <limits>
#include <optional>

namespace {
/// Columns of the footer (left, centred, right) and its bottom edge in the units of the layout of RttR (800 x 600)
constexpr std::array<int, 3> FOOTER_COLUMNS{0, 400, 800};
constexpr int FOOTER_BOTTOM = 600;
constexpr std::array<unsigned, 3> RTTR_FOOTER_IDS{dskMenuBase::ID_txtVersion, dskMenuBase::ID_txtURL,
                                                  dskMenuBase::ID_txtCopyright};
/// The lines of the graphics mod: ids after those of the menus, which some count from ID_FIRST_FREE on, and before the
/// frame rate display, which is drawn last. The first three texts are the line of the mod, the others the second line
/// of the footer in the style of the main menu as a tree.
constexpr unsigned MOD_FOOTER_FIRST_ID = std::numeric_limits<unsigned>::max() - 6;
constexpr std::array<unsigned, 3> MOD_FOOTER_COLORS{COLOR_YELLOW, COLOR_GREEN, COLOR_YELLOW};
constexpr std::array<FontStyle::AlignH, 3> FOOTER_ALIGNS{FontStyle::LEFT, FontStyle::CENTER, FontStyle::RIGHT};
} // namespace

dskMenuBase::dskMenuBase() : Desktop(LOADER.getImageN("menu", 0))
{
    addBottomTexts();
}

dskMenuBase::dskMenuBase(glArchivItem_Bitmap* background) : Desktop(background)
{
    addBottomTexts();
}

void dskMenuBase::addBottomTexts()
{
    addFormattedText(ID_txtVersion, DrawPoint(FOOTER_COLUMNS[0], FOOTER_BOTTOM), "Return To The Roots - %1%",
                     COLOR_YELLOW, FontStyle::LEFT | FontStyle::BOTTOM, NormalFont)
      % rttr::version::getReadableVersion();
    addText(ID_txtURL, DrawPoint(FOOTER_COLUMNS[1], FOOTER_BOTTOM), "http://www.siedler25.org", COLOR_GREEN,
            FontStyle::CENTER | FontStyle::BOTTOM, NormalFont);
    addFormattedText(ID_txtCopyright, DrawPoint(FOOTER_COLUMNS[2], FOOTER_BOTTOM),
                     "\xC2\xA9"
                     " 2005 - %s Settlers Freaks",
                     COLOR_YELLOW, FontStyle::RIGHT | FontStyle::BOTTOM, NormalFont)
      % rttr::version::getYear();

    const graphicsMod::uiFooter::Line modLine = graphicsMod::uiFooter::getModLine();
    const std::array<const std::string*, 3> modTexts{&modLine.left, &modLine.center, &modLine.right};
    for(unsigned i = 0; i < 2 * FOOTER_COLUMNS.size(); ++i)
    {
        const unsigned column = i % FOOTER_COLUMNS.size();
        addCtrl(std::make_unique<graphicsMod::uiMenuTree::SteadyText>(
                  this, MOD_FOOTER_FIRST_ID + i, scaleIf(DrawPoint(FOOTER_COLUMNS[column], FOOTER_BOTTOM)),
                  i < FOOTER_COLUMNS.size() ? *modTexts[i] : "", MOD_FOOTER_COLORS[column],
                  FOOTER_ALIGNS[column] | FontStyle::BOTTOM, NormalFont))
          ->setVisible(false);
    }
    PlaceBottomTexts();
}

void dskMenuBase::PlaceBottomTexts()
{
    const bool isShown = graphicsMod::uiFooter::isShown();
    // Without the theme the texts of RttR stay where RttR puts them
    if(!isShown && !isModFooterShown_)
        return;
    isModFooterShown_ = isShown;
    // From the current size: with the theme the part of the desktop on the screen, else the places of RttR
    const Extent size = isShown ? graphicsMod::uiFooter::getVisibleSize(getSize()) : getSize();
    const graphicsMod::uiFooter::Placement placement =
      graphicsMod::uiFooter::getPlacement(static_cast<int>(size.y), static_cast<int>(NormalFont->getHeight()));
    const int rttrBottom =
      isShown ? placement.rttrBottom : ScaleWindowPropUp::scale(DrawPoint(0, FOOTER_BOTTOM), size).y;
    // The footer in the style of the tree has two narrow lines of the same colour instead of the lines of RttR
    const bool isTreeFooter = isShown && graphicsMod::uiFooter::isTreeFooter();
    const std::array<graphicsMod::uiFooter::Line, 2> lines =
      isTreeFooter ? graphicsMod::uiFooter::getTreeLines() :
                     std::array<graphicsMod::uiFooter::Line, 2>{graphicsMod::uiFooter::getModLine(), {}};
    const graphicsMod::uiFooter::TreeFooterPlacement tree =
      graphicsMod::uiFooter::getTreeFooterPlacement(size, static_cast<int>(NormalFont->getHeight()));
    // The page of the mod moves or leaves where the window is too narrow for it between the other two texts
    const int modLeft = isTreeFooter ? tree.left : 0;
    const int modRight = isTreeFooter ? tree.right : static_cast<int>(size.x);
    std::array<std::optional<int>, 2> centers;
    for(unsigned line = 0; line < lines.size(); ++line)
        centers[line] = graphicsMod::uiFooter::getCenterMiddle(modLeft, modRight, lines[line], *NormalFont);
    for(unsigned i = 0; i < FOOTER_COLUMNS.size(); ++i)
    {
        const int left = ScaleWindowPropUp::scale(DrawPoint(FOOTER_COLUMNS[i], 0), size).x;
        auto* rttrText = getCtrl<Window>(RTTR_FOOTER_IDS[i]);
        rttrText->setPos(DrawPoint(left, rttrBottom));
        rttrText->setVisible(!isTreeFooter);
        for(unsigned line = 0; line < lines.size(); ++line)
        {
            const std::array<const std::string*, 3> texts{&lines[line].left, &lines[line].center, &lines[line].right};
            auto* modText = getCtrl<ctrlText>(MOD_FOOTER_FIRST_ID + line * FOOTER_COLUMNS.size() + i);
            modText->setText(*texts[i]);
            modText->setVisible(isShown && !texts[i]->empty()
                                && (FOOTER_ALIGNS[i] != FontStyle::CENTER || centers[line]));
            const int x = std::array<int, 3>{modLeft, centers[line].value_or(left), modRight}[i];
            if(isTreeFooter)
            {
                modText->setPos(DrawPoint(x, tree.bottom[line]));
                modText->setTextColor(tree.color);
            } else
            {
                modText->setPos(DrawPoint(x, placement.modBottom));
                modText->setTextColor(MOD_FOOTER_COLORS[i]);
            }
        }
    }
}

void dskMenuBase::SetButtonColumn(unsigned firstId, unsigned lastId)
{
    columnFirstId_ = firstId;
    columnLastId_ = lastId;
}

void dskMenuBase::msgPaintBefore()
{
    Desktop::msgPaintBefore();
    PlaceBottomTexts();
    if(PlaceBesideTree())
        return;
    // The graphics mod moves the column to the left edge while it draws the settlement chronicle beside it
    const int columnLeft = graphicsMod::chronicleMenu::getButtonColumnLeft(BUTTON_COLUMN_LEFT);
    if(columnLeft == columnLeft_)
        return;
    columnLeft_ = columnLeft;
    const int left = scaleIf(DrawPoint(columnLeft, 0)).x;
    for(unsigned id = columnFirstId_; id <= columnLastId_; ++id)
    {
        auto* button = getCtrl<Window>(id);
        button->setPos(DrawPoint(left, button->getPos().y));
    }
}

ctrlTextButton* dskMenuBase::AddColumnButton(unsigned id, int y, TextureColor tc, const std::string& text,
                                             graphicsMod::uiMenuTree::Symbol symbol)
{
    return addCtrl(std::make_unique<graphicsMod::uiMenuTree::SymbolButton>(
      this, id, scaleIf(DrawPoint(BUTTON_COLUMN_LEFT, y)), scaleIf(Extent(220, 22)), tc, text, NormalFont, symbol, y));
}

void dskMenuBase::AddMenuTree(unsigned id, unsigned logoId, const std::string& heading)
{
    addCtrl(std::make_unique<graphicsMod::uiMenuTree::TreePicture>(this, id, heading));
    hasTree_ = true;
    logoId_ = logoId;
}

bool dskMenuBase::PlaceBesideTree()
{
    if(!hasTree_)
        return false;
    const bool isTreeShown = graphicsMod::uiMenuTree::isShown();
    if(!isTreeShown && !isTreeShown_)
        return false;
    const auto visible = graphicsMod::uiMenuTree::getVisible(getSize());
    for(unsigned id = columnFirstId_; id <= columnLastId_; ++id)
    {
        auto* button = getCtrl<graphicsMod::uiMenuTree::SymbolButton>(id);
        if(!button)
            continue;
        if(isTreeShown)
            button->placeBesideTree(visible);
        else
            button->placeAsOriginal();
    }
    // Back in the layout of RttR the column is moved for the chronicle once more
    if(!isTreeShown)
        columnLeft_ = BUTTON_COLUMN_LEFT;
    isTreeShown_ = isTreeShown;
    if(auto* logo = getCtrl<Window>(logoId_))
        logo->setVisible(!isTreeShown);
    return isTreeShown;
}
