// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskReturnToFuture.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlTextButton.h"
#include "dskAssetViewer.h"
#include "dskMainMenu.h"
#include "dskModSettings.h"
#include "dskTexturePackViewer.h"
#include "graphicsMod/ui/UiMenuTree.h"
#include <algorithm>
#include <array>
#include <memory>
#include <mygettext/mygettext.h>

namespace {
using graphicsMod::uiMenuTree::Symbol;

/// A page of the workshop
struct Entry
{
    const char* label;
    Symbol symbol;
    bool (*isOffered)();
    std::unique_ptr<Desktop> (*open)();
};

/// The pages of the workshop in the order of the column
constexpr std::array<Entry, 4> ENTRIES{{
  {gettext_noop("Graphics"), Symbol::Eye, &dskModSettings::isOffered,
   []() -> std::unique_ptr<Desktop> { return std::make_unique<dskModSettings>(dskModSettings::Page::Graphics); }},
  {gettext_noop("Game options"), Symbol::Sliders, &dskModSettings::isOffered,
   []() -> std::unique_ptr<Desktop> { return std::make_unique<dskModSettings>(dskModSettings::Page::GameOptions); }},
  {gettext_noop("Asset viewer"), Symbol::Magnifier, &dskAssetViewer::isOffered,
   []() -> std::unique_ptr<Desktop> { return std::make_unique<dskAssetViewer>(); }},
  {gettext_noop("Texture packs"), Symbol::Tiles, &dskTexturePackViewer::isOffered,
   []() -> std::unique_ptr<Desktop> { return std::make_unique<dskTexturePackViewer>(); }},
}};

enum
{
    ID_logo = dskMenuBase::ID_FIRST_FREE,
    ID_tree,
    ID_btBack,
    /// The buttons of the entries follow in their order
    ID_btFirstEntry
};

/// Rows of the column in the units of the layout of RttR (800 x 600), as in the menu for a single player
constexpr int FIRST_ROW_TOP = 180;
constexpr int ROW_HEIGHT = 30;
constexpr int BACK_TOP = 390;
static_assert(FIRST_ROW_TOP + static_cast<int>(ENTRIES.size()) * ROW_HEIGHT <= BACK_TOP, "The entries end above Back");
} // namespace

dskReturnToFuture::dskReturnToFuture()
{
    for(unsigned i = 0; i < ENTRIES.size(); ++i)
    {
        AddColumnButton(ID_btFirstEntry + i, FIRST_ROW_TOP + static_cast<int>(i) * ROW_HEIGHT, TextureColor::Green2,
                        _(ENTRIES[i].label), ENTRIES[i].symbol)
          ->setEnabled(ENTRIES[i].isOffered());
    }
    AddColumnButton(ID_btBack, BACK_TOP, TextureColor::Red1, _("Back"), Symbol::Back);

    SetButtonColumn(ID_btBack, ID_btFirstEntry + ENTRIES.size() - 1);

    addImage(ID_logo, DrawPoint(20, 20), LOADER.getImageN("logo", 0));
    AddMenuTree(ID_tree, ID_logo, _("Mod options"));
    // The graphics page opens at once: the pictures of its preview are read while this menu is shown
    if(dskModSettings::isOffered())
        dskModSettings::prefetchPreview();
}

bool dskReturnToFuture::isOffered()
{
    return std::any_of(ENTRIES.begin(), ENTRIES.end(), [](const Entry& entry) { return entry.isOffered(); });
}

void dskReturnToFuture::msgButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_btBack)
    {
        WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
        return;
    }
    if(ctrl_id >= ID_btFirstEntry && ctrl_id < ID_btFirstEntry + ENTRIES.size())
        WINDOWMANAGER.switchTo(ENTRIES[ctrl_id - ID_btFirstEntry].open());
}
