#include "../common/ps_otherfx.h"   // 1.6.31 StormLight
#include <cmath>
#include "ps_shadow.h"
#include "ps_lightdir.h"
#include "ps_replay_guard.h"
#include "ps_glsl.h"
#include "ps_scene.h"
#include <string>
#include "ps_log.h"
#include "ps_wind.h"
#include "ps_pedcast.h"
#include <GLES3/gl3.h>
#include "ps_gl3dyn.h"
#include <GLES2/gl2ext.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <time.h>

static float g_shadowLightScale = 1.f;           // 1.6.0: moon shadows are weaker than the sun's
namespace {

const int   kMaxDraws = 6000;                 // per capture, scene target only (1.4.6: other targets no longer eat the budget)
const int   kMaxCache = 8000;                 // remembered static casters (1.4.6: oldest evicted, never a full clear = no mass pop-out)

#ifndef GL_MAP_WRITE_BIT
#define GL_MAP_WRITE_BIT 0x0002
#endif
#ifndef GL_GREATER
#define GL_GREATER 0x0204
#endif

struct PInfo { GLint env = -1; GLint obj = -1, bones = -1, cam = -1, dir = -1, aPos = -1, aUV = -1, view = -1, proj = -1, fog = -1; bool discard = false, srcKnown = false; int wind = 0; };
struct Attr  { GLint size = 0, type = 0, norm = 0, stride = 0; uintptr_t ptr = 0; GLuint vbo = 0; };
struct VAttr { Attr pos, uv; bool ok = false; };
// 1.4.6: kind = what CEntity::Render said this draw is (PSDrawKind), alphaRef = alpha-test threshold (0 = solid caster),
//        *Gen = buffer generation at capture time (glBufferData / glBufferSubData / glMapBufferRange / glDeleteBuffers bump it)
struct Draw  { GLuint ibo = 0, tex = 0; GLenum mode = GL_TRIANGLES; GLsizei count = 0; uintptr_t off = 0; Attr pos, uv; float obj[16]; GLint fbo = 0;
               int kind = 0; float alphaRef = 0.f; int wind = 0; uint32_t vboGen = 0, iboGen = 0, uvGen = 0; int maxIdx = -1; bool cacheable = false; };
// A shadow caster remembered across frames. The game only draws what is in view, so a building behind you would stop casting into the view the moment you turn.
// 1.4.6: ONLY static world geometry is remembered (CEntity::Render tagged it as a building / tree and its buffers are not rewritten by the game).
// LOD stand-ins, objects, vehicles and untagged draws cast only in the capture they were drawn in - they can never leave a ghost behind.
struct CEntry { Draw d; uint64_t key = 0; double seen = 0; int hits = 0, miss = 0; uint32_t seenCapture = 0; GLint vboSize = 0, iboSize = 0; bool dead = false, temp = false; float dist2 = 0.f; };
struct FboInfo { GLint id = 0; int n = 0; float cam[3] = {0, 0, 0}; float view[16], proj[16]; bool haveCam = false, haveVP = false; };

struct Prog { GLuint id = 0; GLint uLVP = -1, uObj = -1, uTex = -1, uAlpha = -1, uUvScale = -1, uWindA = -1, uWindB = -1, uWind = -1; };

// ---- 1.4.3 deferred (screen-space) shadows, the libZyZyGFX64 way: see shaders/fragment/shadow_mask.glsl and ps_scene.h ----
struct FrameCam { bool ok = false; GLint fbo = 0; float view[16], proj[16], cam[3] = {0, 0, 0}, fog[3] = {0, 0, 0}; bool haveFog = false; };
struct MaskProg { GLuint id = 0; GLint uDepth = -1, uMap[4] = {-1, -1, -1, -1}, uRaw[2] = {-1, -1}, uIVP = -1, uL[4] = {-1, -1, -1, -1}, uP = -1, uSun = -1, uTex = -1, uTexB = -1,
                  uFog = -1, uShade = -1, uTint = -1, uPcss = -1, uFlags = -1, uSunVector = -1, uUnder = -1; };
struct BlurProg { GLuint id = 0; GLint uMask = -1, uDepth = -1, uDir = -1, uP = -1; };
const int kMaxCasc = 4;
struct Deferred
{
    bool es3 = false, checked = false, failed = false;
    Prog caster; MaskProg mask; GLuint apply = 0; GLint applyMask = -1;
    GLuint mapTex[kMaxCasc] = {0, 0, 0, 0}, mapFbo[kMaxCasc] = {0, 0, 0, 0}; int mapRes = 0, nc = 2;
    GLuint maskTex = 0, maskFbo = 0, tmpTex = 0, tmpFbo = 0; int mw = 0, mh = 0;
    float lvp[kMaxCasc][16]; float R[kMaxCasc] = {0, 0, 0, 0}; bool mapReady[kMaxCasc] = {false, false, false, false};
    GLuint rawSampler = 0;                          // 1.5: COMPARE_NONE sampler object = raw depth of the same map for the PCSS blocker search
    BlurProg blur; bool blurFailed = false;         // 1.5: depth-aware gaussian blur of the mask (soft shadow mask)
    bool camService = false;                        // 1.5: the deferred lighting passes need the camera even with shadows off
    uint32_t captures = 0, applied = 0, missedCam = 0, missedDepth = 0;
    FrameCam cam;
    FrameCam lastCam; uint32_t lastCamFrame = 0;   // 1.4.7: last accepted camera (a frame without one reuses it instead of blinking)
    bool sceneDone = false;
    float underwater = 0.f, sunVector[3] = {0, 0, 1};
};

struct ShadowState
{
    PSSettings s;                // copy of the user settings
    int level = 0;
    bool enabled = false, capturing = false, failed = false, noHighp = false;
    uint32_t frame = 0, frameId = 1;
    // capture
    std::vector<Draw> draws;
    std::vector<FboInfo> fbos;                         // per render target seen during the capture frame (the main scene = the one with the most world draws)
    std::unordered_map<uint64_t, CEntry> cache; std::vector<CEntry*> list; uint32_t captureId = 0;
    std::vector<CEntry> temp;                          // this capture's non-cacheable casters (LOD / dynamic / untagged)
    // 1.4.6: entity tags (render thread, from PS_EV_TAG) + the game's alpha-test state + buffer generations
    int kind = 0; uint32_t taggedThisCapture = 0, capturesWithoutTags = 0; bool legacyCache = false;
    const int* atFunc = nullptr; const float* atRef = nullptr;
    bool bufTracking = false; uint32_t bufWrites = 0;
    std::unordered_map<GLuint, PInfo> progs;
    std::unordered_map<uint64_t, VAttr> vcache;
    float cam[3] = {0, 0, 0}, dir[3] = {0, 0, 1}; bool haveCam = false, haveDir = false;
    // sun smoothing
    float sun[3] = {0, 0, 1}; bool haveSun = false;
    float sunUsed[3] = {0, 0, 1}; bool haveSunUsed = false; int sunMiss = 0;   // 1.6.2 flicker fix: stepped light direction + hold on a missing sun
    float hint[3] = {0, 0, 1}; bool hintValid = false;      // game's CTimeCycle sun vector (set by main.cpp every frame)
    float tcMul = 1.f; bool tcValid = false;
    int   logTick = 0;
    bool ready = false; float fade = 0.f;
    int glErrors = 0;
    Deferred def;
    PSShadowStats stats;
};
ShadowState G;

// ---------------------------------------------------------------------------------------------------------------------
// 1.4.7 camera validation, the libZyZGFX64 way ("camera rejected: ... no TheCamera, view > 10 m from TheCamera"):
// a view matrix is only trusted when it is a perspective view whose camera (-R^T t) sits within 5 m of the game's
// TheCamera position (CPlaceable::m_matrix at +0x18, position at +0x30). 1.4.6 took the first draw's matrices - the sky /
// clouds come first with a view WITHOUT translation, so the mask rebuilt every pixel ~the camera distance from the origin
// away = no shadow anywhere.
const char* g_theCamera = nullptr;
bool GameCamPos(float out[3])
{
    if (!g_theCamera) return false;
    const char* m = *(const char* const*)(g_theCamera + 0x18);
    if (!m) return false;
    const float* p = (const float*)(m + 0x30);
    if (!(isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]))) return false;
    if (fabsf(p[0]) > 1e5f || fabsf(p[1]) > 1e5f || fabsf(p[2]) > 1e5f) return false;
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
    return true;
}
bool GameCamFwd(float out[3])
{   // CMatrix: right +0x00, forward +0x10, up +0x20, pos +0x30
    if (!g_theCamera) return false;
    const char* m = *(const char* const*)(g_theCamera + 0x18);
    if (!m) return false;
    const float* f = (const float*)(m + 0x10);
    const float l = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
    if (!(l > 0.81f && l < 1.21f)) return false;                               // not a unit vector: unknown layout, skip the check
    const float k = 1.f / sqrtf(l); out[0] = f[0] * k; out[1] = f[1] * k; out[2] = f[2] * k;
    return true;
}
void ViewCam(const float* v, float c[3]) { for (int i = 0; i < 3; ++i) c[i] = -(v[i * 4 + 0] * v[12] + v[i * 4 + 1] * v[13] + v[i * 4 + 2] * v[14]); }
bool IsPerspective(const float* p) { return fabsf(fabsf(p[11]) - 1.f) <= 0.01f && fabsf(p[15]) <= 0.01f; }
// 0 = reject; 1 = CameraPosition uniform; 2 = view matrix checked against TheCamera
int ValidCamera(const float* view, const float* proj, bool haveCamUniform, const float camUniform[3], float out[3])
{
    if (!IsPerspective(proj)) return 0;
    float vc[3]; ViewCam(view, vc);
    if (!(isfinite(vc[0]) && isfinite(vc[1]) && isfinite(vc[2]))) return 0;
    float tc[3];
    if (GameCamPos(tc))
    {
        const float dx = vc[0] - tc[0], dy = vc[1] - tc[1], dz = vc[2] - tc[2];
        if (dx * dx + dy * dy + dz * dz > 25.f) return 0;                  // another camera (sky, mirror, reflection, ped shadow)
        // 1.6.27: same place is not enough - a water reflection / mirror camera sits right next to TheCamera when it is low over the
        //   water. Its view is mirrored (negative determinant) and looks the other way vertically; the mask rebuilt from it put the whole
        //   screen in shadow until the camera turned. The view must keep its handedness and look where TheCamera looks.
        {
            const float det = view[0] * (view[5] * view[10] - view[9] * view[6]) - view[4] * (view[1] * view[10] - view[9] * view[2]) + view[8] * (view[1] * view[6] - view[5] * view[2]);
            if (!isfinite(det) || fabsf(det) < 1e-3f) return 0;
            static int s_detVotes = 0;                                         // which handedness the game's main view has (learned, RW may flip x)
            float gf[3]; bool aligned = false;
            if (GameCamFwd(gf))
            {
                const float vf[3] = { -view[2], -view[6], -view[10] };                // GL view: the camera looks down -Z
                const float d = vf[0] * gf[0] + vf[1] * gf[1] + vf[2] * gf[2];
                if (fabsf(d) < 0.85f) return 0;                                  // looks another way (reflection / other pass)
                aligned = fabsf(d) > 0.97f;
            }
            const int sg = det > 0.f ? 1 : -1;
            if ((s_detVotes > 60 && sg < 0) || (s_detVotes < -60 && sg > 0)) return 0;   // mirrored compared to the main view
            if (aligned) { s_detVotes += sg; if (s_detVotes > 1000) s_detVotes = 1000; if (s_detVotes < -1000) s_detVotes = -1000; }
        }
        if (haveCamUniform) { memcpy(out, camUniform, 12); return 1; }
        memcpy(out, vc, 12); return 2;
    }
    if (!haveCamUniform) return 0;                                          // no TheCamera: only shaders with CameraPosition (1.4.5)
    const float dx = vc[0] - camUniform[0], dy = vc[1] - camUniform[1], dz = vc[2] - camUniform[2];
    if (dx * dx + dy * dy + dz * dz > 25.f) return 0;                       // the view does not belong to that camera
    memcpy(out, camUniform, 12); return 1;
}

