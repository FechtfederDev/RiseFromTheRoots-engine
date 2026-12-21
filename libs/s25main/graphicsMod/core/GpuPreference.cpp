// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GpuPreference.h"

#ifdef _WIN32
// unsigned long is the DWORD the drivers read
extern "C" __declspec(dllexport) const unsigned long NvOptimusEnablement = 1;
extern "C" __declspec(dllexport) const int AmdPowerXpressRequestHighPerformance = 1;
#endif

namespace graphicsMod::gpuPreference {

bool isRequested()
{
#ifdef _WIN32
    return NvOptimusEnablement != 0 && AmdPowerXpressRequestHighPerformance != 0;
#else
    return false;
#endif
}

} // namespace graphicsMod::gpuPreference
