// TyFMCGFX 1.6.5 - run-log helpers shared by both builds (header only).
// The Real Shadow Sun mod writes a timestamped log while the game runs and that is how its behaviour could be checked; TyFMCGFX now does
// the same in files/TyFMCGFX/tyfmcgfx_log.txt: GPU limits, hooks with addresses, every changed shader, and live status lines.
#pragma once
#include <GLES2/gl2.h>
#include <string.h>
#include "ps_log.h"

// render thread, once per new GL context
static inline void PS_LogGpuCaps()
{
    const char* ven = (const char*)glGetString(GL_VENDOR); const char* ren = (const char*)glGetString(GL_RENDERER);
    const char* ver = (const char*)glGetString(GL_VERSION); const char* sl = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    GLint range[2] = { 0, 0 }, prec = 0; glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &prec);
    GLint units = 0, vunits = 0, vary = 0, vuni = 0, funi = 0, maxTex = 0, attrs = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units); glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &vunits);
    glGetIntegerv(GL_MAX_VARYING_VECTORS, &vary); glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &vuni); glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_VECTORS, &funi);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex); glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &attrs);
    while (glGetError() != GL_NO_ERROR) {}
    auto has = [&](const char* e) { return ext && strstr(ext, e) ? "yes" : "no"; };
    PS_FileLog("GPU: %s | %s | %s | GLSL %s", ven ? ven : "?", ren ? ren : "?", ver ? ver : "?", sl ? sl : "?");
    PS_FileLog("GPU: highp in fragment shaders %s (precision %d), texture units %d (vertex %d), varyings %d, uniforms vs %d / fs %d, max texture %d, attribs %d",
               prec > 0 ? "yes" : "NO", prec, units, vunits, vary, vuni, funi, maxTex, attrs);
    PS_FileLog("GPU: OES_depth_texture %s, OES_standard_derivatives %s, OES_texture_float %s, EXT_color_buffer_half_float %s, OES_vertex_array_object %s",
               has("GL_OES_depth_texture"), has("GL_OES_standard_derivatives"), has("GL_OES_texture_float"), has("GL_EXT_color_buffer_half_float"), has("GL_OES_vertex_array_object"));
}
