// TyFMCGFX 1.6.19 - peds / player cast into the Dynamic Shadow map with their real, animated mesh (both builds, render thread).
//
// Rockstar's own ped shadow (CRealTimeShadow) renders the ped into a small texture and projects it on the ground: on phones that is a
// thin, pixelated figure, and it fades in / out (+-3 intensity a frame) whenever CRealTimeShadowManager drops and re-adds the ped = flicker.
// With [Shadow] PedShadows = 1 the game's own ped shadow is switched off (main.cpp hooks) and the ped is drawn into our shadow map instead,
// skinned exactly like the game does it on the GPU (libGTASA BuildVertexSource, see gtasa_vita loader/opengl_patch.c):
//     uniform vec4 Bones[RQMaxBones * 3];   attribute vec4 BoneWeight, BoneIndices;
//     BoneToLocal[0..2] = sum_k Bones[idx_k * 3 + 0..2] * weight_k;  BoneToLocal[3] = (0,0,0,1)
//     WorldPos = ObjMatrix * (vec4(Position, 1.0) * BoneToLocal)
// The bone rows come from the game's own glUniform4fv upload (libGTASA GOT hook) or, if that hook is missing, are read back with
// glGetUniformfv - nothing is re-animated, the shadow is the pose the game draws this frame. Skinned draws are never remembered.
#pragma once
#include <GLES2/gl2.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <math.h>
#include <atomic>
#include <string>
#include <vector>
#include <unordered_map>
#include "ps_replay_guard.h"
#include "ps_log.h"

namespace pspc {

struct A { GLint size = 0, type = 0, norm = 0, stride = 0; uintptr_t ptr = 0; GLuint vbo = 0; };
struct PD
{
    GLuint ibo = 0, tex = 0; GLenum mode = GL_TRIANGLES; GLsizei count = 0; uintptr_t off = 0;
    A pos, uv, bw, bi; float obj[16]; GLint fbo = 0; int boneOff = 0, boneVec = 0, maxIdx = -1; float alpha = 0.f;
};
struct PP { bool init = false; GLint bones = -1, aBW = -1, aBI = -1; int arr = 0; std::vector<GLint> elemLoc; std::vector<float> last; int lastVec = 0; uint32_t lastGen = 0; };
struct St
{
    std::unordered_map<GLuint, PP> progs; GLuint cur = 0; uint32_t gen = 1;
    std::vector<PD> draws; std::vector<float> pool;
    GLuint prog = 0; GLint uLVP = -1, uObj = -1, uBones = -1, uTex = -1, uAlpha = -1, uUvScale = -1, uBiScale = -1; int maxVec = 0; bool failed = false;
    std::atomic<long long> lastOk{0};
    std::atomic<bool> hooked{false};
    int recorded = 0, drawn = 0, noBones = 0, tooMany = 0;
};
inline St& S() { static St s; return s; }
inline long long Ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

// true while ped casters reached the shadow map in the last 2 s: only then is Rockstar's own ped shadow switched off
// (so a GPU where this fails never ends up with no ped shadow at all)
inline bool Working() { const long long t = S().lastOk.load(std::memory_order_relaxed); return t && Ms() - t < 2000; }

inline PP& Prog(GLuint p)
{
    PP& pp = S().progs[p];
    if (pp.init) return pp;
    pp.init = true;
    pp.bones = glGetUniformLocation(p, "Bones");
    if (pp.bones < 0) pp.bones = glGetUniformLocation(p, "Bones[0]");
    pp.aBW = glGetAttribLocation(p, "BoneWeight"); pp.aBI = glGetAttribLocation(p, "BoneIndices");
    GLint n = 0; glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &n);
    for (GLint i = 0; i < n && i < 256; ++i)
    {
        char nm[64]; GLsizei l = 0; GLint sz = 0; GLenum ty = 0;
        glGetActiveUniform(p, (GLuint)i, sizeof(nm), &l, &sz, &ty, nm);
        if (!strncmp(nm, "Bones", 5) && ty == GL_FLOAT_VEC4) { pp.arr = sz; break; }
    }
    while (glGetError() != GL_NO_ERROR) {}
    return pp;
}

