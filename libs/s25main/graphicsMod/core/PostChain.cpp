// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PostChain.h"
#include "FrameProfile.h"
#include "GlProgram.h"
#include "GpuTimer.h"
#include <glad/glad.h>
#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <locale>
#include <optional>
#include <set>
#include <sstream>

namespace graphicsMod {

namespace {
    // Not in the OpenGL 2.0 headers
    using glFramebuffer::COLOR_ATTACHMENT0;
    using glFramebuffer::FRAMEBUFFER;
    using glFramebuffer::FRAMEBUFFER_BINDING;
    constexpr GLenum RGBA16F = 0x881A;
    constexpr GLenum SHADING_LANGUAGE_VERSION = 0x8B8C;
    constexpr unsigned MAX_OUTPUTS = 8;

    constexpr const char* SRC = "src";
    constexpr const char* MASK = "maske";
    constexpr const char* OUT_TARGET = "out";

    /// Version of the #version line of a shader (110 without one)
    unsigned versionOf(const std::string& source)
    {
        std::istringstream in(source);
        std::string word;
        std::string line;
        while(std::getline(in, line))
        {
            std::istringstream lineIn(line);
            lineIn.imbue(std::locale::classic());
            if(lineIn >> word && word == "#version")
            {
                unsigned version = 0;
                lineIn >> version;
                return version;
            }
        }
        return 110;
    }

    /// Vertex shader for a full screen quad given as gl_Vertex in clip coordinates, matching the fragment shader
    std::string vertexShaderFor(unsigned version)
    {
        if(version >= 150)
            return "#version " + std::to_string(version) + " compatibility\nvoid main() { gl_Position = gl_Vertex; }\n";
        return "#version " + std::to_string(version) + "\nvoid main() { gl_Position = gl_Vertex; }\n";
    }

    /// Version number "4.60" -> 460, "3.0 Mesa" -> 300
    bool hasExtension(const char* name)
    {
        const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if(!ext)
            return false;
        const std::string all = std::string(" ") + ext + " ";
        return all.find(std::string(" ") + name + " ") != std::string::npos;
    }

    /// Numbers in look.json are written with '.', independent of the locale of the game (e.g. de_DE: ',' decimal)
    float toFloat(const boost::property_tree::ptree& node)
    {
        using Translator =
          boost::property_tree::stream_translator<char, std::char_traits<char>, std::allocator<char>, float>;
        return node.get_value<float>(Translator(std::locale::classic()));
    }

    std::map<std::string, std::vector<float>> readUniforms(const boost::property_tree::ptree& node)
    {
        std::map<std::string, std::vector<float>> uniforms;
        for(const auto& uni : node)
        {
            std::vector<float> values;
            if(uni.second.empty())
                values.push_back(toFloat(uni.second));
            for(const auto& v : uni.second)
                values.push_back(toFloat(v.second));
            if(values.empty() || values.size() > 4)
                throw std::runtime_error("look.json: uniform " + uni.first + " needs 1 to 4 values");
            uniforms[uni.first] = values;
        }
        return uniforms;
    }

    gl::Shader compile(GLenum type, const std::string& source, const std::string& name)
    {
        return glProgram::compile(type, source.c_str(), "shader " + name);
    }

