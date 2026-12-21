// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
// Ground mask of the sprite (uGroundOn 1): its ground texels cast nothing
uniform sampler2D uGround;
uniform float uGroundOn;
// Alpha test of the silhouettes
uniform float uAlphaMin;
varying vec2 vGround;
// The silhouettes as in the shadow buffer, the alpha of the vertex colour carries the length of the shadow at that
// height, red its darkness: the nearest depth is the highest caster whose shadow ends there
void main()
{
    if(texture2D(uTex, gl_TexCoord[0].st).a <= uAlphaMin || (uGroundOn > 0.5 && texture2D(uGround, vGround).r > 0.5))
        discard;
    gl_FragColor = vec4(gl_Color.a, gl_Color.r, 0.0, 0.0);
    gl_FragDepth = 1.0 - gl_Color.a;
}
