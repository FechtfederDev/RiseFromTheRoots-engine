// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MapView.h"
#include <stdexcept>

namespace graphicsMod {

MapPt MapView::wrap(MapPos pt) const
{
    // (as makeMapPoint: into range, the sign of the remainder of negative values is implementation defined)
    pt.x %= size.x;
    pt.y %= size.y;
    if(pt.x < 0)
        pt.x += size.x;
    if(pt.y < 0)
        pt.y += size.y;
    return MapPt(pt);
}

MapPt MapView::neighbour(const MapPt pt, const MapDir dir) const
{
    // Every second row is shifted by half a triangle to the left (MapGeometry getNeighbour)
    const MapPos p(pt);
    const int odd = p.y & 1;
    switch(dir)
    {
        case MapDir::West: return wrap(MapPos(p.x - 1, p.y));
        case MapDir::NorthWest: return wrap(MapPos(p.x - !odd, p.y - 1));
        case MapDir::NorthEast: return wrap(MapPos(p.x + odd, p.y - 1));
        case MapDir::East: return wrap(MapPos(p.x + 1, p.y));
        case MapDir::SouthEast: return wrap(MapPos(p.x + odd, p.y + 1));
        case MapDir::SouthWest: return wrap(MapPos(p.x - !odd, p.y + 1));
    }
    throw std::logic_error("Invalid direction!");
}

MapPt MapView::neighbour2(const MapPt pt, const unsigned dir) const
{
    // (MapGeometry getNeighbour2)
    if(dir >= 12)
        throw std::logic_error("Invalid direction!");
    static constexpr std::array<int, 12> ADD_Y = {0, -1, -2, -2, -2, -1, 0, 1, 2, 2, 2, 1};
    MapPos p(pt);
    const bool odd = (p.y & 1) != 0;
    switch(dir)
    {
        case 0: p.x -= 2; break;
        case 1: p.x -= 2 - (odd ? 1 : 0); break;
        case 2: p.x -= 1; break;
        case 3: break;
        case 4: p.x += 1; break;
        case 5: p.x += 2 - (odd ? 0 : 1); break;
        case 6: p.x += 2; break;
        case 7: p.x += 2 - (odd ? 0 : 1); break;
        case 8: p.x += 1; break;
        case 9: break;
        case 10: p.x -= 1; break;
        default: p.x -= 2 - (odd ? 1 : 0); break;
    }
    p.y += ADD_Y[dir];
    return wrap(p);
}

} // namespace graphicsMod