    void drawQuad()
    {
        glBegin(GL_QUADS);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(1.f, 1.f);
        glVertex2f(-1.f, 1.f);
        glEnd();
    }
} // namespace

bool PostChainDesc::needsMask() const
{
    return std::any_of(passes.begin(), passes.end(), [](const Pass& pass) {
        return std::find(pass.inputs.begin(), pass.inputs.end(), MASK) != pass.inputs.end();
    });
}

unsigned PostChainDesc::glslVersion() const
{
    unsigned version = 110;
    for(const Pass& pass : passes)
        version = std::max(version, versionOf(pass.source));
    return version;
}

bool PostChainDesc::needsHalfFloat() const
{
    return std::any_of(textures.begin(), textures.end(), [](const auto& it) { return it.second.halfFloat; });
}

unsigned parseGlVersion(const char* text, unsigned factor)
{
    // Parsed by hand: a stream would use the global locale of the game, and e.g. de_DE reads "4.60" as the number
    // 460 with a thousands separator, which made every driver look like GLSL 0
    if(!text)
        return 0;
    const auto digits = [&text](unsigned& value) {
        const char* start = text;
        value = 0;
        while(std::isdigit(static_cast<unsigned char>(*text)))
            value = value * 10 + static_cast<unsigned>(*text++ - '0');
        return text != start;
    };
    unsigned major = 0, minor = 0;
    while(*text == ' ')
        ++text;
    if(!digits(major) || *text++ != '.' || !digits(minor))
        return 0;
    while(minor >= factor)
        minor /= 10;
    return major * factor + minor;
}

PostChainDesc PostChainDesc::parse(const std::string& json,
                                   const std::function<std::string(const std::string&)>& readFile)
{
    namespace pt = boost::property_tree;
    pt::ptree tree;
    try
    {
        std::istringstream in(json);
        pt::read_json(in, tree);
    } catch(const pt::json_parser_error& e)
    {
        throw std::runtime_error(std::string("look.json: ") + e.what());
    }
    if(tree.get<std::string>("format", "") != "s2rtt-look" || tree.get<unsigned>("version", 0) != 1)
        throw std::runtime_error("look.json: expected format s2rtt-look, version 1");

    PostChainDesc desc;
    desc.name = tree.get<std::string>("name", "");
    desc.divisor = tree.get<unsigned>("teiler", 4);
    if(desc.divisor < 1 || desc.divisor > 64)
        throw std::runtime_error("look.json: 'teiler' must be in [1, 64]");

    if(const auto textures = tree.get_child_optional("textures"))
    {
        for(const auto& it : *textures)
        {
            if(it.first == SRC || it.first == MASK || it.first == OUT_TARGET)
                throw std::runtime_error("look.json: texture name " + it.first + " is reserved");
            Texture tex;
            const std::string size = it.second.get<std::string>("size", "in");
            const std::string format = it.second.get<std::string>("format", "rgba8");
            if(size != "in" && size != "low")
                throw std::runtime_error("look.json: size of " + it.first + " must be in or low");
            if(format != "rgba8" && format != "rgba16f")
                throw std::runtime_error("look.json: format of " + it.first + " must be rgba8 or rgba16f");
            tex.lowRes = size == "low";
            tex.halfFloat = format == "rgba16f";
            tex.linear = it.second.get<bool>("linear", false);
            desc.textures[it.first] = tex;
        }
    }

    const auto passes = tree.get_child_optional("passes");
    if(!passes || passes->empty())
        throw std::runtime_error("look.json: no passes");
    const pt::ptree empty;
    std::set<std::string> written = {SRC, MASK};
    for(const auto& it : *passes)
    {
        Pass pass;
        pass.shaderFile = it.second.get<std::string>("shader", "");
        if(pass.shaderFile.empty())
            throw std::runtime_error("look.json: pass without shader");
        for(const auto& in : it.second.get_child("inputs", empty))
            pass.inputs.push_back(in.second.get_value<std::string>());
        for(const auto& out : it.second.get_child("outputs", empty))
            pass.outputs.push_back(out.second.get_value<std::string>());
        pass.uniforms = readUniforms(it.second.get_child("uniforms", empty));
        if(pass.outputs.empty() || pass.outputs.size() > MAX_OUTPUTS)
            throw std::runtime_error("look.json: " + pass.shaderFile + " needs 1 to 8 outputs");
        for(const std::string& in : pass.inputs)
        {
            if(!written.count(in))
                throw std::runtime_error("look.json: " + pass.shaderFile + " reads " + in + " before it is written");
        }
        for(const std::string& out : pass.outputs)
        {
            if(out != OUT_TARGET && !desc.textures.count(out))
                throw std::runtime_error("look.json: " + pass.shaderFile + " writes unknown texture " + out);
            if(out != OUT_TARGET && desc.textures[out].lowRes != desc.textures[pass.outputs.front()].lowRes)
                throw std::runtime_error("look.json: outputs of " + pass.shaderFile + " differ in size");
            if(written.count(out))
                throw std::runtime_error("look.json: " + out + " is written twice");
            written.insert(out);
        }
        pass.source = readFile(pass.shaderFile);
        desc.passes.push_back(std::move(pass));
    }
    for(const auto& variant : tree.get_child("varianten", empty))
    {
        for(const auto& shader : variant.second)
        {
            const bool known = std::any_of(desc.passes.begin(), desc.passes.end(),
                                           [&](const Pass& p) { return p.shaderFile == shader.first; });
            if(!known)
                throw std::runtime_error("look.json: variant " + variant.first + " names unknown shader "
                                         + shader.first);
            desc.variants[variant.first][shader.first] = readUniforms(shader.second);
        }
    }
    const Pass& last = desc.passes.back();
    if(last.outputs != std::vector<std::string>{OUT_TARGET})
        throw std::runtime_error("look.json: the last pass must write exactly 'out'");
    for(size_t i = 0; i + 1 < desc.passes.size(); i++)
    {
        const auto& outs = desc.passes[i].outputs;
        if(std::find(outs.begin(), outs.end(), OUT_TARGET) != outs.end())
            throw std::runtime_error("look.json: only the last pass may write 'out'");
    }
    return desc;
}

PostChainDesc PostChainDesc::load(const std::string& dir)
{
    namespace bfs = boost::filesystem;
    const auto readFile = [&dir](const std::string& name) {
        if(name.find("..") != std::string::npos)
            throw std::runtime_error("look.json: invalid file name " + name);
        bfs::ifstream in(bfs::path(dir) / name);
        if(!in)
            throw std::runtime_error("cannot read " + (bfs::path(dir) / name).string());
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    return parse(readFile("look.json"), readFile);
}

struct PostChain::Gl : glFramebuffer::Functions
{
    bool timerQuery = false;
};

PostChain::PostChain(PostChainDesc desc, const GlProcLoader& loader)
    : desc_(std::move(desc)), gl_(std::make_unique<Gl>())
{
    Gl& gl = *gl_;
    if(!gl.load(loader))
        throw std::runtime_error("OpenGL framebuffer objects are not available");
    if(!glCreateShader || !glUseProgram)
        throw std::runtime_error("OpenGL shaders (2.0) are not available");
    const auto* glVersionText = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const auto* glslVersionText = reinterpret_cast<const char*>(glGetString(SHADING_LANGUAGE_VERSION));
    const unsigned glVersion = parseGlVersion(glVersionText, 10);
    const unsigned glslVersion = parseGlVersion(glslVersionText, 100);
    if(glslVersion < desc_.glslVersion())
        throw std::runtime_error("the shaders need GLSL " + std::to_string(desc_.glslVersion()) + ", the driver has "
                                 + std::to_string(glslVersion) + " (GL_SHADING_LANGUAGE_VERSION '"
                                 + (glslVersionText ? glslVersionText : "") + "', GL_VERSION '"
                                 + (glVersionText ? glVersionText : "") + "')");
    if(desc_.needsHalfFloat() && glVersion < 30 && !hasExtension("GL_ARB_texture_float"))
        throw std::runtime_error("floating point textures (OpenGL 3.0) are not available");
    gl.timerQuery = glVersion >= 33 || hasExtension("GL_ARB_timer_query") || hasExtension("GL_EXT_timer_query");

    // (all programs first: a shader that fails leaves no program bound)
    for(const PostChainDesc::Pass& pass : desc_.passes)
    {
        const unsigned version = versionOf(pass.source);
        gl::Shader vs = compile(GL_VERTEX_SHADER, vertexShaderFor(version), pass.shaderFile + " (vertex)");
        gl::Shader fs = compile(GL_FRAGMENT_SHADER, pass.source, pass.shaderFile);
        Program prog;
        prog.program = glProgram::link(std::move(vs), std::move(fs), "shader " + pass.shaderFile);
        const std::string& firstOut = pass.outputs.front();
        prog.lowRes = firstOut != OUT_TARGET && desc_.textures.at(firstOut).lowRes;
        programs_.push_back(std::move(prog));
    }
    for(size_t i = 0; i < desc_.passes.size(); i++)
    {
        Program& p = programs_[i];
        glUseProgram(p.program.get());
        for(unsigned k = 0; k < desc_.passes[i].inputs.size(); k++)
        {
            const GLint loc = glGetUniformLocation(p.program.get(), ("t" + std::to_string(k)).c_str());
            if(loc >= 0)
                glUniform1i(loc, static_cast<GLint>(k));
        }
        p.invSize = glGetUniformLocation(p.program.get(), "invSize");
        p.invSrcSize = glGetUniformLocation(p.program.get(), "invSrcSize");
    }
    glUseProgram(0);
    updateUniforms();
}

void PostChain::setVariant(const std::string& name)
{
    if(name == variant_)
        return;
    variant_ = name;
    updateUniforms();
}

void PostChain::updateUniforms()
{
    const auto variant = desc_.variants.find(variant_);
    for(size_t i = 0; i < desc_.passes.size(); i++)
    {
        const PostChainDesc::Pass& pass = desc_.passes[i];
        auto values = pass.uniforms;
        if(variant != desc_.variants.end())
        {
            const auto overrides = variant->second.find(pass.shaderFile);
            if(overrides != variant->second.end())
            {
                for(const auto& it : overrides->second)
                    values[it.first] = it.second;
            }
        }
        Program& p = programs_[i];
        p.uniforms.clear();
        for(const auto& it : values)
            p.uniforms.emplace_back(glGetUniformLocation(p.program.get(), it.first.c_str()), it.second);
    }
}

PostChain::~PostChain()
{
    for(const unsigned slot : gpuSlots_)
        gpuTimer::release(slot);
}

void PostChain::destroyTextures()
{
    textures_.clear();
    passFramebuffers_.clear();
    maskFramebuffer_.reset();
    size_ = lowSize_ = {0, 0};
}

void PostChain::createTextures(unsigned width, unsigned height)
{
    Gl& gl = *gl_;
    destroyTextures();
    size_ = {width, height};
    lowSize_ = {std::max(1u, static_cast<unsigned>(std::lround(width / static_cast<double>(desc_.divisor)))),
                std::max(1u, static_cast<unsigned>(std::lround(height / static_cast<double>(desc_.divisor))))};

    const auto create = [&](const std::string& name, bool lowRes, bool halfFloat, bool linear) {
        Target t;
        t.lowRes = lowRes;
        t.halfFloat = halfFloat;
        t.texture.create();
        glBindTexture(GL_TEXTURE_2D, t.texture.get());
        const auto& sz = lowRes ? lowSize_ : size_;
        glTexImage2D(GL_TEXTURE_2D, 0, halfFloat ? RGBA16F : GL_RGBA8, sz[0], sz[1], 0, GL_RGBA,
                     halfFloat ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
        const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        textures_[name] = std::move(t);
    };
    create(SRC, false, false, true);
    maskCreated_ = hasMask();
    if(maskCreated_)
        create(MASK, false, false, false);
    for(const auto& it : desc_.textures)
        create(it.first, it.second.lowRes, it.second.halfFloat, it.second.linear);
    glBindTexture(GL_TEXTURE_2D, 0);

    const auto framebufferFor = [&](const std::vector<std::string>& outputs) {
        gl::Framebuffer fb;
        fb.create(gl);
        gl.bindFramebuffer(FRAMEBUFFER, fb.get());
        std::vector<GLenum> buffers;
        for(unsigned i = 0; i < outputs.size(); i++)
        {
            gl.framebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D,
                                    textures_.at(outputs[i]).texture.get(), 0);
            buffers.push_back(COLOR_ATTACHMENT0 + i);
        }
        glDrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
        const bool complete = gl.isComplete("post chain");
        gl.bindFramebuffer(FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer_));
        if(!complete)
        {
            destroyTextures();
            throw std::runtime_error("framebuffer object is incomplete");
        }
        return fb;
    };
    if(maskCreated_)
        maskFramebuffer_ = framebufferFor({MASK});
    for(const PostChainDesc::Pass& pass : desc_.passes)
        passFramebuffers_.push_back(pass.outputs.front() == OUT_TARGET ? gl::Framebuffer() :
                                                                         framebufferFor(pass.outputs));
}

size_t PostChain::getTextureBytes() const
{
    size_t bytes = 0;
    for(const auto& it : textures_)
    {
        const auto& sz = it.second.lowRes ? lowSize_ : size_;
        bytes += static_cast<size_t>(sz[0]) * sz[1] * (it.second.halfFloat ? 8 : 4);
    }
    return bytes;
}

void PostChain::setMaskWanted(bool wanted)
{
    maskWanted_ = wanted;
}

void PostChain::begin(unsigned width, unsigned height)
{
    glGetIntegerv(FRAMEBUFFER_BINDING, &prevFramebuffer_);
    if(size_ != std::array<unsigned, 2>{width, height} || maskCreated_ != hasMask())
        createTextures(width, height);
}

void PostChain::bindMask()
{
    if(!maskFramebuffer_.isValid())
        throw std::logic_error("the look has no mask");
    gl_->bindFramebuffer(FRAMEBUFFER, maskFramebuffer_.get());
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if(scissor)
        glEnable(GL_SCISSOR_TEST);
}

void PostChain::endMask()
{
    gl_->bindFramebuffer(FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer_));
}

