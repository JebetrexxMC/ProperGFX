#include "../common/ps_otherfx.h"   // 1.6.31 StormLight
#include <cmath>
#include "ps_dynshadow.h"
#include "ps_lightdir.h"
#include "ps_replay_guard.h"
#include "ps_log.h"
#include "ps_wind.h"
#include "ps_pedcast.h"
#include <GLES2/gl2ext.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <string>
#include <time.h>

namespace {

const int   kMaxDraws = 6000;
const int   kMaxCache = 8000;
#ifndef GL_GREATER
#define GL_GREATER 0x0204
#endif
const float kDepthRange = 220.f;              // half-extent of the light frustum along the sun direction (metres)

struct PInfo { GLint env = -1; GLint obj = -1, bones = -1, cam = -1, dir = -1, aPos = -1, aUV = -1, view = -1, proj = -1; bool discard = false, srcKnown = false; int wind = 0; };
struct Attr  { GLint size = 0, type = 0, norm = 0, stride = 0; uintptr_t ptr = 0; GLuint vbo = 0; };
struct VAttr { Attr pos, uv; bool ok = false; };
// 1.4.6: alphaRef = alpha-test threshold (0 = solid), *Gen = buffer generation at capture (bumped by the game's glBufferData / SubData / Delete)
struct Draw  { GLuint ibo = 0, tex = 0; GLenum mode = GL_TRIANGLES; GLsizei count = 0; uintptr_t off = 0; Attr pos, uv; float obj[16]; GLint fbo = 0;
               float alphaRef = 0.f; int wind = 0; uint32_t vboGen = 0, iboGen = 0, uvGen = 0; int maxIdx = -1; bool cacheable = false; bool caster = true; };   // 1.6.32 caster false = camera depth only (cars)
// A shadow caster remembered across frames. The game only draws what is in view, so a building behind you would stop casting into the view the moment you turn;
// anything seen at the same place in two capture frames is treated as static and keeps casting while it is out of view.
struct CEntry { Draw d; uint64_t key = 0; double seen = 0; int hits = 0, miss = 0; uint32_t seenCapture = 0; GLint vboSize = 0, iboSize = 0; bool dead = false, temp = false; float dist2 = 0.f; };
struct FboInfo { GLint id = 0; int n = 0; float cam[3] = {0, 0, 0}; float view[16], proj[16]; bool haveCam = false, haveVP = false, vpWeak = false; };   // 1.6.32 vpWeak: first view, eye not checked (fallback)

struct Prog { GLuint id = 0; GLint uLVP = -1, uObj = -1, uTex = -1, uAlpha = -1, uUvScale = -1, uWindA = -1, uWindB = -1, uWind = -1; };

struct ShadowState
{
    PSSettings s;                // copy of the user settings
    int level = 0;
    bool enabled = false, capturing = false, failed = false, noHighp = false;
    uint32_t frame = 0, frameId = 1;
    // capture
    std::vector<Draw> draws;
    std::vector<FboInfo> fbos;                         // per render target seen during the capture frame (the main scene = the one with the most world draws)
    std::vector<CEntry*> list; uint32_t captureId = 0;
    GLint mainFbo = 0;                                 // 1.6.19: render target of the main scene (ped casters drawn into it only)
    std::vector<CEntry> temp;                          // 1.4.6: this capture's non-cacheable casters (dynamic buffers)
    const int* atFunc = nullptr; const float* atRef = nullptr; bool bufTracking = false;
    std::unordered_map<GLuint, PInfo> progs;
    std::unordered_map<uint64_t, VAttr> vcache;
    float cam[3] = {0, 0, 0}, dir[3] = {0, 0, 1}; bool haveCam = false, haveDir = false;
    // sun smoothing
    float sun[3] = {0, 0, 1}; bool haveSun = false;
    float sunUsed[3] = {0, 0, 1}; bool haveSunUsed = false; int sunMiss = 0;   // 1.6.2 flicker fix: stepped light direction + hold on a missing sun
    float hint[3] = {0, 0, 1}; bool hintValid = false;      // game's CTimeCycle sun vector (set by main.cpp every frame)
    float tcMul = 1.f; bool tcValid = false;
    int   logTick = 0;
    // GPU objects
    Prog rp; GLuint fbo = 0, colorTex = 0, depthRb = 0; int res = 0;
    // 1.6.1 camera depth pass for the real depth of field (GLES2 has no readable scene depth)
    bool depthWanted = false, shadowFrame = false, depthFailed = false, depthService = false;
    GLuint camProg = 0, camFbo = 0, camTex = 0, camRb = 0; int camW = 0, camH = 0; GLint cuView = -1, cuProj = -1, cuObj = -1, cuTex = -1, cuAlpha = -1, cuUv = -1;
    // result for the receivers
    bool ready = false; float lvp[16] = {0}; float biasNorm = 0.f, texel = 0.f, fade = 0.f;
    float R1 = 60.f, camLS[3] = {0, 0, 0}, backface = 0.f;
    // 1.6.15 far map (cascade 2, Real Shadow Sun / ZyZ style): same light rotation, bigger square around the camera, redrawn every 2nd shadow frame
    GLuint fbo2 = 0, colorTex2 = 0, depthRb2 = 0; int res2 = 0; bool ready2 = false, farFailed = false;
    float lvp2[16] = {0}; float bias2 = 0.f, texel2 = 0.f, R2 = 0.f, D2 = 0.f, farSun[3] = {0, 0, 0}; uint32_t farTick = 0; int drawn2 = 0;
    int glErrors = 0;
    int kind = 0; uint32_t tagged = 0;      // 1.6.15: entity tags (vehicle / ped) from CEntity::Render
    PSShadowStats stats;
};
ShadowState G;

// 1.4.6 buffer generations (see the 64-bit tree): a remembered caster dies when the game rewrites / frees its buffers = no ghost shadows
struct BufInfo { uint32_t gen = 0, lastFrame = 0; uint16_t hot = 0; };
std::vector<BufInfo> g_buf; std::unordered_map<GLuint, BufInfo> g_bufBig;
BufInfo* Buf(GLuint id, bool create)
{
    if (id < (1u << 18)) { if (id >= g_buf.size()) { if (!create) return nullptr; g_buf.resize(((size_t)id + 4096) & ~(size_t)4095); } return &g_buf[id]; }
    auto it = g_bufBig.find(id);
    if (it != g_bufBig.end()) return &it->second;
    return create ? &g_bufBig[id] : nullptr;
}
uint32_t BufGen(GLuint id) { const BufInfo* b = Buf(id, false); return b ? b->gen : 0u; }
bool BufHot(GLuint id) { const BufInfo* b = Buf(id, false); return b && b->hot >= 3 && G.frame - b->lastFrame < 600; }
void BufTouch(GLuint id)
{
    if (!id) return;
    BufInfo* b = Buf(id, true);
    b->hot = (G.frame - b->lastFrame < 120 && b->gen) ? (uint16_t)(b->hot < 1000 ? b->hot + 1 : b->hot) : 1;
    b->lastFrame = G.frame; ++b->gen;
}

static const char* kRVS =
"attribute vec3 aPos; attribute vec4 aUV;\n"
"uniform mat4 uLightVP; uniform mat4 uObj; uniform float uUvScale;\n"
"uniform vec4 uWindA; uniform vec4 uWindB; uniform float uWind;\n"
"varying vec2 vUV;\n"
"void main(){ vUV = aUV.xy * uUvScale; vec4 wp = uObj * vec4(aPos, 1.0);\n"
// 1.6.18: the same wind sway the game's tree / plant / flag shader got (common/ps_wind.h PatchVertex), so the shadow moves with the leaves
"  if (uWind > 0.5) {\n"
"    float t = uWindA.x; float ph = dot(uObj[3].xy, vec2(0.071, 0.113));\n"
"    float sw = sin(t * 0.9 + ph) * 0.55 + sin(t * 1.7 + ph * 1.3) * 0.3;\n"
"    float lean = 0.35 + 0.45 * uWindA.w;\n"
"    float fl = sin(t * 6.3 + dot(aPos, vec3(2.1, 1.7, 2.9))) * 0.6 + sin(t * 9.7 + dot(aPos.yx, vec2(3.3, 2.2))) * 0.4;\n"
"    float bend; float flex; float h = clamp(aPos.z * 0.08, 0.0, 1.0);\n"
"    if (uWind < 1.5) { bend = h * h * 0.35; flex = smoothstep(0.45, 2.2, length(aPos.xy)) * clamp(aPos.z * 0.3, 0.0, 1.0); }\n"
"    else if (uWind < 2.5) { bend = h * h * 0.22; flex = 0.0; }\n"
"    else if (uWind < 3.5) { bend = pow(clamp(aPos.z * 0.6, 0.0, 1.0), 1.5); flex = bend * 0.6; }\n"
"    else { float r = clamp(length(aPos.xy) * 0.4, 0.0, 1.0); bend = r * 0.5; flex = r * 1.3; }\n"
"    vec2 d = (uWindB.xy * (lean + sw) + vec2(-uWindB.y, uWindB.x) * sw * 0.3) * bend * uWindA.y;\n"
"    wp.xyz += vec3(d, 0.0) + vec3(uWindB.xy * 0.6 + vec2(-uWindB.y, uWindB.x) * 0.4, 0.5) * (fl * flex * uWindA.y * uWindA.z);\n"
"  }\n"
"  gl_Position = uLightVP * wp; }\n";

static const char* kRFS =
"#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
"uniform sampler2D uTex; uniform float uAlpha; varying vec2 vUV;\n"
"void main(){\n"
// 1.6.18: -1 mip bias: the shadow map sees a leaf card from far away, so the blurred small mips washed the leaf cut-outs into blobs
"  if (uAlpha > 0.0) { if (texture2D(uTex, vUV, -1.0).a < uAlpha) discard; }\n"
"  vec3 enc = fract(gl_FragCoord.z * vec3(1.0, 255.0, 65025.0));\n"
"  enc -= enc.yzz * vec3(1.0/255.0, 1.0/255.0, 0.0);\n"
"  gl_FragColor = vec4(enc, 1.0);\n"
"}\n";

double NowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
void Note(const char* t)
{
    snprintf(G.stats.note, sizeof(G.stats.note), "%s", t);
    // 1.6.4: every change of the shadow state goes to tyfmcgfx_log.txt too (max 40 per launch), so a log shows WHY shadows are missing
    static char s_last[96] = ""; static int s_n = 0;
    // 1.6.7: notes with live numbers ("... 532 calls all rejected ...") are compared by their first 30 characters, so they are not
    // logged every frame; the periodic "shadows:" status line carries the numbers
    if (s_n < 40 && strncmp(s_last, t, 30) != 0) { snprintf(s_last, sizeof(s_last), "%s", t); ++s_n; PS_FileLog("dynamic shadow: %s", t); }
}

bool Compile(GLuint& out, GLenum type, const char* src)
{
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof(log), nullptr, log); PS_Log("shadow shader failed: %s", log); glDeleteShader(s); return false; }
    out = s; return true;
}

