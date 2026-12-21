// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/stream_translator.hpp>
#include <locale>
#include <string>

/// Numbers in the JSON files of the graphics mod are written with '.', independent of the locale of the game (the
/// system locale becomes the global one, e.g. de_DE with ',' as the decimal mark)
namespace graphicsMod::jsonNumber {

template<typename T>
using Translator = boost::property_tree::stream_translator<char, std::char_traits<char>, std::allocator<char>, T>;

/// The value of node (throws boost::property_tree::ptree_bad_data if it is no number)
template<typename T>
T get(const boost::property_tree::ptree& node)
{
    return node.get_value<T>(Translator<T>(std::locale::classic()));
}

/// The value at path below node, fallback if there is none (throws as get if it is no number)
template<typename T>
T get(const boost::property_tree::ptree& node, const std::string& path, T fallback)
{
    const auto child = node.get_child_optional(path);
    return child ? get<T>(*child) : fallback;
}

} // namespace graphicsMod::jsonNumber
