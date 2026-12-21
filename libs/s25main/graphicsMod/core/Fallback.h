// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <utility>
#include <vector>

/// Fallback of the graphics mod: one place that knows which feature could not set up its GL objects. A feature that
/// fails to compile or link a shader, to complete a framebuffer or that lacks a GL capability reports it here (fail)
/// and asks here whether it may draw (isFailed). It is then off for the rest of the program and its part draws as the
/// original. Features are named by the key of their switch (the register adds its dependencies, reg::isFailed); parts
/// without a switch of their own use a name of their own. Game independent.
///
/// A failure stays when a new GL context is created; only reset() (glContext::rebuild, i.e. the development switch
/// glsl_reload) lets every feature try again. Without failures nothing here changes how the game draws.
namespace graphicsMod::fallback {

/// The step that failed, for the test hook (forceFailure)
enum class Step
{
    /// A GL function, extension or version is missing (require)
    Capability,
    /// A shader stage does not compile (glProgram::compile)
    Compile,
    /// A program does not link (glProgram::link)
    Link,
    /// A framebuffer object is incomplete (glFramebuffer::Functions::isComplete)
    Framebuffer
};

/// The feature could not set up its GL objects (error: the reason, e.g. the info log of the driver). From now on it
/// is off. Only its first error is kept and reported.
void fail(const std::string& feature, const std::string& error);
/// The feature failed (itself; dependencies are the business of the register)
bool isFailed(const std::string& feature);
/// Some feature failed (cheap: the features ask every frame)
bool anyFailed();
/// First error of the feature, empty if it did not fail
std::string getError(const std::string& feature);
/// Failures not taken yet, as (feature, error) in the order they happened. Each failure is returned once: the game
/// shows it once (switchNotice).
std::vector<std::pair<std::string, std::string>> takeUnreported();
/// The feature may try again because it sets up something else now (e.g. the world look with another package)
void clear(const std::string& feature);
/// Every feature may try again (glContext::rebuild after the GLSL files were read again, tests)
void reset();

/// Throws std::runtime_error(error) if not available (a missing GL function, extension or version); a forced failure of
/// the step Capability whose pattern is part of error throws as well
void require(bool available, const std::string& error);

/// Test hook: from now on a step whose description (what) contains pattern fails as if the driver refused it; an
/// empty pattern ends that for the step. Not used by the game.
void forceFailure(Step step, const std::string& pattern);
/// A forced failure applies to this step and description
bool isForced(Step step, const std::string& what);

} // namespace graphicsMod::fallback