bool EnsureProgram()
{
    if (G.rp.id) return true;
    // the shadow lookup needs highp floats in fragment shaders; if the GPU has none, shadows stay off
    GLint range[2] = {0, 0}, prec = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &prec);
    if (prec == 0) { G.noHighp = true; Note("GPU has no highp in fragment shaders - shadows disabled"); return false; }
    GLuint v = 0, f = 0;
    if (!Compile(v, GL_VERTEX_SHADER, kRVS) || !Compile(f, GL_FRAGMENT_SHADER, kRFS)) { G.failed = true; Note("shadow shader compile failed"); return false; }
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, "aUV");
    glLinkProgram(p); glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(p); G.failed = true; Note("shadow program link failed"); return false; }
    G.rp.id = p; G.rp.uLVP = glGetUniformLocation(p, "uLightVP"); G.rp.uObj = glGetUniformLocation(p, "uObj");
    G.rp.uTex = glGetUniformLocation(p, "uTex"); G.rp.uAlpha = glGetUniformLocation(p, "uAlpha"); G.rp.uUvScale = glGetUniformLocation(p, "uUvScale");
    G.rp.uWindA = glGetUniformLocation(p, "uWindA"); G.rp.uWindB = glGetUniformLocation(p, "uWindB"); G.rp.uWind = glGetUniformLocation(p, "uWind");
    return true;
}

bool MakeTarget(GLuint& fbo, GLuint& tex, GLuint& rb, int& cur, int res, GLenum unit)
{
    if (fbo && cur == res) return true;
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (tex) glDeleteTextures(1, &tex);
    if (rb) glDeleteRenderbuffers(1, &rb);
    fbo = tex = rb = 0; cur = 0;
    glGenTextures(1, &tex);
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, res, res, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, res, res);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    cur = res;
    if (st != GL_FRAMEBUFFER_COMPLETE) { PS_Log("shadow FBO %d incomplete 0x%x", res, st);
        if (res > 512) return MakeTarget(fbo, tex, rb, cur, res / 2, unit);   // 1.6.11: smaller map instead of switching Shadow off
        cur = 0; return false; }
    return true;
}

bool EnsureTarget(int res)
{
    if (MakeTarget(G.fbo, G.colorTex, G.depthRb, G.res, res, GL_TEXTURE3)) return true;
    G.failed = true; Note("shadow render target unsupported"); return false;
}

PInfo& GetProg(GLuint prog)
{
    auto it = G.progs.find(prog);
    if (it != G.progs.end()) return it->second;
    PInfo pi;
    pi.obj = glGetUniformLocation(prog, "ObjMatrix");
    pi.bones = glGetUniformLocation(prog, "Bones");
    // 1.6.11: skinned meshes (CJ, peds) are never casters - also when a modded / ported shader names its bone data differently.
    //   A skinned mesh replayed without its bones is CJ in his bind pose at the wrong place = the "own shadow flickering".
    if (pi.bones < 0) { const char* kb[] = { "BoneMatrices", "BoneToLocal", "Bone" }; for (const char* n : kb) if ((pi.bones = glGetUniformLocation(prog, n)) >= 0) break; }
    if (pi.bones < 0 && (glGetAttribLocation(prog, "BoneWeight") >= 0 || glGetAttribLocation(prog, "BoneIndices") >= 0 || glGetAttribLocation(prog, "BoneWeights") >= 0)) pi.bones = 0x7fff;
    pi.env = glGetUniformLocation(prog, "EnvMapCoefficient");     // 1.6.9: vehicle paint shader
    pi.cam = glGetUniformLocation(prog, "CameraPosition");
    pi.dir = glGetUniformLocation(prog, "DirLightDirection");
    pi.aPos = glGetAttribLocation(prog, "Position");
    pi.aUV = glGetAttribLocation(prog, "TexCoord0");
    pi.view = glGetUniformLocation(prog, "ViewMatrix");
    pi.proj = glGetUniformLocation(prog, "ProjMatrix");
    {   // 1.4.6: does the game's fragment shader alpha-test (discard)?
        GLuint sh[4] = {0, 0, 0, 0}; GLsizei n = 0;
        glGetAttachedShaders(prog, 4, &n, sh);
        for (GLsizei i = 0; i < n; ++i)
        {
            GLint type = 0, len = 0; glGetShaderiv(sh[i], GL_SHADER_TYPE, &type);
            if (type != GL_FRAGMENT_SHADER && type != GL_VERTEX_SHADER) continue;
            glGetShaderiv(sh[i], GL_SHADER_SOURCE_LENGTH, &len);
            if (len <= 1 || len > (1 << 20)) continue;
            std::string src((size_t)len, '\0'); GLsizei got = 0;
            glGetShaderSource(sh[i], len, &got, &src[0]);
            if (got <= 0) continue;
            if (type == GL_FRAGMENT_SHADER) { pi.srcKnown = true; pi.discard = src.find("discard") != std::string::npos; continue; }
            // 1.6.18: which wind sway did common/ps_wind.h add to this vertex shader? The caster pass repeats it.
            if (src.find("PS_WindA") == std::string::npos) continue;
            if (src.find("ps_bend = ps_h * ps_h * 0.35") != std::string::npos) pi.wind = 1;          // tree leaves
            else if (src.find("ps_bend = ps_h * ps_h * 0.22") != std::string::npos) pi.wind = 2;     // rigid trunk
            else if (src.find("pow(clamp(Position.z * 0.6") != std::string::npos) pi.wind = 3;       // grass / plants
            else if (src.find("ps_r = clamp(length(Position.xy)") != std::string::npos) pi.wind = 4; // flags / cables
        }
        while (glGetError() != GL_NO_ERROR) {}
    }
    return G.progs.emplace(prog, pi).first->second;
}

void QueryAttr(GLint loc, Attr& a)
{
    GLint en = 0, buf = 0; GLvoid* p = nullptr;
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &en);
    if (!en) { a = Attr(); return; }
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a.size);
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a.type);
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a.norm);
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a.stride);
    glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buf);
    glGetVertexAttribPointerv(loc, GL_VERTEX_ATTRIB_ARRAY_POINTER, &p);
    a.vbo = (GLuint)buf; a.ptr = (uintptr_t)p;
}

inline float Dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Norm3(float* v) { float l = sqrtf(Dot3(v, v)); if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; } }
inline void Cross3(const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
inline float Smooth(float a, float b, float x) { float t = x < a ? 0.f : (x > b ? 1.f : (x - a) / (b - a)); return t * t * (3.f - 2.f * t); }


uint64_t DrawKey(const Draw& d)
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
    mix(d.pos.vbo); mix(d.ibo); mix((uint64_t)d.off); mix((uint64_t)d.count); mix((uint64_t)d.mode);
    for (int i : { 12, 13, 14 }) mix((uint64_t)(int64_t)lroundf(d.obj[i] * 50.f));              // 2 cm grid: the same mesh instanced elsewhere is a different caster
    for (int i : { 0, 1, 4, 5 })  mix((uint64_t)(int64_t)lroundf(d.obj[i] * 100.f));
    return h;
}

