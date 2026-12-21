// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "ogl/FontStyle.h"
#include <string>

/// Free sans-serif font for the texts the mod draws over the game world (building names, productivity, soldiers),
/// instead of the bitmap font of the original which is hardly legible on small screens (Steam Deck, 1280x800).
/// The glyphs are pre-rendered (folder with overlay_font.txt and atlas<N>.rgba, white
/// fill with a dark outline), so no font library is needed at run time. Settings: "overlay_font" (folder, empty = off)
/// or the command line option --overlay-font. Without a usable folder, or for text with glyphs the font lacks, the
/// callers draw with the original font.
namespace graphicsMod { namespace overlayFont {

    /// Load the font folder. Returns false (and logs) if it is not usable, the font stays off then.
    bool load(const std::string& folder);
    /// A font folder is loaded (shown or not)
    bool isLoaded();
    /// The font is shown (loaded and not switched off)
    bool isActive();
    /// Switched on (also true without a loaded font, see isLoaded, and while it is hidden)
    bool isEnabled();
    /// Switches the font on and shows it, or off (original font again)
    void setEnabled(bool enabled);
    /// Hides the font with all of the new look (key F5) or shows it again, its switch keeps its value
    void setShown(bool shown);
    bool isShown();
    /// While held back the font is not used, its switch keeps its value and goes on to take changes
    void setHeldBack(bool heldBack);

    /// Height of one line of text at the current render size (line distance)
    unsigned lineHeight();

    /// Zoom of the world view, which scales the projection (not the modelview): zoom and the shift (diffX, diffY) the
    /// view applies before scaling. The font needs both to pick the atlas of the size really drawn and to snap to
    /// screen pixels. Without a call (or zoom 1) the modelview is used as before.
    void setWorldZoom(double zoom, double diffX = 0, double diffY = 0);

    /// Pixel size of the text at the render height and zoom of the world: it grows with the square root of the height
    /// and less than the sprites with the zoom; zoomed out below overlay_font_min_zoom_percent it keeps its size there
    double getTextPixels(unsigned renderHeight, double zoom);

    /// Pixel size of the text on the screen: getTextPixels is in units of the interface, a GUI scale (screen pixels
    /// per unit) enlarges it as all the interface, the atlas is picked for the pixels really drawn
    double getScreenTextPixels(unsigned renderHeight, double guiScale, double zoom);

    /// Draw text (one line, alignment as glFont::Draw, outline always on) in the pixel size that fits the render size.
    /// Returns false without drawing if the font is off or lacks a glyph of the text: draw with the original font then.
    bool draw(DrawPoint pos, const std::string& text, FontStyle format, unsigned color);

}} // namespace graphicsMod::overlayFont
