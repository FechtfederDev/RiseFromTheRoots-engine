// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
// Alpha test of the sprite: what lies at or below it is left out
uniform float uMinAlpha;
varying vec4 vColor;
// The texture times the colour as with the fixed function; above the alpha test the alpha of the texture rises from 0,
// so a pixel the edge of a moving sprite crosses fades in instead of appearing with the alpha of the test. The alpha of
// the colour is kept out of the test: a sprite that fades in does so evenly from 0.
void main()
{
    vec4 texel = texture2D(uTex, gl_TexCoord[0].st);
    if(texel.a <= uMinAlpha)
        discard;
    gl_FragColor = vec4(texel.rgb * vColor.rgb, min((texel.a - uMinAlpha) / (1.0 - uMinAlpha), 1.0) * vColor.a);
}