// 1.6.13 Dynamic Shadow: ONLY this frame's draws are cast (the old cross-frame caster cache is gone - it was the source of stale /
// ghost / popping casters). Sorted nearest first so the per-preset caster budget always drops the same far casters.
void Commit()
{
    G.list.clear(); G.temp.clear(); G.haveCam = false;
    FboInfo* main = nullptr;
    for (FboInfo& f : G.fbos) if (!main || f.n > main->n) main = &f;
    if (!main) return;
    G.stats.otherTargets = 0;
    for (const FboInfo& f : G.fbos) if (&f != main) G.stats.otherTargets += f.n;
    if (main->haveCam) { memcpy(G.cam, main->cam, sizeof(G.cam)); G.haveCam = true; }
    G.mainFbo = main->id;
    ++G.captureId;
    G.temp.reserve(G.draws.size());
    for (const Draw& d : G.draws)
    {
        if (d.fbo != main->id || !d.caster) continue;
        G.temp.emplace_back(); CEntry& e = G.temp.back();
        e.d = d; e.seenCapture = G.captureId; e.temp = true;
        const float dx = d.obj[12] - G.cam[0], dy = d.obj[13] - G.cam[1], dz = d.obj[14] - G.cam[2];
        e.dist2 = dx * dx + dy * dy + dz * dz;
    }
    G.list.reserve(G.temp.size());
    for (CEntry& e : G.temp) G.list.push_back(&e);
    std::stable_sort(G.list.begin(), G.list.end(), [](const CEntry* a, const CEntry* b) { return a->dist2 < b->dist2; });
    G.stats.cacheSize = 0; G.stats.cacheKept = 0;
}

// 1.6.15: one caster pass into the bound target (used for the near and the far map)
int DrawCasters(const float vp[16], float R, int budget, int& rej, int& errs)
{
    GLuint curVbo = 0xffffffffu, curIbo = 0xffffffffu, curTex = 0xffffffffu, curUvVbo = 0xffffffffu; int curWind = -1;
    bool uvOn = false;
    std::unordered_map<GLuint, GLint> iboSize, vboSize;
    const float reach = R * 1.5f + 160.f;                      // objects can be large: generous distance cull
    int drawn = 0, fromCache = 0;
    // 1.6.13 light-space cull: a caster whose origin is far outside the shadow map square cannot throw a shadow into it
    // 1.6.15: 120 m margin (was 80): tall buildings / hills just outside the square cast long shadows into it
    const float lsLim = 1.f + 120.f / (R > 10.f ? R : 10.f);
    psrg::IsolateAttribs(1, 8);                                  // 1.6.1: the game's other attributes must not be fetched for our draws
    for (CEntry* ep : G.list)
    {
        CEntry& e = *ep; const Draw& d = e.d;
        if (drawn >= budget) break;
        const bool fresh = e.seenCapture == G.captureId;           // drawn by the game this frame (otherwise: remembered)
        const float dx = d.obj[12] - G.cam[0], dy = d.obj[13] - G.cam[1], dz = d.obj[14] - G.cam[2];
        if (dx * dx + dy * dy + dz * dz > reach * reach) { ++rej; ++G.stats.rejDistance; continue; }
        {
            const float lx = vp[0] * d.obj[12] + vp[4] * d.obj[13] + vp[8] * d.obj[14] + vp[12];
            const float ly = vp[1] * d.obj[12] + vp[5] * d.obj[13] + vp[9] * d.obj[14] + vp[13];
            if (fabsf(lx) > lsLim || fabsf(ly) > lsLim) { ++rej; ++G.stats.rejDistance; continue; }
        }
        if (G.bufTracking && (BufGen(d.pos.vbo) != d.vboGen || BufGen(d.ibo) != d.iboGen || (d.uv.vbo && BufGen(d.uv.vbo) != d.uvGen)))
        { ++rej; ++G.stats.rejStale; if (!e.temp) e.dead = true; continue; }      // the buffer now holds something else
        if (!glIsBuffer(d.pos.vbo) || !glIsBuffer(d.ibo)) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
        if (d.ibo != curIbo) { glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.ibo); curIbo = d.ibo; }
        auto it = iboSize.find(d.ibo);
        if (it == iboSize.end()) { GLint sz = 0; glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); it = iboSize.emplace(d.ibo, sz).first; }
        if ((long long)d.off + (long long)d.count * 2 > it->second) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }      // stale / re-uploaded buffer: never read out of range
        if (d.pos.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.pos.vbo); curVbo = d.pos.vbo; }
        auto vt = vboSize.find(d.pos.vbo);
        if (vt == vboSize.end()) { GLint sz = 0; glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); vt = vboSize.emplace(d.pos.vbo, sz).first; }
        // a remembered caster whose buffers changed size was freed / re-used by the game for something else: forget it
        if (fresh) { e.vboSize = vt->second; e.iboSize = it->second; }
        else if (e.vboSize != vt->second || e.iboSize != it->second) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
        // 1.6.1: every index of the draw must address a vertex inside the position buffer (1.6.0 crashed in the driver's vertex fetch)
        if (d.maxIdx == -2 || (d.maxIdx >= 0 && !psrg::AttrFits(d.pos.ptr, d.pos.stride, d.pos.size, d.pos.type, d.maxIdx, vt->second))) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
        if (d.maxIdx < 0 && !fresh && !G.bufTracking) { ++rej; ++G.stats.rejStale; continue; }   // unknown indices + no buffer tracking: only what the game drew this capture
        const bool cut = d.alphaRef > 0.f;
        if (cut && (!d.tex || !d.uv.vbo || d.uv.size <= 0 || (!fresh && !glIsTexture(d.tex)))) { ++rej; ++G.stats.rejStale; if (!fresh) e.dead = true; continue; }
        if (cut && d.uv.vbo != d.pos.vbo)
        {   // 1.6.1: the uv buffer is checked like the position buffer
            if (!glIsBuffer(d.uv.vbo)) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
            auto ut = vboSize.find(d.uv.vbo);
            if (ut == vboSize.end()) { glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); curVbo = d.uv.vbo; GLint sz = 0; glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); ut = vboSize.emplace(d.uv.vbo, sz).first; }
            if (!psrg::AttrFits(d.uv.ptr, d.uv.stride, d.uv.size, d.uv.type, d.maxIdx, ut->second)) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
            if (d.pos.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.pos.vbo); curVbo = d.pos.vbo; }
        }
        else if (cut && !psrg::AttrFits(d.uv.ptr, d.uv.stride, d.uv.size, d.uv.type, d.maxIdx, vt->second)) { ++rej; ++G.stats.rejStale; e.dead = true; continue; }
        glVertexAttribPointer(0, d.pos.size, d.pos.type, d.pos.norm != 0, d.pos.stride, (const void*)d.pos.ptr);
        glEnableVertexAttribArray(0);
        float alpha = 0.f, uvScale = 1.f;
        if (cut)
        {
            if (d.uv.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); curVbo = d.uv.vbo; }
            glVertexAttribPointer(1, d.uv.size, d.uv.type, d.uv.norm != 0, d.uv.stride, (const void*)d.uv.ptr);
            glEnableVertexAttribArray(1); uvOn = true;
            if ((d.uv.type == GL_SHORT || d.uv.type == GL_UNSIGNED_SHORT) && !d.uv.norm) uvScale = 1.f / 512.f;   // the game divides by 512.0
            if (d.tex != curTex) { glBindTexture(GL_TEXTURE_2D, d.tex); curTex = d.tex; }
            alpha = d.alphaRef;
        }
        else if (uvOn) { glDisableVertexAttribArray(1); uvOn = false; }
        glUniform1f(G.rp.uAlpha, alpha);
        glUniform1f(G.rp.uUvScale, uvScale);
        glUniformMatrix4fv(G.rp.uObj, 1, GL_FALSE, d.obj);
        if (d.wind != curWind) { glUniform1f(G.rp.uWind, (float)d.wind); curWind = d.wind; }
        glDrawElements(d.mode, d.count, GL_UNSIGNED_SHORT, (const void*)d.off);
        ++drawn; if (!fresh) ++fromCache;
        if ((drawn & 255) == 0) { if (glGetError() != GL_NO_ERROR) ++errs; }
    }
    (void)fromCache;
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    return drawn;
}