// ---- GOT hooks (main.cpp): the game's own program / bone uploads
inline void OnUseProgram(GLuint p) { S().cur = p; }
inline void OnUniform4fv(GLint loc, GLsizei count, const GLfloat* v)
{
    St& s = S();
    if (count < 3 || !v || !s.cur || loc < 0) return;
    auto it = s.progs.find(s.cur);
    PP& pp = it != s.progs.end() ? it->second : Prog(s.cur);
    if (loc != pp.bones) return;
    pp.last.assign(v, v + (size_t)count * 4); pp.lastVec = count; pp.lastGen = s.gen;
}
inline void SetHooked(bool h) { S().hooked = h; }

inline void QueryA(GLint loc, A& a)
{
    a = A(); if (loc < 0) return;
    GLint en = 0, buf = 0; GLvoid* p = nullptr;
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &en);
    if (!en) return;
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a.size);
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a.type);
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a.norm);
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a.stride);
    glGetVertexAttribiv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buf);
    glGetVertexAttribPointerv((GLuint)loc, GL_VERTEX_ATTRIB_ARRAY_POINTER, &p);
    a.vbo = (GLuint)buf; a.ptr = (uintptr_t)p;
}

inline void BeginCapture() { St& s = S(); s.draws.clear(); s.pool.clear(); ++s.gen; s.recorded = 0; }

// a skinned draw of a ped (render thread, inside the game's glDrawElements): obj = its ObjMatrix, alpha / tex = cut-out (hair) or 0
inline bool Record(GLuint prog, GLint aPos, GLint aUV, const float obj[16], GLuint ibo, GLenum mode, GLsizei count, uintptr_t off, GLint fbo, float alpha, GLuint tex)
{
    St& s = S();
    if (s.draws.size() >= 256) return false;
    PP& pp = Prog(prog);
    if (pp.bones < 0 || pp.aBW < 0 || pp.aBI < 0 || aPos < 0) return false;
    PD d;
    QueryA(aPos, d.pos); QueryA(pp.aBW, d.bw); QueryA(pp.aBI, d.bi);
    if (!d.pos.vbo || d.pos.size < 3 || d.pos.type != GL_FLOAT || !d.bw.vbo || !d.bi.vbo) return false;
    if (alpha > 0.f && tex && aUV >= 0) { QueryA(aUV, d.uv); if (!d.uv.vbo || d.uv.size <= 0) { alpha = 0.f; d.uv = A(); } }
    else alpha = 0.f;
    // this draw's bones: the upload the game just made for this program, else read them back
    const float* src = nullptr; int nvec = 0;
    if (pp.lastVec > 0 && pp.lastGen == s.gen) { src = pp.last.data(); nvec = pp.lastVec; }
    else
    {
        const int n = pp.arr > 0 ? (pp.arr < 240 ? pp.arr : 240) : 0;
        if (n <= 0) { ++s.noBones; return false; }
        if ((int)pp.elemLoc.size() != n)
        {
            pp.elemLoc.resize(n);
            for (int i = 0; i < n; ++i) { char nm[24]; snprintf(nm, sizeof(nm), "Bones[%d]", i); pp.elemLoc[i] = glGetUniformLocation(prog, nm); }
        }
        const size_t o = s.pool.size(); s.pool.resize(o + (size_t)n * 4, 0.f);
        for (int i = 0; i < n; ++i) if (pp.elemLoc[i] >= 0) glGetUniformfv(prog, pp.elemLoc[i], &s.pool[o + (size_t)i * 4]);
        d.boneOff = (int)o; d.boneVec = n;
    }
    if (src) { d.boneOff = (int)s.pool.size(); d.boneVec = nvec; s.pool.insert(s.pool.end(), src, src + (size_t)nvec * 4); }
    memcpy(d.obj, obj, sizeof(d.obj));
    d.ibo = ibo; d.mode = mode; d.count = count; d.off = off; d.fbo = fbo; d.alpha = alpha; d.tex = alpha > 0.f ? tex : 0;
    d.maxIdx = psrg::MaxIndex(ibo, off, count);
    if (d.maxIdx == -2) return false;
    s.draws.push_back(d); ++s.recorded;
    return true;
}

