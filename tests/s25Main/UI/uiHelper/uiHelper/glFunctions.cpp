// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "glFunctions.hpp"
#include <glad/glad.h>

namespace uiHelper {

namespace {
    template<typename T_Function>
    struct Ignored;
    template<typename T_Result, typename... T_Args>
    struct Ignored<T_Result(APIENTRYP)(T_Args...)>
    {
        static T_Result APIENTRY call(T_Args...) { return T_Result(); }
    };
} // namespace

template<typename T_Function>
void PainterFunctions::ignoreIfMissing(T_Function& function)
{
    if(function)
        return;
    function = &Ignored<T_Function>::call;
    restore_.emplace_back([&function] { function = nullptr; });
}

PainterFunctions::PainterFunctions()
{
    ignoreIfMissing(glad_glBegin);
    ignoreIfMissing(glad_glBindBuffer);
    ignoreIfMissing(glad_glColorPointer);
    ignoreIfMissing(glad_glDisable);
    ignoreIfMissing(glad_glDisableClientState);
    ignoreIfMissing(glad_glEnable);
    ignoreIfMissing(glad_glEnableClientState);
    ignoreIfMissing(glad_glEnd);
    ignoreIfMissing(glad_glGetFloatv);
    ignoreIfMissing(glad_glGetIntegerv);
    ignoreIfMissing(glad_glIsEnabled);
    ignoreIfMissing(glad_glPixelStorei);
    ignoreIfMissing(glad_glPopClientAttrib);
    ignoreIfMissing(glad_glPopMatrix);
    ignoreIfMissing(glad_glPushClientAttrib);
    ignoreIfMissing(glad_glPushMatrix);
    ignoreIfMissing(glad_glScalef);
    ignoreIfMissing(glad_glScissor);
    ignoreIfMissing(glad_glTexCoord2f);
    ignoreIfMissing(glad_glTexParameterf);
    ignoreIfMissing(glad_glTexSubImage2D);
    ignoreIfMissing(glad_glTranslatef);
    ignoreIfMissing(glad_glVertex2f);
}

PainterFunctions::~PainterFunctions()
{
    for(const std::function<void()>& restore : restore_)
        restore();
}

} // namespace uiHelper
