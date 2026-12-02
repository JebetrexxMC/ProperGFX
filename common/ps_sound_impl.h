// TyFMCGFX 1.6.9 - menu sound runtime (see ps_sound.h). Included by exactly ONE .cpp per build (src32/ps_sound.cpp, src64/ps_sound.cpp).
#pragma once
#include "ps_sound.h"
#include "ps_sound_synth.h"
#include <aaudio/AAudio.h>
#include <atomic>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO_FILE_WARNINGS
#include "stb/stb_vorbis.c"
#undef L
#undef C
#undef R

void PS_FileLog(const char* fmt, ...);

namespace pssnd {
namespace {

Stats g_st;
std::vector<float> g_pcm[PSSND_COUNT];
std::atomic<uint32_t> g_trigger[PSSND_COUNT];
std::atomic<bool> g_on{true};
std::atomic<float> g_vol{0.8f};
double g_pos[PSSND_COUNT];            // callback thread only
uint32_t g_seen[PSSND_COUNT];         // callback thread only
std::atomic<int> g_active{0};         // voices still sounding (set by the callback)
std::atomic<bool> g_want{false};      // a sound was requested -> Tick() opens the stream
float g_idle = 0.f;
int g_streamRate = kRate;

// ---- AAudio, loaded at run time (libaaudio.so exists on Android 8.0+) ----
typedef aaudio_result_t (*PFN_createBuilder)(AAudioStreamBuilder**);
typedef void (*PFN_setI)(AAudioStreamBuilder*, int32_t);
typedef void (*PFN_setCb)(AAudioStreamBuilder*, AAudioStream_dataCallback, void*);
typedef aaudio_result_t (*PFN_open)(AAudioStreamBuilder*, AAudioStream**);
typedef aaudio_result_t (*PFN_delB)(AAudioStreamBuilder*);
typedef aaudio_result_t (*PFN_streamOp)(AAudioStream*);
typedef int32_t (*PFN_streamGetI)(AAudioStream*);
struct AA
{
    bool ok = false;
    PFN_createBuilder create; PFN_setI setFormat, setChannels, setRate, setPerf, setSharing, setUsage, setContent; PFN_setCb setCb;
    PFN_open open; PFN_delB del; PFN_streamOp start, stop, close; PFN_streamGetI rate;
} A;
AAudioStream* g_stream = nullptr;

bool LoadAA()
{
    void* h = dlopen("libaaudio.so", RTLD_NOW);
    if (!h) { snprintf(g_st.note, sizeof(g_st.note), "no AAudio on this Android version (8.0+ needed) - menu sounds off"); return false; }
    #define LD(f, n) A.f = (decltype(A.f))dlsym(h, n)
    LD(create, "AAudio_createStreamBuilder"); LD(setFormat, "AAudioStreamBuilder_setFormat"); LD(setChannels, "AAudioStreamBuilder_setChannelCount");
    LD(setRate, "AAudioStreamBuilder_setSampleRate"); LD(setPerf, "AAudioStreamBuilder_setPerformanceMode"); LD(setSharing, "AAudioStreamBuilder_setSharingMode");
    LD(setUsage, "AAudioStreamBuilder_setUsage"); LD(setContent, "AAudioStreamBuilder_setContentType");
    LD(setCb, "AAudioStreamBuilder_setDataCallback"); LD(open, "AAudioStreamBuilder_openStream"); LD(del, "AAudioStreamBuilder_delete");
    LD(start, "AAudioStream_requestStart"); LD(stop, "AAudioStream_requestStop"); LD(close, "AAudioStream_close"); LD(rate, "AAudioStream_getSampleRate");
    #undef LD
    A.ok = A.create && A.setFormat && A.setChannels && A.setRate && A.setCb && A.open && A.del && A.start && A.stop && A.close && A.rate;
    if (!A.ok) snprintf(g_st.note, sizeof(g_st.note), "AAudio symbols missing - menu sounds off");
    return A.ok;
}

aaudio_data_callback_result_t Callback(AAudioStream*, void*, void* data, int32_t frames)
{
    int16_t* out = (int16_t*)data;
    const float vol = g_on.load() ? g_vol.load() : 0.f;
    const double step = (double)kRate / (double)g_streamRate;
    int active = 0;
    for (int i = 0; i < frames; ++i) out[i] = 0;
    for (int s = 0; s < PSSND_COUNT; ++s)
    {
        const uint32_t tr = g_trigger[s].load(std::memory_order_acquire);
        if (tr != g_seen[s]) { g_seen[s] = tr; g_pos[s] = 0.0; }
        const std::vector<float>& p = g_pcm[s];
        if (p.empty() || g_pos[s] >= (double)p.size()) continue;
        ++active;
        double pos = g_pos[s];
        for (int i = 0; i < frames; ++i)
        {
            const size_t k = (size_t)pos; if (k + 1 >= p.size()) { pos = (double)p.size(); break; }
            const float f = (float)(pos - (double)k);
            const float v = (p[k] + (p[k + 1] - p[k]) * f) * vol * 32767.f;
            int m = out[i] + (int)v; out[i] = (int16_t)(m > 32767 ? 32767 : (m < -32768 ? -32768 : m));
            pos += step;
        }
        g_pos[s] = pos;
    }
    g_active.store(active);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

bool OpenStream()
{
    if (g_stream) return true;
    if (!A.ok) return false;
    AAudioStreamBuilder* b = nullptr;
    if (A.create(&b) != AAUDIO_OK || !b) { snprintf(g_st.note, sizeof(g_st.note), "AAudio builder failed"); return false; }
    A.setFormat(b, AAUDIO_FORMAT_PCM_I16); A.setChannels(b, 1); A.setRate(b, kRate);
    if (A.setPerf) A.setPerf(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    if (A.setSharing) A.setSharing(b, AAUDIO_SHARING_MODE_SHARED);
    if (A.setUsage) A.setUsage(b, AAUDIO_USAGE_GAME);
    if (A.setContent) A.setContent(b, AAUDIO_CONTENT_TYPE_SONIFICATION);
    A.setCb(b, Callback, nullptr);
    const aaudio_result_t r = A.open(b, &g_stream);
    A.del(b);
    if (r != AAUDIO_OK || !g_stream) { g_stream = nullptr; snprintf(g_st.note, sizeof(g_st.note), "AAudio open failed (%d)", (int)r); return false; }
    g_streamRate = A.rate(g_stream); if (g_streamRate < 8000) g_streamRate = kRate;
    if (A.start(g_stream) != AAUDIO_OK) { A.close(g_stream); g_stream = nullptr; snprintf(g_st.note, sizeof(g_st.note), "AAudio start failed"); return false; }
    g_st.open = true;
    return true;
}
void CloseStream()
{
    if (!g_stream) return;
    A.stop(g_stream); A.close(g_stream); g_stream = nullptr; g_st.open = false;
}

bool LoadOgg(const char* path, std::vector<float>& out)
{
    int ch = 0, rate = 0; short* pcm = nullptr;
    const int n = stb_vorbis_decode_filename(path, &ch, &rate, &pcm);
    if (n <= 0 || !pcm || ch <= 0 || rate <= 0) { if (pcm) free(pcm); return false; }
    // to mono at kRate (linear resample)
    std::vector<float> mono((size_t)n);
    for (int i = 0; i < n; ++i) { int acc = 0; for (int c = 0; c < ch; ++c) acc += pcm[i * ch + c]; mono[i] = acc / (32768.f * ch); }
    free(pcm);
    if (rate == kRate) { out.swap(mono); return true; }
    const double step = (double)rate / kRate; const size_t m = (size_t)((double)n / step);
    out.resize(m);
    for (size_t i = 0; i < m; ++i) { const double p = i * step; const size_t k = (size_t)p; const float f = (float)(p - k); out[i] = k + 1 < mono.size() ? mono[k] + (mono[k + 1] - mono[k]) * f : mono.back(); }
    return true;
}

} // namespace

void Init(const char* folder)
{
    g_st = Stats();
    for (int s = 0; s < PSSND_COUNT; ++s)
    {
        char p[600]; snprintf(p, sizeof(p), "%s/sounds/%s.ogg", folder ? folder : ".", kNames[s]);
        if (LoadOgg(p, g_pcm[s])) ++g_st.fromFile;
        else { g_pcm[s] = Synth(s); ++g_st.synthesized; }
        g_trigger[s] = 0; g_seen[s] = 0; g_pos[s] = 1e18;
    }
    g_st.aaudio = LoadAA();
    PS_FileLog("sounds: %d from sounds/*.ogg, %d synthesized by the mod, playback %s", g_st.fromFile, g_st.synthesized, g_st.aaudio ? "AAudio" : g_st.note);
}
void Configure(bool on, float v) { g_on = on; g_vol = v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
void Play(int id)
{
    if (id < 0 || id >= PSSND_COUNT || !g_on.load() || !A.ok) return;
    g_trigger[id].fetch_add(1, std::memory_order_release);
    g_want = true; ++g_st.played;
}
void Tick(float dt)
{
    if (!A.ok) return;
    if (g_want.exchange(false)) { g_idle = 0.f; OpenStream(); return; }
    if (!g_stream) return;
    if (g_active.load() == 0) { g_idle += dt; if (g_idle > 4.f) CloseStream(); }   // nothing sounding for 4 s: release the audio device
    else g_idle = 0.f;
}
const Stats& S() { return g_st; }

} // namespace pssnd
