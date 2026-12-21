// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/water/SwampShare.h"
#include "graphicsMod/core/StreamArrays.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace graphicsMod::swampShare {

namespace {
    /// Byte of a channel of the mask at full strength
    constexpr float CHANNEL_MAX = 255.f;
    /// Shares closer than this to all swamp or all water are not seen in the 8 bits of the mask
    constexpr float MIN_FADE = 1.f / CHANNEL_MAX;
} // namespace

float getMaskValue(const float share)
{
    constexpr float none = MASK_NONE;
    return (none + (CHANNEL_MAX - none) * std::clamp(share, 0.f, 1.f)) / CHANNEL_MAX;
}

bool isFading(const bool isSwamp, const std::array<float, 3>& shares)
{
    const float full = isSwamp ? 1.f : 0.f;
    return std::any_of(shares.begin(), shares.end(),
                       [full](const float share) { return std::abs(share - full) > MIN_FADE; });
}

void Triangles::add(const std::array<std::array<float, 2>, 3>& corners, const std::array<float, 3>& shares)
{
    for(unsigned i = 0; i < corners.size(); i++)
        vertices_.push_back(Vertex{corners[i][0], corners[i][1], {{0.f, getMaskValue(shares[i]), 0.f}}});
}

void Triangles::draw() const
{
    if(vertices_.empty())
        return;
    GLint prevProgram = 0, prevBuffer = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glUseProgram(0);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE);
    const Vertex* const data = vertices_.data();
    const streamArrays::Upload stream(data, vertices_.size() * sizeof(Vertex));
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(Vertex), stream.at(&data->x));
    glColorPointer(3, GL_FLOAT, sizeof(Vertex), stream.at(data->color.data()));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    glPopClientAttrib();
    glPopAttrib();
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glUseProgram(static_cast<GLuint>(prevProgram));
}

} // namespace graphicsMod::swampShare