// ---- 1.4.6 buffer generations: a cached caster is only valid while the game has not rewritten / freed its buffers.
// The game streams models in and out and re-uses GL buffer names (and refills dynamic buffers every frame); replaying a draw from
// such a buffer renders SOMETHING ELSE at the old place = the "ghost shadow" with no object in front of it, or a wrong box shape.
struct BufInfo { uint32_t gen = 0, lastFrame = 0; uint16_t hot = 0; };
std::vector<BufInfo> g_buf;                            // indexed by GL buffer name (names are small integers)
std::unordered_map<GLuint, BufInfo> g_bufBig;          // names beyond the table (rare)
BufInfo* Buf(GLuint id, bool create)
{
    if (id < (1u << 18)) { if (id >= g_buf.size()) { if (!create) return nullptr; g_buf.resize(((size_t)id + 4096) & ~(size_t)4095); } return &g_buf[id]; }
    auto it = g_bufBig.find(id);
    if (it != g_bufBig.end()) return &it->second;
    return create ? &g_bufBig[id] : nullptr;
}
uint32_t BufGen(GLuint id) { const BufInfo* b = Buf(id, false); return b ? b->gen : 0u; }
bool BufHot(GLuint id) { const BufInfo* b = Buf(id, false); return b && b->hot >= 3 && G.frame - b->lastFrame < 600; }   // rewritten again and again = a dynamic / streaming buffer
void BufTouch(GLuint id)
{
    if (!id) return;
    BufInfo* b = Buf(id, true);
    b->hot = (G.frame - b->lastFrame < 120 && b->gen) ? (uint16_t)(b->hot < 1000 ? b->hot + 1 : b->hot) : 1;
    b->lastFrame = G.frame; ++b->gen; ++G.bufWrites;
}

double NowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
void Note(const char* t)
{
    snprintf(G.stats.note, sizeof(G.stats.note), "%s", t);
    // 1.6.4: every change of the shadow state goes to tyfmcgfx_log.txt too (max 40 per launch), so a log shows WHY shadows are missing
    static char s_last[96] = ""; static int s_n = 0;
    if (s_n < 40 && strcmp(s_last, t) != 0) { snprintf(s_last, sizeof(s_last), "%s", t); ++s_n; PS_FileLog("shadows: %s", t); }
}

