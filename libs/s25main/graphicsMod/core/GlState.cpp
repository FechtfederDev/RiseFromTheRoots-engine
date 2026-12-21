// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlState.h"
#include "DevConfig.h"
#include <glad/glad.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace graphicsMod::glState {

namespace {

    using devConfig::Mode;

    Mode getMode() { return devConfig::get().glState; }

    constexpr unsigned MAX_UNITS = 32;
    /// Mesa: MAX_MODELVIEW_STACK_DEPTH and MAX_PROJECTION_STACK_DEPTH
    constexpr std::size_t MAX_MATRIX_DEPTH = 32;

    /// A noted value, `known` false: ask the driver
    template<typename T>
    struct Noted
    {
        T value{};
        bool known = false;
        void set(const T& v)
        {
            value = v;
            known = true;
        }
    };

    using Matrix = std::array<GLfloat, 16>;

    struct Unit
    {
        Noted<bool> texture2D;
        Noted<GLint> binding2D;
        Noted<GLfloat> rgbScale;
    };

    /// The state that Push/PopAttrib saves (copied as a whole, restored by groups)
    struct Attribs
    {
        Noted<bool> alphaTest, scissorTest, dither;
        Noted<std::array<GLint, 4>> viewport, scissorBox;
        Noted<GLint> blendSrc, blendDst;
        Noted<std::array<GLfloat, 4>> clearColor;
        Noted<unsigned> activeUnit; ///< index of the active texture unit
        Noted<GLenum> matrixMode;
        std::array<Unit, MAX_UNITS> units;
    };

    struct Shadow
    {
        Attribs a;
        Noted<GLint> elementBuffer;
        std::vector<Noted<Matrix>> modelview{1}, projection{1};
        /// Size of level 0 of the 2D textures (by name)
        std::unordered_map<GLuint, std::array<GLint, 2>> textureSizes;
        std::vector<std::pair<GLbitfield, Attribs>> attribStack;
        std::vector<std::pair<GLbitfield, Noted<GLint>>> clientAttribStack;
    };

    Shadow& shadow()
    {
        static Shadow s;
        return s;
    }
    unsigned long mismatches = 0;

// The driver functions (the glad pointers before install)
#define STATE_REAL(name) decltype(glad_gl##name) real_##name = nullptr;
    STATE_REAL(Enable)
    STATE_REAL(Disable)
    STATE_REAL(IsEnabled)
    STATE_REAL(GetIntegerv)
    STATE_REAL(GetFloatv)
    STATE_REAL(GetTexEnvfv)
    STATE_REAL(GetTexLevelParameteriv)
    STATE_REAL(ActiveTexture)
    STATE_REAL(BindTexture)
    STATE_REAL(DeleteTextures)
    STATE_REAL(TexImage2D)
    STATE_REAL(Viewport)
    STATE_REAL(Scissor)
    STATE_REAL(BlendFunc)
    STATE_REAL(BlendFuncSeparate)
    STATE_REAL(ClearColor)
    STATE_REAL(TexEnvf)
    STATE_REAL(TexEnvi)
    STATE_REAL(TexEnvfv)
    STATE_REAL(BindBuffer)
    STATE_REAL(DeleteBuffers)
    STATE_REAL(PushAttrib)
    STATE_REAL(PopAttrib)
    STATE_REAL(PushClientAttrib)
    STATE_REAL(PopClientAttrib)
    STATE_REAL(MatrixMode)
    STATE_REAL(LoadIdentity)
    STATE_REAL(LoadMatrixf)
    STATE_REAL(LoadMatrixd)
    STATE_REAL(MultMatrixf)
    STATE_REAL(MultMatrixd)
    STATE_REAL(Ortho)
    STATE_REAL(Frustum)
    STATE_REAL(Translatef)
    STATE_REAL(Translated)
    STATE_REAL(Scalef)
    STATE_REAL(Scaled)
    STATE_REAL(Rotatef)
    STATE_REAL(Rotated)
    STATE_REAL(PushMatrix)
    STATE_REAL(PopMatrix)
#undef STATE_REAL

