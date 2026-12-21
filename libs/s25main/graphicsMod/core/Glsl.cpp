// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Glsl.h"
#include "DevConfig.h"
#include <boost/filesystem/operations.hpp>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace graphicsMod::glsl {

namespace {
    constexpr char INCLUDE[] = "#include \"";
    constexpr std::size_t INCLUDE_LENGTH = sizeof(INCLUDE) - 1;

    const detail::EmbeddedFile* find(const char* path)
    {
        for(std::size_t i = 0; i < detail::NUM_EMBEDDED_FILES; i++)
        {
            if(std::strcmp(detail::EMBEDDED_FILES[i].path, path) == 0)
                return &detail::EMBEDDED_FILES[i];
        }
        return nullptr;
    }

    const char* embeddedText(const char* path)
    {
        const detail::EmbeddedFile* file = find(path);
        if(!file)
            throw std::runtime_error(std::string("GLSL file not embedded: graphicsMod/") + path);
        return file->text;
    }

    /// Path of the include line text[begin, end) ("" if the line is none)
    std::string includedPath(const std::string& text, std::size_t begin, std::size_t end)
    {
        if(end - begin < INCLUDE_LENGTH + 2 || text.compare(begin, INCLUDE_LENGTH, INCLUDE) != 0
           || text[end - 1] != '"')
            return "";
        std::string path = text.substr(begin + INCLUDE_LENGTH, end - 1 - begin - INCLUDE_LENGTH);
        return path.find('"') == std::string::npos ? path : "";
    }

    constexpr char DEFINE[] = "#define ";
    constexpr std::size_t DEFINE_LENGTH = sizeof(DEFINE) - 1;
    /// Values of the defines set by the program (setDefine), by name
    std::map<std::string, std::string> definesSet;

    /// The line text[begin, end) as the program wants it: with the value set for its define, if any
    void appendLine(std::string& result, const std::string& text, std::size_t begin, std::size_t end)
    {
        if(!definesSet.empty() && text.compare(begin, DEFINE_LENGTH, DEFINE) == 0)
        {
            const std::size_t nameBegin = begin + DEFINE_LENGTH;
            const std::size_t nameEnd = std::min(text.find(' ', nameBegin), end);
            const auto it = definesSet.find(text.substr(nameBegin, nameEnd - nameBegin));
            if(it != definesSet.end())
            {
                result += DEFINE + it->first + " " + it->second;
                return;
            }
        }
        result.append(text, begin, end - begin);
    }

    std::string resolve(const std::string& path, const std::function<std::string(const std::string&)>& lookup,
                        std::vector<std::string>& open)
    {
        if(std::find(open.begin(), open.end(), path) != open.end())
            throw std::runtime_error("GLSL files include each other in a cycle: graphicsMod/" + path);
        open.push_back(path);
        const std::string text = lookup(path);
        std::string result;
        result.reserve(text.size());
        std::size_t begin = 0;
        while(begin < text.size())
        {
            const std::size_t newline = text.find('\n', begin);
            const std::size_t end = newline == std::string::npos ? text.size() : newline;
            const std::string included = includedPath(text, begin, end);
            if(included.empty())
                appendLine(result, text, begin, end);
            else
            {
                std::string sub = resolve(included, lookup, open);
                if(!sub.empty() && sub.back() == '\n')
                    sub.pop_back();
                result += sub;
            }
            if(newline == std::string::npos)
                break;
            result += '\n';
            begin = newline + 1;
        }
        open.pop_back();
        return result;
    }

    /// Development: the texts read from the files (setFromFiles), resolved
    struct Files
    {
        bool on = false;
        unsigned generation = 1;
        std::map<std::string, std::string> texts;
        /// Hash of the text of each embedded file in the folder when the texts were read (0: none there)
        std::vector<std::size_t> fingerprints;
    };
    /// Constructed before main, so it outlives the features, which may still build shaders while the objects of the
    /// game are destroyed during exit
    Files filesRead;
    Files& files() { return filesRead; }
    /// The embedded texts with their includes resolved, by path (the same lifetime)
    std::map<std::string, std::string> resolvedTexts;

