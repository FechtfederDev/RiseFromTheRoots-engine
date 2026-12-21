// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// A sprite of the batch as the fixed function draws it (SpriteBatch.cpp, soft edge). Its vertex colors times
// uColorScale: brighter than 1 where a light is added to the sprite.
uniform float uColorScale;
varying vec4 vColor;
void main()
{
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    vColor = vec4(gl_Color.rgb * uColorScale, gl_Color.a);
}
