// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


uniform vec2 uPeriod;
uniform vec2 uCells[10];
uniform vec4 uLattice[10];
#include "core/glsl/noise.glsl"
// Hash of lattice point i, taken modulo the lattice B * cells (adj = adjugate of B)
float latticeHash(vec2 i, vec4 adj, vec2 m)
{
    vec2 k = vec2(adj.x * i.x + adj.y * i.y, adj.z * i.x + adj.w * i.y);
    return hashUnit(floor(mod(k + 0.5, m)));
}
// Value noise in [-1, 1] of layer l at ground position g
float lnoise(vec2 g, int l)
{
    vec2 cells = uCells[l];
    vec4 b = uLattice[l];
    vec2 p = g / uPeriod * cells;
    vec2 q = vec2(b.x * p.x + b.y * p.y, b.z * p.x + b.w * p.y);
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec4 adj = vec4(b.w, -b.y, -b.z, b.x);
    vec2 m = (b.x * b.w - b.y * b.z) * cells;
    float h00 = latticeHash(i, adj, m);
    float h10 = latticeHash(i + vec2(1.0, 0.0), adj, m);
    float h01 = latticeHash(i + vec2(0.0, 1.0), adj, m);
    float h11 = latticeHash(i + vec2(1.0, 1.0), adj, m);
    return 2.0 * mix(mix(h00, h10, u.x), mix(h01, h11, u.x), u.y) - 1.0;
}
