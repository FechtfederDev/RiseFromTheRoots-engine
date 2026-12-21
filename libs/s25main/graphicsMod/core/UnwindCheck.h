// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <exception>

namespace graphicsMod {

/// Member of a scope that draws when it ends: notes the exceptions in flight when the scope opens. While an exception
/// thrown inside the scope leaves it (e.g. the crash handler of the game after a fault in drawing), its destructor must
/// not draw over what may be broken, it only restores its state. A scope opened during the unwinding of an earlier
/// exception ends normally.
class UnwindCheck
{
public:
    UnwindCheck() noexcept : numExceptions_(std::uncaught_exceptions()) {}

    /// True in the destructor of the scope if an exception thrown since its construction leaves it
    bool isUnwinding() const noexcept { return std::uncaught_exceptions() > numExceptions_; }

private:
    int numExceptions_;
};

} // namespace graphicsMod
