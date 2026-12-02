// TyFMCGFX 1.6.5 [Clouds] (1.6.8: camera axes fixed - flat layer in true perspective; CClouds::Render fallback; far-plane composite) - a ray-marched cloud layer in the sky (GTA SA 2.00 armv7 and 2.10 arm64, GLES 2.0 shaders).
//
// How it works (own implementation; the approach was studied in the unlicensed "Cloud Shader and Color correction" (RealClouds)
// binaries with Ghidra 12.2, see docs/RESEARCH_RealClouds.md - no code or shader text was copied):
//   1. CClouds::RenderBackground (game thread) records the sky gradient. Right after it a TyFMCGFX command is put into the game's
//      render queue, so on the render thread the clouds are drawn after the sky gradient and BEFORE any building / tree / car:
//      the world drawn later covers them naturally (no depth buffer needed), and the HUD / menus are never touched.
//   2. The camera (TheCamera matrix, CDraw FOV / aspect), sun vector, wind and rain are copied on the game thread when the command is
//      posted, so the render thread always uses values that belong to the same frame.
//   3. Render thread: half resolution pass into an own RGBA8 target: per pixel a view ray through a cloud slab (base ~420 m,
//      thickness ~380 m), Quality 0 = one flat layer sample, 1 = 5 steps, 2 = 8 steps; fbm value noise + large "holes" noise for
//      coverage, a short light ray toward the sun for self shadowing, colours from the sun elevation (day / sunset / night) mixed
//      with the game's own sky colours (the RenderBackground arguments), rain darkens and closes the sky, wind (CWeather::WindDir)
//      moves the clouds, a horizon fade hides the slab edge. Then it is blended over the sky (premultiplied alpha, depth off).
#pragma once
#include <GLES2/gl2.h>
#include <sys/mman.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <mutex>
#include "ps_log.h"
#include "ps_glstate.h"

namespace psclouds {

struct Cfg { bool on = true; float opacity = 0.6f, coverage = 0.5f, speed = 1.f; int quality = 1; };
struct Stats { bool symbols = false, hooked = false, ready = false, failed = false; unsigned posted = 0, drawn = 0, skipped = 0; char note[160] = ""; };

struct Snap
{
    bool valid = false;
    float R[3], U[3], F[3], pos[3];
    float tanX = 0.7f, tanY = 0.4f;
    float sun[3] = { 0.f, 0.f, 1.f };
    float skyTop[3] = { 0.35f, 0.55f, 0.85f }, skyBot[3] = { 0.7f, 0.8f, 0.9f }; bool skyOk = false;
    float wind = 0.2f, rain = 0.f, windDir[2] = { 1.f, 0.f };
};

struct State
{
    Cfg cfg; Stats st;
    void* camera = nullptr; float* fov = nullptr; float* aspect = nullptr;
    float* vecToSun = nullptr; int* sunIdx = nullptr;
    float* wind = nullptr; float* windDir = nullptr; float* rain = nullptr;
    bool* userPause = nullptr; bool* codePause = nullptr;
    std::mutex mx; Snap pending, cur;
    double t = 0.0; float off[2] = { 0.f, 0.f };
    // GL
    GLuint prog = 0, comp = 0, fbo = 0, tex = 0; int tw = 0, th = 0, progQ = -1;
    GLint uR = -1, uU = -1, uF = -1, uCam = -1, uProj = -1, uSun = -1, uOpt = -1, uWind = -1, uTop = -1, uBot = -1, uSunCol = -1, cuTex = -1;
};
inline State& G() { static State s; return s; }
inline Stats& S() { return G().st; }

inline bool Readable(const void* p, size_t n)
{
    if (!p) return false;
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)4095, e = ((uintptr_t)p + n + 4095) & ~(uintptr_t)4095;
    unsigned char vec[8];
    for (uintptr_t pg = a; pg < e; pg += 4096) if (mincore((void*)pg, 4096, vec) != 0) return false;
    return true;
}

