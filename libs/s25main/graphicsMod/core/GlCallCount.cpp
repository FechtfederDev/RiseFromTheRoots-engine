// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlCallCount.h"
#include <glad/glad.h>
#include <chrono>

namespace graphicsMod::glCallCount {

namespace {

    Counts* target = nullptr;
    bool timing = false;

    double nowMs()
    {
        using clock = std::chrono::steady_clock;
        return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
    }

    void add(Category category, double value)
    {
        if(target)
            (*target)[category] += value;
    }

    /// One counted call: counts on construction, adds the time inside the call on destruction
    class Call
    {
        Counts* counts_;
        double start_ = 0.;

    public:
        explicit Call(Category category) : counts_(target)
        {
            if(!counts_)
                return;
            (*counts_)[category] += 1.;
            (*counts_)[Calls] += 1.;
            if(timing)
                start_ = nowMs();
        }
        ~Call()
        {
            if(counts_ && timing)
                (*counts_)[TimeMs] += nowMs() - start_;
        }
        Call(const Call&) = delete;
        Call& operator=(const Call&) = delete;
    };

    double texKiB(GLsizei w, GLsizei h, const void* pixels)
    {
        return pixels ? static_cast<double>(w) * h * 4. / 1024. : 0.;
    }

// A wrapper per counted function: the pointer of the driver is kept in real_<name>
#define COUNT_WRAP(name, category, params, args, extra) \
    decltype(glad_gl##name) real_##name = nullptr;      \
    void APIENTRY wrap_##name params                    \
    {                                                   \
        Call call(category);                            \
        extra;                                          \
        real_##name args;                               \
    }
#define COUNT_WRAP_RET(ret, name, category, params, args) \
    decltype(glad_gl##name) real_##name = nullptr;        \
    ret APIENTRY wrap_##name params                       \
    {                                                     \
        Call call(category);                              \
        return real_##name args;                          \
    }

    COUNT_WRAP(DrawArrays, Draw, (GLenum m, GLint f, GLsizei n), (m, f, n), add(Vertices, n))
    COUNT_WRAP(DrawElements, Draw, (GLenum m, GLsizei n, GLenum t, const void* i), (m, n, t, i), add(Vertices, n))
    COUNT_WRAP(MultiDrawArrays, Draw, (GLenum m, const GLint* f, const GLsizei* n, GLsizei c), (m, f, n, c),
               for(GLsizei k = 0; k < c; k++) add(Vertices, n[k]))
    COUNT_WRAP(Begin, Draw, (GLenum m), (m), add(Immediate, 0.))
    COUNT_WRAP(End, Immediate, (), (), add(Immediate, 0.))
    COUNT_WRAP(Vertex2i, Immediate, (GLint x, GLint y), (x, y), add(Vertices, 1.))
    COUNT_WRAP(Vertex2f, Immediate, (GLfloat x, GLfloat y), (x, y), add(Vertices, 1.))
    COUNT_WRAP(TexCoord2f, Immediate, (GLfloat s, GLfloat t), (s, t), add(Immediate, 0.))
    COUNT_WRAP(MultiTexCoord4f, Immediate, (GLenum u, GLfloat s, GLfloat t, GLfloat r, GLfloat q), (u, s, t, r, q),
               add(Immediate, 0.))
    COUNT_WRAP(BindTexture, Texture, (GLenum t, GLuint id), (t, id), add(Texture, 0.))
    COUNT_WRAP(ActiveTexture, Texture, (GLenum u), (u), add(Texture, 0.))
    COUNT_WRAP(UseProgram, Program, (GLuint p), (p), add(Program, 0.))
    COUNT_WRAP(Uniform1f, Uniform, (GLint l, GLfloat a), (l, a), add(Uniform, 0.))
    COUNT_WRAP(Uniform1i, Uniform, (GLint l, GLint a), (l, a), add(Uniform, 0.))
    COUNT_WRAP(Uniform2f, Uniform, (GLint l, GLfloat a, GLfloat b), (l, a, b), add(Uniform, 0.))
    COUNT_WRAP(Uniform3f, Uniform, (GLint l, GLfloat a, GLfloat b, GLfloat c), (l, a, b, c), add(Uniform, 0.))
    COUNT_WRAP(Uniform4f, Uniform, (GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d), (l, a, b, c, d),
               add(Uniform, 0.))
    COUNT_WRAP(Uniform1fv, Uniform, (GLint l, GLsizei n, const GLfloat* v), (l, n, v), add(Uniform, 0.))
    COUNT_WRAP(Uniform2fv, Uniform, (GLint l, GLsizei n, const GLfloat* v), (l, n, v), add(Uniform, 0.))
    COUNT_WRAP(Uniform3fv, Uniform, (GLint l, GLsizei n, const GLfloat* v), (l, n, v), add(Uniform, 0.))
    COUNT_WRAP(Uniform4fv, Uniform, (GLint l, GLsizei n, const GLfloat* v), (l, n, v), add(Uniform, 0.))
    COUNT_WRAP_RET(GLint, GetUniformLocation, UniformLocation, (GLuint p, const GLchar* n), (p, n))
    COUNT_WRAP(GetIntegerv, Query, (GLenum e, GLint* v), (e, v), add(Query, 0.))
    COUNT_WRAP(GetFloatv, Query, (GLenum e, GLfloat* v), (e, v), add(Query, 0.))
    COUNT_WRAP_RET(GLboolean, IsEnabled, Query, (GLenum e), (e))
    COUNT_WRAP(GetTexLevelParameteriv, Query, (GLenum t, GLint l, GLenum e, GLint* v), (t, l, e, v), add(Query, 0.))
    COUNT_WRAP(GetPointerv, Query, (GLenum e, void** v), (e, v), add(Query, 0.))
    COUNT_WRAP(GetTexEnvfv, Query, (GLenum t, GLenum e, GLfloat* v), (t, e, v), add(Query, 0.))
    COUNT_WRAP(ReadPixels, Query, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void* p),
               (x, y, w, h, f, t, p), add(Query, 0.))
    COUNT_WRAP(GetTexImage, Query, (GLenum t, GLint l, GLenum f, GLenum ty, void* p), (t, l, f, ty, p), add(Query, 0.))
    COUNT_WRAP(Finish, Query, (), (), add(Query, 0.))
    COUNT_WRAP(Enable, State, (GLenum e), (e), add(State, 0.))
    COUNT_WRAP(Disable, State, (GLenum e), (e), add(State, 0.))
    COUNT_WRAP(BlendFunc, State, (GLenum s, GLenum d), (s, d), add(State, 0.))
    COUNT_WRAP(BlendFuncSeparate, State, (GLenum a, GLenum b, GLenum c, GLenum d), (a, b, c, d), add(State, 0.))
    COUNT_WRAP(BlendEquation, State, (GLenum m), (m), add(State, 0.))
    COUNT_WRAP(TexEnvi, State, (GLenum t, GLenum p, GLint v), (t, p, v), add(State, 0.))
    COUNT_WRAP(TexEnvf, State, (GLenum t, GLenum p, GLfloat v), (t, p, v), add(State, 0.))
    COUNT_WRAP(TexEnvfv, State, (GLenum t, GLenum p, const GLfloat* v), (t, p, v), add(State, 0.))
    COUNT_WRAP(TexParameteri, State, (GLenum t, GLenum p, GLint v), (t, p, v), add(State, 0.))
    COUNT_WRAP(ColorMask, State, (GLboolean r, GLboolean g, GLboolean b, GLboolean a), (r, g, b, a), add(State, 0.))
    COUNT_WRAP(AlphaFunc, State, (GLenum f, GLfloat r), (f, r), add(State, 0.))
    COUNT_WRAP(Scissor, State, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h), add(State, 0.))
    COUNT_WRAP(Viewport, State, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h), add(State, 0.))
    COUNT_WRAP(PushAttrib, State, (GLbitfield m), (m), add(State, 0.))
    COUNT_WRAP(PopAttrib, State, (), (), add(State, 0.))
    COUNT_WRAP(PushClientAttrib, State, (GLbitfield m), (m), add(State, 0.))
    COUNT_WRAP(PopClientAttrib, State, (), (), add(State, 0.))
    COUNT_WRAP(DrawBuffer, State, (GLenum b), (b), add(State, 0.))
    COUNT_WRAP(DrawBuffers, State, (GLsizei n, const GLenum* b), (n, b), add(State, 0.))
    COUNT_WRAP(DepthMask, State, (GLboolean f), (f), add(State, 0.))
    COUNT_WRAP(Color4ub, State, (GLubyte r, GLubyte g, GLubyte b, GLubyte a), (r, g, b, a), add(State, 0.))
    COUNT_WRAP(Color4f, State, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a), add(State, 0.))
    COUNT_WRAP(Color3f, State, (GLfloat r, GLfloat g, GLfloat b), (r, g, b), add(State, 0.))
    COUNT_WRAP(Color3ub, State, (GLubyte r, GLubyte g, GLubyte b), (r, g, b), add(State, 0.))
    COUNT_WRAP(MatrixMode, Matrix, (GLenum m), (m), add(Matrix, 0.))
    COUNT_WRAP(LoadMatrixf, Matrix, (const GLfloat* m), (m), add(Matrix, 0.))
    COUNT_WRAP(LoadIdentity, Matrix, (), (), add(Matrix, 0.))
    COUNT_WRAP(Translatef, Matrix, (GLfloat x, GLfloat y, GLfloat z), (x, y, z), add(Matrix, 0.))
    COUNT_WRAP(Scalef, Matrix, (GLfloat x, GLfloat y, GLfloat z), (x, y, z), add(Matrix, 0.))
    COUNT_WRAP(PushMatrix, Matrix, (), (), add(Matrix, 0.))
    COUNT_WRAP(PopMatrix, Matrix, (), (), add(Matrix, 0.))
    COUNT_WRAP(Ortho, Matrix, (GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f),
               (l, r, b, t, n, f), add(Matrix, 0.))
    COUNT_WRAP(VertexPointer, Arrays, (GLint s, GLenum t, GLsizei st, const void* p), (s, t, st, p), add(Arrays, 0.))
    COUNT_WRAP(TexCoordPointer, Arrays, (GLint s, GLenum t, GLsizei st, const void* p), (s, t, st, p), add(Arrays, 0.))
    COUNT_WRAP(ColorPointer, Arrays, (GLint s, GLenum t, GLsizei st, const void* p), (s, t, st, p), add(Arrays, 0.))
    COUNT_WRAP(EnableClientState, Arrays, (GLenum a), (a), add(Arrays, 0.))
    COUNT_WRAP(DisableClientState, Arrays, (GLenum a), (a), add(Arrays, 0.))
    COUNT_WRAP(ClientActiveTexture, Arrays, (GLenum u), (u), add(Arrays, 0.))
    COUNT_WRAP(BindBuffer, Arrays, (GLenum t, GLuint b), (t, b), add(Arrays, 0.))
    COUNT_WRAP(VertexAttribPointer, Arrays, (GLuint i, GLint s, GLenum t, GLboolean n, GLsizei st, const void* p),
               (i, s, t, n, st, p), add(Arrays, 0.))
    COUNT_WRAP(EnableVertexAttribArray, Arrays, (GLuint i), (i), add(Arrays, 0.))
    COUNT_WRAP(DisableVertexAttribArray, Arrays, (GLuint i), (i), add(Arrays, 0.))
    COUNT_WRAP(TexImage2D, Upload,
               (GLenum t, GLint l, GLint fi, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void* p),
               (t, l, fi, w, h, b, f, ty, p), add(UploadKiB, texKiB(w, h, p)))
    COUNT_WRAP(TexSubImage2D, Upload,
               (GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void* p),
               (t, l, x, y, w, h, f, ty, p), add(UploadKiB, texKiB(w, h, p)))
    COUNT_WRAP(CopyTexSubImage2D, Upload,
               (GLenum t, GLint l, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h),
               (t, l, xo, yo, x, y, w, h), add(Upload, 0.))
    // (storage without data, as before uploads in pieces, moves no bytes)
    COUNT_WRAP(BufferData, Upload, (GLenum t, GLsizeiptr n, const void* p, GLenum u), (t, n, p, u),
               add(UploadKiB, p ? static_cast<double>(n) / 1024. : 0.))
    COUNT_WRAP(BufferSubData, Upload, (GLenum t, GLintptr o, GLsizeiptr n, const void* p), (t, o, n, p),
               add(UploadKiB, static_cast<double>(n) / 1024.))
    COUNT_WRAP(Clear, Clear, (GLbitfield m), (m), add(Clear, 0.))

