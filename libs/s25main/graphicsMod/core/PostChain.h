// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GlFramebuffer.h"
#include "GlHandle.h"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace graphicsMod {

/// Description of a post-processing chain: GLSL fragment shaders run one after the other on an image.
/// Read from a look package (<dir>/look.json, shaders next to it). Independent of the game: it only knows
/// the input image ("src"), an optional id mask of the same size ("maske") and the result ("out").
///
/// look.json (format "s2rtt-look", version 1):
///   name       name of the look
///   teiler     divisor of the reduced resolution "low" (default 4): low = round(in / teiler)
///   textures   intermediate textures: name -> {size: in|low, format: rgba8|rgba16f, linear: bool}
///   passes     list of {shader: file, inputs: [texture], outputs: [texture], uniforms: {name: [1-4 floats]}}
///              A pass renders into all its outputs at their (common) size. The last pass writes "out".
///   varianten  optional: variant name -> {shader file -> {uniform: [floats]}}, overrides the uniforms of the
///              passes while this variant is selected (e.g. per landscape of a game)
/// Texture "src" (the image, linear filtering) and "maske" (the mask, nearest) are provided by the caller.
/// Uniforms set for every pass: t0..tN (samplers of the inputs in this order), invSize (1 / size of the render
/// target in pixels) and invSrcSize (1 / size of "src"). Texture row 0 is the bottom row of the image (OpenGL).
struct PostChainDesc
{
    struct Texture
    {
        bool lowRes = false;
        bool halfFloat = false;
        bool linear = false;
    };
    struct Pass
    {
        std::string shaderFile;
        std::string source;
        std::vector<std::string> inputs;
        std::vector<std::string> outputs;
        std::map<std::string, std::vector<float>> uniforms;
    };

    std::string name;
    unsigned divisor = 4;
    std::map<std::string, Texture> textures;
    std::vector<Pass> passes;
    /// Variant name -> shader file -> uniform values replacing those of the pass
    std::map<std::string, std::map<std::string, std::map<std::string, std::vector<float>>>> variants;

    /// True if a pass reads the mask ("maske")
    bool needsMask() const;
    /// Highest GLSL version (#version line) of the shaders, 110 without such a line
    unsigned glslVersion() const;
    /// True if intermediate textures need floating point formats
    bool needsHalfFloat() const;

    /// Parse look.json (text). Shader sources are read with readFile(name). Throws std::runtime_error.
    static PostChainDesc parse(const std::string& json, const std::function<std::string(const std::string&)>& readFile);
    /// Load <dir>/look.json and its shaders. Throws std::runtime_error.
    static PostChainDesc load(const std::string& dir);
};

/// Version number of an OpenGL version string ("4.6 (Compatibility Profile) Mesa", "4.60"): major * factor + minor,
/// minor cut to fit (factor 10: 46, factor 100: 460). 0 if unreadable. Independent of the locale.
unsigned parseGlVersion(const char* text, unsigned factor);

/// Runs a PostChainDesc with OpenGL (2.0 plus framebuffer objects, rgba16f needs 3.0 or ARB_texture_float).
/// The image is drawn as usual into the current framebuffer. finish() copies it into the texture "src" (a copy on
/// the GPU, so drawing is exactly as without the chain), runs all passes and writes the result back.
/// Needs a current GL context for all calls; destroyed without it, it only forgets its GL objects (gl::Handle).
class PostChain
{
public:
    /// Compile all shaders. Throws std::runtime_error if the context lacks something or a shader fails.
    PostChain(PostChainDesc desc, const GlProcLoader& loader);
    ~PostChain();
    PostChain(const PostChain&) = delete;
    PostChain& operator=(const PostChain&) = delete;

    const PostChainDesc& getDesc() const { return desc_; }

    /// Select the uniform values of a variant (unknown or empty name: those of the passes)
    void setVariant(const std::string& name);

    const std::string& getVariant() const { return variant_; }

    /// Start a frame: the image has the given size in the current framebuffer at the origin (textures are
    /// recreated if the size changed). The current framebuffer receives the result in finish().
    void begin(unsigned width, unsigned height);
    /// Keep a mask even if no pass reads it (for the source filter). A change recreates the textures in begin.
    void setMaskWanted(bool wanted);
    /// True if the chain has a mask (a pass reads it or setMaskWanted)
    bool hasMask() const { return desc_.needsMask() || maskWanted_; }
    /// Filter of the image before the passes (e.g. a light applied per pixel): called in finish with the current
    /// framebuffer bound, the viewport of the image and the textures of the image and the mask (0 without mask). It
    /// draws the filtered image into the framebuffer, which is then copied again as the image of the passes.
    /// Empty: no filter.
    using SourceFilter = std::function<void(unsigned imageTexture, unsigned maskTexture)>;
    void setSourceFilter(SourceFilter filter) { sourceFilter_ = std::move(filter); }
    /// Bind the framebuffer of the mask (same size as the image) and clear it. Call between begin and finish,
    /// followed by endMask when the mask is drawn.
    void bindMask();
    /// Bind the framebuffer of the mask again after it was drawn, keeping its content; followed by endMask
    void continueMask();
    void endMask();
    /// Texture of the mask (0 without mask): the G-buffer (graphicsMod::gbuffer) draws the mask pass into its own,
    /// larger framebuffer and copies the visible part into it, instead of bindMask
    unsigned getMaskTexture() const;
    /// Size of the image (and the mask) of the last begin
    std::array<unsigned, 2> getSize() const { return size_; }
    /// Copy the image from the current framebuffer, run all passes and write the result back (viewport of the
    /// image). Scissor test and rectangle of the caller apply to the result. GL state changed by the passes is
    /// restored except for the texture bindings (unit 0 has texture 0 bound).
    void finish();

    /// GPU time of all passes of an earlier frame in milliseconds (timer query), negative if not available
    double getLastGpuMs() const { return lastGpuMs_; }
    /// Video memory of the textures in bytes (without the shaders)
    size_t getTextureBytes() const;

private:
    struct Gl;
    struct Target
    {
        gl::Texture texture;
        bool lowRes = false;
        bool halfFloat = false;
    };
    struct Program
    {
        gl::Program program;
        int invSize = -1;
        int invSrcSize = -1;
        std::vector<std::pair<int, std::vector<float>>> uniforms;
        bool lowRes = false;
    };
    void createTextures(unsigned width, unsigned height);
    void updateUniforms();
    void destroyTextures();

    PostChainDesc desc_;
    std::unique_ptr<Gl> gl_;
    std::vector<Program> programs_;
    std::map<std::string, Target> textures_;
    std::array<unsigned, 2> size_ = {0, 0};
    std::array<unsigned, 2> lowSize_ = {0, 0};
    gl::Framebuffer maskFramebuffer_;
    /// Framebuffer of each pass (none for the result)
    std::vector<gl::Framebuffer> passFramebuffers_;
    int prevFramebuffer_ = 0;
    /// gpuTimer slots of the frames whose GPU time is not read yet (oldest first)
    std::vector<unsigned> gpuSlots_;
    unsigned frame_ = 0;
    double lastGpuMs_ = -1;
    std::string variant_;
    bool maskWanted_ = false;
    /// The textures were created with a mask
    bool maskCreated_ = false;
    SourceFilter sourceFilter_;
};

} // namespace graphicsMod