typedef void* (*Lookup)(const char*);
inline bool Init(Lookup h, const Cfg& c)
{
    State& g = G(); g.cfg = c;
    g.camera = h("TheCamera"); g.fov = (float*)h("_ZN5CDraw7ms_fFOVE"); g.aspect = (float*)h("_ZN5CDraw15ms_fAspectRatioE");
    g.vecToSun = (float*)h("_ZN10CTimeCycle13m_VectorToSunE"); g.sunIdx = (int*)h("_ZN10CTimeCycle20m_CurrentStoredValueE");
    g.wind = (float*)h("_ZN8CWeather4WindE"); g.windDir = (float*)h("_ZN8CWeather7WindDirE"); g.rain = (float*)h("_ZN8CWeather4RainE");
    g.userPause = (bool*)h("_ZN6CTimer11m_UserPauseE"); g.codePause = (bool*)h("_ZN6CTimer11m_CodePauseE");
    g.st.symbols = g.camera && g.vecToSun && g.sunIdx && (h("_ZN7CClouds16RenderBackgroundEssssssss") || h("_ZN7CClouds16RenderBackgroundEsssssss") || h("_ZN7CClouds6RenderEv"));   // 1.6.8: Render fallback
    snprintf(g.st.note, sizeof(g.st.note), "TheCamera=%p VectorToSun=%p FOV=%p Wind=%p Rain=%p", g.camera, (void*)g.vecToSun, (void*)g.fov, (void*)g.wind, (void*)g.rain);
    return g.st.symbols;
}
inline void SetCfg(const Cfg& c) { G().cfg = c; }

// game thread, inside the CClouds::RenderBackground hook (sky colours = its first six arguments, 0..255)
inline bool Snapshot(const short* sky6, float dt)
{
    State& g = G();
    if (!g.cfg.on || !g.camera) return false;
    Snap s;
    void* mp = *(void**)((char*)g.camera + sizeof(void*) + 16);       // CPlaceable::m_matrix
    if (!Readable(mp, 0x40)) return false;
    const float* m = (const float*)mp;
    // 1.6.8 fix: GTA's CMatrix rows are right, FORWARD, UP, pos (RenderWare's are right, up, at). 1.6.5-1.6.7 used row 1 as "up" and
    // row 2 as "forward", so every cloud ray was traced as if the camera looked straight up: the whole layer bent into a circle.
    for (int i = 0; i < 3; ++i) { s.F[i] = m[4 + i]; s.U[i] = m[8 + i]; s.pos[i] = m[12 + i]; }
    // screen right = forward x up (z-up world), never mirrored whatever sign the game keeps in row 0
    s.R[0] = s.F[1] * s.U[2] - s.F[2] * s.U[1]; s.R[1] = s.F[2] * s.U[0] - s.F[0] * s.U[2]; s.R[2] = s.F[0] * s.U[1] - s.F[1] * s.U[0];
    auto len = [](const float* a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); };
    const float lr = len(s.R), lu = len(s.U), lf = len(s.F);
    if (!(lr > 0.9f && lr < 1.1f && lu > 0.9f && lu < 1.1f && lf > 0.9f && lf < 1.1f)) return false;
    if (!isfinite(s.pos[0]) || !isfinite(s.pos[1]) || !isfinite(s.pos[2]) || fabsf(s.pos[0]) > 1e5f || fabsf(s.pos[1]) > 1e5f) return false;
    const float fov = (g.fov && *g.fov > 10.f && *g.fov < 170.f) ? *g.fov : 70.f;
    const float asp = (g.aspect && *g.aspect > 0.5f && *g.aspect < 4.f) ? *g.aspect : 16.f / 9.f;
    s.tanX = tanf(fov * 0.5f * 3.14159265f / 180.f); s.tanY = s.tanX / asp;
    if (g.vecToSun && g.sunIdx && *g.sunIdx >= 0 && *g.sunIdx < 16)
    { const float* v = g.vecToSun + *g.sunIdx * 3; if (isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2])) { s.sun[0] = v[0]; s.sun[1] = v[1]; s.sun[2] = v[2]; } }
    if (sky6)
    {
        bool ok = true; for (int i = 0; i < 6; ++i) if (sky6[i] < 0 || sky6[i] > 255) ok = false;
        if (ok) { for (int i = 0; i < 3; ++i) { s.skyTop[i] = sky6[i] / 255.f; s.skyBot[i] = sky6[3 + i] / 255.f; } s.skyOk = true; }
    }
    s.wind = g.wind && isfinite(*g.wind) ? fminf(fmaxf(*g.wind, 0.f), 1.5f) : 0.2f;
    s.rain = g.rain && isfinite(*g.rain) ? fminf(fmaxf(*g.rain, 0.f), 1.f) : 0.f;
    if (g.windDir) { float x = g.windDir[0], y = g.windDir[1], l = sqrtf(x * x + y * y); if (isfinite(l) && l > 1e-3f) { s.windDir[0] = x / l; s.windDir[1] = y / l; } }
    const bool paused = (g.userPause && *g.userPause) || (g.codePause && *g.codePause);
    if (!paused)
    {
        if (dt > 0.1f) dt = 0.1f; if (dt < 0.f) dt = 0.f;
        const float v = g.cfg.speed * (4.f + 18.f * s.wind);       // metres per second
        g.off[0] += s.windDir[0] * v * dt; g.off[1] += s.windDir[1] * v * dt;
        if (fabsf(g.off[0]) > 50000.f) g.off[0] = 0.f; if (fabsf(g.off[1]) > 50000.f) g.off[1] = 0.f;
        g.t += dt;
    }
    s.valid = true;
    std::lock_guard<std::mutex> l(g.mx); g.pending = s;
    return true;
}