#undef COUNT_WRAP
#undef COUNT_WRAP_RET

} // namespace

void install(bool time)
{
    static bool installed = false;
    timing = time;
    if(installed)
        return;
    installed = true;
#define COUNT_HOOK(name)             \
    if(glad_gl##name)                \
    {                                \
        real_##name = glad_gl##name; \
        glad_gl##name = wrap_##name; \
    }
    COUNT_HOOK(DrawArrays)
    COUNT_HOOK(DrawElements)
    COUNT_HOOK(MultiDrawArrays)
    COUNT_HOOK(Begin)
    COUNT_HOOK(End)
    COUNT_HOOK(Vertex2i)
    COUNT_HOOK(Vertex2f)
    COUNT_HOOK(TexCoord2f)
    COUNT_HOOK(MultiTexCoord4f)
    COUNT_HOOK(BindTexture)
    COUNT_HOOK(ActiveTexture)
    COUNT_HOOK(UseProgram)
    COUNT_HOOK(Uniform1f)
    COUNT_HOOK(Uniform1i)
    COUNT_HOOK(Uniform2f)
    COUNT_HOOK(Uniform3f)
    COUNT_HOOK(Uniform4f)
    COUNT_HOOK(Uniform1fv)
    COUNT_HOOK(Uniform2fv)
    COUNT_HOOK(Uniform3fv)
    COUNT_HOOK(Uniform4fv)
    COUNT_HOOK(GetUniformLocation)
    COUNT_HOOK(GetIntegerv)
    COUNT_HOOK(GetFloatv)
    COUNT_HOOK(IsEnabled)
    COUNT_HOOK(GetTexLevelParameteriv)
    COUNT_HOOK(GetPointerv)
    COUNT_HOOK(GetTexEnvfv)
    COUNT_HOOK(ReadPixels)
    COUNT_HOOK(GetTexImage)
    COUNT_HOOK(Finish)
    COUNT_HOOK(Enable)
    COUNT_HOOK(Disable)
    COUNT_HOOK(BlendFunc)
    COUNT_HOOK(BlendFuncSeparate)
    COUNT_HOOK(BlendEquation)
    COUNT_HOOK(TexEnvi)
    COUNT_HOOK(TexEnvf)
    COUNT_HOOK(TexEnvfv)
    COUNT_HOOK(TexParameteri)
    COUNT_HOOK(ColorMask)
    COUNT_HOOK(AlphaFunc)
    COUNT_HOOK(Scissor)
    COUNT_HOOK(Viewport)
    COUNT_HOOK(PushAttrib)
    COUNT_HOOK(PopAttrib)
    COUNT_HOOK(PushClientAttrib)
    COUNT_HOOK(PopClientAttrib)
    COUNT_HOOK(DrawBuffer)
    COUNT_HOOK(DrawBuffers)
    COUNT_HOOK(DepthMask)
    COUNT_HOOK(Color4ub)
    COUNT_HOOK(Color4f)
    COUNT_HOOK(Color3f)
    COUNT_HOOK(Color3ub)
    COUNT_HOOK(MatrixMode)
    COUNT_HOOK(LoadMatrixf)
    COUNT_HOOK(LoadIdentity)
    COUNT_HOOK(Translatef)
    COUNT_HOOK(Scalef)
    COUNT_HOOK(PushMatrix)
    COUNT_HOOK(PopMatrix)
    COUNT_HOOK(Ortho)
    COUNT_HOOK(VertexPointer)
    COUNT_HOOK(TexCoordPointer)
    COUNT_HOOK(ColorPointer)
    COUNT_HOOK(EnableClientState)
    COUNT_HOOK(DisableClientState)
    COUNT_HOOK(ClientActiveTexture)
    COUNT_HOOK(BindBuffer)
    COUNT_HOOK(VertexAttribPointer)
    COUNT_HOOK(EnableVertexAttribArray)
    COUNT_HOOK(DisableVertexAttribArray)
    COUNT_HOOK(TexImage2D)
    COUNT_HOOK(TexSubImage2D)
    COUNT_HOOK(CopyTexSubImage2D)
    COUNT_HOOK(BufferData)
    COUNT_HOOK(BufferSubData)
    COUNT_HOOK(Clear)
#undef COUNT_HOOK
}

void setTarget(Counts* counts)
{
    target = counts;
}

const char* getName(Category category)
{
    static const char* const names[NumCategories] = {"draw",  "verts", "tex",    "prog",   "uni",    "uloc",
                                                     "query", "state", "matrix", "arrays", "upload", "upload_kib",
                                                     "imm",   "clear", "calls",  "gl_ms"};
    return names[category];
}

} // namespace graphicsMod::glCallCount