void BeginTarget(GLuint fbo, int res, const float vp[16])
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, res, res);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_DITHER);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(1.f, 1.f, 1.f, 1.f); glClearDepthf(1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(G.rp.id);
    glUniformMatrix4fv(G.rp.uLVP, 1, GL_FALSE, vp);
    glUniform1i(G.rp.uTex, 0);
    {   // 1.6.18: this frame's wind (time, strength, gusts, direction) for the leaves / grass / flags that sway
        const pswind::State& w = pswind::G();
        glUniform4f(G.rp.uWindA, w.uA[0].load(), w.uA[1].load(), w.uA[2].load(), w.uA[3].load());
        glUniform4f(G.rp.uWindB, w.uB[0].load(), w.uB[1].load(), w.uB[2].load(), w.uB[3].load());
        glUniform1f(G.rp.uWind, 0.f);
    }
    glActiveTexture(GL_TEXTURE0);
}

float BiasNorm(float R, int res, float elev, float D)
{
    const float texelWorld = 2.f * R / (float)res;
    // receivers without derivatives (old GPUs) still need a bias that covers flat ground at the current sun height: texel * cot(elevation).
    // 1.6.15: smaller constant (was 0.12 + 1.3 texel); the shader adds a slope term and, with derivatives, uses 40 % of it + the
    //   receiver-plane gradient, so shadows start at the foot of the caster instead of a few decimetres away
    const float e = elev < 0.15f ? 0.15f : (elev > 1.f ? 1.f : elev);
    float cot = sqrtf(1.f - e * e) / e; if (cot > 4.5f) cot = 4.5f;
    const float biasMeters = (0.06f + texelWorld * (0.9f + 0.7f * cot)) * G.s.shadowBias;
    return biasMeters * (0.5f / D);
}

void Replay()
{
    G.stats.captured = (int)G.draws.size();
    if (G.draws.empty())
    {   // 1.6.7: say WHY - no draw call reached the capture at all, or every one of them was rejected (and for which reason)
        char n[200];
        if (!G.stats.seen) snprintf(n, sizeof(n), "no world draws captured: no draw call reached the capture (source %s)", G.stats.captureSource == 2 ? "glDrawElements" : "rqDrawIndexed");
        else snprintf(n, sizeof(n), "no world draws captured: %d calls all rejected (shader %d, no program %d, no depth write %d, blend %d, no IBO %d, format %d, mode %d, stale %d)",
                      G.stats.seen, G.stats.rejNoShaderInfo, G.stats.rejNoProgram, G.stats.rejNoDepthWrite, G.stats.rejBlend, G.stats.rejNoIndexBuffer, G.stats.rejVertexFormat, G.stats.rejMode, G.stats.rejStale);
        // 1.6.11: a loading / menu frame (only a handful of HUD / sky draws, none writes depth) is normal - status only, not logged,
        //   and the last shadow map stays published (no flicker)
        if (G.stats.seen < 50) snprintf(G.stats.note, sizeof(G.stats.note), "%s", n); else Note(n);
        return;
    }
    if (!G.haveCam) { Note("camera uniform not found"); return; }

    // ---- sun direction (toward the sun), low-passed so the clock-mod steps never pop ----
    // Preferred source: the game's own CTimeCycle sun vector (the one the sun disc / coronas use). Fallback: the directional-light uniform of the object shaders.
    float L[3]; int srcUsed = 0; bool held = false;
    {
        const bool hintOk = G.hintValid && Dot3(G.hint, G.hint) > 0.7f && Dot3(G.hint, G.hint) < 1.35f;
        const bool lightOk = G.haveDir && Dot3(G.dir, G.dir) > 0.25f;
        const int want = G.s.sunSource;                      // 0 auto, 1 time-cycle, 2 light uniform
        if ((want == 0 || want == 1) && hintOk)      { memcpy(L, G.hint, sizeof(L)); srcUsed = 1; }
        // 1.6.4: Auto no longer jumps to the light uniform for a few frames when the time-cycle vector drops out - the two directions
        //   differ, so every switch turned the light matrix and the shadows flickered / jumped. Hold the last time-cycle sun instead.
        else if (want == 0 && G.stats.sunSource == 1 && G.haveSun && G.sunMiss < 90 && !(lightOk && G.dir[2] <= 0.02f)) {   // a light below the horizon still wins (sunset)
                                                                                     memcpy(L, G.sun, sizeof(L)); srcUsed = 1; ++G.sunMiss; held = true; }
        else if ((want == 0 || want == 2) && lightOk) { memcpy(L, G.dir, sizeof(L)); srcUsed = 2; }
        else if (hintOk)                              { memcpy(L, G.hint, sizeof(L)); srcUsed = 1; }
        else if (lightOk)                             { memcpy(L, G.dir, sizeof(L)); srcUsed = 2; }
        // 1.6.2: a single frame without a sun vector used to switch the shadows off for that frame (= flicker): keep the last one for a while
        else if (G.haveSun && G.sunMiss < 90) { memcpy(L, G.sun, sizeof(L)); srcUsed = G.stats.sunSource; ++G.sunMiss; held = true; }
        else { L[0] = 0.45f; L[1] = -0.35f; L[2] = 0.82f; srcUsed = 0; held = true; Note("1.6.11: no sun vector from the game - fixed fallback sun, shadow stays on"); }

    }
    if (!held) G.sunMiss = 0;
    G.stats.sunSource = srcUsed;
    float len = sqrtf(Dot3(L, L));
    if (len < 0.5f || !std::isfinite(len)) { L[0] = 0.45f; L[1] = -0.35f; L[2] = 0.82f; len = 1.f; }   // 1.6.11: never switch Shadow off
    Norm3(L);
    // 1.6.25: a time jump (clock set from a menu / cheat / script, skip-wait, save load) snaps the sun at once. The low-pass used to sweep
    //   the shadows across the ground over a few seconds, like a time-lapse. Only the small per-minute clock steps are smoothed now.
    if (G.haveSun && Dot3(G.sun, L) < 0.99863f) { memcpy(G.sun, L, sizeof(L)); G.haveSunUsed = false; }
    if (!G.haveSun) { memcpy(G.sun, L, sizeof(L)); G.haveSun = true; }
    else
    {
        float k = G.s.sunSmoothing;
        for (int i = 0; i < 3; ++i) G.sun[i] += (L[i] - G.sun[i]) * k;
        Norm3(G.sun);
    }
    // 1.6.2 flicker fix: the smoothed sun moves a tiny bit EVERY frame (game clock), which rotated the light matrix every frame -
    //   the texel snapping only works for a fixed rotation, so shadow edges crawled / flickered. The matrix now uses a direction that
    //   only steps when the sun has moved by more than 0.4 degrees (a few seconds of game time).
    G.stats.sunElevation = G.sun[2];                          // the real sun (log)
    memcpy(G.stats.sunDir, G.sun, sizeof(G.sun));
    // 1.6.11: cast from the sun clamped to MinElevation..MaxElevation, from the moon at night - never "off" (Real Shadow Sun behaviour)
    pslight::Params lp; lp.minElevDeg = G.s.shadowMinElev; lp.maxElevDeg = G.s.shadowMaxElev; lp.moonMaxElevDeg = G.s.shadowMoonMaxElev;
    lp.night = G.s.shadowNight; lp.nightStrength = G.s.shadowNightStrength;
    const pslight::Result lr = pslight::FromSun(G.sun, lp);
    if (!G.haveSunUsed || Dot3(lr.dir, G.sunUsed) < 0.999976f) { memcpy(G.sunUsed, lr.dir, sizeof(lr.dir)); G.haveSunUsed = true; }
    const float elev = sinf(lr.elevDeg * 0.0174533f);         // bias uses the height the shadow is really cast from
    G.fade = lr.strength;
    G.stats.fade = G.fade;
    if (G.fade <= 0.001f) { Note(lr.moon ? "night - ShadowsAtNight is off" : "sun on the horizon (sun / moon swap)"); return; }

    if (!EnsureProgram()) return;
    static const int kRes[3] = { 512, 1024, 2048 };
    const int res = kRes[G.s.shadowRes < 0 ? 0 : (G.s.shadowRes > 2 ? 2 : G.s.shadowRes)];
    if (!EnsureTarget(res)) return;

    const double t0 = NowMs();
    const float R = G.s.shadowDist;
    float vp[16];
    Shadow_BuildLightMatrix(G.sunUsed, G.cam, R, kDepthRange, res, vp);

    BeginTarget(G.fbo, res, vp);
    int rej = 0, errs = 0;
    const int kMaxReplay = G.s.shadowCasters < 200 ? 200 : (G.s.shadowCasters > 5000 ? 5000 : G.s.shadowCasters);   // 1.6.13 per-preset budget
    int drawn = DrawCasters(vp, R, kMaxReplay, rej, errs);
    if (G.s.pedShadows == 1) { drawn += pspc::Replay(vp, G.mainFbo, G.cam, R * 1.5f); glUseProgram(G.rp.id); glUniformMatrix4fv(G.rp.uLVP, 1, GL_FALSE, vp); }   // 1.6.19
    // ---- 1.6.15 far map ----
    const float R2 = G.s.shadowFarDist;
    bool farOn = R2 > R * 1.4f && !G.farFailed;
    if (farOn)
    {
        static const int kRes2[3] = { 512, 1024, 2048 };
        const int res2w = kRes2[G.s.shadowFarRes < 0 ? 0 : (G.s.shadowFarRes > 2 ? 2 : G.s.shadowFarRes)];
        if (!MakeTarget(G.fbo2, G.colorTex2, G.depthRb2, G.res2, res2w, GL_TEXTURE4)) { G.farFailed = true; G.ready2 = false; farOn = false; Note("far shadow map unsupported - near map only"); }
    }
    else G.ready2 = false;
    if (farOn)
    {
        const bool sunMoved = memcmp(G.farSun, G.sunUsed, sizeof(G.farSun)) != 0;
        if (!G.ready2 || sunMoved || fabsf(G.R2 - R2) > 0.5f || G.s.shadowEvery >= 2 || (++G.farTick & 1u) == 0)
        {
            const float D2 = kDepthRange > R2 * 1.15f ? kDepthRange : R2 * 1.15f;
            float vp2[16];
            Shadow_BuildLightMatrix(G.sunUsed, G.cam, R2, D2, G.res2, vp2);
            const double tf = NowMs();
            BeginTarget(G.fbo2, G.res2, vp2);
            const int b2 = G.s.shadowFarCasters < 200 ? 200 : (G.s.shadowFarCasters > 5000 ? 5000 : G.s.shadowFarCasters);
            G.drawn2 = DrawCasters(vp2, R2, b2, rej, errs);
            if (G.s.pedShadows == 1) { G.drawn2 += pspc::Replay(vp2, G.mainFbo, G.cam, R2 * 1.5f); glUseProgram(G.rp.id); }   // 1.6.19
            memcpy(G.lvp2, vp2, sizeof(vp2)); memcpy(G.farSun, G.sunUsed, sizeof(G.farSun));
            G.R2 = R2; G.D2 = D2;
            G.bias2 = BiasNorm(R2, G.res2, elev, D2);
            G.texel2 = G.s.shadowSoft / (float)G.res2;
            G.ready2 = true;
            G.stats.farMs = (float)(NowMs() - tf); G.stats.farReplayed = G.drawn2; G.stats.farRes = G.res2; G.stats.farDist = R2;
        }
    }
    G.list.clear(); G.temp.clear();
    G.stats.cacheKept = 0; G.stats.cacheSize = 0;
    while (glGetError() != GL_NO_ERROR) ++errs;
    if (errs > 8) { if ((++G.glErrors % 300) == 1) PS_Log("dynamic shadow: %d GL errors this frame (kept on)", errs); }   // 1.6.11: never disables Shadow

    // ---- publish for the receivers ----
    memcpy(G.lvp, vp, sizeof(vp));
    G.biasNorm = BiasNorm(R, res, elev, kDepthRange);
    G.R1 = R;
    {   // camera in the near map's light space, z scaled to x/y units (the shader flips derivative face normals toward it)
        const float* c = G.cam;
        G.camLS[0] = vp[0] * c[0] + vp[4] * c[1] + vp[8] * c[2] + vp[12];
        G.camLS[1] = vp[1] * c[0] + vp[5] * c[1] + vp[9] * c[2] + vp[13];
        G.camLS[2] = (vp[2] * c[0] + vp[6] * c[1] + vp[10] * c[2] + vp[14]) * (kDepthRange / R);
    }
    // back faces: full at a normal sun, eased at a very low sun (gentle slopes would turn dark at sunrise / sunset)
    { const float t = (elev - 0.2f) / 0.25f; const float sm = t <= 0.f ? 0.f : (t >= 1.f ? 1.f : t * t * (3.f - 2.f * t)); G.backface = G.s.shadowBackface * (0.55f + 0.45f * sm); }
    G.texel = G.s.shadowSoft / (float)res;
    G.ready = true;
    ++G.frameId;
    G.stats.replayed = drawn; G.stats.rejected += rej; G.stats.resolution = res; G.stats.ready = true;
    G.stats.cpuMs = (float)(NowMs() - t0);
    Note(lr.moon ? "ok (moon)" : "ok (sun)");
    if (G.logTick == 1 || G.logTick == 600 || G.logTick == 3600)
        PS_FileLog("dynamic shadow: drawing - captured=%d replayed=%d cache=%d othertargets=%d rej(blend=%d nodepth=%d noibo=%d vfmt=%d noshader=%d mode=%d dist=%d stale=%d) res=%d sun=(%.2f %.2f %.2f) src=%s fade=%.2f %.1fms far=%.0fm/%d px casters=%d %.1fms",
                   G.stats.captured, drawn, G.stats.cacheSize, G.stats.otherTargets, G.stats.rejBlend, G.stats.rejNoDepthWrite, G.stats.rejNoIndexBuffer, G.stats.rejVertexFormat, G.stats.rejNoShaderInfo, G.stats.rejMode,
                   G.stats.rejDistance, G.stats.rejStale, res, G.sun[0], G.sun[1], G.sun[2], G.stats.sunSource == 1 ? "timecycle" : "light", G.fade, G.stats.cpuMs, G.ready2 ? G.stats.farDist : 0.f, G.stats.farRes, G.stats.farReplayed, G.stats.farMs);
    if (G.logTick++ % 120 == 0)
        PS_Log("dynamic shadow: captured=%d replayed=%d cache=%d(kept %d) othertargets=%d (rej: blend=%d nodepthwrite=%d noibo=%d vformat=%d noshader=%d mode=%d dist=%d stale=%d) res=%d sun=(%.2f %.2f %.2f) src=%s %.1fms far=%.0fm/%d px casters=%d %.1fms",
               G.stats.captured, drawn, G.stats.cacheSize, G.stats.cacheKept, G.stats.otherTargets, G.stats.rejBlend, G.stats.rejNoDepthWrite, G.stats.rejNoIndexBuffer, G.stats.rejVertexFormat, G.stats.rejNoShaderInfo, G.stats.rejMode,
               G.stats.rejDistance, G.stats.rejStale, res, G.sun[0], G.sun[1], G.sun[2], G.stats.sunSource == 1 ? "timecycle" : "light", G.stats.cpuMs, G.ready2 ? G.stats.farDist : 0.f, G.stats.farRes, G.stats.farReplayed, G.stats.farMs);
}

} // namespace