bool Compile(GLuint& out, GLenum type, const char* src)
{
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof(log), nullptr, log); PS_Log("shadow shader failed: %s", log); glDeleteShader(s); return false; }
    out = s; return true;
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
    pi.fog = glGetUniformLocation(prog, "FogDistances");
    {   // 1.4.6: does the game's fragment shader alpha-test (discard)? Then this program's draws are cut out like the game does it (foliage, fences)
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

// probably drawn by the game if it existed: inside the view frustum (generous) and close
bool ProbablyDrawn(const FboInfo& f, const float p[3], const float cam[3], float maxDist)
{
    const float dx = p[0] - cam[0], dy = p[1] - cam[1], dz = p[2] - cam[2];
    if (dx * dx + dy * dy + dz * dz > maxDist * maxDist) return false;
    float v[4], c[4];
    for (int r = 0; r < 4; ++r) v[r] = f.view[r] * p[0] + f.view[4 + r] * p[1] + f.view[8 + r] * p[2] + f.view[12 + r];
    for (int r = 0; r < 4; ++r) c[r] = f.proj[r] * v[0] + f.proj[4 + r] * v[1] + f.proj[8 + r] * v[2] + f.proj[12 + r] * v[3];
    return c[3] > 0.f && fabsf(c[0]) < 0.9f * c[3] && fabsf(c[1]) < 0.9f * c[3];     // well inside: the game's own culling is not exact at the borders
}

// Turns this capture's draws into the list that gets rendered.
// 1.4.6 rules (the libZyZGFX64 way - no more guessing what moved):
//  * static world geometry (tagged building / tree, buffers not streamed) goes into the cache and keeps casting while out of view;
//  * LOD stand-ins, objects, vehicles and untagged draws cast ONLY in this capture (never remembered = no ghosts);
//  * a remembered caster dies the moment the game rewrites / frees one of its buffers, when it is far away, or when it is right in
//    front of the camera and the game stopped drawing it;
//  * the list is sorted (this capture first, then nearest first), so the draw caps always drop the same far casters - no on/off flicker.
void Commit()
{
    G.list.clear(); G.temp.clear(); G.haveCam = false;
    FboInfo* main = nullptr;
    for (FboInfo& f : G.fbos) if (!main || f.n > main->n) main = &f;
    if (!main) return;
    for (const FboInfo& f : G.fbos) if (&f != main) G.stats.otherTargets += f.n;
    if (main->haveCam) { memcpy(G.cam, main->cam, sizeof(G.cam)); G.haveCam = true; }
    else if (G.def.cam.ok) { memcpy(G.cam, G.def.cam.cam, sizeof(G.cam)); G.haveCam = true; }
    else if (GameCamPos(G.cam)) G.haveCam = true;
    ++G.captureId;
    // no tags at all for a while (CEntity::Render not hooked / render queue full): fall back to the old guess, stricter
    if (G.taggedThisCapture == 0) { if (G.capturesWithoutTags < 1000) ++G.capturesWithoutTags; } else G.capturesWithoutTags = 0;
    G.legacyCache = G.capturesWithoutTags > 30;
    G.taggedThisCapture = 0;
    const double now = NowMs();
    G.temp.reserve(G.draws.size());
    for (const Draw& d : G.draws)
    {
        if (d.fbo != main->id) continue;
        const bool cacheable = d.cacheable || (G.legacyCache && d.kind == PS_KIND_NONE && !BufHot(d.pos.vbo) && !BufHot(d.ibo));
        if (!cacheable)
        {
            G.temp.emplace_back(); CEntry& e = G.temp.back();
            e.d = d; e.seen = now; e.hits = 1; e.seenCapture = G.captureId; e.temp = true;
            continue;
        }
        const uint64_t k = DrawKey(d);
        auto it = G.cache.find(k);
        if (it == G.cache.end()) { it = G.cache.emplace(k, CEntry()).first; it->second.key = k; }
        CEntry& e = it->second;
        if (e.seenCapture != G.captureId) ++e.hits;                              // twice in ONE frame (multi-pass) is not "stable"
        e.d = d; e.seen = now; e.miss = 0; e.seenCapture = G.captureId; e.dead = false;
    }
    const float keepR = G.s.shadowDist * 1.5f + 260.f;
    int kept = 0;
    for (auto it = G.cache.begin(); it != G.cache.end();)
    {
        CEntry& e = it->second;
        bool erase = e.dead;
        if (!erase && e.seenCapture != G.captureId)
        {
            const float dx = e.d.obj[12] - G.cam[0], dy = e.d.obj[13] - G.cam[1], dz = e.d.obj[14] - G.cam[2];
            const uint32_t gv = BufGen(e.d.pos.vbo), gi = BufGen(e.d.ibo), gu = e.d.uv.vbo ? BufGen(e.d.uv.vbo) : e.d.uvGen;
            if (gv != e.d.vboGen || gi != e.d.iboGen || gu != e.d.uvGen) erase = true;              // the game rewrote / freed the mesh
            else if (G.legacyCache && e.hits < 2) erase = true;                                    // legacy: seen once and gone = moving
            else if (now - e.seen > (G.legacyCache ? 20000.0 : 90000.0)) erase = true;
            else if (G.haveCam && dx * dx + dy * dy + dz * dz > keepR * keepR) erase = true;       // left behind
            else if (main->haveVP && main->haveCam && ProbablyDrawn(*main, &e.d.obj[12], main->cam, 110.f) && ++e.miss >= 2) erase = true;   // in front of us, not drawn: gone
            else ++kept;
        }
        if (erase) { it = G.cache.erase(it); continue; }
        ++it;
    }
    if ((int)G.cache.size() > kMaxCache)
    {   // too many: drop the ones not seen for the longest time (never a full clear - that made every remembered shadow vanish at once)
        std::vector<std::pair<double, uint64_t>> age; age.reserve(G.cache.size());
        for (auto& kv : G.cache) if (kv.second.seenCapture != G.captureId) age.emplace_back(kv.second.seen, kv.first);
        std::sort(age.begin(), age.end());
        const size_t drop = std::min(age.size(), G.cache.size() - (size_t)(kMaxCache * 9 / 10));
        for (size_t i = 0; i < drop; ++i) G.cache.erase(age[i].second);
    }
    G.list.reserve(G.cache.size() + G.temp.size());
    for (CEntry& e : G.temp) G.list.push_back(&e);
    for (auto& kv : G.cache) G.list.push_back(&kv.second);
    for (CEntry* e : G.list)
    {
        const float dx = e->d.obj[12] - G.cam[0], dy = e->d.obj[13] - G.cam[1], dz = e->d.obj[14] - G.cam[2];
        e->dist2 = dx * dx + dy * dy + dz * dz;
    }
    const uint32_t cid = G.captureId;
    std::sort(G.list.begin(), G.list.end(), [cid](const CEntry* a, const CEntry* b) {
        const bool fa = a->seenCapture == cid, fb = b->seenCapture == cid;
        if (fa != fb) return fa;                                                 // drawn by the game this time first
        if (a->dist2 != b->dist2) return a->dist2 < b->dist2;                    // then nearest first
        return a->key < b->key;                                                  // stable order = the same draws survive the caps every capture
    });
    G.stats.cacheSize = (int)G.cache.size(); G.stats.cacheKept = kept;
}

// sun direction (toward the sun), low-passed so the clock-mod steps never pop; false = no shadows this time (night, interior ...)
// Preferred source: the game's own CTimeCycle sun vector (the one the sun disc / coronas use). Fallback: the directional-light uniform.
bool UpdateSun()
{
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
    if (!G.haveSun || Dot3(G.sun, L) < 0.f) { memcpy(G.sun, L, sizeof(L)); G.haveSun = true; }   // 1.6.0: sun <-> moon switch: no swing through the horizon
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
    if (G.fade <= 0.001f) { Note(lr.moon ? "night - ShadowsAtNight is off" : "sun on the horizon (sun / moon swap)"); return false; }
    return true;
}

// Draws G.list (this capture's casters + remembered ones) for cascade `cascade` (0 near, 1 far); culls by distance from the cascade centre.
// The caller has bound the target, viewport, depth state, program and the light matrix.
int DrawList(const Prog& p, int cascade, const float center[3], float reach, int maxDraws, int& rej, int& fromCache, int& errs)
{
    GLuint curVbo = 0xffffffffu, curIbo = 0xffffffffu, curTex = 0xffffffffu;
    bool uvOn = false; int curWind = -1;
    std::unordered_map<GLuint, GLint> iboSize, vboSize;
    int drawn = 0;
    glActiveTexture(GL_TEXTURE0);
    psrg::IsolateAttribs(1, 8);                                  // 1.6.1: the game's other attributes must not be fetched for our draws
    for (CEntry* ep : G.list)
    {
        CEntry& e = *ep; const Draw& d = e.d;
        if (e.dead) continue;
        if (drawn >= maxDraws) break;
        const bool fresh = e.seenCapture == G.captureId;           // drawn by the game this capture (otherwise: remembered)
        // LOD stand-ins: the real model casts near the camera (a remembered LOD next to the real building = a doubled / box shadow);
        // LOD trees never cast (their crossed boxes have no leaf shape)
        if (d.kind == PS_KIND_LODTREE || (d.kind == PS_KIND_LOD && (cascade == 0 || !fresh))) { ++rej; continue; }
        const float dx = d.obj[12] - center[0], dy = d.obj[13] - center[1], dz = d.obj[14] - center[2];
        if (dx * dx + dy * dy + dz * dz > reach * reach) { ++rej; ++G.stats.rejDistance; continue; }
        // the game rewrote one of the buffers after the draw (dynamic / streamed): its content is no longer this mesh
        if (G.bufTracking && (BufGen(d.pos.vbo) != d.vboGen || BufGen(d.ibo) != d.iboGen || (d.uv.vbo && BufGen(d.uv.vbo) != d.uvGen)))
        { ++rej; ++G.stats.rejStale; if (!e.temp) e.dead = true; continue; }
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
        // remembered textures can be freed too: an alpha-tested caster without its texture is skipped (never cast as a solid box)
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
        float uvScale = 1.f;
        if (cut)
        {
            if (d.uv.vbo != curVbo) { glBindBuffer(GL_ARRAY_BUFFER, d.uv.vbo); curVbo = d.uv.vbo; }
            glVertexAttribPointer(1, d.uv.size, d.uv.type, d.uv.norm != 0, d.uv.stride, (const void*)d.uv.ptr);
            glEnableVertexAttribArray(1); uvOn = true;
            if ((d.uv.type == GL_SHORT || d.uv.type == GL_UNSIGNED_SHORT) && !d.uv.norm) uvScale = 1.f / 512.f;   // the game divides by 512.0
            if (d.tex != curTex) { glBindTexture(GL_TEXTURE_2D, d.tex); curTex = d.tex; }
        }
        else if (uvOn) { glDisableVertexAttribArray(1); uvOn = false; }
        glUniform1f(p.uAlpha, cut ? d.alphaRef : 0.f);
        glUniform1f(p.uUvScale, uvScale);
        glUniformMatrix4fv(p.uObj, 1, GL_FALSE, d.obj);
        if (d.wind != curWind) { glUniform1f(p.uWind, (float)d.wind); curWind = d.wind; }
        glDrawElements(d.mode, d.count, GL_UNSIGNED_SHORT, (const void*)d.off);
        ++drawn; if (!fresh) ++fromCache;
        if ((drawn & 255) == 0) { if (glGetError() != GL_NO_ERROR) ++errs; }
    }
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    while (glGetError() != GL_NO_ERROR) ++errs;
    return drawn;
}

void FinishList()
{
    for (CEntry* ep : G.list) if (ep->dead && !ep->temp) G.cache.erase(ep->key);      // after drawing: the list holds pointers into the map
    G.list.clear(); G.temp.clear();
    G.stats.cacheSize = (int)G.cache.size();
}

// =====================================================================================================================
// 1.4.3 deferred method (default)
// =====================================================================================================================
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE 0x884C
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#endif
const float kDefDepth = 260.f;                  // half-extent of the cascades along the sun direction (m)

bool DefBuild(GLuint& out, const char* vsRel, const char* fsRel)
{
    std::string vs, fs;
    if (!GLSL_Source(vsRel, vs) || !GLSL_Source(fsRel, fs)) { PS_Log("deferred shadows: %s / %s are not built into the mod", vsRel, fsRel); return false; }
    GLuint v = 0, f = 0;
    if (!Compile(v, GL_VERTEX_SHADER, vs.c_str())) { GLSL_MarkFailed(vsRel, "did not compile - see tyfmcgfx_log.txt"); return false; }
    if (!Compile(f, GL_FRAGMENT_SHADER, fs.c_str())) { glDeleteShader(v); GLSL_MarkFailed(fsRel, "did not compile - see tyfmcgfx_log.txt"); return false; }
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glLinkProgram(p); glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[512] = ""; glGetProgramInfoLog(p, sizeof(log), nullptr, log); PS_Log("deferred shadows: %s + %s link failed: %s", vsRel, fsRel, log); glDeleteProgram(p); GLSL_MarkFailed(fsRel, "link failed - see tyfmcgfx_log.txt"); return false; }
    out = p; return true;
}

