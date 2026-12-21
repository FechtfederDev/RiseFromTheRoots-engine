// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D tex;
uniform sampler2D heightTex;
uniform sampler2D groundTex;
// Alpha test: 1 that of the fixed function on 8 bits (maskProgram mode flat), 0 alpha above minAlpha (light, sun)
uniform float quantized;
uniform float minAlpha;
// 1 with height map, ground mask (their texture coordinate = that of the image * gbScale)
uniform float hasHeight;
uniform float hasGround;
uniform vec2 gbScale;
varying vec3 node;
varying float objY;
// Texels of the ground mask from this value on are ground (hdAssets GBUFFER_GROUND_MIN)
const float GROUND_MIN = 128.0 / 255.0;
void main()
{
    vec4 t = texture2D(tex, gl_TexCoord[0].st);
    if(quantized > 0.5)
    {
        if(floor(t.a * 255.0 + 0.5) <= floor(minAlpha * 255.0 + 0.5))
            discard;
    } else if(t.a <= minAlpha)
        discard;
    // Height map: 8 bit, 0.5 world pixels per step (hdAssets GBUFFER_HEIGHT_STEP), else the height above the foot
    float h = hasHeight > 0.5 ? texture2D(heightTex, gl_TexCoord[0].st * gbScale).r * 127.5 : max(node.y - objY, 0.0);
    // Ground drawn with the sprite keeps its height, but gets the id of the terrain
    bool ground = hasGround > 0.5 && texture2D(groundTex, gl_TexCoord[0].st * gbScale).r >= GROUND_MIN;
    float id = ground ? 0.0 : node.z;
    gl_FragData[0] = vec4(floor(clamp(node.x + h, 0.0, 1023.0) * 64.0 + 0.5) / 65535.0, id / 65535.0, 0.0, 0.0);
}