void Shadow_BuildLightMatrix(const float sunDir[3], const float center[3], float R, float D, int res, float out[16])
{
    float f[3] = { -sunDir[0], -sunDir[1], -sunDir[2] };            // light looks from the sun toward the scene
    Norm3(f);
    float up[3] = { 0.f, 0.f, 1.f };
    if (fabsf(f[2]) > 0.98f) { up[0] = 0.f; up[1] = 1.f; up[2] = 0.f; }
    float right[3]; Cross3(f, up, right); Norm3(right);
    float u[3];     Cross3(right, f, u);  Norm3(u);
    // snap the centre to whole texels in light space -> shadows do not shimmer when the camera moves
    const float ts = 2.f * R / (float)res;
    float cx = Dot3(right, center), cy = Dot3(u, center);
    float sx = floorf(cx / ts + 0.5f) * ts, sy = floorf(cy / ts + 0.5f) * ts;
    float C[3] = { center[0] + right[0] * (sx - cx) + u[0] * (sy - cy), center[1] + right[1] * (sx - cx) + u[1] * (sy - cy),
                   center[2] + right[2] * (sx - cx) + u[2] * (sy - cy) };
    const float r0[4] = { right[0] / R, right[1] / R, right[2] / R, -Dot3(right, C) / R };
    const float r1[4] = { u[0] / R,     u[1] / R,     u[2] / R,     -Dot3(u, C) / R };
    const float r2[4] = { f[0] / D,     f[1] / D,     f[2] / D,     -Dot3(f, C) / D };
    const float r3[4] = { 0.f, 0.f, 0.f, 1.f };
    const float* rows[4] = { r0, r1, r2, r3 };
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) out[c * 4 + r] = rows[r][c];     // column-major for glUniformMatrix4fv
}

void Shadow_Configure(const PSSettings& s, int level)
{
    G.s = s; G.level = level;
    G.enabled = s.enabled && s.shadows && !G.failed && !G.noHighp;     // 1.6.9: adaptive quality never pauses Shadow (level 3 froze it at night -> no shadows at sunrise)
    G.depthWanted = ((s.enabled && s.postFx && s.tiltShift && s.dofMode == 2 && s.tiltStrength > 0.01f && level < 3) || (s.enabled && G.depthService)) && !G.depthFailed;
    G.stats.enabled = G.enabled;
}

void Shadow_SetDrawKind(int kind) { G.kind = kind; if (kind) ++G.tagged; }
void Shadow_SetAlphaTestState(const int* func, const float* ref) { G.atFunc = func; G.atRef = ref; }
void Shadow_SetBufferTracking(bool on) { G.bufTracking = on; }
void Shadow_OnBufferWrite(GLenum target)
{
    GLenum q = target == GL_ARRAY_BUFFER ? GL_ARRAY_BUFFER_BINDING : (target == GL_ELEMENT_ARRAY_BUFFER ? GL_ELEMENT_ARRAY_BUFFER_BINDING : 0);
    if (!q) return;
    GLint id = 0; glGetIntegerv(q, &id);
    if (id > 0) BufTouch((GLuint)id);
}
void Shadow_OnBufferDelete(GLsizei n, const GLuint* ids)
{
    if (!ids || n <= 0) return;
    for (GLsizei i = 0; i < n; ++i) BufTouch(ids[i]);
}

