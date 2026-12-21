// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// The objects are drawn this many world pixels left and up of the world (GameWorldView offset)
uniform vec2 uOffset;
uniform float uGroundY;
// texture coordinate of the cover of the patch, ground position
varying vec4 vUvGround;
// shade of the ground in RGB, the alpha of the sprite
varying vec4 vColor;
void main()
{
    gl_Position = ftransform();
    vec2 world = gl_Vertex.xy + uOffset;
    vUvGround = vec4(gl_MultiTexCoord0.xy, world.x, world.y * uGroundY);
    vColor = gl_Color;
}