    void reportMismatch(const char* what, GLenum pname, const double* noted, const double* real, int n)
    {
        mismatches++;
        if(mismatches > 100)
            return;
        std::fprintf(stderr, "glState mismatch %s(0x%04X): noted", what, pname);
        for(int i = 0; i < n; i++)
            std::fprintf(stderr, " %g", noted[i]);
        std::fprintf(stderr, ", driver");
        for(int i = 0; i < n; i++)
            std::fprintf(stderr, " %g", real[i]);
        std::fprintf(stderr, "\n");
    }

    template<typename T>
    void compare(const char* what, GLenum pname, const T* noted, const T* real, int n)
    {
        bool same = true;
        for(int i = 0; i < n; i++)
            same = same && noted[i] == real[i]; //-V550
        if(same)
            return;
        std::array<double, 16> a{}, b{};
        for(int i = 0; i < n; i++)
        {
            a[i] = static_cast<double>(noted[i]);
            b[i] = static_cast<double>(real[i]);
        }
        reportMismatch(what, pname, a.data(), b.data(), n);
    }

    // ---- what the driver says (when a value is not known yet)

    GLint realInt(GLenum pname)
    {
        GLint v = 0;
        real_GetIntegerv(pname, &v);
        return v;
    }

    unsigned activeUnit()
    {
        Noted<unsigned>& u = shadow().a.activeUnit;
        if(!u.known)
            u.set(static_cast<unsigned>(realInt(GL_ACTIVE_TEXTURE) - GL_TEXTURE0));
        return u.value;
    }

    /// The noted state of the active texture unit, nullptr if it has no slot
    Unit* currentUnit()
    {
        const unsigned u = activeUnit();
        return u < MAX_UNITS ? &shadow().a.units[u] : nullptr;
    }

    GLenum matrixMode()
    {
        Noted<GLenum>& m = shadow().a.matrixMode;
        if(!m.known)
            m.set(static_cast<GLenum>(realInt(GL_MATRIX_MODE)));
        return m.value;
    }

    /// The stack of the current matrix mode, nullptr for texture and color matrices (not shadowed)
    std::vector<Noted<Matrix>>* currentStack()
    {
        switch(matrixMode())
        {
            case GL_MODELVIEW: return &shadow().modelview;
            case GL_PROJECTION: return &shadow().projection;
            default: return nullptr;
        }
    }

    Noted<Matrix>& topOf(std::vector<Noted<Matrix>>& stack, GLenum pname)
    {
        Noted<Matrix>& top = stack.back();
        if(!top.known)
        {
            Matrix m{};
            real_GetFloatv(pname, m.data());
            top.set(m);
        }
        return top;
    }

    Noted<bool>* enableOf(GLenum cap)
    {
        switch(cap)
        {
            case GL_ALPHA_TEST: return &shadow().a.alphaTest;
            case GL_SCISSOR_TEST: return &shadow().a.scissorTest;
            case GL_DITHER: return &shadow().a.dither;
            case GL_TEXTURE_2D:
            {
                Unit* u = currentUnit();
                return u ? &u->texture2D : nullptr;
            }
            default: return nullptr;
        }
    }

    // ---- matrices as Mesa computes them (src/mesa/math/m_matrix.c, column major)

    bool isAffine(const Matrix& m)
    {
        return m[3] == 0.f && m[7] == 0.f && m[11] == 0.f && m[15] == 1.f; //-V550
    }

    /// product = a * b (Mesa matmul4, or matmul34 when both are affine)
    void multiply(Matrix& a, const Matrix& b)
    {
        const auto A = [&a](int row, int col) { return a[col * 4 + row]; };
        const auto B = [&b](int row, int col) { return b[col * 4 + row]; };
        Matrix p{};
        const auto P = [&p](int row, int col) -> GLfloat& { return p[col * 4 + row]; };
        if(isAffine(a) && isAffine(b))
        {
            for(int i = 0; i < 3; i++)
            {
                const GLfloat ai0 = A(i, 0), ai1 = A(i, 1), ai2 = A(i, 2), ai3 = A(i, 3);
                P(i, 0) = ai0 * B(0, 0) + ai1 * B(1, 0) + ai2 * B(2, 0);
                P(i, 1) = ai0 * B(0, 1) + ai1 * B(1, 1) + ai2 * B(2, 1);
                P(i, 2) = ai0 * B(0, 2) + ai1 * B(1, 2) + ai2 * B(2, 2);
                P(i, 3) = ai0 * B(0, 3) + ai1 * B(1, 3) + ai2 * B(2, 3) + ai3;
            }
            P(3, 0) = 0;
            P(3, 1) = 0;
            P(3, 2) = 0;
            P(3, 3) = 1;
        } else
        {
            for(int i = 0; i < 4; i++)
            {
                const GLfloat ai0 = A(i, 0), ai1 = A(i, 1), ai2 = A(i, 2), ai3 = A(i, 3);
                P(i, 0) = ai0 * B(0, 0) + ai1 * B(1, 0) + ai2 * B(2, 0) + ai3 * B(3, 0);
                P(i, 1) = ai0 * B(0, 1) + ai1 * B(1, 1) + ai2 * B(2, 1) + ai3 * B(3, 1);
                P(i, 2) = ai0 * B(0, 2) + ai1 * B(1, 2) + ai2 * B(2, 2) + ai3 * B(3, 2);
                P(i, 3) = ai0 * B(0, 3) + ai1 * B(1, 3) + ai2 * B(2, 3) + ai3 * B(3, 3);
            }
        }
        a = p;
    }