    /// Text of the file path in the folder without the licence header (as EmbedGlsl.cmake), the embedded text if the
    /// folder has no such file
    std::string fileText(const std::string& path)
    {
        std::ifstream in(getFolder() + "/" + path, std::ios::binary);
        if(!in)
            return embeddedText(path.c_str());
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::size_t line1 = text.find('\n');
        const char* const tail = "//\n// SPDX-License-Identifier: GPL-2.0-or-later\n\n";
        if(text.compare(0, 17, "// Copyright (C) ") != 0 || line1 == std::string::npos
           || text.compare(line1 + 1, std::strlen(tail), tail) != 0)
        {
            throw std::runtime_error("graphicsMod/" + path
                                     + ": must start with the licence header of RttR and an empty line");
        }
        return text.substr(line1 + 1 + std::strlen(tail));
    }
    std::vector<std::size_t> readFingerprints()
    {
        std::vector<std::size_t> fingerprints(detail::NUM_EMBEDDED_FILES, 0u);
        for(std::size_t i = 0; i < detail::NUM_EMBEDDED_FILES; i++)
        {
            std::ifstream in(getFolder() + "/" + detail::EMBEDDED_FILES[i].path, std::ios::binary);
            if(in)
            {
                fingerprints[i] = std::hash<std::string>()(
                  std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
            }
        }
        return fingerprints;
    }

    /// check accepts the text
    bool passes(const Check& check, const std::string& path, const std::string& text)
    {
        try
        {
            check(path, text);
            return true;
        } catch(const std::runtime_error&)
        {
            return false;
        }
    }
} // namespace

namespace detail {
    std::string resolveIncludes(const std::string& path, const std::function<std::string(const std::string&)>& lookup)
    {
        std::vector<std::string> open;
        return resolve(path, lookup, open);
    }
} // namespace detail

const char* Source::text() const
{
    const char* embedded = embeddedText(path_);
    Files& f = files();
    if(f.on)
    {
        auto it = f.texts.find(path_);
        if(it == f.texts.end())
            it = f.texts.emplace(path_, detail::resolveIncludes(path_, fileText)).first;
        return it->second.c_str();
    }
    // Files without an include are their embedded text (most of them)
    if(!std::strstr(embedded, INCLUDE) && definesSet.empty())
        return embedded;
    auto it = resolvedTexts.find(path_);
    if(it == resolvedTexts.end())
    {
        const auto lookup = [](const std::string& path) { return std::string(embeddedText(path.c_str())); };
        it = resolvedTexts.emplace(path_, detail::resolveIncludes(path_, lookup)).first;
    }
    return it->second.c_str();
}

void setFromFiles(bool on)
{
    files().on = on;
    reload();
}

bool isFromFiles()
{
    return files().on;
}

std::string getFolder()
{
    if(const auto folder = devConfig::getGlslFolder())
        return *folder;
#ifdef RTTR_GRAPHICS_MOD_GLSL_DIR
    return RTTR_GRAPHICS_MOD_GLSL_DIR;
#else
    return "";
#endif
}

bool hasFolder()
{
    const std::string folder = getFolder();
    boost::system::error_code ec;
    return !folder.empty() && boost::filesystem::is_directory(folder, ec);
}

std::size_t reload()
{
    Files& f = files();
    f.texts.clear();
    f.generation++;
    f.fingerprints = f.on ? readFingerprints() : std::vector<std::size_t>();
    std::size_t found = 0;
    for(std::size_t i = 0; i < detail::NUM_EMBEDDED_FILES && f.on; i++)
    {
        if(std::ifstream(getFolder() + "/" + detail::EMBEDDED_FILES[i].path).good())
            found++;
    }
    return found;
}

void setDefine(const std::string& name, const std::string& value)
{
    const auto it = definesSet.find(name);
    if(value.empty() ? it == definesSet.end() : (it != definesSet.end() && it->second == value))
        return;
    if(value.empty())
        definesSet.erase(it);
    else
        definesSet[name] = value;
    resolvedTexts.clear();
    reload();
}

unsigned getGeneration()
{
    return files().generation;
}

bool haveFilesChanged()
{
    return files().on && readFingerprints() != files().fingerprints;
}

std::string reloadChecked(const Check& check)
{
    Files& f = files();
    try
    {
        for(const auto& [path, text] : f.texts)
        {
            const std::string changed = detail::resolveIncludes(path, fileText);
            if(changed != text && passes(check, path, text))
                check(path, changed);
        }
    } catch(const std::runtime_error& e)
    {
        f.fingerprints = readFingerprints();
        return e.what();
    }
    reload();
    return "";
}

const char* Joined::text()
{
    if(generation_ != getGeneration())
    {
        text_ = build_();
        generation_ = getGeneration();
    }
    return text_.c_str();
}

std::size_t getNumFiles()
{
    return detail::NUM_EMBEDDED_FILES;
}

const char* getPath(std::size_t i)
{
    return detail::EMBEDDED_FILES[i].path;
}

} // namespace graphicsMod::glsl
