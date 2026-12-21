// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GlslWatch.h"
#include "graphicsMod/SwitchNotice.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <boost/algorithm/string/predicate.hpp>

namespace graphicsMod::glslWatch {

void poll()
{
    if(!glsl::isFromFiles())
        return;
    static std::chrono::steady_clock::time_point nextCheck;
    const auto now = std::chrono::steady_clock::now();
    if(now < nextCheck)
        return;
    nextCheck = now + CHECK_INTERVAL;
    if(!glsl::haveFilesChanged())
        return;
    const std::string error = glsl::reloadChecked(checkCompiles);
    if(!error.empty())
    {
        LOG.write("GLSL files not taken, the shaders of before stay: %1%\n") % error;
        // (the first line of the log of the driver names the file and the line)
        switchNotice::show(helpers::format(_("GLSL files not taken: %1%"), error.substr(0, error.find('\n'))));
        return;
    }
    glContext::rebuildShaders();
    LOG.write("GLSL files read again from %1%\n") % glsl::getFolder();
    switchNotice::show(_("Shaders read again from the GLSL files"));
}

void checkCompiles(const std::string& path, const std::string& text)
{
    GLenum type = 0;
    if(boost::algorithm::ends_with(path, ".frag.glsl"))
        type = GL_FRAGMENT_SHADER;
    else if(boost::algorithm::ends_with(path, ".vert.glsl"))
        type = GL_VERTEX_SHADER;
    if(type == 0 || !glCreateShader)
        return;
    glProgram::compile(type, text.c_str(), "graphicsMod/" + path);
}

} // namespace graphicsMod::glslWatch