    /// Applies op to the top of the current matrix (if it is shadowed and known; otherwise it stays unknown)
    template<typename Op>
    void changeTop(Op op)
    {
        std::vector<Noted<Matrix>>* stack = currentStack();
        if(stack && stack->back().known)
            op(stack->back().value);
    }

    void forgetTop()
    {
        if(std::vector<Noted<Matrix>>* stack = currentStack())
            stack->back().known = false;
    }

    // ---- wrappers of the functions that change the state

    void APIENTRY wrapEnable(GLenum cap)
    {
        real_Enable(cap);
        if(Noted<bool>* e = enableOf(cap))
            e->set(true);
    }
    void APIENTRY wrapDisable(GLenum cap)
    {
        real_Disable(cap);
        if(Noted<bool>* e = enableOf(cap))
            e->set(false);
    }
    void APIENTRY wrapActiveTexture(GLenum unit)
    {
        real_ActiveTexture(unit);
        if(unit >= GL_TEXTURE0)
            shadow().a.activeUnit.set(unit - GL_TEXTURE0);
        else
            shadow().a.activeUnit.known = false;
    }
    void APIENTRY wrapBindTexture(GLenum target, GLuint texture)
    {
        real_BindTexture(target, texture);
        if(target != GL_TEXTURE_2D)
            return;
        if(Unit* u = currentUnit())
            u->binding2D.set(static_cast<GLint>(texture));
    }
    void APIENTRY wrapDeleteTextures(GLsizei n, const GLuint* textures)
    {
        real_DeleteTextures(n, textures);
        for(GLsizei i = 0; i < n; i++)
        {
            const GLuint t = textures[i];
            if(!t)
                continue;
            shadow().textureSizes.erase(t);
            // The driver binds the default texture where a deleted one was bound
            for(Unit& u : shadow().a.units)
            {
                if(u.binding2D.known && u.binding2D.value == static_cast<GLint>(t))
                    u.binding2D.set(0);
            }
            for(auto& saved : shadow().attribStack)
            {
                for(Unit& u : saved.second.units)
                {
                    if(u.binding2D.value == static_cast<GLint>(t))
                        u.binding2D.known = false;
                }
            }
        }
    }
    void APIENTRY wrapTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width, GLsizei height,
                                 GLint border, GLenum format, GLenum type, const void* pixels)
    {
        real_TexImage2D(target, level, internalFormat, width, height, border, format, type, pixels);
        if(target != GL_TEXTURE_2D || level != 0)
            return;
        Unit* u = currentUnit();
        if(!u || !u->binding2D.known)
        {
            shadow().textureSizes.clear();
            return;
        }
        const auto name = static_cast<GLuint>(u->binding2D.value);
        if(width >= 0 && height >= 0)
            shadow().textureSizes[name] = {width, height};
        else
            shadow().textureSizes.erase(name);
    }
    void APIENTRY wrapViewport(GLint x, GLint y, GLsizei w, GLsizei h)
    {
        real_Viewport(x, y, w, h);
        if(w < 0 || h < 0)
            return; // GL_INVALID_VALUE, nothing changes
        // (the driver limits the size to GL_MAX_VIEWPORT_DIMS: ask it for large ones)
        if(w > 8192 || h > 8192)
            shadow().a.viewport.known = false;
        else
            shadow().a.viewport.set({x, y, w, h});
    }
    void APIENTRY wrapScissor(GLint x, GLint y, GLsizei w, GLsizei h)
    {
        real_Scissor(x, y, w, h);
        if(w >= 0 && h >= 0)
            shadow().a.scissorBox.set({x, y, w, h});
    }
    void APIENTRY wrapBlendFunc(GLenum src, GLenum dst)
    {
        real_BlendFunc(src, dst);
        shadow().a.blendSrc.set(static_cast<GLint>(src));
        shadow().a.blendDst.set(static_cast<GLint>(dst));
    }
    void APIENTRY wrapBlendFuncSeparate(GLenum srcRgb, GLenum dstRgb, GLenum srcAlpha, GLenum dstAlpha)
    {
        real_BlendFuncSeparate(srcRgb, dstRgb, srcAlpha, dstAlpha);
        shadow().a.blendSrc.set(static_cast<GLint>(srcRgb));
        shadow().a.blendDst.set(static_cast<GLint>(dstRgb));
    }
    void APIENTRY wrapClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
    {
        real_ClearColor(r, g, b, a);
        const auto inside = [](GLfloat v) { return v >= 0.f && v <= 1.f; };
        // (the driver may clamp the value it returns)
        if(inside(r) && inside(g) && inside(b) && inside(a))
            shadow().a.clearColor.set({r, g, b, a});
        else
            shadow().a.clearColor.known = false;
    }
    void noteRgbScale(GLenum target, GLenum pname, GLfloat v)
    {
        if(target != GL_TEXTURE_ENV || pname != GL_RGB_SCALE)
            return;
        Unit* u = currentUnit();
        if(!u)
            return;
        if(v == 1.f || v == 2.f || v == 4.f) //-V550
            u->rgbScale.set(v);
        else
            u->rgbScale.known = false; // GL_INVALID_VALUE
    }
    void APIENTRY wrapTexEnvf(GLenum target, GLenum pname, GLfloat v)
    {
        real_TexEnvf(target, pname, v);
        noteRgbScale(target, pname, v);
    }
    void APIENTRY wrapTexEnvi(GLenum target, GLenum pname, GLint v)
    {
        real_TexEnvi(target, pname, v);
        noteRgbScale(target, pname, static_cast<GLfloat>(v));
    }
    void APIENTRY wrapTexEnvfv(GLenum target, GLenum pname, const GLfloat* v)
    {
        real_TexEnvfv(target, pname, v);
        if(v)
            noteRgbScale(target, pname, v[0]);
    }
    void APIENTRY wrapBindBuffer(GLenum target, GLuint buffer)
    {
        real_BindBuffer(target, buffer);
        if(target == GL_ELEMENT_ARRAY_BUFFER)
            shadow().elementBuffer.set(static_cast<GLint>(buffer));
    }
    void APIENTRY wrapDeleteBuffers(GLsizei n, const GLuint* buffers)
    {
        real_DeleteBuffers(n, buffers);
        for(GLsizei i = 0; i < n; i++)
        {
            if(buffers[i] && shadow().elementBuffer.known
               && shadow().elementBuffer.value == static_cast<GLint>(buffers[i]))
                shadow().elementBuffer.set(0);
            for(auto& saved : shadow().clientAttribStack)
            {
                if(saved.second.value == static_cast<GLint>(buffers[i]))
                    saved.second.known = false;
            }
        }
    }
    void APIENTRY wrapPushAttrib(GLbitfield mask)
    {
        real_PushAttrib(mask);
        shadow().attribStack.emplace_back(mask, shadow().a);
    }
    void APIENTRY wrapPopAttrib()
    {
        real_PopAttrib();
        if(shadow().attribStack.empty())
            return; // GL_STACK_UNDERFLOW
        const GLbitfield mask = shadow().attribStack.back().first;
        const Attribs saved = shadow().attribStack.back().second;
        shadow().attribStack.pop_back();
        Attribs& a = shadow().a;
        if(mask & (GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT))
        {
            a.alphaTest = saved.alphaTest;
            a.dither = saved.dither;
        }
        if(mask & (GL_ENABLE_BIT | GL_SCISSOR_BIT))
            a.scissorTest = saved.scissorTest;
        if(mask & (GL_ENABLE_BIT | GL_TEXTURE_BIT))
        {
            for(unsigned i = 0; i < MAX_UNITS; i++)
                a.units[i].texture2D = saved.units[i].texture2D;
        }
        if(mask & GL_COLOR_BUFFER_BIT)
        {
            a.blendSrc = saved.blendSrc;
            a.blendDst = saved.blendDst;
            a.clearColor = saved.clearColor;
        }
        if(mask & GL_SCISSOR_BIT)
            a.scissorBox = saved.scissorBox;
        if(mask & GL_VIEWPORT_BIT)
            a.viewport = saved.viewport;
        if(mask & GL_TRANSFORM_BIT)
            a.matrixMode = saved.matrixMode;
        if(mask & GL_TEXTURE_BIT)
        {
            // (not used by the game: ask the driver again)
            a.activeUnit.known = false;
            for(Unit& u : a.units)
            {
                u.binding2D.known = false;
                u.rgbScale.known = false;
            }
            shadow().textureSizes.clear();
        }
    }
    void APIENTRY wrapPushClientAttrib(GLbitfield mask)
    {
        real_PushClientAttrib(mask);
        shadow().clientAttribStack.emplace_back(mask, shadow().elementBuffer);
    }
    void APIENTRY wrapPopClientAttrib()
    {
        real_PopClientAttrib();
        if(shadow().clientAttribStack.empty())
            return;
        if(shadow().clientAttribStack.back().first & GL_CLIENT_VERTEX_ARRAY_BIT)
            shadow().elementBuffer = shadow().clientAttribStack.back().second;
        shadow().clientAttribStack.pop_back();
    }
    void APIENTRY wrapMatrixMode(GLenum mode)
    {
        real_MatrixMode(mode);
        if(mode == GL_MODELVIEW || mode == GL_PROJECTION || mode == GL_TEXTURE)
            shadow().a.matrixMode.set(mode);
        else
            shadow().a.matrixMode.known = false;
    }
    void APIENTRY wrapLoadIdentity()
    {
        real_LoadIdentity();
        if(std::vector<Noted<Matrix>>* stack = currentStack())
            stack->back().set({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    }
    void APIENTRY wrapLoadMatrixf(const GLfloat* m)
    {
        real_LoadMatrixf(m);
        if(std::vector<Noted<Matrix>>* stack = currentStack())
        {
            Matrix copy{};
            std::memcpy(copy.data(), m, sizeof(copy));
            stack->back().set(copy);
        }
    }
    void APIENTRY wrapMultMatrixf(const GLfloat* m)
    {
        real_MultMatrixf(m);
        Matrix b{};
        std::memcpy(b.data(), m, sizeof(b));
        // (Mesa _math_matrix_mul_floats always takes the full product)
        changeTop([&b](Matrix& top) {
            const auto A = [&top](int row, int col) { return top[col * 4 + row]; };
            const auto B = [&b](int row, int col) { return b[col * 4 + row]; };
            Matrix p{};
            for(int i = 0; i < 4; i++)
            {
                const GLfloat ai0 = A(i, 0), ai1 = A(i, 1), ai2 = A(i, 2), ai3 = A(i, 3);
                for(int j = 0; j < 4; j++)
                    p[j * 4 + i] = ai0 * B(0, j) + ai1 * B(1, j) + ai2 * B(2, j) + ai3 * B(3, j);
            }
            top = p;
        });
    }
    void APIENTRY wrapOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f)
    {
        real_Ortho(l, r, b, t, n, f);
        // Mesa _mesa_Ortho: the arguments as float, _math_float_ortho, then matrix_multf
        const auto left = static_cast<GLfloat>(l), right = static_cast<GLfloat>(r);
        const auto bottom = static_cast<GLfloat>(b), top = static_cast<GLfloat>(t);
        const auto nearVal = static_cast<GLfloat>(n), farVal = static_cast<GLfloat>(f);
        if(l == r || b == t || n == f) //-V550
            return;                    // GL_INVALID_VALUE (Mesa compares the doubles)
        Matrix m{};
        m[0] = 2.0F / (right - left);
        m[12] = -(right + left) / (right - left);
        m[5] = 2.0F / (top - bottom);
        m[13] = -(top + bottom) / (top - bottom);
        m[10] = -2.0F / (farVal - nearVal);
        m[14] = -(farVal + nearVal) / (farVal - nearVal);
        m[15] = 1.0F;
        changeTop([&m](Matrix& mat) { multiply(mat, m); });
    }
    void APIENTRY wrapTranslatef(GLfloat x, GLfloat y, GLfloat z)
    {
        real_Translatef(x, y, z);
        changeTop([x, y, z](Matrix& m) {
            m[12] = m[0] * x + m[4] * y + m[8] * z + m[12];
            m[13] = m[1] * x + m[5] * y + m[9] * z + m[13];
            m[14] = m[2] * x + m[6] * y + m[10] * z + m[14];
            m[15] = m[3] * x + m[7] * y + m[11] * z + m[15];
        });
    }
    void APIENTRY wrapScalef(GLfloat x, GLfloat y, GLfloat z)
    {
        real_Scalef(x, y, z);
        changeTop([x, y, z](Matrix& m) {
            for(int i = 0; i < 4; i++)
            {
                m[i] *= x;
                m[4 + i] *= y;
                m[8 + i] *= z;
            }
        });
    }
    // Matrix functions the game does not use: the shadow asks the driver afterwards
    void APIENTRY wrapLoadMatrixd(const GLdouble* m)
    {
        real_LoadMatrixd(m);
        forgetTop();
    }
    void APIENTRY wrapMultMatrixd(const GLdouble* m)
    {
        real_MultMatrixd(m);
        forgetTop();
    }
    void APIENTRY wrapFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f)
    {
        real_Frustum(l, r, b, t, n, f);
        forgetTop();
    }
    void APIENTRY wrapTranslated(GLdouble x, GLdouble y, GLdouble z)
    {
        real_Translated(x, y, z);
        forgetTop();
    }
    void APIENTRY wrapScaled(GLdouble x, GLdouble y, GLdouble z)
    {
        real_Scaled(x, y, z);
        forgetTop();
    }
    void APIENTRY wrapRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z)
    {
        real_Rotatef(a, x, y, z);
        forgetTop();
    }
    void APIENTRY wrapRotated(GLdouble a, GLdouble x, GLdouble y, GLdouble z)
    {
        real_Rotated(a, x, y, z);
        forgetTop();
    }
    void APIENTRY wrapPushMatrix()
    {
        real_PushMatrix();
        std::vector<Noted<Matrix>>* stack = currentStack();
        if(stack && stack->size() < MAX_MATRIX_DEPTH)
            stack->push_back(stack->back());
    }
    void APIENTRY wrapPopMatrix()
    {
        real_PopMatrix();
        std::vector<Noted<Matrix>>* stack = currentStack();
        if(stack && stack->size() > 1)
            stack->pop_back();
    }

    // ---- wrappers of the queries

    GLboolean APIENTRY wrapIsEnabled(GLenum cap)
    {
        Noted<bool>* e = enableOf(cap);
        if(!e)
            return real_IsEnabled(cap);
        if(!e->known)
            e->set(real_IsEnabled(cap) == GL_TRUE);
        else if(getMode() == Mode::Check)
        {
            const int noted = e->value ? 1 : 0, real = real_IsEnabled(cap) == GL_TRUE ? 1 : 0;
            compare("glIsEnabled", cap, &noted, &real, 1);
        }
        return e->value ? GL_TRUE : GL_FALSE;
    }

    /// Answers an integer query from the shadow (n values), false: not shadowed
    bool answerInt(GLenum pname, GLint* out, int& n)
    {
        const auto one = [&](Noted<GLint>& v) {
            if(!v.known)
                v.set(realInt(pname));
            out[0] = v.value;
            n = 1;
            return true;
        };
        const auto four = [&](Noted<std::array<GLint, 4>>& v) {
            if(!v.known)
            {
                std::array<GLint, 4> real{};
                real_GetIntegerv(pname, real.data());
                v.set(real);
            }
            std::memcpy(out, v.value.data(), sizeof(v.value));
            n = 4;
            return true;
        };
        switch(pname)
        {
            case GL_VIEWPORT: return four(shadow().a.viewport);
            case GL_SCISSOR_BOX: return four(shadow().a.scissorBox);
            case GL_BLEND_SRC: return one(shadow().a.blendSrc);
            case GL_BLEND_DST: return one(shadow().a.blendDst);
            case GL_ELEMENT_ARRAY_BUFFER_BINDING: return one(shadow().elementBuffer);
            case GL_TEXTURE_BINDING_2D:
            {
                Unit* u = currentUnit();
                return u && one(u->binding2D);
            }
            default: return false;
        }
    }

    void APIENTRY wrapGetIntegerv(GLenum pname, GLint* data)
    {
        int n = 0;
        std::array<GLint, 4> noted{};
        if(!answerInt(pname, noted.data(), n))
        {
            real_GetIntegerv(pname, data);
            return;
        }
        if(getMode() == Mode::Check)
        {
            std::array<GLint, 4> real{};
            real_GetIntegerv(pname, real.data());
            compare("glGetIntegerv", pname, noted.data(), real.data(), n);
        }
        std::memcpy(data, noted.data(), n * sizeof(GLint));
    }

    void APIENTRY wrapGetFloatv(GLenum pname, GLfloat* data)
    {
        std::array<GLfloat, 16> noted{};
        int n = 0;
        if(pname == GL_MODELVIEW_MATRIX || pname == GL_PROJECTION_MATRIX)
        {
            std::vector<Noted<Matrix>>& stack = pname == GL_MODELVIEW_MATRIX ? shadow().modelview : shadow().projection;
            noted = topOf(stack, pname).value;
            n = 16;
        } else if(pname == GL_COLOR_CLEAR_VALUE)
        {
            Noted<std::array<GLfloat, 4>>& c = shadow().a.clearColor;
            if(!c.known)
            {
                std::array<GLfloat, 4> real{};
                real_GetFloatv(pname, real.data());
                c.set(real);
            }
            std::memcpy(noted.data(), c.value.data(), sizeof(c.value));
            n = 4;
        } else
        {
            real_GetFloatv(pname, data);
            return;
        }
        if(getMode() == Mode::Check)
        {
            std::array<GLfloat, 16> real{};
            real_GetFloatv(pname, real.data());
            compare("glGetFloatv", pname, noted.data(), real.data(), n);
        }
        std::memcpy(data, noted.data(), n * sizeof(GLfloat));
    }

    void APIENTRY wrapGetTexEnvfv(GLenum target, GLenum pname, GLfloat* params)
    {
        Unit* u = target == GL_TEXTURE_ENV && pname == GL_RGB_SCALE ? currentUnit() : nullptr;
        if(!u)
        {
            real_GetTexEnvfv(target, pname, params);
            return;
        }
        if(!u->rgbScale.known)
        {
            GLfloat real = 1.f;
            real_GetTexEnvfv(target, pname, &real);
            u->rgbScale.set(real);
        } else if(getMode() == Mode::Check)
        {
            GLfloat real = 1.f;
            real_GetTexEnvfv(target, pname, &real);
            compare("glGetTexEnvfv", pname, &u->rgbScale.value, &real, 1);
        }
        params[0] = u->rgbScale.value;
    }

    void APIENTRY wrapGetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint* params)
    {
        Unit* u = target == GL_TEXTURE_2D && level == 0 && (pname == GL_TEXTURE_WIDTH || pname == GL_TEXTURE_HEIGHT) ?
                    currentUnit() :
                    nullptr;
        if(!u || !u->binding2D.known || u->binding2D.value == 0)
        {
            real_GetTexLevelParameteriv(target, level, pname, params);
            return;
        }
        const auto name = static_cast<GLuint>(u->binding2D.value);
        auto it = shadow().textureSizes.find(name);
        if(it == shadow().textureSizes.end())
        {
            std::array<GLint, 2> size{};
            real_GetTexLevelParameteriv(target, 0, GL_TEXTURE_WIDTH, &size[0]);
            real_GetTexLevelParameteriv(target, 0, GL_TEXTURE_HEIGHT, &size[1]);
            it = shadow().textureSizes.emplace(name, size).first;
        } else if(getMode() == Mode::Check)
        {
            GLint real = 0;
            real_GetTexLevelParameteriv(target, level, pname, &real);
            compare("glGetTexLevelParameteriv", pname, &it->second[pname == GL_TEXTURE_WIDTH ? 0 : 1], &real, 1);
        }
        params[0] = it->second[pname == GL_TEXTURE_WIDTH ? 0 : 1];
    }

} // namespace

