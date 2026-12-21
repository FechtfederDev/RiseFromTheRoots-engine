// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Shadow of the GL state that the game and the graphics mod query in every frame. With a threaded GL driver (Mesa
/// glthread) a query such as glGetIntegerv(GL_VIEWPORT) or glIsEnabled(GL_ALPHA_TEST) waits until the driver thread
/// has run every command before it; at zoom 0.5 that was about 240 waits per frame.
///
/// The glad pointers of the functions that change the shadowed state are replaced by wrappers that call the driver
/// and note the new value; the query functions answer the shadowed values from the notes and pass everything else to
/// the driver. A value that is not known (after the start, after a call the shadow does not follow) is asked from the
/// driver once and noted. Shadowed: the enables ALPHA_TEST, SCISSOR_TEST, DITHER and TEXTURE_2D (per unit), viewport,
/// scissor box, RGB blend factors, clear color, 2D texture binding and RGB_SCALE of the texture environment per unit,
/// element array buffer binding, modelview and projection matrices (computed as Mesa does) and the size of level 0 of
/// the 2D textures. Push/PopAttrib and Push/PopClientAttrib restore the noted values of their groups.
///
/// Mode from core/DevConfig (GLSTATE): 0 off (every query goes to the driver), check: every answer is compared with
/// the driver (differences on stderr, see getMismatches), otherwise on. Game independent.
namespace graphicsMod::glState {

/// Replaces the glad pointers by the wrappers (again after glad loaded new ones) and forgets every noted value.
/// Called by glContext::created() with the new context current.
void install();
/// Number of answers that differed from the driver (only in the mode check)
unsigned long getMismatches();

} // namespace graphicsMod::glState