static const char* const kVS =
    "attribute vec2 aPos; varying vec2 vUV;\n"
    "void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";

// 1.6.8: the composite is drawn at the far plane with depth test LEQUAL: it only lands where nothing was drawn yet (the sky), so
// the clouds can never cover a building, tree, car or CJ - also when the hook point is after some of the world (CClouds::Render)
static const char* const kVSComp =
    "attribute vec2 aPos; varying vec2 vUV;\n"
    "void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 1.0, 1.0); }\n";

static const char* const kFSHead =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
    "varying vec2 vUV;\n"
    "uniform vec3 uR; uniform vec3 uU; uniform vec3 uF;\n"
    "uniform vec4 uCam;   // camera position, time\n"
    "uniform vec4 uProj;  // tan(fov/2) x / y, base height, thickness\n"
    "uniform vec4 uSun;   // vector to the sun, elevation\n"
    "uniform vec4 uOpt;   // coverage, density, opacity, rain\n"
    "uniform vec4 uWind;  // drift offset xy (m)\n"
    "uniform vec3 uTop; uniform vec3 uBot; uniform vec3 uSunCol;\n";

static const char* const kFSBody =
    "float h2(vec2 p){ p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }\n"
    "float vn(vec2 p){ vec2 i = floor(p); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
    "  return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }\n"
    "float fbm(vec2 p){ float a = 0.5; float s = 0.0; for (int i = 0; i < 4; i++) { s += a * vn(p); p = p * 2.03 + vec2(17.1, 9.2); a *= 0.5; } return s; }\n"
    "float cov(vec2 xy){\n"
    "  vec2 q = (xy + uWind.xy) * 0.0016;\n"
    "  float n = fbm(q + vec2(uCam.w * 0.004, 0.0));\n"
    "  float holes = vn((xy + uWind.xy * 0.6) * 0.00042);\n"
    "  float c = n * (0.55 + 0.9 * holes) - (1.05 - uOpt.x * 0.9 - uOpt.w * 0.35);\n"
    "  return clamp(c * 2.6, 0.0, 1.0);\n"
    "}\n"
    "float dens(vec3 p){ float h = clamp((p.z - uProj.z) / uProj.w, 0.0, 1.0); return cov(p.xy) * clamp(h * (1.0 - h) * 4.5, 0.0, 1.0); }\n"
    "void main(){\n"
    "  vec2 ndc = vUV * 2.0 - 1.0;\n"
    "  vec3 d = normalize(uF + uR * (ndc.x * uProj.x) + uU * (ndc.y * uProj.y));\n"
    "  if (d.z < 0.015) { gl_FragColor = vec4(0.0); return; }\n"
    "  float t0 = max((uProj.z - uCam.z) / d.z, 0.0);\n"
    "  float t1 = (uProj.z + uProj.w - uCam.z) / d.z;\n"
    "  if (t1 <= 0.0 || t0 > 24000.0) { gl_FragColor = vec4(0.0); return; }\n"
    "  t1 = min(t1, t0 + 3000.0);\n"
    "  vec3 amb = mix(uBot, uTop, 0.6);\n"
    "  float T = 1.0; vec3 L = vec3(0.0);\n"
    "#if CL_STEPS == 0\n"
    "  vec3 p = uCam.xyz + d * mix(t0, t1, 0.5);\n"
    "  float s = cov(p.xy);\n"
    "  float ls = cov(p.xy + uSun.xy * 90.0);\n"
    "  float a = clamp(s * uOpt.y, 0.0, 1.0);\n"
    "  L = (amb * 0.6 + uSunCol * exp(-ls * 2.0) * 0.8) * a; T = 1.0 - a;\n"
    "#else\n"
    "  float dt = (t1 - t0) / float(CL_STEPS);\n"
    "  float jit = h2(gl_FragCoord.xy + fract(uCam.w) * 61.0);\n"
    "  for (int i = 0; i < CL_STEPS; i++) {\n"
    "    vec3 p = uCam.xyz + d * (t0 + (float(i) + jit) * dt);\n"
    "    float s = dens(p);\n"
    "    if (s > 0.002) {\n"
    "      float ls = dens(p + uSun.xyz * 110.0);\n"
    "      vec3 c = amb * (0.5 + 0.25 * (p.z - uProj.z) / uProj.w) + uSunCol * exp(-ls * 2.4) * 0.85;\n"
    "      float a = 1.0 - exp(-s * uOpt.y * dt * 0.010);\n"
    "      L += T * a * c; T *= 1.0 - a;\n"
    "      if (T < 0.03) break;\n"
    "    }\n"
    "  }\n"
    "#endif\n"
    "  float alpha = (1.0 - T) * smoothstep(0.015, 0.14, d.z) * exp(-t0 * 0.00005) * uOpt.z;\n"
    "  vec3 col = L / max(1.0 - T, 0.001);\n"
    "  col *= 1.0 - uOpt.w * 0.45;\n"
    "  gl_FragColor = vec4(col * alpha, alpha);\n"
    "}\n";

