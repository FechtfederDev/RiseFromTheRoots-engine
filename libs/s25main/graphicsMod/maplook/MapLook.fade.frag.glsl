// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
// Alpha test of the sprite: what lies at or below it is left out
uniform float uMinAlpha;
// What the frame adds to the cover where its texture is opaque (MapLookPasses.cpp, drawFading)
varying vec4 vColor;
// The ramp of the plan look from the cover to the colours it shows (MapLook.blueprint.glsl)
const float KEPT_FROM = 0.35;
const float KEPT_GAIN = 3.0;
// Opacity up to which the cover climbs to the foot of the ramp, and the one from which the frame covers wholly
const float FAINT = 0.05;
const float NEARLY_OPAQUE = 0.9;

// The cover that makes the plan look show a sprite of this opacity by just that share, so the edge of a swaying tree
// is as soft as in the world. (Twice the opacity, as the sprites of the fixed function have it, goes through the ramp
// within a sixth of the opacity: a hard edge that flickers as the crown moves by parts of a pixel.)
float getCover(float alpha)
{
    return KEPT_FROM * min(alpha / FAINT, 1.0) + alpha / KEPT_GAIN
           + (1.0 - KEPT_FROM - 1.0 / KEPT_GAIN) * smoothstep(NEARLY_OPAQUE, 1.0, alpha);
}

// A frame of a blended sway into the cover of the map look, added to that of the other frame of the blend: together
// they cover like one sprite
void main()
{
    float alpha = texture2D(uTex, gl_TexCoord[0].st).a;
    if(alpha <= uMinAlpha)
        discard;
    gl_FragColor = vec4(vColor.rgb * getCover(alpha), vColor.a * alpha);
}
