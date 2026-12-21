// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 local;  // x along the body: -1 end of the tail .. 1 head; y across (same units)
varying vec4 params; // r phase of the tail, g softness of the outline, a opacity
varying vec2 world;
void main()
{
    gl_Position = ftransform();
    local = gl_MultiTexCoord0.xy;
    params = gl_Color;
    world = gl_Vertex.xy;
}
