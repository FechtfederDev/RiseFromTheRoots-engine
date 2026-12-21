// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
// Alpha test of the sprite as drawn into the frame (the fixed function on 8 bits)
uniform float uAlphaMin;
// Highest caster whose shadow ends at a place: r times uHeightScale the length of its shadow in world pixels, g times
// uDarknessScale its darkness
uniform sampler2D uHeight;
uniform float uHeightScale;
uniform float uDarknessScale;
// Length of the shadow by which another caster has to rise above the point: the spread of its own silhouette in the
// height buffer around the place it casts onto
uniform float uMargin;
// Height in world pixels over which the shadow on an object fades out at its upper edge
uniform float uRamp;
varying vec2 vLands;
varying float vHeight;
varying float vLength;
// The visible pixels of the objects, front over back: r the darkness of the shadow of other objects on it (that of the
// caster where its sun ray lands, if it rises above it), g the share of the shadow (the alpha is not written: it keeps
// the cover of the effects)
void main()
{
    if(floor(texture2D(uTex, gl_TexCoord[0].st).a * 255.0 + 0.5) <= floor(uAlphaMin * 255.0 + 0.5))
        discard;
    if(any(lessThan(vLands, vec2(0.0))) || any(greaterThan(vLands, vec2(1.0))))
    {
        gl_FragColor = vec4(0.0);
        return;
    }
    vec4 caster = texture2D(uHeight, vLands);
    float above = caster.r * uHeightScale - vHeight * vLength - uMargin;
    float share = clamp(above / (uRamp * vLength), 0.0, 1.0);
    float shadow = min(caster.g * uDarknessScale, 1.0);
    gl_FragColor = vec4(shadow * share, share, 0.0, 0.0);
}
