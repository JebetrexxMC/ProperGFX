// TyFMCGFX 1.6.13 - Dynamic Shadow (32-bit): smooth, low-end sun / moon shadows. Replaces the old Shadow module (cache removed).
// Opaque world draws of a frame are captured (world matrix + buffers), re-rendered depth-only from the sun direction into a shadow map
// and sampled by the game's own object shaders (patched in ps_world.cpp). The sun direction is the game's own DirLightDirection, so it follows
// the time of day (the game clock, and so anything that sets it); strength follows timecyc.dat's Shdw column.
#pragma once
#define PS_SHADOW_LABEL "Dynamic Shadow"
#include "ps_settings.h"
#include <GLES2/gl2.h>
#include <stdint.h>

struct PSShadowStats
{
    bool  enabled = false, ready = false;
    int   captured = 0, replayed = 0, rejected = 0, resolution = 0;
    // why draws were not captured (per capture frame) - shown in the menu / logcat so a failing setup can be diagnosed from one screenshot
    int   rejBlend = 0, rejNoDepthWrite = 0, rejNoIndexBuffer = 0, rejVertexFormat = 0, rejNoShaderInfo = 0, rejMode = 0, rejDistance = 0, rejStale = 0;
    int   seen = 0, rejNoProgram = 0;   // 1.6.7: draw calls that reached the capture this frame / drawn without a bound program
    int   captureSource = 0;           // 1.6.7: 1 = render-queue command (rqDrawIndexed), 2 = glDrawElements in libGTASA's GOT (like Real Shadow Sun)
    int   lastSeen = 0, lastCaptured = 0; // the previous full capture frame (for the log / menu)
    float sunDir[3] = {0, 0, 1};   // direction toward the sun that the map was rendered with
    int   sunSource = 0;           // 1 = game time-cycle sun vector, 2 = directional-light uniform
    int   cacheSize = 0, cacheKept = 0, otherTargets = 0;   // casters remembered from earlier frames / kept this frame although the game culled them / draws into other render targets (ignored)
    bool  guardTripped = false;
    float timecycMul = 1.f; int timecycRaw = -1, timecycMax = 0; bool timecycValid = false;   // timecyc.dat 'Shdw' value for the current hour/weather
    float sunElevation = 0.f;      // sin(elevation): 0 = horizon, 1 = zenith
    float cpuMs = 0.f;             // CPU time of the last replay
    float farMs = 0.f; int farReplayed = 0, farRes = 0; float farDist = 0.f;   // 1.6.15 far map: CPU time of its last redraw, casters, size, metres
    float fade = 0.f;              // 0 = no shadows (night), 1 = full
    int   depthDraws = 0;          // 1.6.1: world draws in the camera depth pass (real depth of field)
    char  note[96] = "";
};

void   Shadow_Configure(const PSSettings& s, int perfLevel);   // once per frame (render thread)
void   Shadow_SetTimecyc(float mul, int raw, int rawMax, bool valid);   // strength multiplier derived from CTimeCycle::m_nShadowStrength (timecyc.dat)
void   Shadow_SetSunHint(const float v[3], bool valid);        // CTimeCycle::m_VectorToSun[current] (points TOWARD the sun); once per frame before Shadow_EndFrame
bool   Shadow_WantCapture();                                   // true while this frame's draws are being recorded
void   Shadow_SetCameraPos(const float p[3]);              // 1.6.8: game camera position (game thread, every frame)
void   Shadow_SetCaptureSource(int src);                       // 1.6.7: 1 = rqDrawIndexed, 2 = glDrawElements (GOT hook, like Real Shadow Sun)
void   Shadow_RecordDraw(int mode, int count, uintptr_t offset);   // call right AFTER the game issued the draw
void   Shadow_EndFrame();
void   Shadow_SetDepthService(bool on);                         // 1.6.20: Other Render also needs the camera depth (OR-ed into the DoF request)
bool   Shadow_GetCameraVP(float view[16], float proj[16], float cam[3]);   // 1.6.20: this frame's main world camera (after the scene); false = unknown
GLuint Shadow_RenderCameraDepth(int w, int h);                // 1.6.1: this frame's world draws from the camera -> half-res depth (RG = log depth, B = geometry); 0 = none
// 1.4.6: the game's alpha-test state (RQ_Command_rqSetAlphaTest statics) and buffer writes seen by the GOT hooks on libGTASA's GL imports
void   Shadow_SetAlphaTestState(const int* func, const float* ref);
void   Shadow_SetBufferTracking(bool on);
void   Shadow_OnBufferWrite(GLenum target);
void   Shadow_OnBufferDelete(GLsizei n, const GLuint* ids);                                      // at swap: replays the capture (GL state must be saved by the caller)
// 1.6.15: kind of the entity whose draws follow (render thread, from the CEntity::Render tag events): 0 none / world, 2 vehicle, 3 ped
enum { PS_SKIND_NONE = 0, PS_SKIND_BUILDING = 1, PS_SKIND_VEHICLE = 2, PS_SKIND_PED = 3, PS_SKIND_OBJECT = 4 };
void   Shadow_SetDrawKind(int kind);
void   Shadow_Uniforms(float lightVP[16], float params[4]);    // values for the object shaders (zero = shadows off)
GLuint Shadow_Texture();
void   Shadow_UniformsExt(float x[16]);                        // 1.6.15: PS_Shadow2, PS_ShadowN, PS_ShadowCam, PS_Casc (far map, back faces)
GLuint Shadow_Texture2();                                      // 1.6.15: far map (0 = none)
uint32_t Shadow_FrameId();
bool   Shadow_SetGuardFailed(bool failed);
void   Shadow_ClearProgramCache();                             // GL program ids may be recycled
void   Shadow_ContextLost();
void   Shadow_Shutdown();
const PSShadowStats& Shadow_Stats();

// exposed for tests
void   Shadow_BuildLightMatrix(const float sunDir[3], const float center[3], float radius, float depthRange, int res, float outColMajor[16]);