unsigned PostChain::getMaskTexture() const
{
    const auto it = textures_.find(MASK);
    return it == textures_.end() ? 0u : it->second.texture.get();
}

void PostChain::finish()
{
    Gl& gl = *gl_;
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    // Fixed function tests would drop fragments: the alpha channel of intermediate textures is data (may be <= 0)
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    const GLboolean dither = glIsEnabled(GL_DITHER);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DITHER);

    // GPU time of the chain: the results of the frames before that the GPU has written already. Never waits, neither
    // for the GPU (hitches while scrolling) nor for the driver thread (gpuTimer::isBuffered; without it no time).
    while(!gpuSlots_.empty())
    {
        double ms = 0.;
        if(!gpuTimer::poll(gpuSlots_.front(), ms))
            break;
        lastGpuMs_ = ms;
        gpuTimer::release(gpuSlots_.front());
        gpuSlots_.erase(gpuSlots_.begin());
    }
    constexpr std::size_t MAX_GPU_SLOTS = 8;
    const unsigned query =
      gl.timerQuery && !frameProfile::isGpuTiming() && gpuTimer::isBuffered() && gpuSlots_.size() < MAX_GPU_SLOTS ?
        gpuTimer::begin() :
        gpuTimer::NONE;

    // The image: copy of the current framebuffer
    gl.bindFramebuffer(FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer_));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures_.at(SRC).texture.get());
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, size_[0], size_[1]);
    if(sourceFilter_)
    {
        // The filtered image goes into the framebuffer and from there into the image again
        glViewport(0, 0, size_[0], size_[1]);
        const auto mask = textures_.find(MASK);
        sourceFilter_(textures_.at(SRC).texture.get(), mask != textures_.end() ? mask->second.texture.get() : 0u);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, textures_.at(SRC).texture.get());
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, size_[0], size_[1]);
    }

    for(size_t i = 0; i < desc_.passes.size(); i++)
    {
        std::optional<frameProfile::Scope> profilePass;
        if(i < 8)
            profilePass.emplace(static_cast<frameProfile::Section>(frameProfile::Pass0 + i));
        const PostChainDesc::Pass& pass = desc_.passes[i];
        const Program& prog = programs_[i];
        const bool last = i + 1 == desc_.passes.size();
        const auto& sz = prog.lowRes ? lowSize_ : size_;
        if(last)
        {
            gl.bindFramebuffer(FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer_));
            if(scissor)
                glEnable(GL_SCISSOR_TEST);
        } else
        {
            gl.bindFramebuffer(FRAMEBUFFER, passFramebuffers_[i].get());
            glDisable(GL_SCISSOR_TEST);
        }
        glViewport(0, 0, sz[0], sz[1]);
        glUseProgram(prog.program.get());
        for(unsigned k = 0; k < pass.inputs.size(); k++)
        {
            glActiveTexture(GL_TEXTURE0 + k);
            glBindTexture(GL_TEXTURE_2D, textures_.at(pass.inputs[k]).texture.get());
        }
        if(prog.invSize >= 0)
            glUniform2f(prog.invSize, 1.f / sz[0], 1.f / sz[1]);
        if(prog.invSrcSize >= 0)
            glUniform2f(prog.invSrcSize, 1.f / size_[0], 1.f / size_[1]);
        for(const auto& uni : prog.uniforms)
        {
            const auto& v = uni.second;
            switch(v.size())
            {
                case 1: glUniform1f(uni.first, v[0]); break;
                case 2: glUniform2f(uni.first, v[0], v[1]); break;
                case 3: glUniform3f(uni.first, v[0], v[1], v[2]); break;
                default: glUniform4f(uni.first, v[0], v[1], v[2], v[3]); break;
            }
        }
        drawQuad();
        for(unsigned k = pass.inputs.size(); k-- > 0;)
        {
            glActiveTexture(GL_TEXTURE0 + k);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }
    if(query != gpuTimer::NONE)
    {
        gpuTimer::end(query);
        gpuSlots_.push_back(query);
    }
    frame_++;

    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if(blend)
        glEnable(GL_BLEND);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    if(dither)
        glEnable(GL_DITHER);
    if(scissor)
        glEnable(GL_SCISSOR_TEST);
    else
        glDisable(GL_SCISSOR_TEST);
}

} // namespace graphicsMod
