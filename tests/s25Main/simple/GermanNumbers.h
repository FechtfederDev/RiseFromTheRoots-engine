// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <locale>
#include <string>

namespace germanNumbers {

/// Decimal ',' and thousands separator '.', like de_DE (the system locale becomes the global locale of the game)
struct Numpunct : std::numpunct<char>
{
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return '.'; }
    std::string do_grouping() const override { return "\3"; }
};

/// The global locale with these numbers while it lives
struct GlobalLocale
{
    std::locale prev;
    GlobalLocale() : prev(std::locale::global(std::locale(std::locale::classic(), new Numpunct))) {}
    ~GlobalLocale() { std::locale::global(prev); }
    GlobalLocale(const GlobalLocale&) = delete;
    GlobalLocale& operator=(const GlobalLocale&) = delete;
};

} // namespace germanNumbers