// GLSL ES 1.00 (runs on the ES2 and the ES3 context). Colour = packed depth like the 32-bit map; the 64-bit map only keeps the depth.
inline bool Build()
{
    St& s = S();
    if (s.prog) return true;
    if (s.failed) return false;
    GLint lim = 0; glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &lim);
    int n = 192; if (lim > 0 && lim - 16 < n) n = (lim - 16) / 3 * 3;
    if (n < 48) { s.failed = true; PS_FileLog("ped shadow: only %d vertex uniform vectors - Rockstar's ped shadow is kept", lim); return false; }
    char vs[3072];
    snprintf(vs, sizeof(vs),
        "attribute vec3 aPos; attribute vec4 aUV; attribute vec4 aBW; attribute vec4 aBI;\n"
        "uniform mat4 uLightVP; uniform mat4 uObj; uniform float uUvScale; uniform float uBiScale;\n"
        "uniform vec4 uBones[%d];\n"
        "varying vec2 vUV;\n"
        "vec3 B(float i, vec4 p){ int k = int(i * uBiScale + 0.5) * 3; return vec3(dot(p, uBones[k]), dot(p, uBones[k + 1]), dot(p, uBones[k + 2])); }\n"
        "void main(){\n"
        "  vec4 p = vec4(aPos, 1.0);\n"
        "  vec3 v = B(aBI.x, p) * aBW.x + B(aBI.y, p) * aBW.y + B(aBI.z, p) * aBW.z + B(aBI.w, p) * aBW.w;\n"
        "  vUV = aUV.xy * uUvScale;\n"
        "  gl_Position = uLightVP * (uObj * vec4(v, 1.0));\n"
        "}\n", n);
    static const char* fs =
        "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
        "uniform sampler2D uTex; uniform float uAlpha; varying vec2 vUV;\n"
        "void main(){\n"
        "  if (uAlpha > 0.0) { if (texture2D(uTex, vUV).a < uAlpha) discard; }\n"
        "  vec3 enc = fract(gl_FragCoord.z * vec3(1.0, 255.0, 65025.0));\n"
        "  enc -= enc.yzz * vec3(1.0/255.0, 1.0/255.0, 0.0);\n"
        "  gl_FragColor = vec4(enc, 1.0);\n"
        "}\n";
    auto comp = [](GLenum t, const char* src) -> GLuint {
        GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &src, nullptr); glCompileShader(sh);
        GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512] = {0}; glGetShaderInfoLog(sh, sizeof(log), nullptr, log); PS_FileLog("ped shadow: shader compile failed: %s", log); glDeleteShader(sh); return 0; }
        return sh;
    };
    GLuint v = comp(GL_VERTEX_SHADER, vs), f = comp(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); s.failed = true; return false; }
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, "aUV"); glBindAttribLocation(p, 2, "aBW"); glBindAttribLocation(p, 3, "aBI");
    glLinkProgram(p); glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(p); s.failed = true; PS_FileLog("ped shadow: link failed - Rockstar's ped shadow is kept"); return false; }
    s.prog = p; s.maxVec = n;
    s.uLVP = glGetUniformLocation(p, "uLightVP"); s.uObj = glGetUniformLocation(p, "uObj"); s.uBones = glGetUniformLocation(p, "uBones");
    s.uTex = glGetUniformLocation(p, "uTex"); s.uAlpha = glGetUniformLocation(p, "uAlpha"); s.uUvScale = glGetUniformLocation(p, "uUvScale");
    s.uBiScale = glGetUniformLocation(p, "uBiScale");
    PS_FileLog("ped shadow: skinned caster ready (%d bone rows, bone upload hook %s)", n, s.hooked.load() ? "on" : "off - read back");
    return true;
}

inline GLint BufBytes(GLenum target, GLuint b)
{
    if (!b || !glIsBuffer(b)) return 0;
    glBindBuffer(target, b); GLint sz = 0; glGetBufferParameteriv(target, GL_BUFFER_SIZE, &sz); return sz;
}

