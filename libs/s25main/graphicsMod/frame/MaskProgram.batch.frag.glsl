// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 130
// The draws of a batch of the mask pass with one blend state (captureMask): the second output is the write mask of the
// draw as blend factor (source * mask + target * (1 - mask), an exact choice at the factors 0 and 1), the first one the
// value where it is written and 0 elsewhere, so that blending with the maximum keeps the target there.
#include "frame/MaskProgram.output.glsl"

// Channels the draw writes, as in maskBatch::writeBits: red 1, green 2, blue 4, alpha 8 (MaskProgram.vert.glsl)
varying float writeBits;
out vec4 maskColor;
out vec4 maskWrite;

void main()
{
    float bits = floor(writeBits + 0.5);
    vec4 write = vec4(mod(bits, 2.0), mod(floor(bits / 2.0), 2.0), mod(floor(bits / 4.0), 2.0), floor(bits / 8.0));
    maskColor = maskOutput() * write;
    maskWrite = write;
}