void install()
{
    shadow() = Shadow{};
    if(getMode() == Mode::Off)
        return;
    // All or nothing: without a setter its query must not be answered (e.g. GLES has no fixed function)
    const bool complete = glad_glEnable && glad_glDisable && glad_glIsEnabled && glad_glGetIntegerv && glad_glGetFloatv
                          && glad_glGetTexEnvfv && glad_glGetTexLevelParameteriv && glad_glActiveTexture
                          && glad_glBindTexture && glad_glDeleteTextures && glad_glTexImage2D && glad_glViewport
                          && glad_glScissor && glad_glBlendFunc && glad_glBlendFuncSeparate && glad_glClearColor
                          && glad_glTexEnvf && glad_glTexEnvi && glad_glTexEnvfv && glad_glBindBuffer
                          && glad_glDeleteBuffers && glad_glPushAttrib && glad_glPopAttrib && glad_glPushClientAttrib
                          && glad_glPopClientAttrib && glad_glMatrixMode && glad_glLoadIdentity && glad_glLoadMatrixf
                          && glad_glLoadMatrixd && glad_glMultMatrixf && glad_glMultMatrixd && glad_glOrtho
                          && glad_glFrustum && glad_glTranslatef && glad_glTranslated && glad_glScalef && glad_glScaled
                          && glad_glRotatef && glad_glRotated && glad_glPushMatrix && glad_glPopMatrix;
    if(!complete)
        return;
#define STATE_HOOK(name, wrapper)    \
    if(glad_gl##name != (wrapper))   \
    {                                \
        real_##name = glad_gl##name; \
        glad_gl##name = wrapper;     \
    }
    STATE_HOOK(Enable, wrapEnable)
    STATE_HOOK(Disable, wrapDisable)
    STATE_HOOK(IsEnabled, wrapIsEnabled)
    STATE_HOOK(GetIntegerv, wrapGetIntegerv)
    STATE_HOOK(GetFloatv, wrapGetFloatv)
    STATE_HOOK(GetTexEnvfv, wrapGetTexEnvfv)
    STATE_HOOK(GetTexLevelParameteriv, wrapGetTexLevelParameteriv)
    STATE_HOOK(ActiveTexture, wrapActiveTexture)
    STATE_HOOK(BindTexture, wrapBindTexture)
    STATE_HOOK(DeleteTextures, wrapDeleteTextures)
    STATE_HOOK(TexImage2D, wrapTexImage2D)
    STATE_HOOK(Viewport, wrapViewport)
    STATE_HOOK(Scissor, wrapScissor)
    STATE_HOOK(BlendFunc, wrapBlendFunc)
    STATE_HOOK(BlendFuncSeparate, wrapBlendFuncSeparate)
    STATE_HOOK(ClearColor, wrapClearColor)
    STATE_HOOK(TexEnvf, wrapTexEnvf)
    STATE_HOOK(TexEnvi, wrapTexEnvi)
    STATE_HOOK(TexEnvfv, wrapTexEnvfv)
    STATE_HOOK(BindBuffer, wrapBindBuffer)
    STATE_HOOK(DeleteBuffers, wrapDeleteBuffers)
    STATE_HOOK(PushAttrib, wrapPushAttrib)
    STATE_HOOK(PopAttrib, wrapPopAttrib)
    STATE_HOOK(PushClientAttrib, wrapPushClientAttrib)
    STATE_HOOK(PopClientAttrib, wrapPopClientAttrib)
    STATE_HOOK(MatrixMode, wrapMatrixMode)
    STATE_HOOK(LoadIdentity, wrapLoadIdentity)
    STATE_HOOK(LoadMatrixf, wrapLoadMatrixf)
    STATE_HOOK(LoadMatrixd, wrapLoadMatrixd)
    STATE_HOOK(MultMatrixf, wrapMultMatrixf)
    STATE_HOOK(MultMatrixd, wrapMultMatrixd)
    STATE_HOOK(Ortho, wrapOrtho)
    STATE_HOOK(Frustum, wrapFrustum)
    STATE_HOOK(Translatef, wrapTranslatef)
    STATE_HOOK(Translated, wrapTranslated)
    STATE_HOOK(Scalef, wrapScalef)
    STATE_HOOK(Scaled, wrapScaled)
    STATE_HOOK(Rotatef, wrapRotatef)
    STATE_HOOK(Rotated, wrapRotated)
    STATE_HOOK(PushMatrix, wrapPushMatrix)
    STATE_HOOK(PopMatrix, wrapPopMatrix)
#undef STATE_HOOK
}

unsigned long getMismatches()
{
    return mismatches;
}

} // namespace graphicsMod::glState