bool DefEnsurePrograms()
{
    Deferred& D = G.def;
    if (D.failed) return false;
    if (!D.checked)
    {
        D.checked = true;
        const char* ver = (const char*)glGetString(GL_VERSION);
        D.es3 = ver && strstr(ver, "OpenGL ES 3") != nullptr;
        if (!D.es3) { D.failed = true; Note("Shadow needs OpenGL ES 3.0 (this GPU / driver only has ES 2)"); return false; }
    }
    if (D.caster.id && D.mask.id && D.apply) return true;
    if (!D.caster.id)
    {
        if (!DefBuild(D.caster.id, "vertex/shadow_depth.glsl", "fragment/shadow_depth.glsl")) { D.failed = true; Note("shadow_depth.glsl failed - see tyfmcgfx_log.txt"); return false; }
        GLuint p = D.caster.id;
        D.caster.uLVP = glGetUniformLocation(p, "uLightVP"); D.caster.uObj = glGetUniformLocation(p, "uObj"); D.caster.uTex = glGetUniformLocation(p, "uTex");
        D.caster.uAlpha = glGetUniformLocation(p, "uAlpha"); D.caster.uUvScale = glGetUniformLocation(p, "uUvScale");
        D.caster.uWindA = glGetUniformLocation(p, "uWindA"); D.caster.uWindB = glGetUniformLocation(p, "uWindB"); D.caster.uWind = glGetUniformLocation(p, "uWind");
    }
    if (!D.mask.id)
    {
        if (!DefBuild(D.mask.id, "vertex/shadow_screen.glsl", "fragment/shadow_mask.glsl")) { D.failed = true; Note("shadow_mask.glsl failed - see tyfmcgfx_log.txt"); return false; }
        MaskProg& m = D.mask; GLuint p = m.id;
        m.uDepth = glGetUniformLocation(p, "uDepth");
        for (int i = 0; i < kMaxCasc; ++i) { char n[8]; snprintf(n, sizeof(n), "uMap%d", i); m.uMap[i] = glGetUniformLocation(p, n); snprintf(n, sizeof(n), "uL%d", i); m.uL[i] = glGetUniformLocation(p, n); }
        m.uRaw[0] = glGetUniformLocation(p, "uRaw0"); m.uRaw[1] = glGetUniformLocation(p, "uRaw1"); m.uPcss = glGetUniformLocation(p, "uPcss");
        m.uIVP = glGetUniformLocation(p, "uIVP"); m.uTexB = glGetUniformLocation(p, "uTexB");
        m.uP = glGetUniformLocation(p, "uP"); m.uSun = glGetUniformLocation(p, "uSun"); m.uTex = glGetUniformLocation(p, "uTex");
        m.uFog = glGetUniformLocation(p, "uFog"); m.uShade = glGetUniformLocation(p, "uShade"); m.uTint = glGetUniformLocation(p, "uTint");
        m.uFlags = glGetUniformLocation(p, "ShaderFlags"); m.uSunVector = glGetUniformLocation(p, "SunVector"); m.uUnder = glGetUniformLocation(p, "UnderWaterness");
    }
    if (!D.apply)
    {
        if (!DefBuild(D.apply, "vertex/shadow_screen.glsl", "fragment/shadow_apply.glsl")) { D.failed = true; Note("shadow_apply.glsl failed - see tyfmcgfx_log.txt"); return false; }
        D.applyMask = glGetUniformLocation(D.apply, "uMask");
    }
    if (!D.blur.id && !D.blurFailed)
    {   // optional: a failed blur only loses the soft mask
        if (DefBuild(D.blur.id, "vertex/shadow_screen.glsl", "fragment/shadow_blur.glsl"))
        { GLuint p = D.blur.id; D.blur.uMask = glGetUniformLocation(p, "uMask"); D.blur.uDepth = glGetUniformLocation(p, "uDepth"); D.blur.uDir = glGetUniformLocation(p, "uDir"); D.blur.uP = glGetUniformLocation(p, "uP"); }
        else D.blurFailed = true;
    }
    if (!D.rawSampler)
    {
        glGenSamplers(1, &D.rawSampler);
        glSamplerParameteri(D.rawSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glSamplerParameteri(D.rawSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glSamplerParameteri(D.rawSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glSamplerParameteri(D.rawSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glSamplerParameteri(D.rawSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    return true;
}

bool DefEnsureMaps(int res)
{
    Deferred& D = G.def;
    const int nc = G.s.shadowCascades >= 4 ? 4 : 2;
    if (D.mapFbo[0] && D.mapRes == res && D.nc == nc) return true;
    for (int i = 0; i < kMaxCasc; ++i)
    {
        if (D.mapFbo[i]) glDeleteFramebuffers(1, &D.mapFbo[i]);
        if (D.mapTex[i]) glDeleteTextures(1, &D.mapTex[i]);
        D.mapFbo[i] = D.mapTex[i] = 0; D.mapReady[i] = false;
    }
    D.mapRes = res; D.nc = nc;
    for (int i = 0; i < nc; ++i)
    {
        glGenTextures(1, &D.mapTex[i]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, D.mapTex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, res, res, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);         // + compare mode = hardware 2x2 PCF
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glGenFramebuffers(1, &D.mapFbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, D.mapFbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, D.mapTex[i], 0);
        const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE) { PS_Log("deferred shadows: %d^2 depth target incomplete 0x%x", res, st); D.failed = true; Note("shadow depth target unsupported"); return false; }
    }
    return true;
}

bool DefEnsureMask(int w, int h)
{
    Deferred& D = G.def;
    if (D.maskFbo && D.mw == w && D.mh == h) return true;
    GLuint* texs[2] = { &D.maskTex, &D.tmpTex }; GLuint* fbos[2] = { &D.maskFbo, &D.tmpFbo };
    for (int i = 0; i < 2; ++i) { if (*fbos[i]) glDeleteFramebuffers(1, fbos[i]); if (*texs[i]) glDeleteTextures(1, texs[i]); *fbos[i] = *texs[i] = 0; }
    D.mw = w; D.mh = h;
    for (int i = 0; i < 2; ++i)
    {   // [1] = ping-pong target of the soft-mask blur
        glGenTextures(1, texs[i]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, *texs[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, fbos[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, *fbos[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *texs[i], 0);
        const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE) { PS_Log("deferred shadows: mask target %dx%d incomplete 0x%x", w, h, st); D.failed = true; Note("shadow mask target incomplete - off"); return false; }
    }
    return true;
}

// double-precision 4x4 helpers (column-major like GL)
void MulD(const double* a, const double* b, double* o) { for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) { double s = 0; for (int k = 0; k < 4; ++k) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; } }
bool InvD(const double* m, double* inv)
{
    double t[16];
    t[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    t[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    t[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    t[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    t[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    t[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    t[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    t[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    t[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    t[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    t[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    t[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    t[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    t[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    t[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    t[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    double det = m[0] * t[0] + m[1] * t[4] + m[2] * t[8] + m[3] * t[12];
    if (fabs(det) < 1e-30) return false;
    det = 1.0 / det;
    for (int i = 0; i < 16; ++i) inv[i] = t[i] * det;
    return true;
}
// M * translate(t): the matrix then takes (world - camera) instead of world positions
void RelToCam(const float* m, const float t[3], float* out)
{
    for (int i = 0; i < 12; ++i) out[i] = m[i];
    for (int r = 0; r < 4; ++r) out[12 + r] = (float)((double)m[r] * t[0] + (double)m[4 + r] * t[1] + (double)m[8 + r] * t[2] + (double)m[12 + r]);
}

// casters -> the two cascades (near every capture, far every second one)
void DefRenderCascades()
{
    Deferred& D = G.def;
    G.stats.captured = (int)G.draws.size();
    if (G.draws.empty()) { Note("no world draws captured (the draw hook is not active?)"); return; }
    if (!G.haveCam) { Note("camera uniform not found"); return; }
    static const int kRes[3] = { 512, 1024, 2048 };
    const int res = kRes[G.s.shadowRes < 0 ? 0 : (G.s.shadowRes > 2 ? 2 : G.s.shadowRes)];
    if (!DefEnsureMaps(res)) return;
    const double t0 = NowMs();
    const float far = G.s.shadowDist, nearR = fminf(fmaxf(far * 0.28f, 14.f), 40.f);
    const int nc = D.nc;
    float radii[kMaxCasc] = { nearR, far, far, far };
    if (nc == 4) { radii[1] = fmaxf(nearR * 2.2f, far * 0.25f); radii[2] = fmaxf(radii[1] * 1.8f, far * 0.5f); radii[3] = far; }
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_DITHER);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE); glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glClearDepthf(1.f);
    glUseProgram(D.caster.id);
    glUniform1i(D.caster.uTex, 0);
    int drawn = 0, rej = 0, errs = 0, fromCache = 0;
    for (int c = 0; c < nc; ++c)
    {   // near: every capture; 2nd: every second one; 3rd / 4th (4-cascade mode): every fourth one, staggered
        if (c == 1 && D.mapReady[1] && (D.captures & 1)) continue;
        if (c == 2 && D.mapReady[2] && (D.captures & 3) != 1) continue;
        if (c == 3 && D.mapReady[3] && (D.captures & 3) != 3) continue;
        const float R = radii[c];
        float vp[16];
        Shadow_BuildLightMatrix(G.sunUsed, G.cam, R, kDefDepth, res, vp);
        glBindFramebuffer(GL_FRAMEBUFFER, D.mapFbo[c]);
        glViewport(0, 0, res, res);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUniformMatrix4fv(D.caster.uLVP, 1, GL_FALSE, vp);
        {   // 1.6.18: this frame's wind for the leaves / grass / flags that sway
            const pswind::State& w = pswind::G();
            glUniform4f(D.caster.uWindA, w.uA[0].load(), w.uA[1].load(), w.uA[2].load(), w.uA[3].load());
            glUniform4f(D.caster.uWindB, w.uB[0].load(), w.uB[1].load(), w.uB[2].load(), w.uB[3].load());
        }
        drawn += DrawList(D.caster, c, G.cam, c == 0 ? R * 1.5f + 60.f : R * 1.5f + 160.f, c == 0 ? 5000 : 6000, rej, fromCache, errs);
        if (G.s.pedShadows == 1) { drawn += pspc::Replay(vp, -1, G.cam, R * 1.5f + 30.f); glUseProgram(D.caster.id); glUniform1i(D.caster.uTex, 0); }   // 1.6.19 peds / player
        memcpy(D.lvp[c], vp, sizeof(vp)); D.R[c] = R; D.mapReady[c] = true;
    }
    FinishList();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    ++D.captures;
    if (errs > 8) { if ((++G.glErrors % 300) == 1) PS_Log("shadow: %d GL errors this frame (kept on)", errs); }   // 1.6.11: never disables Shadow
    G.stats.bufWrites = G.bufWrites; G.stats.bufTracked = G.bufTracking; G.stats.tagsOn = !G.legacyCache;
    G.stats.replayed = drawn; G.stats.rejected += rej; G.stats.resolution = res; G.stats.cacheKept = fromCache;
    G.stats.cpuMs = (float)(NowMs() - t0);
    if (G.logTick == 1 || G.logTick == 600 || G.logTick == 3600)
        PS_FileLog("shadows: drawing - captured=%d replayed=%d cache=%d othertargets=%d rej(blend=%d nodepth=%d noibo=%d vfmt=%d noshader=%d mode=%d dist=%d stale=%d) res=%d sun=(%.2f %.2f %.2f) src=%s fade=%.2f %.1fms",
                   G.stats.captured, drawn, G.stats.cacheSize, G.stats.otherTargets, G.stats.rejBlend, G.stats.rejNoDepthWrite, G.stats.rejNoIndexBuffer, G.stats.rejVertexFormat, G.stats.rejNoShaderInfo, G.stats.rejMode,
                   G.stats.rejDistance, G.stats.rejStale, res, G.sun[0], G.sun[1], G.sun[2], G.stats.sunSource == 1 ? "timecycle" : "light", G.fade, G.stats.cpuMs);
    if (G.logTick++ % 120 == 0)
        PS_Log("shadows (deferred): captured=%d rendered=%d (cascades %d^2, near %.0f m / far %.0f m) cache=%d kept=%d othertargets=%d tags=%s alphatest=%s buffers=%s(%u writes) "
               "rej: blend=%d nodepthwrite=%d noibo=%d vformat=%d noshader=%d mode=%d dist=%d stale=%d sun=(%.2f %.2f %.2f) %.1fms",
               G.stats.captured, drawn, res, nearR, far, G.stats.cacheSize, fromCache, G.stats.otherTargets, G.legacyCache ? "MISSING (legacy cache)" : "on",
               G.atFunc ? "game state" : "shader only", G.bufTracking ? "tracked" : "untracked", G.bufWrites, G.stats.rejBlend, G.stats.rejNoDepthWrite, G.stats.rejNoIndexBuffer,
               G.stats.rejVertexFormat, G.stats.rejNoShaderInfo, G.stats.rejMode, G.stats.rejDistance, G.stats.rejStale, G.sun[0], G.sun[1], G.sun[2], G.stats.cpuMs);
}

// mask (scene depth + cascades -> multiply factor) and apply (scene colour *= mask). The scene target is bound when this runs.
bool CamMatrices(const FrameCam& fc, float ivp[16], float vp[16])
{   // inverse view-projection relative to the camera: ndc -> world - camera (double precision: world coordinates reach 3000 m)
    double P[16], V[16], PV[16], T[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}, PVT[16], I[16];
    for (int i = 0; i < 16; ++i) { P[i] = fc.proj[i]; V[i] = fc.view[i]; }
    T[12] = fc.cam[0]; T[13] = fc.cam[1]; T[14] = fc.cam[2];
    MulD(P, V, PV); MulD(PV, T, PVT);
    if (!InvD(PVT, I)) return false;
    for (int i = 0; i < 16; ++i) { ivp[i] = (float)I[i]; if (vp) vp[i] = (float)PVT[i]; }
    return true;
}

void DefMaskAndApply(GLint sceneFbo, GLuint depthTex, int w, int h)
{
    Deferred& D = G.def;
    const int nc = D.nc;
    for (int i = 0; i < nc; ++i) if (!D.mapReady[i]) return;
    const FrameCam& fc = D.cam;
    float ivp[16];
    if (!CamMatrices(fc, ivp, nullptr)) { Note("camera matrix not invertible"); return; }
    float L[kMaxCasc][16];
    for (int i = 0; i < kMaxCasc; ++i) RelToCam(D.lvp[i < nc ? i : nc - 1], fc.cam, L[i]);

    const int scale = (G.s.shadowMaskHalf || G.level >= 2) ? 2 : 1;      // adaptive quality 2+: half-res mask
    const int mw = (w + scale - 1) / scale, mh = (h + scale - 1) / scale;
    if (!DefEnsureMask(mw, mh)) return;
    const float res = (float)D.mapRes;
    const float strength = G.s.shadowStrength * G.fade * ((G.s.shadowTimecyc && G.tcValid) ? G.tcMul : 1.f) * g_shadowLightScale
                         * (1.f - psor::StormSunCut());   // 1.6.31 StormLight: the sun shadows fade out under storm clouds (smooth, real time)

    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_TEST);
    glDisable(GL_DITHER); glDisable(GL_POLYGON_OFFSET_FILL); glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    for (int i = 0; i < 8; ++i) glDisableVertexAttribArray(i);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    // ---- mask
    glBindFramebuffer(GL_FRAMEBUFFER, D.maskFbo);
    glViewport(0, 0, mw, mh);
    const MaskProg& m = D.mask;
    glUseProgram(m.id);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, depthTex);
    for (int i = 0; i < kMaxCasc; ++i) { glActiveTexture(GL_TEXTURE1 + i); glBindTexture(GL_TEXTURE_2D, D.mapTex[i < nc ? i : nc - 1]); }
    const bool pcss = G.s.shadowPcss && D.rawSampler;
    for (int i = 0; i < 2; ++i) { glActiveTexture(GL_TEXTURE5 + i); glBindTexture(GL_TEXTURE_2D, D.mapTex[i]); glBindSampler(5 + i, D.rawSampler); }
    glUniform1i(m.uDepth, 0);
    for (int i = 0; i < kMaxCasc; ++i) { glUniform1i(m.uMap[i], 1 + i); glUniformMatrix4fv(m.uL[i], 1, GL_FALSE, L[i]); }
    glUniform1i(m.uRaw[0], 5); glUniform1i(m.uRaw[1], 6);
    glUniformMatrix4fv(m.uIVP, 1, GL_FALSE, ivp);
    glUniform4f(m.uP, (float)scale, fc.cam[2] > 0.5f ? fc.cam[2] : 0.f, G.s.shadowSoft, G.s.shadowBias);
    glUniform4f(m.uSun, G.sun[0], G.sun[1], G.sun[2], 0.5f / kDefDepth);
    glUniform4f(m.uTex, 2.f * D.R[0] / res, 2.f * D.R[nc > 1 ? 1 : 0] / res, 1.f / res, 1.f / res);
    glUniform4f(m.uTexB, 2.f * D.R[nc > 2 ? 2 : nc - 1] / res, 2.f * D.R[nc - 1] / res, (float)nc, 0.f);
    glUniform4f(m.uPcss, pcss ? 1.f : 0.f, 0.035f * (0.5f + G.s.shadowSoft), 2.f * kDefDepth, 0.f);   // on, sun "size" (penumbra growth per metre), light depth range
    if (fc.haveFog && fc.fog[2] > 0.f) glUniform2f(m.uFog, fc.fog[0], fc.fog[2]); else glUniform2f(m.uFog, 0.f, 0.f);
    glUniform4f(m.uShade, strength, G.s.shadowTint, 0.6f, 0.f);
    glUniform3f(m.uTint, G.s.shadowTintR, G.s.shadowTintG, G.s.shadowTintB);
    if (m.uFlags >= 0) glUniform1i(m.uFlags, 0x20000000 | 0x100);
    if (m.uSunVector >= 0) glUniform3f(m.uSunVector, D.sunVector[0], D.sunVector[1], D.sunVector[2]);
    if (m.uUnder >= 0) glUniform1f(m.uUnder, D.underwater);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindSampler(5, 0); glBindSampler(6, 0);
    // ---- 1.5 soft shadow mask: separable depth-aware gaussian (mask -> tmp -> mask)
    if (G.s.shadowBlurOn && D.blur.id && G.level < 3)
    {
        const BlurProg& b = D.blur;
        glUseProgram(b.id);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, depthTex);
        glUniform1i(b.uMask, 0); glUniform1i(b.uDepth, 1);
        const float A = fc.proj[10], B = fc.proj[14];
        glUniform4f(b.uP, (float)scale, A, B, 0.f);
        glBindFramebuffer(GL_FRAMEBUFFER, D.tmpFbo);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, D.maskTex);
        glUniform2f(b.uDir, 1.f / mw, 0.f); glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, D.maskFbo);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, D.tmpTex);
        glUniform2f(b.uDir, 0.f, 1.f / mh); glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // ---- apply: scene colour *= mask (alpha untouched)
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)sceneFbo);
    glViewport(0, 0, w, h);
    glUseProgram(D.apply);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, D.maskTex);
    glUniform1i(D.applyMask, 0);
    glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    ++D.applied;
    G.ready = true; G.stats.ready = true;
    Note("ok (deferred)");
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
    // 1.4.5: adaptive quality no longer switches shadows off (level 3 did it silently: "0 captured" and a stale status line);
    // it only lowers the update rate and the mask resolution (Shadow_EndFrame / DefMaskAndApply)
    const bool was = G.enabled;
    G.enabled = s.enabled && s.shadows && !G.failed && !G.noHighp;
    G.stats.enabled = G.enabled;
    if (!G.enabled && !G.failed && !G.noHighp)
        Note(!s.enabled ? "off: TyFMCGFX master switch is off" : "off: Shadow is unchecked (the Low preset turns it off - pick Medium or High)");
    else if (G.enabled && !was) Note("starting (deferred)...");
    G.s.shadowMethod = 0;                                       // 1.4.6: always Deferred (like libZyZGFX64) - the 1.4.2 in-shader method is gone
    G.stats.deferred = true;
    Scene_SetWanted((G.enabled && !G.def.failed) || G.def.camService);
}

void Shadow_SetCameraService(bool on) { G.def.camService = on; }
bool Shadow_SceneWanted() { return G.enabled && !G.def.failed; }

bool Shadow_GetFrameCamera(PSFrameCam& o)
{
    Deferred& D = G.def;
    const FrameCam* fc = D.cam.ok ? &D.cam : ((D.lastCam.ok && G.frame - D.lastCamFrame <= 2) ? &D.lastCam : nullptr);
    o.ok = false;
    if (!fc) return false;
    if (!CamMatrices(*fc, o.ivp, o.vp)) return false;
    memcpy(o.view, fc->view, sizeof(o.view)); memcpy(o.proj, fc->proj, sizeof(o.proj)); memcpy(o.cam, fc->cam, sizeof(o.cam));
    o.fbo = fc->fbo; o.haveFog = fc->haveFog; memcpy(o.fog, fc->fog, sizeof(o.fog));
    if (!Scene_DepthOf(o.fbo, o.depthTex, o.w, o.h)) return false;
    if (o.w <= 0 || o.h <= 0) { GLint vp[4] = {0, 0, 0, 0}; glGetIntegerv(GL_VIEWPORT, vp); o.w = vp[2]; o.h = vp[3]; }
    if (o.w < 16 || o.h < 16) return false;
    o.mapOk = G.enabled && D.mapReady[0] && G.fade > 0.001f && G.ready;
    o.mapTex = D.mapTex[0]; o.mapR = D.R[0]; o.shadowFade = G.fade;
    if (o.mapOk) { RelToCam(D.lvp[D.nc > 1 ? 1 : 0], fc->cam, o.lvp); o.mapTex = D.mapTex[D.nc > 1 ? 1 : 0]; o.mapR = D.R[D.nc > 1 ? 1 : 0]; }   // a wider cascade for the god rays
    o.depthRange = 2.f * kDefDepth;
    o.ok = true;
    return true;
}

bool Shadow_Deferred() { return true; }

void Shadow_SetDrawKind(int kind) { G.kind = kind; }
void Shadow_SetGameCamera(const void* theCamera) { g_theCamera = (const char*)theCamera; }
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

void Shadow_SetFrameGlobals(float underwater, const float sunVector[3])
{
    G.def.underwater = underwater;
    memcpy(G.def.sunVector, sunVector, sizeof(G.def.sunVector));
}

bool Shadow_WantCamera() { return (G.enabled || G.def.camService) && !G.def.cam.ok && Scene_Wanted(); }

// deferred: the camera of THIS frame (the mask is rebuilt every frame, the casters only every N frames)
void Shadow_RecordCamera()
{
    if (G.def.cam.ok) return;
    GLint prog = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    if (!prog) return;
    PInfo& pi = GetProg((GLuint)prog);
    if (pi.obj < 0 || pi.view < 0 || pi.proj < 0) return;                             // 2D / HUD shaders
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    GLuint dt = 0; int w = 0, h = 0;
    if (!Scene_DepthOf(fb, dt, w, h)) return;                                           // not the scene target (ped shadows, reflections)
    FrameCam& c = G.def.cam;
    float view[16], proj[16], cu[3] = {0, 0, 0}, cam[3];
    glGetUniformfv((GLuint)prog, pi.view, view); glGetUniformfv((GLuint)prog, pi.proj, proj);
    if (pi.cam >= 0) glGetUniformfv((GLuint)prog, pi.cam, cu);
    const int src = ValidCamera(view, proj, pi.cam >= 0, cu, cam);
    if (!src) { ++G.stats.camRejected; return; }
    memcpy(c.view, view, sizeof(view)); memcpy(c.proj, proj, sizeof(proj)); memcpy(c.cam, cam, sizeof(cam));
    G.stats.camSource = src;
    c.haveFog = pi.fog >= 0; if (c.haveFog) glGetUniformfv((GLuint)prog, pi.fog, c.fog);
    c.fbo = fb; c.ok = true;
    G.def.lastCam = c; G.def.lastCamFrame = G.frame;
}

void Shadow_BeginScene()
{
    G.stats.camRejected = 0;
    G.def.cam.ok = false; G.def.sceneDone = false; G.kind = 0;
}

// render thread, right after the game's RenderScene (event 2): the scene target holds the 3D world, nothing 2D yet
bool Shadow_AfterSceneNeeded() { return G.enabled && !G.def.sceneDone && !G.def.failed; }

void Shadow_AfterScene()
{
    Deferred& D = G.def;
    if (!Shadow_AfterSceneNeeded()) return;
    D.sceneDone = true;
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    if (!DefEnsurePrograms()) { G.capturing = false; return; }
    if (G.capturing)
    {   // this frame's world draws are complete: casters -> cascades
        G.capturing = false;
        Commit();
        if (UpdateSun()) DefRenderCascades();
        G.draws.clear(); G.vcache.clear(); G.fbos.clear(); G.list.clear(); G.temp.clear();
    }
    else if (!UpdateSun()) return;                       // sun under the horizon: no mask
    if (G.fade <= 0.001f) return;
    if (!D.cam.ok && D.lastCam.ok && G.frame - D.lastCamFrame <= 2) { D.cam = D.lastCam; G.stats.camSource = 3; }   // reuse, do not blink
    if (!D.cam.ok) { ++D.missedCam; if (D.missedCam % 300 == 1) Note("no camera seen in the scene target this frame"); return; }
    GLuint dt = 0; int w = 0, h = 0;
    GLint target = D.cam.fbo;
    if (!Scene_DepthOf(target, dt, w, h)) { ++D.missedDepth; Note("the scene target has no readable depth"); return; }
    if (w <= 0 || h <= 0) { GLint vp[4] = {0, 0, 0, 0}; glGetIntegerv(GL_VIEWPORT, vp); w = vp[2]; h = vp[3]; }   // foreign depth texture: viewport size
    if (w < 16 || h < 16) return;
    DefMaskAndApply(target, dt, w, h);
    (void)fb;
}

void Shadow_SetTimecyc(float mul, int raw, int rawMax, bool valid)
{
    G.tcValid = valid; G.tcMul = valid ? mul : 1.f;
    G.stats.timecycValid = valid; G.stats.timecycMul = G.tcMul; G.stats.timecycRaw = raw; G.stats.timecycMax = rawMax;
}

void Shadow_SetLightScale(float k) { g_shadowLightScale = k < 0.f ? 0.f : (k > 1.f ? 1.f : k); }
void Shadow_SetSunHint(const float v[3], bool valid)
{
    G.hintValid = valid;
    if (valid) { G.hint[0] = v[0]; G.hint[1] = v[1]; G.hint[2] = v[2]; }
}

bool Shadow_WantCapture() { return G.capturing; }

// 1.6.19: a skinned ped / player draw -> common/ps_pedcast.h (its real animated mesh casts; Rockstar's own ped shadow is off)
static void RecordPed(GLuint prog, const PInfo& pi, int mode, int count, uintptr_t off, GLint fb)
{
    if ((mode != 0 && mode != 1) || count < 3) return;
    GLboolean dm = GL_TRUE; glGetBooleanv(GL_DEPTH_WRITEMASK, &dm);
    if (!dm) return;
    if (glIsEnabled(GL_BLEND) && !pi.discard) return;           // translucent ped parts cast nothing
    GLint ibo = 0; glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo);
    if (!ibo) return;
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
    if (!G.def.cam.ok) Shadow_RecordCamera();
    if ((int)G.draws.size() >= kMaxDraws) return;
    if ((mode != 0 && mode != 1) || count < 3) { ++G.stats.rejected; ++G.stats.rejMode; return; }   // 0 = triangle list, 1 = strip (game's own primitive ids)
    const int kind = G.kind;
    if (kind != PS_KIND_NONE) ++G.taggedThisCapture;
    // 1.4.8: LOD stand-ins never cast. They are coarse copies that sit slightly above / around the real terrain and buildings,
    // so in the far cascade they shaded whole areas ("huge shadows from nothing"); LOD tree boxes never had a leaf shape.
    if (kind == PS_KIND_LODTREE || kind == PS_KIND_LOD) { ++G.stats.rejected; ++G.stats.rejLod; return; }
    // 1.6.15: the map casts the world only (buildings, houses, trees, grass, posts, props). Vehicles and peds already have Rockstar's
    //   own shadow; casting them into the map too gave a doubled shadow under CJ and every car.
    if (kind == PS_KIND_PED || kind == PS_KIND_VEHICLE)   // 1.6.25: always - CJ / peds / cars keep only Rockstar's shadow
        { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; }
    // 1.4.8: with the entity tags working, ONLY draws made by an object (CEntity::Render) cast. Everything else - clouds, sky,
    // water, rain, particles, coronas, the game's own shadow polygons, skid marks - comes from the game's shared immediate-mode
    // buffers that are refilled many times per frame: replayed after the scene they held other geometry = big random shadows.
    if (kind == PS_KIND_NONE && !G.legacyCache) { ++G.stats.rejected; ++G.stats.rejUntagged; return; }
    GLint prog = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    if (!prog) return;
    // 1.4.6: only draws into the game's SCENE target (the one with our depth texture): ped-shadow / reflection / mirror passes
    // use the same shaders with other cameras, and they used to eat the draw budget so random world casters went missing
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    { GLuint t = 0; int w = 0, h = 0; if (!Scene_DepthOf(fb, t, w, h)) { ++G.stats.otherTargets; return; } }
    PInfo& pi = GetProg((GLuint)prog);
    // 1.6.25: skinned (ped / player) draws never cast into the mod's map: Rockstar's own player shadow is the only one
    if (pi.obj < 0 || pi.bones >= 0 || pi.aPos < 0) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; }        // 2D / HUD / skinned: not a shadow caster
    // 1.6.9: peds (skinned) and vehicles keep Rockstar's own shadow (turned toward the sun by SunShadows); Shadow casts the world.
    const bool worldModel = G.s.shadowCastMore && (kind == PS_KIND_BUILDING || kind == PS_KIND_TREE || kind == PS_KIND_DYNAMIC);   // 1.6.24: tagged from CEntity in memory
    if (pi.env >= 0 && !G.s.shadowCastVehicles && !worldModel) { ++G.stats.rejected; ++G.stats.rejNoShaderInfo; return; }
    GLboolean dm = GL_TRUE; glGetBooleanv(GL_DEPTH_WRITEMASK, &dm);
    if (!dm) { ++G.stats.rejected; ++G.stats.rejNoDepthWrite; return; }                                               // sky dome, particles etc. do not write depth
    // alpha test: the game's own state (RQ_Command_rqSetAlphaTest statics: GL_GREATER / NOTEQUAL / GEQUAL with a 0..1 reference) or a
    // fragment shader that discards. 1.4.5 rejected EVERY blended draw - tree leaves are blended + alpha-tested in SA, so trees cast only
    // their trunk / LOD box. Now they cast their real leaf shape, cut out with the game's threshold.
    bool at = false; float ref = 0.f;
    if (G.atFunc && G.atRef) { const int f = *G.atFunc; const float r = *G.atRef; if (f >= GL_GREATER && f <= GL_GREATER + 2 && r >= 0.f && r < 1.f) { at = true; ref = r; } }
    const bool blend = glIsEnabled(GL_BLEND) != GL_FALSE;
    float alphaRef = 0.f;
    if (blend)
    {
        if (!(at || pi.discard || (!G.atFunc && !pi.srcKnown) || worldModel)) { ++G.stats.rejected; ++G.stats.rejBlend; return; }     // translucent without a cut-out: glass, water, effects
        if (kind == PS_KIND_NONE) { ++G.stats.rejected; ++G.stats.rejBlend; return; }                                    // blended + not an object: an effect
        alphaRef = fmaxf(at ? ref : 0.f, 0.5f);                                                                          // half-transparent glass does not cast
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

    FboInfo* fi = nullptr;
    for (FboInfo& f : G.fbos) if (f.id == fb) { fi = &f; break; }
    if (!fi) { if (G.fbos.size() >= 8) return; G.fbos.emplace_back(); fi = &G.fbos.back(); fi->id = fb; }
    ++fi->n;
    if (!fi->haveCam && pi.view >= 0 && pi.proj >= 0)
    {   // 1.4.7: camera + view of this target only from a validated main camera (see ValidCamera)
        float view[16], proj[16], cu[3] = {0, 0, 0}, cam[3];
        glGetUniformfv((GLuint)prog, pi.view, view); glGetUniformfv((GLuint)prog, pi.proj, proj);
        if (pi.cam >= 0) glGetUniformfv((GLuint)prog, pi.cam, cu);
        if (ValidCamera(view, proj, pi.cam >= 0, cu, cam))
        { memcpy(fi->view, view, sizeof(view)); memcpy(fi->proj, proj, sizeof(proj)); memcpy(fi->cam, cam, sizeof(cam)); fi->haveCam = fi->haveVP = true; }
    }

    Draw d;
    d.fbo = fb; d.kind = kind;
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
    {   // diffuse texture (unit 0) for the cut-out; the active unit is restored so the game's own tracker stays valid
        if (d.uv.size <= 0 || !d.uv.vbo)
        {   // alpha-tested but no readable texture coordinates: a blended draw would become a solid box - skip; an opaque one casts solid
            if (blend) { ++G.stats.rejected; ++G.stats.rejVertexFormat; return; }
            alphaRef = 0.f;
        }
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
    // cache only what cannot move: tagged static buildings / trees whose buffers the game is not refilling
    d.cacheable = (kind == PS_KIND_BUILDING || kind == PS_KIND_TREE) && !BufHot(d.pos.vbo) && !BufHot(d.ibo);
    G.draws.push_back(d);
}

void Shadow_EndFrame()
{
    if (G.capturing)
    {   // the capture ends at the after-scene event; still capturing here = that event never came this frame
        G.capturing = false;
        if (G.enabled && !G.def.failed)
        {
            const PSSceneStats& ss = Scene_Stats();
            G.stats.captured = (int)G.draws.size();
            if (!ss.rqSymbols || ss.rqBadLayout || ss.disabled) Note(ss.note[0] ? ss.note : "deferred shadows unavailable on this game version");
            else if (!ss.rqReady) Note("waiting for the game's render queue (after-scene event not delivered yet)");
            else if (ss.posted[2] == 0) Note("RenderScene was not called this frame (menu / loading screen?)");
            else if (!ss.depthTex) Note("no readable depth on the game's scene target yet (see Scene line below)");
            else Note("the after-scene pass did not run this frame");
        }
        G.draws.clear(); G.vcache.clear(); G.fbos.clear(); G.list.clear(); G.temp.clear();
    }
    G.def.cam.ok = false; G.def.sceneDone = false;
    ++G.frame;
    if (!G.enabled) return;
    // 1.6.9: the casters are redrawn EVERY frame (no UpdateEvery / adaptive skipping) - an older map left CJ under his own old shadow.
    G.capturing = true;
    pspc::BeginCapture();                       // 1.6.19
    if (G.capturing) { G.draws.clear(); G.vcache.clear(); G.fbos.clear(); G.haveCam = G.haveDir = false; G.stats.rejected = 0; G.stats.otherTargets = 0; G.stats.rejBlend = G.stats.rejNoDepthWrite = G.stats.rejNoIndexBuffer = G.stats.rejVertexFormat = G.stats.rejNoShaderInfo = G.stats.rejMode = G.stats.rejDistance = G.stats.rejStale = G.stats.rejUntagged = G.stats.rejLod = 0; }
}

void Shadow_Uniforms(float lightVP[16], float params[4])
{   // 1.4.6: the in-shader receivers are gone - the game's shaders always get "no shadow"
    memset(lightVP, 0, 16 * sizeof(float)); memset(params, 0, 4 * sizeof(float));
}

GLuint Shadow_Texture() { return G.def.maskTex; }
uint32_t Shadow_FrameId() { return G.frameId; }
bool Shadow_SetGuardFailed(bool failed)
{
    G.failed = failed; G.stats.guardTripped = failed;
    if (failed) Note("SAFE MODE: the game closed while the shadow pass was running last time. Tap 'Retry shadows' (works right away).");
    else Note("retry: shadows on");
    return G.failed;
}
void Shadow_ClearProgramCache() { G.progs.clear(); G.vcache.clear(); }
const PSShadowStats& Shadow_Stats() { return G.stats; }

void Shadow_ContextLost()
{
    bool failed = G.failed, cs = G.def.camService; PSSettings s = G.s; const int* af = G.atFunc; const float* ar = G.atRef; bool bt = G.bufTracking;
    G = ShadowState(); G.failed = failed; G.s = s; G.atFunc = af; G.atRef = ar; G.bufTracking = bt; G.def.camService = cs;
    g_buf.clear(); g_bufBig.clear(); psrg::Clear(); pspc::ContextLost();
    Note("context lost - rebuilding");
}

void Shadow_Shutdown()
{
    Deferred& D = G.def;
    if (D.caster.id) glDeleteProgram(D.caster.id);
    if (D.mask.id) glDeleteProgram(D.mask.id);
    if (D.apply) glDeleteProgram(D.apply);
    for (int i = 0; i < kMaxCasc; ++i) { if (D.mapFbo[i]) glDeleteFramebuffers(1, &D.mapFbo[i]); if (D.mapTex[i]) glDeleteTextures(1, &D.mapTex[i]); }
    if (D.maskFbo) glDeleteFramebuffers(1, &D.maskFbo);
    if (D.maskTex) glDeleteTextures(1, &D.maskTex);
    if (D.tmpFbo) glDeleteFramebuffers(1, &D.tmpFbo);
    if (D.tmpTex) glDeleteTextures(1, &D.tmpTex);
    if (D.blur.id) glDeleteProgram(D.blur.id);
    if (D.rawSampler) glDeleteSamplers(1, &D.rawSampler);
    G = ShadowState();
}
