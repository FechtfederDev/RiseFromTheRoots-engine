// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "desktops/dskMenuBase.h"

/// Menu "Mod options": the workshop of the graphics mod, a column of buttons like the other menus (beside the tree of
/// the main menu with the new menus). Each entry opens a page of the workshop, an entry whose page is not offered is
/// disabled. "Back" returns to the main menu.
class dskReturnToFuture : public dskMenuBase
{
public:
    dskReturnToFuture();

    /// The main menu offers the menu: a page of it is offered
    static bool isOffered();

private:
    void msgButtonClick(unsigned ctrl_id) override;
};