static const char* const kCompFS =
    "precision mediump float; varying vec2 vUV; uniform sampler2D uTex;\n"
    "void main(){ gl_FragColor = texture2D(uTex, vUV); }\n";

inline GLuint Compile(GLenum t, const char* a, const char* b, const char* c)
{
    GLuint s = glCreateShader(t); const char* src[3] = { a, b ? b : "", c ? c : "" };
    glShaderSource(s, 3, src, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512] = ""; glGetShaderInfoLog(s, sizeof(log), nullptr, log); for (char* q = log; *q; ++q) if (*q == '\n') *q = ' '; PS_FileLog("clouds: shader error: %s", log); glDeleteShader(s); return 0; }
    return s;
}
inline GLuint Link(const char* vs, const char* fsA, const char* fsB, const char* fsC)
{
    GLuint v = Compile(GL_VERTEX_SHADER, vs, nullptr, nullptr), f = Compile(GL_FRAGMENT_SHADER, fsA, fsB, fsC);
    if (!v || !f) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); return 0; }
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f); glBindAttribLocation(p, 0, "aPos"); glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(p); return 0; }
    return p;
}

inline bool EnsureGL(int w, int h)
{
    State& g = G();
    const int q = g.cfg.quality < 0 ? 0 : (g.cfg.quality > 2 ? 2 : g.cfg.quality);
    if (!g.prog || g.progQ != q)
    {
        if (g.prog) glDeleteProgram(g.prog);
        char def[64]; snprintf(def, sizeof(def), "#define CL_STEPS %d\n", q == 0 ? 0 : (q == 1 ? 5 : 8));
        g.prog = Link(kVS, def, kFSHead, kFSBody); g.progQ = q;
        if (!g.prog) { g.st.failed = true; PS_FileLog("clouds: shader could not be built on this GPU - clouds off"); return false; }
        GLuint p = g.prog;
        g.uR = glGetUniformLocation(p, "uR"); g.uU = glGetUniformLocation(p, "uU"); g.uF = glGetUniformLocation(p, "uF");
        g.uCam = glGetUniformLocation(p, "uCam"); g.uProj = glGetUniformLocation(p, "uProj"); g.uSun = glGetUniformLocation(p, "uSun");
        g.uOpt = glGetUniformLocation(p, "uOpt"); g.uWind = glGetUniformLocation(p, "uWind");
        g.uTop = glGetUniformLocation(p, "uTop"); g.uBot = glGetUniformLocation(p, "uBot"); g.uSunCol = glGetUniformLocation(p, "uSunCol");
        PS_FileLog("clouds: shader built (quality %d = %s)", q, q == 0 ? "flat layer" : (q == 1 ? "5 ray-march steps" : "8 ray-march steps"));
    }
    if (!g.comp)
    {
        g.comp = Link(kVSComp, kCompFS, nullptr, nullptr);
        if (!g.comp) { g.st.failed = true; return false; }
        g.cuTex = glGetUniformLocation(g.comp, "uTex");
    }
    const int tw = (w + 1) / 2, th = (h + 1) / 2;
    if (!g.fbo || g.tw != tw || g.th != th)
    {
        if (!g.tex) glGenTextures(1, &g.tex);
        glBindTexture(GL_TEXTURE_2D, g.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (!g.fbo) glGenFramebuffers(1, &g.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { g.st.failed = true; PS_FileLog("clouds: render target incomplete - clouds off"); return false; }
        g.tw = tw; g.th = th;
        PS_FileLog("clouds: half-resolution target %dx%d", tw, th);
    }
    return true;
}

inline void Mix3(float* o, const float* a, const float* b, float t) { for (int i = 0; i < 3; ++i) o[i] = a[i] + (b[i] - a[i]) * t; }

// render thread, at the queue position right after the sky gradient. Draws into the bound framebuffer / viewport.
inline void Render()
{
    State& g = G();
    if (!g.cfg.on || g.st.failed || g.cfg.opacity <= 0.01f) return;
    { std::lock_guard<std::mutex> l(g.mx); if (!g.pending.valid) { ++g.st.skipped; return; } g.cur = g.pending; }
    const Snap& s = g.cur;
    PSGLState gs; gs.Save();
    GLint fb = 0, vp[4] = { 0, 0, 0, 0 };
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb); glGetIntegerv(GL_VIEWPORT, vp);
    if (vp[2] < 64 || vp[3] < 64 || !EnsureGL(vp[2], vp[3])) { gs.Restore(); ++g.st.skipped; return; }
    // sun colour by elevation: day white-gold, sunset orange, night faint blue moonlight
    const float e = s.sun[2];
    const float day[3] = { 1.00f, 0.97f, 0.90f }, dusk[3] = { 1.00f, 0.55f, 0.30f }, night[3] = { 0.10f, 0.12f, 0.18f };
    float sc[3];
    if (e > 0.25f) memcpy(sc, day, sizeof(sc));
    else if (e > 0.0f) Mix3(sc, dusk, day, e / 0.25f);
    else Mix3(sc, dusk, night, fminf(-e / 0.12f, 1.f));
    float top[3], bot[3];
    if (s.skyOk) { memcpy(top, s.skyTop, sizeof(top)); memcpy(bot, s.skyBot, sizeof(bot)); }
    else { const float dt_[3] = { 0.35f, 0.55f, 0.85f }, db[3] = { 0.7f, 0.8f, 0.9f }; memcpy(top, dt_, sizeof(top)); memcpy(bot, db, sizeof(bot)); }
    const float rainK = 1.f - 0.5f * s.rain;
    for (int i = 0; i < 3; ++i) { sc[i] *= rainK; }
    glBindFramebuffer(GL_FRAMEBUFFER, g.fbo); glViewport(0, 0, g.tw, g.th);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(g.prog);
    glUniform3f(g.uR, s.R[0], s.R[1], s.R[2]); glUniform3f(g.uU, s.U[0], s.U[1], s.U[2]); glUniform3f(g.uF, s.F[0], s.F[1], s.F[2]);
    glUniform4f(g.uCam, s.pos[0], s.pos[1], s.pos[2], (float)fmod(g.t, 3600.0));
    glUniform4f(g.uProj, s.tanX, s.tanY, 650.f, 420.f);     // 1.6.8: base 650 m (above most hills), 420 m thick
    glUniform4f(g.uSun, s.sun[0], s.sun[1], s.sun[2], e);
    glUniform4f(g.uOpt, g.cfg.coverage, 1.0f + 0.6f * s.rain, g.cfg.opacity, s.rain);
    glUniform4f(g.uWind, g.off[0], g.off[1], 0.f, 0.f);
    glUniform3f(g.uTop, top[0], top[1], top[2]); glUniform3f(g.uBot, bot[0], bot[1], bot[2]); glUniform3f(g.uSunCol, sc[0], sc[1], sc[2]);
    static const float kTri[6] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    for (int i = 1; i < 8; ++i) glDisableVertexAttribArray(i);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, kTri);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // composite over the sky
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb); glViewport(vp[0], vp[1], vp[2], vp[3]);
    GLint oldDepthFunc = GL_LESS; glGetIntegerv(GL_DEPTH_FUNC, &oldDepthFunc);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glUseProgram(g.comp); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.tex); glUniform1i(g.cuTex, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthFunc((GLenum)oldDepthFunc);
    int errs = 0; while (glGetError() != GL_NO_ERROR) ++errs;
    gs.Restore();
    if (errs > 4) { g.st.failed = true; PS_FileLog("clouds: GL errors (%d) - clouds off", errs); return; }
    ++g.st.drawn; g.st.ready = true;
    if (g.st.drawn == 1) PS_FileLog("clouds: first frame drawn (viewport %dx%d, fbo %d, sun elevation %.2f, sky colours %s)", vp[2], vp[3], fb, e, s.skyOk ? "from the game" : "default");
}

inline void ContextLost() { State& g = G(); g.prog = g.comp = g.fbo = g.tex = 0; g.tw = g.th = 0; g.progQ = -1; g.st.failed = false; }

} // namespace psclouds
