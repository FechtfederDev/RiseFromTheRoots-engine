// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <vector>

namespace uiHelper {

/// The functions of GL the painter of the interface needs beyond those of the renderer of the tests do nothing as long
/// as this lives, so windows with the new look can be drawn
class PainterFunctions
{
public:
    PainterFunctions();
    ~PainterFunctions();
    PainterFunctions(const PainterFunctions&) = delete;
    PainterFunctions& operator=(const PainterFunctions&) = delete;

private:
    template<typename T_Function>
    void ignoreIfMissing(T_Function& function);

    std::vector<std::function<void()>> restore_;
};

} // namespace uiHelper
