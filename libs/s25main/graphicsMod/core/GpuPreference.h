// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Laptops with an integrated and a dedicated GPU (NVIDIA Optimus, AMD PowerXpress) run a program on the integrated one
/// unless its executable exports the symbols NvOptimusEnablement and AmdPowerXpressRequestHighPerformance. On Windows
/// GpuPreference.cpp defines them. Drivers of other systems do not look at them.
namespace graphicsMod::gpuPreference {

/// Whether the executable asks the drivers for the dedicated GPU (Windows). Called at the start
/// (switches::applyAtStart): the symbols are in the static library of the core, whose objects only reach the
/// executable when it uses something of them.
bool isRequested();

} // namespace graphicsMod::gpuPreference
