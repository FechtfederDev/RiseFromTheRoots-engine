// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewWindow.h"
#include "IngameMinimap.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "controls/ctrlIngameMinimap.h"
#include "graphicsMod/overview/OverviewFrame.h"
#include "graphicsMod/overview/OverviewMap.h"
#include "graphicsMod/ui/UiPainter.h"
#include "ingameWindows/IngameWindow.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldView.h"
#include "world/MapGeometry.h"
#include "gameData/const_gui_ids.h"

namespace graphicsMod::overview {

namespace {
    /// The control with the map in iwMinimap
    constexpr unsigned ID_ORIGINAL_MAP = 0;
    /// The image of the mark in the map files and how far ctrlIngameMinimap draws it from the place in the middle
    constexpr unsigned VIEW_MARK = 23;
    const DrawPoint VIEW_MARK_OFFSET(2, 2);

    unsigned toId(const WindowCtrl ctrl) { return static_cast<unsigned>(ctrl); }
} // namespace

PictureLayer::PictureLayer(Window& window, std::shared_ptr<OverviewMap>& map, const IngameMinimap& minimap,
                           const GameWorldView& view, const ctrlMinimap& original)
    : Window(&window, toId(WindowCtrl::Picture), DrawPoint(0, 0)), map_(map), minimap_(minimap), view_(view),
      original_(original)
{}

void PictureLayer::drawImpl()
{
    const Rect rect = original_.getMapDrawArea();
    const Shown shown{minimap_.isTerritoryShown(), minimap_.areHousesShown(), minimap_.areRoadsShown()};
    if(overview::draw(map_, view_.getViewer(), rect, shown))
        drawViewMark();
}

void PictureLayer::drawViewMark() const
{
    const Rect rect = original_.getMapDrawArea();
    if(rect.getSize().x == 0 || rect.getSize().y == 0)
        return;
    const Position middle = (view_.getLastPt() + view_.getFirstPt()) / 2;
    const DrawPoint node(makeMapPoint(middle, minimap_.getMapSize()));
    const DrawPoint pos = node * DrawPoint(rect.getSize()) / DrawPoint(minimap_.getMapSize()) + VIEW_MARK_OFFSET;
    const uiPainter::ScissorScope scissor(uiPainter::toRectF(rect));
    LOADER.getMapImage(VIEW_MARK)->drawFull(rect.getOrigin() + pos);
}

void syncWindow(std::shared_ptr<OverviewMap>& map, const IngameMinimap& minimap, const GameWorldView& view)
{
    IngameWindow* const window = WINDOWMANAGER.findNonModalWindow(CGI_MINIMAP);
    if(!window)
        return;
    const auto* const original = window->getCtrl<ctrlIngameMinimap>(ID_ORIGINAL_MAP);
    RTTR_Assert(original != nullptr);
    if(!window->getCtrl<PictureLayer>(toId(WindowCtrl::Picture)))
        window->addCtrl(std::make_unique<PictureLayer>(*window, map, minimap, view, *original));
    syncFrame(*window, toId(WindowCtrl::Frame), *original, minimap.getMapSize());
}

} // namespace graphicsMod::overview
