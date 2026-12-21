// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// What a draw writes (maskProgram::DRAW_ATTRIBUTE): mode, minAlpha and value of the mode (flat: color code, soft
// shadow: strength, light and sun: layer code). The same at all vertices of a draw.
attribute vec3 drawValues;
// Light: slope; sun: foot, half of the sun and width of the ramp (maskProgram::LIGHT_ATTRIBUTE)
attribute vec3 lightValues;
varying vec3 values;
varying vec3 lightPars;
varying float objY;
void main()
{
    // Fixed function transform, y of the vertex in the drawing space of the sprites
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;
    values = drawValues;
    lightPars = lightValues;
    objY = gl_Vertex.y;
}