// draws this capture's ped casters into the bound shadow target (depth state set by the caller). Returns the number drawn.
// The caller re-binds its own program afterwards.
inline int Replay(const float vp[16], GLint mainFbo, const float center[3], float reach)
{
    St& s = S();
    if (s.draws.empty() || !Build()) return 0;
    glUseProgram(s.prog);
    glUniformMatrix4fv(s.uLVP, 1, GL_FALSE, vp);
    glUniform1i(s.uTex, 0);
    glActiveTexture(GL_TEXTURE0);
    psrg::IsolateAttribs(1, 8);
    int drawn = 0;
    for (const PD& d : s.draws)
    {
        if (mainFbo >= 0 && d.fbo != mainFbo) continue;                                  // the game's own small ped-shadow / mirror passes
        const float dx = d.obj[12] - center[0], dy = d.obj[13] - center[1], dz = d.obj[14] - center[2];
        if (dx * dx + dy * dy + dz * dz > reach * reach && fabsf(d.obj[12]) + fabsf(d.obj[13]) > 0.01f) continue;
        if (d.boneVec <= 0 || d.boneVec > s.maxVec) { ++s.tooMany; continue; }
        const GLint ib = BufBytes(GL_ELEMENT_ARRAY_BUFFER, d.ibo);
        if ((long long)d.off + (long long)d.count * 2 > ib) continue;
        const GLint pb = BufBytes(GL_ARRAY_BUFFER, d.pos.vbo), wb = BufBytes(GL_ARRAY_BUFFER, d.bw.vbo), xb = BufBytes(GL_ARRAY_BUFFER, d.bi.vbo);
        if (d.maxIdx < 0) continue;                                      // unknown indices: never let the driver read past a buffer
        if (!psrg::AttrFits(d.pos.ptr, d.pos.stride, d.pos.size, d.pos.type, d.maxIdx, pb) ||
            !psrg::AttrFits(d.bw.ptr, d.bw.stride, d.bw.size, d.bw.type, d.maxIdx, wb) ||
            !psrg::AttrFits(d.bi.ptr, d.bi.stride, d.bi.size, d.bi.type, d.maxIdx, xb)) continue;
        bool cut = d.alpha > 0.f && d.tex && glIsTexture(d.tex);
        if (cut) { const GLint ub = BufBytes(GL_ARRAY_BUFFER, d.uv.vbo); if (!psrg::AttrFits(d.uv.ptr, d.uv.stride, d.uv.size, d.uv.type, d.maxIdx, ub)) cut = false; }
        glBindBuffer(GL_ARRAY_BUFFER, d.pos.vbo); glVertexAttribPointer(0, d.pos.size, d.pos.type, d.pos.norm != 0, d.pos.stride, (const void*)d.pos.ptr); glEnableVertexAttribArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, d.bw.vbo); glVertexAttribPointer(2, d.bw.size, d.bw.type, d.bw.norm != 0, d.bw.stride, (const void*)d.bw.ptr); glEnableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, d.bi.vbo); glVertexAttribPointer(3, d.bi.size, d.bi.type, d.bi.norm != 0, d.bi.stride, (const void*)d.bi.ptr); glEnableVertexAttribArray(3);
        if (d.bw.size < 4) glVertexAttrib4f(2, 0.f, 0.f, 0.f, 0.f);
        float uvScale = 1.f;
        if (cut)
        {
            glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); glVertexAttribPointer(1, d.uv.size, d.uv.type, d.uv.norm != 0, d.uv.stride, (const void*)d.uv.ptr); glEnableVertexAttribArray(1);
            if ((d.uv.type == GL_SHORT || d.uv.type == GL_UNSIGNED_SHORT) && !d.uv.norm) uvScale = 1.f / 512.f;
            glBindTexture(GL_TEXTURE_2D, d.tex);
        }
        else { glDisableVertexAttribArray(1); glVertexAttrib4f(1, 0.f, 0.f, 0.f, 0.f); }
        glUniform1f(s.uAlpha, cut ? d.alpha : 0.f);
        glUniform1f(s.uUvScale, uvScale);
        glUniform1f(s.uBiScale, d.bi.norm ? 255.f : 1.f);               // normalized byte indices come in as 0..1
        glUniformMatrix4fv(s.uObj, 1, GL_FALSE, d.obj);
        glUniform4fv(s.uBones, d.boneVec, &s.pool[(size_t)d.boneOff]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.ibo);
        glDrawElements(d.mode, d.count, GL_UNSIGNED_SHORT, (const void*)d.off);
        ++drawn;
    }
    glDisableVertexAttribArray(1); glDisableVertexAttribArray(2); glDisableVertexAttribArray(3);
    while (glGetError() != GL_NO_ERROR) {}
    s.drawn = drawn;
    if (drawn > 0) s.lastOk.store(Ms(), std::memory_order_relaxed);
    return drawn;
}

inline void ContextLost() { St& s = S(); s.prog = 0; s.failed = false; s.progs.clear(); s.draws.clear(); s.pool.clear(); }

} // namespace pspc
