// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


uniform float uGroundY;
uniform float uWarp;
// (packed: at most 8 vec4 varyings with GLSL 1.20) ground position, texture coordinates
varying vec4 vPos;
// vertex color, keep of an overlay (-1..1)
varying vec4 vColorKeep;
// large scale fields (brightness, dryness), two barycentric coordinates of an overlay
varying vec4 vFieldBary;
// Overlays: corner values (weight of the terrain, sum of the weights of it and the members of its family below it,
// weight of its family, sum of the weights of the family and the families below it) and their quadratic parts
varying vec4 vLayer;
varying vec4 vBump0;
varying vec4 vBump1;
varying vec4 vBump2;
// Border of an overlay (terrainSurface::appendOverlay): beach (wider border with tufts) and rock (patches and flecks)
varying vec2 vBorder;
// Calm zone of the fine detail around objects on the ground (terrainDetail::CalmScope, unit 6 = CALM_UNIT; 0 where no
// array is bound)
varying float vCalm;
// Field of the mountain look per vertex (terrainMountain, unit 7 = ATTRIBUTE_UNIT): height, exposure, shade, steepness
varying vec4 vMount;
void main()
{
    gl_Position = ftransform();
    vec2 ground = vec2(gl_Vertex.x, gl_Vertex.y * uGroundY);
    vPos = vec4(ground, gl_MultiTexCoord0.xy);
    // Large scale fields per vertex (cells of several nodes, linear over a triangle is close enough), the domain
    // warped so the patches do not line up
    vec2 g = ground + uWarp * vec2(lnoise(ground, 4), lnoise(ground, 5));
    float bright = 0.62 * lnoise(g, 0) + 0.38 * lnoise(g, 1);
    float dry = 0.68 * lnoise(g, 2) + 0.32 * lnoise(g, 3);
    vColorKeep = vec4(gl_Color.rgb, 2.0 * gl_Color.a - 1.0);
    vFieldBary = vec4(bright, dry, gl_MultiTexCoord2.w, gl_MultiTexCoord3.w);
    vLayer = gl_MultiTexCoord1;
    vBump0 = vec4(gl_MultiTexCoord2.xyz, gl_MultiTexCoord3.x);
    vBump1 = vec4(gl_MultiTexCoord3.yz, gl_MultiTexCoord4.xy);
    vBump2 = vec4(gl_MultiTexCoord4.z, gl_MultiTexCoord5.xyz);
    vBorder = vec2(gl_MultiTexCoord4.w, gl_MultiTexCoord5.w);
    vCalm = gl_MultiTexCoord6.x;
    vMount = gl_MultiTexCoord7;
}
