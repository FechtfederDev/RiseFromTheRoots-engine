// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// The layer of the signs (SignLayer.cpp) onto the image: its pixels as they are, colour premultiplied
uniform sampler2D uLayer;
uniform vec2 uInvSize; // 1 / size of the layer

void main()
{
    gl_FragColor = texture2D(uLayer, gl_FragCoord.xy * uInvSize);
}
