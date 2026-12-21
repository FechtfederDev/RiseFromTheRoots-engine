// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Colour of the rock of the mountains (mountainColour): the hue turned, the chroma and L* scaled in CIE Lab, like the
// colour balance does it
#include "core/glsl/color.glsl"
// Cosine and sine of the hue turn, factor on the chroma, factor on L*; (1, 0, 1, 1) leaves the colour as it is
uniform vec4 uMountainColour;
// Factor on the distance of L* from the pivot, pivot L*; a factor 1 leaves the colour as it is
uniform vec2 uMountainContrast;
const vec4 MOUNTAIN_COLOUR_NEUTRAL = vec4(1.0, 0.0, 1.0, 1.0);

bool hasMountainColour()
{
    return uMountainColour != MOUNTAIN_COLOUR_NEUTRAL || uMountainContrast.x != 1.0;
}

vec3 mountainColour(vec3 color)
{
    vec3 lab = toLab(clamp(color, 0.0, 1.0));
    vec2 ab = uMountainColour.z * vec2(lab.y * uMountainColour.x - lab.z * uMountainColour.y,
                                       lab.y * uMountainColour.y + lab.z * uMountainColour.x);
    // (the contrast around the mean of the rock first, so the brightness scales the mean and the spread alike; in this
    // form a factor 1 gives L* exactly)
    float lightness = lab.x * uMountainContrast.x + uMountainContrast.y * (1.0 - uMountainContrast.x);
    return fromLab(vec3(clamp(lightness * uMountainColour.w, 0.0, 100.0), ab));
}
