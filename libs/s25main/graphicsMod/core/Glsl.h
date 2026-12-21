// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>

/// GLSL files of the graphics mod. The shaders live as .glsl files next to the code of their family
/// (graphicsMod/terrain/, water/, light/, frame/, core/glsl/). The build embeds all of them into the program
/// (EmbedGlsl.cmake writes a generated source file), so the game needs no loose files at runtime. Game independent.
///
/// A file starts with the licence header of RttR and an empty line; both are not part of its text.
///
/// A line `#include "<path>"` (alone on its line, path below graphicsMod/, e.g. "core/glsl/noise.glsl") stands for the
/// text of that file: it takes the place of the line, without its last line break. Included files may include others;
/// a library file guards itself (#ifndef), so a shader may include it more than once. External benchmarks
/// resolve the includes the same way, so they compile the same text as the game.
namespace graphicsMod::glsl {

/// One GLSL file, named by its path below graphicsMod/ (e.g. "terrain/TerrainSurface.frag.glsl"). Converts to its
/// text, so it stands in for the string constant the shader used to be.
class Source
{
public:
    constexpr explicit Source(const char* path) noexcept : path_(path) {}
    const char* path() const { return path_; }
    /// Text of the file with its includes resolved (once per file, then kept). Throws std::runtime_error if the build
    /// did not embed a file of that path or of a file it includes, or if files include each other in a cycle.
    const char* text() const;
    operator const char*() const { return text(); }

private:
    const char* path_;
};

/// Development (switch glsl_reload): the texts come from the .glsl files in getFolder() instead of the embedded ones,
/// so a changed shader shows after glContext::rebuild without a new build. A file missing there keeps its embedded
/// text. Off by default: then no file is read at runtime. Switching forgets the texts read so far (as reload).
void setFromFiles(bool on);
bool isFromFiles();
/// Folder of the files: the environment variable RTTR_GLSL_DIR, else graphicsMod/ of the source of the build
std::string getFolder();
/// True if getFolder() is a folder
bool hasFolder();
/// Forgets the texts read so far, so they are read again from the files (if isFromFiles). Shaders use the new texts
/// once they are built anew (glContext::rebuild). Returns the number of embedded files found in the folder.
std::size_t reload();
/// Changes with every reload and setFromFiles: texts joined from these files are stale then (Joined)
unsigned getGeneration();
/// While the texts come from the files: a file in getFolder() changed since they were read (its text: the time of the
/// last change has only seconds)
bool haveFilesChanged();
/// Checks the text of a shader (its path below graphicsMod/): throws std::runtime_error if it is not usable
using Check = std::function<void(const std::string& path, const std::string& text)>;
/// Reads the files again like reload, unless a shader read since the last reload whose text changes fails check with
/// its new text and passes it with the text of now (a shader that fails either way, e.g. one that is joined with
/// others, is not judged). Then the texts of now stay until a file changes again, and the error is returned; empty
/// if the files were read again.
std::string reloadChecked(const Check& check);

/// Value of a constant of the GLSL files set by the program (e.g. from the settings): a line `#define <name> <value>`
/// of a file gets this value instead of the one written there; an empty value keeps that of the file. Texts joined
/// from the files are stale then (getGeneration changes); shaders take the new value once they are built anew
/// (glContext::rebuildShaders).
void setDefine(const std::string& name, const std::string& value);

/// Text joined from GLSL files (e.g. a snippet inserted after the version line), built on first use and again after a
/// reload of the files. Stands in for a static std::string of the text.
class Joined
{
public:
    explicit Joined(std::function<std::string()> build) : build_(std::move(build)) {}
    const char* text();

private:
    std::function<std::string()> build_;
    std::string text_;
    unsigned generation_ = 0;
};

/// Number of embedded files
std::size_t getNumFiles();
/// Path of the embedded file i (sorted by path)
const char* getPath(std::size_t i);

namespace detail {
    struct EmbeddedFile
    {
        const char* path;
        const char* text;
    };
    /// Replaces the include lines of the text of path (from lookup) by the texts of the included files, resolved the
    /// same way (see Source). Throws std::runtime_error on a cycle; lookup throws for a missing file.
    std::string resolveIncludes(const std::string& path, const std::function<std::string(const std::string&)>& lookup);
    /// Written by the build (graphicsModGlsl.cpp, generated from the .glsl files)
    extern const EmbeddedFile EMBEDDED_FILES[];
    extern const std::size_t NUM_EMBEDDED_FILES;
} // namespace detail

} // namespace graphicsMod::glsl