void Shadow_SetTimecyc(float mul, int raw, int rawMax, bool valid)
{
    G.tcValid = valid; G.tcMul = valid ? mul : 1.f;
    G.stats.timecycValid = valid; G.stats.timecycMul = G.tcMul; G.stats.timecycRaw = raw; G.stats.timecycMax = rawMax;
}

void Shadow_SetSunHint(const float v[3], bool valid)
{
    G.hintValid = valid;
    if (valid) { G.hint[0] = v[0]; G.hint[1] = v[1]; G.hint[2] = v[2]; }
}

bool Shadow_WantCapture() { return G.capturing; }
void Shadow_SetCaptureSource(int src) { G.stats.captureSource = src; }
static float s_camNow[3] = { 0, 0, 0 }; static bool s_camHave = false;
void Shadow_SetCameraPos(const float p[3]) { memcpy(s_camNow, p, sizeof(s_camNow)); s_camHave = true; }

// 1.6.19: a skinned ped / player draw -> common/ps_pedcast.h (its real animated mesh casts; Rockstar's own ped shadow is off)
static void RecordPed(GLuint prog, const PInfo& pi, int mode, int count, uintptr_t off)
{
    if ((mode != 0 && mode != 1) || count < 3) return;
    GLboolean dm = GL_TRUE; glGetBooleanv(GL_DEPTH_WRITEMASK, &dm);
    if (!dm) return;
    const bool blend = glIsEnabled(GL_BLEND) != GL_FALSE;
    if (blend && !pi.discard) return;                            // translucent ped parts (glasses) cast nothing
    GLint ibo = 0; glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo);
    if (!ibo) return;
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    float obj[16]; glGetUniformfv(prog, pi.obj, obj);
    GLuint tex = 0;
    if (pi.discard)
    {
        GLint prev = 0, t = 0; glGetIntegerv(GL_ACTIVE_TEXTURE, &prev);
        if (prev != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &t);
        if (prev != GL_TEXTURE0) glActiveTexture((GLenum)prev);
        tex = (GLuint)t;
    }
    pspc::Record(prog, pi.aPos, pi.aUV, obj, (GLuint)ibo, mode == 1 ? GL_TRIANGLE_STRIP : GL_TRIANGLES, count, off, fb, pi.discard ? 0.5f : 0.f, tex);
}

void Shadow_RecordDraw(int mode, int count, uintptr_t off)
{
    if (!G.capturing) return;
    ++G.stats.seen;
    if ((int)G.draws.size() >= kMaxDraws) return;
    if ((mode != 0 && mode != 1) || count < 3) { ++G.stats.rejected; ++G.stats.rejMode; return; }   // 0 = triangle list, 1 = strip (game's own primitive ids)
    GLint prog = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    if (!prog) { ++G.stats.rejected; ++G.stats.rejNoProgram; return; }
    PInfo& pi = GetProg((GLuint)prog);
    // 1.6.25: skinned (ped / player) draws never cast into the mod's map: Rockstar's own player shadow is the only one
    if (pi.obj < 0 || pi.bones >= 0 || pi.aPos < 0) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; }        // 2D / HUD / skinned: not a shadow caster
    // 1.6.9: peds (skinned, above) and vehicles already get Rockstar's own shadow, which SunShadows turns toward the sun -
    //   Shadow casts the world: buildings, houses, palm trees and all trees, fences, poles, props.
    const bool worldModel = G.s.shadowCastMore && (G.kind == PS_SKIND_BUILDING || G.kind == PS_SKIND_OBJECT);   // 1.6.24: tagged from CEntity in memory
    // 1.6.32: cars do not cast into the map, but they must be in the camera depth (rain mirror, DoF): without them the mirror
    //   rays went through the cars, hit the wall behind and copied the car's screen colour onto the ground in the wrong place
    bool caster = true;
    if (pi.env >= 0 && !G.s.shadowCastVehicles && !worldModel) { if (!G.depthWanted) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; } caster = false; }
    // 1.6.15: the map casts the world only (buildings, houses, trees, grass, posts, props). Every draw of a vehicle (wheels, windows,
    //   parts without the paint shader) and of a ped (weapons, hats) is skipped: Rockstar's own player / car shadow is the only one,
    //   no doubled shadow under CJ and the cars
    if (G.kind == PS_SKIND_PED || G.kind == PS_SKIND_VEHICLE)   // 1.6.25: always (1.6.32: still in the camera depth)
        { if (!G.depthWanted) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; } caster = false; }
    GLboolean dm = GL_TRUE; glGetBooleanv(GL_DEPTH_WRITEMASK, &dm);
    if (!dm) { ++G.stats.rejected; ++G.stats.rejNoDepthWrite; return; }                                               // sky dome etc. do not write depth
    // 1.4.6: alpha test like the game (RQ_Command_rqSetAlphaTest state or a discarding shader). Tree leaves are blended + alpha-tested:
    // 1.4.5 rejected every blended draw, so trees only cast their trunk / a box. Now they cast their leaves.
    bool at = false; float ref = 0.f;
    if (G.atFunc && G.atRef) { const int f = *G.atFunc; const float r = *G.atRef; if (f >= GL_GREATER && f <= GL_GREATER + 2 && r >= 0.f && r < 1.f) { at = true; ref = r; } }
    const bool blend = glIsEnabled(GL_BLEND) != GL_FALSE;
    float alphaRef = 0.f;
    if (blend)
    {
        if (!(at || pi.discard || (!G.atFunc && !pi.srcKnown) || worldModel)) { ++G.stats.rejected; ++G.stats.rejBlend; return; }     // translucent: glass, water, effects
        alphaRef = fmaxf(at ? ref : 0.f, 0.5f);
    }
    else if (at && ref > 0.004f) alphaRef = fmaxf(ref, 0.01f);
    else if (pi.discard) alphaRef = 0.5f;
    GLint ibo = 0; glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo);
    if (!ibo) { ++G.stats.rejected; ++G.stats.rejNoIndexBuffer; return; }                                              // client-side indices: not replayable
    GLint vbo = 0; glGetVertexAttribiv(pi.aPos, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &vbo);
    if (!vbo) { ++G.stats.rejected; ++G.stats.rejVertexFormat; return; }

    const uint64_t key = ((uint64_t)(GLuint)prog << 32) | (uint32_t)vbo;
    auto it = G.vcache.find(key);
    if (it == G.vcache.end())
    {
        VAttr va;
        QueryAttr(pi.aPos, va.pos);
        if (pi.aUV >= 0) QueryAttr(pi.aUV, va.uv);
        va.ok = va.pos.vbo && va.pos.size >= 3 && va.pos.type == GL_FLOAT;
        it = G.vcache.emplace(key, va).first;
    }
    if (!it->second.ok) { ++G.stats.rejected; ++G.stats.rejVertexFormat; return; }
    if (!G.haveDir && pi.dir >= 0) { glGetUniformfv((GLuint)prog, pi.dir, G.dir); G.haveDir = true; }

    // which render target is this draw going into? (the game also renders its own ped-shadow / reflection passes with the same shaders)
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    FboInfo* fi = nullptr;
    for (FboInfo& f : G.fbos) if (f.id == fb) { fi = &f; break; }
    if (!fi) { if (G.fbos.size() >= 8) return; G.fbos.emplace_back(); fi = &G.fbos.back(); fi->id = fb; }
    ++fi->n;
    if (!fi->haveCam && pi.cam >= 0) { glGetUniformfv((GLuint)prog, pi.cam, fi->cam); fi->haveCam = true; }
    if (!fi->haveVP && pi.cam >= 0 && pi.view >= 0 && pi.proj >= 0)
    {   // 1.6.32: only a view whose eye (-R^T t) is at CameraPosition: a translation-free sky / env view drawn first put the camera
        //   depth and the mirror in the wrong place (the reflection floated and slid with the camera)
        float v[16], pr[16], c[3]; glGetUniformfv((GLuint)prog, pi.view, v); glGetUniformfv((GLuint)prog, pi.proj, pr); glGetUniformfv((GLuint)prog, pi.cam, c);
        float e[3]; for (int i = 0; i < 3; ++i) e[i] = -(v[i * 4 + 0] * v[12] + v[i * 4 + 1] * v[13] + v[i * 4 + 2] * v[14]);
        const float dx = e[0] - c[0], dy = e[1] - c[1], dz = e[2] - c[2];
        if (isfinite(dx) && isfinite(dy) && isfinite(dz) && dx * dx + dy * dy + dz * dz < 25.f && fabsf(fabsf(pr[11]) - 1.f) <= 0.01f)
            { memcpy(fi->view, v, sizeof(v)); memcpy(fi->proj, pr, sizeof(pr)); fi->haveVP = true; }
        else if (!fi->vpWeak) { memcpy(fi->view, v, sizeof(v)); memcpy(fi->proj, pr, sizeof(pr)); fi->vpWeak = true; }   // fallback only
    }
    // 1.4.7: the camera only from CameraPosition (1.4.6 derived it from the first view matrix - the sky has one without translation)

    Draw d;
    d.fbo = fb;
    d.ibo = (GLuint)ibo; d.mode = mode == 1 ? GL_TRIANGLE_STRIP : GL_TRIANGLES; d.count = count; d.off = off;
    d.maxIdx = psrg::MaxIndex(d.ibo, d.off, count);                                     // 1.6.1: -1 unknown, -2 does not fit the index buffer
    d.pos = it->second.pos; d.uv = it->second.uv;
    glGetUniformfv((GLuint)prog, pi.obj, d.obj);
    {   // 1.6.11 (Real Shadow Sun counts these as "ident"): an identity object matrix is a skinned / screen-space draw, never a world caster
        const float* o = d.obj; bool ident = fabsf(o[12]) < 0.01f && fabsf(o[13]) < 0.01f && fabsf(o[14]) < 0.01f;
        for (int i = 0; ident && i < 12; ++i) if (fabsf(o[i] - ((i % 5) == 0 ? 1.f : 0.f)) > 1e-4f) ident = false;
        if (ident || !isfinite(o[12]) || !isfinite(o[13]) || !isfinite(o[14])) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; }
    }
    if (alphaRef > 0.f)
    {   // diffuse texture (unit 0) for alpha-tested foliage / fences; the active unit is restored so the game's own tracker stays valid
        if (d.uv.size <= 0 || !d.uv.vbo) { if (blend) { ++G.stats.rejected; ++G.stats.rejVertexFormat; return; } alphaRef = 0.f; }
        else
        {
            GLint prev = 0, t = 0; glGetIntegerv(GL_ACTIVE_TEXTURE, &prev);
            if (prev != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &t);
            if (prev != GL_TEXTURE0) glActiveTexture((GLenum)prev);
            d.tex = (GLuint)t;
            if (!d.tex) { if (blend) { ++G.stats.rejected; ++G.stats.rejVertexFormat; return; } alphaRef = 0.f; }
        }
    }
    d.alphaRef = alphaRef;
    d.wind = pi.wind;                                            // 1.6.18: the caster sways like the drawn tree / plant / flag
    d.vboGen = BufGen(d.pos.vbo); d.iboGen = BufGen(d.ibo); d.uvGen = d.uv.vbo ? BufGen(d.uv.vbo) : 0;
    // 1.4.8: buffers the game refills again and again (immediate-mode: clouds, water, effects, game shadow polygons) never cast -
    // replayed later they hold other geometry = big shadows from nothing
    if (BufHot(d.pos.vbo) || BufHot(d.ibo)) { ++G.stats.rejected; ++G.stats.rejStale; return; }
    d.cacheable = true; d.caster = caster;
    G.draws.push_back(d);
}

