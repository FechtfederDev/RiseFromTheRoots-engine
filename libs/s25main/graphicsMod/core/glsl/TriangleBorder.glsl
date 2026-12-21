// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Triangle border (graphicsMod/TriangleBorder): undistorted lattice (node spacing 1, y down), height of a row,
// directions from a node (east, then clockwise)
const float BORDER_ROW = 0.8660254;
const vec2 BORDER_DIR[6] = vec2[6](vec2(1.0, 0.0), vec2(0.5, BORDER_ROW), vec2(-0.5, BORDER_ROW), vec2(-1.0, 0.0),
                                   vec2(-0.5, -BORDER_ROW), vec2(0.5, -BORDER_ROW));

// Distance of p to the border edges starting at corner c (bits of rays per direction), 2 if none
float triangleBorderRays(vec2 p, vec2 c, float rays)
{
    float d = 2.0;
    float m = rays;
    vec2 r = p - c;
    for(int k = 0; k < 6; k++)
    {
        float bit = mod(m, 2.0);
        m = floor(m * 0.5);
        if(bit > 0.5)
        {
            float t = clamp(dot(r, BORDER_DIR[k]), 0.0, 1.0);
            d = min(d, length(r - t * BORDER_DIR[k]));
        }
    }
    return d;
}

// Signed distance to the border in node spacings (positive inside), nodes on the border keep the outside within
// nodeRadius around them (triangleBorder::getSignedDistance)
float triangleBorderDistance(vec3 rays, float cell, vec3 b, float nodeRadius)
{
    float second = mod(cell, 2.0);
    vec2 p1 = second > 0.5 ? vec2(0.5, BORDER_ROW) : vec2(-0.5, BORDER_ROW);
    vec2 p2 = second > 0.5 ? vec2(1.0, 0.0) : vec2(0.5, BORDER_ROW);
    vec2 p = b.y * p1 + b.z * p2;
    float d = min(triangleBorderRays(p, vec2(0.0), rays.x),
                  min(triangleBorderRays(p, p1, rays.y), triangleBorderRays(p, p2, rays.z)));
    float s = cell > 1.5 ? d : -d;
    float node = 2.0;
    if(rays.x > 0.5)
        node = min(node, length(p));
    if(rays.y > 0.5)
        node = min(node, length(p - p1));
    if(rays.z > 0.5)
        node = min(node, length(p - p2));
    return min(s, node - nodeRadius);
}
