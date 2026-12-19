#pragma once

// opengl32.dll exports OpenGL 1.1. Newer entry points belong to the current
// context's driver. Use SDL's declarations for their exact calling conventions.
#include <SDL3/SDL.h>
#define GL_GLEXT_PROTOTYPES 1
#include <SDL3/SDL_opengl.h>
#undef GL_GLEXT_PROTOTYPES
#undef near
#undef far
#undef small

namespace sim3d {
namespace {
#define SIM3D_GL_FUNCTIONS(X) \
    X(glActiveTexture) X(glTexImage3D) X(glTexSubImage3D) X(glGenerateMipmap) \
    X(glFramebufferTextureLayer) X(glCopyTexSubImage3D) \
    X(glAttachShader) X(glCompileShader) X(glCreateProgram) X(glCreateShader) \
    X(glDeleteProgram) X(glDeleteShader) X(glGetProgramInfoLog) X(glGetProgramiv) \
    X(glGetShaderInfoLog) X(glGetShaderiv) X(glLinkProgram) X(glShaderSource) X(glUseProgram) \
    X(glBindFragDataLocation) X(glGetAttribLocation) X(glGetStringi) X(glGetUniformLocation) \
    X(glUniform1f) X(glUniform1i) X(glUniform2f) X(glUniform2i) X(glUniform3f) X(glUniform3fv) \
    X(glUniform4f) X(glUniform4fv) X(glUniformMatrix3fv) X(glUniformMatrix4fv) \
    X(glGenBuffers) X(glBindBuffer) X(glBufferData) X(glDeleteBuffers) \
    X(glGenVertexArrays) X(glBindVertexArray) X(glDeleteVertexArrays) \
    X(glEnableVertexAttribArray) X(glVertexAttribPointer) X(glMultiDrawArrays) \
    X(glDrawArraysInstanced) X(glDrawElementsInstanced) X(glDrawBuffers) \
    X(glGenFramebuffers) X(glBindFramebuffer) X(glBlitFramebuffer) X(glDeleteFramebuffers) \
    X(glCheckFramebufferStatus) X(glFramebufferRenderbuffer) X(glFramebufferTexture2D) \
    X(glGenRenderbuffers) X(glBindRenderbuffer) X(glDeleteRenderbuffers) \
    X(glRenderbufferStorage) X(glRenderbufferStorageMultisample) X(glGetRenderbufferParameteriv)

#define DECLARE_GL(name) decltype(&::name) name = nullptr;
SIM3D_GL_FUNCTIONS(DECLARE_GL)
#undef DECLARE_GL

bool loadOpenGL() {
#define LOAD_GL(name) \
    name = reinterpret_cast<decltype(name)>(SDL_GL_GetProcAddress(#name)); \
    if (!name) return SDL_SetError("OpenGL 3.2 required. Missing driver function " #name);
    SIM3D_GL_FUNCTIONS(LOAD_GL)
#undef LOAD_GL
    return true;
}
#undef SIM3D_GL_FUNCTIONS
} // namespace
} // namespace sim3d