void Shadow_EndFrame()
{
    if (G.capturing)
    {
        G.capturing = false;
        G.stats.lastSeen = G.stats.seen; G.stats.lastCaptured = (int)G.draws.size();
        if (G.enabled && G.shadowFrame) { Commit(); Replay(); }
        G.draws.clear(); G.vcache.clear(); G.fbos.clear(); G.list.clear(); G.temp.clear();
    }
    G.kind = 0;                                // a tag never leaks into the next frame
    ++G.frame;
    bool sh = false;
    if (G.enabled)
    {
        // 1.6.9: the shadow map is redrawn EVERY frame (no UpdateEvery skipping, no adaptive skipping): a map kept from older frames
        // left CJ / moving objects under their own old shadow = flicker.
        sh = true;
    }
    G.shadowFrame = sh;
    G.capturing = sh || G.depthWanted;          // 1.6.1: the real DoF needs this frame's world draws every frame
    if (G.capturing) pspc::BeginCapture();      // 1.6.19
    if (G.capturing) { G.draws.clear(); G.vcache.clear(); G.fbos.clear(); G.haveCam = G.haveDir = false; G.stats.rejected = 0; G.stats.seen = G.stats.rejNoProgram = 0; G.stats.rejBlend = G.stats.rejNoDepthWrite = G.stats.rejNoIndexBuffer = G.stats.rejVertexFormat = G.stats.rejNoShaderInfo = G.stats.rejMode = G.stats.rejDistance = G.stats.rejStale = 0; }
}

// ---- 1.6.1 camera depth (real depth of field on GLES2) ----
static const char* kCVS =
"attribute vec3 aPos; attribute vec4 aUV;\n"
"uniform mat4 uView; uniform mat4 uProj; uniform mat4 uObj; uniform float uUvScale;\n"
"varying vec2 vUV; varying float vZ;\n"
"void main(){ vUV = aUV.xy * uUvScale; vec4 v = uView * (uObj * vec4(aPos, 1.0)); vZ = abs(v.z); gl_Position = uProj * v; }\n";
static const char* kCFS =
"#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
"uniform sampler2D uTex; uniform float uAlpha; varying vec2 vUV; varying float vZ;\n"
"void main(){\n"
"  if (uAlpha > 0.0) { if (texture2D(uTex, vUV).a < uAlpha) discard; }\n"
"  float v = clamp(log2(vZ + 1.0) / 11.0, 0.0, 1.0) * 65535.0; float hi = floor(v / 256.0);\n"
"  gl_FragColor = vec4(hi / 255.0, (v - hi * 256.0) / 255.0, 1.0, 1.0);\n"     // b = 1: geometry (0 = sky / nothing drawn)
"}\n";

static bool EnsureCamDepth(int w, int h)
{
    if (!G.camProg)
    {
        GLuint v = 0, f = 0;
        if (!Compile(v, GL_VERTEX_SHADER, kCVS) || !Compile(f, GL_FRAGMENT_SHADER, kCFS)) { G.depthFailed = true; return false; }
        GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
        glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, "aUV");
        glLinkProgram(p); glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { glDeleteProgram(p); G.depthFailed = true; return false; }
        G.camProg = p; G.cuView = glGetUniformLocation(p, "uView"); G.cuProj = glGetUniformLocation(p, "uProj"); G.cuObj = glGetUniformLocation(p, "uObj");
        G.cuTex = glGetUniformLocation(p, "uTex"); G.cuAlpha = glGetUniformLocation(p, "uAlpha"); G.cuUv = glGetUniformLocation(p, "uUvScale");
    }
    if (G.camFbo && G.camW == w && G.camH == h) return true;
    if (G.camFbo) glDeleteFramebuffers(1, &G.camFbo);
    if (G.camTex) glDeleteTextures(1, &G.camTex);
    if (G.camRb) glDeleteRenderbuffers(1, &G.camRb);
    G.camFbo = G.camTex = G.camRb = 0;
    glGenTextures(1, &G.camTex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, G.camTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);    // encoded depth: never filter
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &G.camRb);
    glBindRenderbuffer(GL_RENDERBUFFER, G.camRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
    glGenFramebuffers(1, &G.camFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, G.camFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, G.camTex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, G.camRb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { G.depthFailed = true; return false; }
    G.camW = w; G.camH = h;
    return true;
}

void Shadow_SetDepthService(bool on) { G.depthService = on; }
bool Shadow_GetCameraVP(float view[16], float proj[16], float cam[3])
{
    const FboInfo* main = nullptr;
    for (const FboInfo& f : G.fbos) if (!main || f.n > main->n) main = &f;
    if (!main || !(main->haveVP || main->vpWeak)) return false;
    memcpy(view, main->view, 16 * sizeof(float)); memcpy(proj, main->proj, 16 * sizeof(float));
    if (main->haveCam) { cam[0] = main->cam[0]; cam[1] = main->cam[1]; cam[2] = main->cam[2]; }
    else
    {   // camera = -R^T t (view is world -> eye, column-major)
        const float* v = main->view;
        for (int i = 0; i < 3; ++i) cam[i] = -(v[i * 4 + 0] * v[12] + v[i * 4 + 1] * v[13] + v[i * 4 + 2] * v[14]);
    }
    for (int i = 0; i < 16; ++i) if (!isfinite(view[i]) || !isfinite(proj[i])) return false;
    return true;
}
GLuint Shadow_RenderCameraDepth(int w, int h)
{
    G.stats.depthDraws = 0;             // 1.6.5: no pass this frame = 0 (the DoF checks it before it blurs anything)
    if (!G.depthWanted || !G.capturing || G.draws.empty() || w < 16 || h < 16) return 0;
    const FboInfo* main = nullptr;
    for (const FboInfo& f : G.fbos) if (!main || f.n > main->n) main = &f;
    if (!main || !(main->haveVP || main->vpWeak)) return 0;
    const int dw = (w + 1) / 2, dh = (h + 1) / 2;
    if (!EnsureCamDepth(dw, dh)) return 0;
    glBindFramebuffer(GL_FRAMEBUFFER, G.camFbo);
    glViewport(0, 0, dw, dh);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_DITHER); glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.f, 0.f, 0.f, 0.f); glClearDepthf(1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(G.camProg);
    glUniformMatrix4fv(G.cuView, 1, GL_FALSE, main->view);
    glUniformMatrix4fv(G.cuProj, 1, GL_FALSE, main->proj);
    glUniform1i(G.cuTex, 0);
    glActiveTexture(GL_TEXTURE0);
    psrg::IsolateAttribs(1, 8);
    GLuint curVbo = 0xffffffffu, curIbo = 0xffffffffu, curTex = 0xffffffffu;
    bool uvOn = false; int drawn = 0;
    std::unordered_map<GLuint, GLint> iboSize, vboSize;
    for (const Draw& d : G.draws)
    {
        if (d.fbo != main->id) continue;
        if (G.bufTracking && (BufGen(d.pos.vbo) != d.vboGen || BufGen(d.ibo) != d.iboGen || (d.uv.vbo && BufGen(d.uv.vbo) != d.uvGen))) continue;
        if (!glIsBuffer(d.pos.vbo) || !glIsBuffer(d.ibo)) continue;
        if (d.ibo != curIbo) { glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.ibo); curIbo = d.ibo; }
        auto it = iboSize.find(d.ibo);
        if (it == iboSize.end()) { GLint sz = 0; glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); it = iboSize.emplace(d.ibo, sz).first; }
        if ((long long)d.off + (long long)d.count * 2 > it->second || d.maxIdx == -2) continue;
        if (d.pos.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.pos.vbo); curVbo = d.pos.vbo; }
        auto vt = vboSize.find(d.pos.vbo);
        if (vt == vboSize.end()) { GLint sz = 0; glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); vt = vboSize.emplace(d.pos.vbo, sz).first; }
        if (d.maxIdx >= 0 && !psrg::AttrFits(d.pos.ptr, d.pos.stride, d.pos.size, d.pos.type, d.maxIdx, vt->second)) continue;
        bool cut = d.alphaRef > 0.f && d.tex && d.uv.vbo && d.uv.size > 0;
        if (cut && d.uv.vbo != d.pos.vbo)
        {
            auto ut = vboSize.find(d.uv.vbo);
            if (ut == vboSize.end()) { glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); curVbo = d.uv.vbo; GLint sz = 0; glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &sz); ut = vboSize.emplace(d.uv.vbo, sz).first; }
            if (!psrg::AttrFits(d.uv.ptr, d.uv.stride, d.uv.size, d.uv.type, d.maxIdx, ut->second)) cut = false;
            if (d.pos.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.pos.vbo); curVbo = d.pos.vbo; }
        }
        else if (cut && !psrg::AttrFits(d.uv.ptr, d.uv.stride, d.uv.size, d.uv.type, d.maxIdx, vt->second)) cut = false;
        if (!cut && d.alphaRef > 0.f) continue;                  // a fence / leaf card without its texture would be a solid wall in the depth
        glVertexAttribPointer(0, d.pos.size, d.pos.type, d.pos.norm != 0, d.pos.stride, (const void*)d.pos.ptr);
        glEnableVertexAttribArray(0);
        float uvScale = 1.f;
        if (cut)
        {
            if (d.uv.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); curVbo = d.uv.vbo; }
            glVertexAttribPointer(1, d.uv.size, d.uv.type, d.uv.norm != 0, d.uv.stride, (const void*)d.uv.ptr);
            glEnableVertexAttribArray(1); uvOn = true;
            if ((d.uv.type == GL_SHORT || d.uv.type == GL_UNSIGNED_SHORT) && !d.uv.norm) uvScale = 1.f / 512.f;
            if (d.tex != curTex) { glBindTexture(GL_TEXTURE_2D, d.tex); curTex = d.tex; }
        }
        else if (uvOn) { glDisableVertexAttribArray(1); uvOn = false; }
        glUniform1f(G.cuAlpha, cut ? d.alphaRef : 0.f);
        glUniform1f(G.cuUv, uvScale);
        glUniformMatrix4fv(G.cuObj, 1, GL_FALSE, d.obj);
        glDrawElements(d.mode, d.count, GL_UNSIGNED_SHORT, (const void*)d.off);
        ++drawn;
    }
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    int errs = 0; while (glGetError() != GL_NO_ERROR) ++errs;
    if (errs > 8) { G.depthFailed = true; PS_Log("camera depth: GL errors - real depth of field disabled"); return 0; }
    G.stats.depthDraws = drawn;
    return drawn > 0 ? G.camTex : 0;
}

void Shadow_UniformsExt(float x[16])
{
    memset(x, 0, 16 * sizeof(float));
    if (!G.ready || !G.enabled) return;
    const bool far = G.ready2 && G.R2 > 0.f;
    x[0] = G.bias2; x[1] = far ? kDepthRange / G.D2 : 1.f; x[2] = G.texel2; x[3] = G.texel2 > 0.f ? 1.f / G.texel2 : 0.f;   // PS_Shadow2
    x[4] = kDepthRange / G.R1; x[5] = G.backface; x[6] = far ? 1.f : 0.f;                                                   // PS_ShadowN
    x[8] = G.camLS[0]; x[9] = G.camLS[1]; x[10] = G.camLS[2];                                                                // PS_ShadowCam
    if (far)
    {   // PS_Casc: near light space -> far light space (same rotation): p2 = p1 * (k, k, kz) + off
        const float k = G.R1 / G.R2, kz = kDepthRange / G.D2;
        x[12] = k; x[13] = G.lvp2[12] - k * G.lvp[12]; x[14] = G.lvp2[13] - k * G.lvp[13]; x[15] = G.lvp2[14] - kz * G.lvp[14];
    }
}

void Shadow_Uniforms(float lightVP[16], float params[4])
{
    if (!G.ready || !G.enabled) { memset(lightVP, 0, 16 * sizeof(float)); memset(params, 0, 4 * sizeof(float)); return; }
    memcpy(lightVP, G.lvp, 16 * sizeof(float));
    params[0] = G.s.shadowStrength * G.fade * ((G.s.shadowTimecyc && G.tcValid) ? G.tcMul : 1.f)
              * (1.f - psor::StormSunCut());   // 1.6.31 StormLight: the sun shadows fade out under storm clouds (smooth, real time)
    params[1] = G.biasNorm; params[2] = G.texel; params[3] = G.texel > 0.f ? 1.f / G.texel : 0.f;   // 1.6.13: .w = grid size for the smooth (bilinear) PCF
}

GLuint Shadow_Texture() { return G.colorTex; }
GLuint Shadow_Texture2() { return G.ready2 ? G.colorTex2 : 0; }
uint32_t Shadow_FrameId() { return G.frameId + G.frame * 0u; }
bool Shadow_SetGuardFailed(bool failed)
{
    G.failed = failed; G.stats.guardTripped = failed;
    if (failed) Note("SAFE MODE: the previous launch did not finish, shadows are off. Tap 'Retry shadows' in the menu and restart the game.");
    else Note("ok - shadows on (the receivers are always compiled, no restart needed)");
    return G.failed;
}
void Shadow_ClearProgramCache() { G.progs.clear(); G.vcache.clear(); }
const PSShadowStats& Shadow_Stats() { return G.stats; }

void Shadow_ContextLost()
{
    bool failed = G.failed; PSSettings s = G.s; const int* af = G.atFunc; const float* ar = G.atRef; bool bt = G.bufTracking;
    G = ShadowState(); G.failed = failed; G.s = s; G.atFunc = af; G.atRef = ar; G.bufTracking = bt;
    g_buf.clear(); g_bufBig.clear(); psrg::Clear(); pspc::ContextLost();   // 1.6.19 ped casters
    Note("context lost - rebuilding");
}

void Shadow_Shutdown()
{
    if (G.rp.id) glDeleteProgram(G.rp.id);
    if (G.fbo) glDeleteFramebuffers(1, &G.fbo);
    if (G.colorTex) glDeleteTextures(1, &G.colorTex);
    if (G.depthRb) glDeleteRenderbuffers(1, &G.depthRb);
    if (G.fbo2) glDeleteFramebuffers(1, &G.fbo2);
    if (G.colorTex2) glDeleteTextures(1, &G.colorTex2);
    if (G.depthRb2) glDeleteRenderbuffers(1, &G.depthRb2);
    if (G.camProg) glDeleteProgram(G.camProg);
    if (G.camFbo) glDeleteFramebuffers(1, &G.camFbo);
    if (G.camTex) glDeleteTextures(1, &G.camTex);
    if (G.camRb) glDeleteRenderbuffers(1, &G.camRb);
    G = ShadowState();
}
