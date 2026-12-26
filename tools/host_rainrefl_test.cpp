// 1.6.30 host test: RainReflection ground mirror on a synthetic scene (Mesa surfaceless EGL, GLES 3 context, GLES2 shaders).
// Scene: camera 1.7 m above flat ground (z = 0), looking along +y and a little down; a red box 2 m wide, 1.5 m high at y = 12.
// The game's ground is faked (FindGroundZFor3DCoord returns 0, the box top must NOT be ground). Writes /tmp/rr_*.ppm.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <math.h>
#include <vector>
#include <stdlib.h>
#include "../common/ps_otherfx_impl.h"
static int fails = 0;
#define CHECK(c, msg) do { bool ok_ = (c); printf("%s  %s\n", ok_ ? "PASS" : "FAIL", msg); if (!ok_) ++fails; } while (0)
static float FakeGround(float, float, float, bool* found, void**) { *found = true; return 0.f; }
static void Mul(const float* a, const float* b, float* o) { for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) { float s = 0; for (int k = 0; k < 4; ++k) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; } }
static bool Inv(const float* m, float* o) { double inv[16], det; int i;
  inv[0]=m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
  inv[4]=-m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
  inv[8]=m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
  inv[12]=-m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
  inv[1]=-m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
  inv[5]=m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
  inv[9]=-m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
  inv[13]=m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
  inv[2]=m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
  inv[6]=-m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
  inv[10]=m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
  inv[14]=-m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
  inv[3]=-m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
  inv[7]=m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
  inv[11]=-m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
  inv[15]=m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
  det=m[0]*inv[0]+m[1]*inv[4]+m[2]*inv[8]+m[3]*inv[12]; if (fabs(det)<1e-12) return false; for(i=0;i<16;i++) o[i]=(float)(inv[i]/det); return true; }

int main()
{
    const int W = 320, H = 180;
    auto gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr); EGLint a, b; eglInitialize(d, &a, &b); eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE }; EGLConfig c; EGLint n; eglChooseConfig(d, ca, &c, 1, &n);
    EGLint pa[] = { EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE }; EGLSurface s = eglCreatePbufferSurface(d, c, pa);
    EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }; EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, xa); eglMakeCurrent(d, s, s, x);
    printf("GL_RENDERER %s\n", glGetString(GL_RENDERER));

    // camera: world z up. eye-space looks down -z. view rotation: right = +x, up ~ +z, forward = +y tilted down 8 deg
    const float pitch = -8.f * 3.14159265f / 180.f; const float cam[3] = { 0.3f, 0.f, 1.7f };
    const float fw[3] = { 0.f, cosf(pitch), sinf(pitch) }, rt[3] = { 1.f, 0.f, 0.f };
    const float up[3] = { rt[1] * fw[2] - rt[2] * fw[1], rt[2] * fw[0] - rt[0] * fw[2], rt[0] * fw[1] - rt[1] * fw[0] };
    float V[16] = { rt[0], up[0], -fw[0], 0,  rt[1], up[1], -fw[1], 0,  rt[2], up[2], -fw[2], 0,  0, 0, 0, 1 };
    const float zn = 0.3f, zf = 800.f, fy = 1.f / tanf(35.f * 3.14159265f / 180.f), asp = (float)W / H;
    float P[16] = { fy / asp, 0, 0, 0,  0, fy, 0, 0,  0, 0, (zf + zn) / (zn - zf), -1,  0, 0, 2 * zf * zn / (zn - zf), 0 };
    psor::Frame f; f.w = W; f.h = H; Mul(P, V, f.vp); Inv(f.vp, f.ivp); f.haveCam = true;
    memcpy(f.cam, cam, 12);
    {   // 1.6.32: the forward from the matrices must be the camera's look direction
        float d[3]; const bool ok = psor::FwdFromIVP(f.ivp, d);
        const float e = ok ? fabsf(d[0] - fw[0]) + fabsf(d[1] - fw[1]) + fabsf(d[2] - fw[2]) : 9.f;
        printf("fwd from ivp: %d (%.4f %.4f %.4f) err %.5f\n", (int)ok, d[0], d[1], d[2], e); if (e > 1e-3f) { printf("FAIL fwd\n"); return 1; }
        memcpy(f.fwd, d, 12); } f.sun[0] = 0.3f; f.sun[1] = 0.2f; f.sun[2] = -0.4f; f.hours = 22.f; f.dt = 0.25f;

    // synthetic scene by ray casting on the CPU: colour + hardware-style window depth
    std::vector<unsigned char> col(W * H * 4); std::vector<unsigned> dep(W * H);
    const float bx0 = -1.f, bx1 = 1.f, by0 = 11.f, by1 = 13.f, bz1 = 1.5f;
    for (int py = 0; py < H; ++py) for (int px = 0; px < W; ++px)
    {
        float q[4] = { (px + 0.5f) / W * 2 - 1, (py + 0.5f) / H * 2 - 1, 1, 1 }, r[4] = {0,0,0,0};
        for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) r[i] += f.ivp[k * 4 + i] * q[k];
        float dir[3] = { r[0] / r[3], r[1] / r[3], r[2] / r[3] }; float l = sqrtf(dir[0]*dir[0]+dir[1]*dir[1]+dir[2]*dir[2]); for (float& v : dir) v /= l;
        float tBest = 1e9f; unsigned char cc[3] = { 20, 25, 40 };   // night sky
        // box (slab test)
        float t0 = 0, t1 = 1e9f; const float lo[3] = { bx0, by0, 0 }, hi[3] = { bx1, by1, bz1 }; bool hitBox = true;
        for (int k = 0; k < 3; ++k) { float o = cam[k], dd = dir[k]; if (fabsf(dd) < 1e-6f) { if (o < lo[k] || o > hi[k]) hitBox = false; continue; }
            float ta = (lo[k] - o) / dd, tb = (hi[k] - o) / dd; if (ta > tb) { float t = ta; ta = tb; tb = t; } if (ta > t0) t0 = ta; if (tb < t1) t1 = tb; }
        if (hitBox && t0 < t1 && t0 > 0) { tBest = t0; cc[0] = 230; cc[1] = 30; cc[2] = 30; }
        if (dir[2] < -1e-4f) { float t = -cam[2] / dir[2]; if (t < tBest) { tBest = t; float gx = cam[0] + dir[0] * t, gy = cam[1] + dir[1] * t;
            bool chk = ((int)floorf(gx) + (int)floorf(gy)) & 1; cc[0] = cc[1] = cc[2] = chk ? 70 : 55; } }
        unsigned char* o = &col[(py * W + px) * 4]; o[0] = cc[0]; o[1] = cc[1]; o[2] = cc[2]; o[3] = 255;
        if (tBest < 1e8f) { float rel[3] = { dir[0] * tBest, dir[1] * tBest, dir[2] * tBest }; float cl[4] = {0,0,0,0};
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) cl[i] += f.vp[k * 4 + i] * rel[k]; for (int i = 0; i < 4; ++i) cl[i] += f.vp[12 + i];
            float z = cl[2] / cl[3] * 0.5f + 0.5f; dep[py * W + px] = (unsigned)(z * 16777215.0) << 8; }
        else dep[py * W + px] = 0xFFFFFF00u;
    }
    GLuint ct, dt, fbo; glGenTextures(1, &ct); glBindTexture(GL_TEXTURE_2D, ct); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, col.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenTextures(1, &dt); glBindTexture(GL_TEXTURE_2D, dt); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, W, H, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, dep.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ct, 0);
    CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "scene target complete");
    f.targetFbo = fbo; f.depthTex = dt; f.depthKind = 1;

    psor::Settings& S = psor::Cfg();
    for (int e = 0; e < psor::E_COUNT; ++e) S.on[e] = false; S.on[psor::E_RAINREFL] = true;
    if (getenv("RR_RAYS")) S.v[10*4+2] = atof(getenv("RR_RAYS"));
    if (getenv("RR_THICK")) S.v[12*4+0] = atof(getenv("RR_THICK"));
    if (getenv("RR_LEN")) S.v[10*4+1] = atof(getenv("RR_LEN"));
    psground::Init((void*)&FakeGround);
    auto frame = [&](float rain, int frames) { f.rain = rain; for (int i = 0; i < frames; ++i) {
        glBindTexture(GL_TEXTURE_2D, ct); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, col.data());
        psground::GameTick(); psor::Render(f); f.time += f.dt; } };
    auto read = [&](std::vector<unsigned char>& out) { out.resize(W * H * 4); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data()); };
    auto save = [&](const char* p, const std::vector<unsigned char>& im) { FILE* fp = fopen(p, "wb"); fprintf(fp, "P6 %d %d 255\n", W, H);
        for (int y = H - 1; y >= 0; --y) for (int xx = 0; xx < W; ++xx) fwrite(&im[(y * W + xx) * 4], 1, 3, fp); fclose(fp); };
    // locate the box on screen and the ground just below it
    int boxBottom = H, boxX = W / 2; for (int y = 0; y < H; ++y) if (col[(y * W + boxX) * 4] == 230) { boxBottom = y; break; }
    printf("box bottom row %d\n", boxBottom);
    auto redBelow = [&](const std::vector<unsigned char>& im) { float acc = 0; int nn = 0;
        for (int y = boxBottom - 12; y < boxBottom - 2; ++y) if (y >= 0) for (int xx = boxX - 10; xx <= boxX + 10; ++xx) { const unsigned char* p = &im[(y * W + xx) * 4]; acc += (float)p[0] - (p[1] + p[2]) * 0.5f; ++nn; }
        return nn ? acc / nn : 0.f; };

    std::vector<unsigned char> im;
    frame(0.f, 4); read(im); const float dry = redBelow(im); save("/tmp/rr_dry.ppm", im);
    printf("status: %s\n", psor::GetStats().status);
    frame(1.f, 1); read(im); const float start = redBelow(im);
    frame(1.f, 200); read(im); const float wet = redBelow(im); save("/tmp/rr_wet.ppm", im);
    printf("status: %s\n", psor::GetStats().status);
    printf("red under the box: dry %.1f, first rain frame %.1f, after 50 s rain %.1f (fade %.2f)\n", dry, start, wet, psor::RainReflectionFade());
    CHECK(fabsf(dry) < 2.f, "dry: no reflection");
    CHECK(start < wet * 0.3f, "rain fades in (not instant)");
    CHECK(wet > 25.f, "rain: the red box is mirrored on the ground");
    // box top must not be treated as ground: the top face pixels must stay their original colour (ShowMask debug)
    S.v[26 * 4 + 1] = 1.f; ++S.gen; frame(1.f, 1); read(im); save("/tmp/rr_mask.ppm", im);
    int topY = -1; for (int y = H - 1; y >= 0; --y) if (col[(y * W + boxX) * 4] == 230) { topY = y; break; }
    const unsigned char* tp = &im[((topY - 1) * W + boxX) * 4]; const unsigned char* gp = &im[(10 * W + boxX) * 4];
    printf("mask: ground pixel %d,%d,%d  box pixel %d,%d,%d\n", gp[0], gp[1], gp[2], tp[0], tp[1], tp[2]);
    CHECK(gp[0] > 120 && gp[1] < 60, "ground is in the mask");
    CHECK(tp[0] == 230 && tp[1] == 30, "the box (not ground) is outside the mask");
    S.v[26 * 4 + 1] = 0.f; ++S.gen;
    frame(0.f, 300); read(im); const float after = redBelow(im);
    printf("after the rain stopped (75 s): %.1f fade %.2f\n", after, psor::RainReflectionFade());
    CHECK(after < wet * 0.3f, "rain stopped: the mirror fades out");
    // blur / cheap preset compiles and runs
    S.v[10 * 4 + 2] = 12; S.v[11 * 4 + 3] = 2; S.v[11 * 4 + 2] = 0.6f; ++S.gen; frame(1.f, 200); read(im); save("/tmp/rr_soft.ppm", im);
    CHECK(redBelow(im) > 15.f, "soft & cheap preset still reflects");
    // 1.6.31 StormLight: daytime, bright sun-lit box. Clear weather = untouched; a rain storm fades the sun look out smoothly
    S.v[10 * 4 + 2] = 40; S.v[11 * 4 + 3] = 5; S.v[11 * 4 + 2] = 0.f; S.on[psor::E_RAINREFL] = false; S.on[psor::E_STORM] = true; ++S.gen;
    f.sun[0] = 0.3f; f.sun[1] = 0.3f; f.sun[2] = 0.9f; f.hours = 13.f;
    for (int i = 0; i < W * H; ++i) if (col[i * 4] == 230) { col[i * 4] = 250; col[i * 4 + 1] = 200; col[i * 4 + 2] = 120; }   // sun-lit wall
    const int bi = ((boxBottom + 10) * W + boxX) * 4;
    auto stormFrames = [&](int wOld, int wNew, float rain, int n) { f.weatherOld = wOld; f.weatherNew = wNew; f.weatherInterp = 1.f; f.rain = rain;
        for (int i = 0; i < n; ++i) { psor::StormTick(f); glBindTexture(GL_TEXTURE_2D, ct); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, col.data()); psor::Render(f); } };
    stormFrames(1, 1, 0.f, 4); read(im); save("/tmp/rr_clear.ppm", im);
    const unsigned char* cp = &im[bi];
    printf("clear: storm %.2f wall %d,%d,%d (scene %d,%d,%d)\n", psor::StormFactor(), cp[0], cp[1], cp[2], col[bi], col[bi + 1], col[bi + 2]);
    CHECK(psor::StormFactor() < 0.01f && abs(cp[0] - 250) <= 1 && abs(cp[1] - 200) <= 1, "clear weather: picture untouched");
    stormFrames(1, 8, 1.f, 4); const float early = psor::StormFactor();
    stormFrames(1, 8, 1.f, 400); read(im); save("/tmp/rr_storm.ppm", im);
    const unsigned char* sp2 = &im[bi]; const unsigned char* sky = &im[((H - 5) * W + 10) * 4];
    printf("storm: after 1 s %.2f, after 100 s %.2f sunCut %.2f bloomCut %.2f, wall %d,%d,%d sky %d,%d,%d\n", early, psor::StormFactor(), psor::StormSunCut(), psor::StormBloomCut(), sp2[0], sp2[1], sp2[2], sky[0], sky[1], sky[2]);
    CHECK(early > 0.f && early < 0.2f, "storm fades in smoothly (not instant)");
    CHECK(psor::StormFactor() > 0.95f, "rain storm reaches full storm light");
    CHECK(sp2[0] < 200 && (sp2[0] - sp2[2]) < (250 - 120) * 0.6f, "storm: sun-lit wall darker and greyer");
    stormFrames(8, 1, 0.f, 400); printf("storm over: %.2f\n", psor::StormFactor());
    CHECK(psor::StormFactor() < 0.05f, "storm over: sun look comes back");
    // WaterFX is gone: even switched on it draws nothing
    S.on[psor::E_WATER] = true; S.on[psor::E_STORM] = false; ++S.gen; stormFrames(1, 1, 0.f, 2); read(im);
    CHECK(im[bi] == col[bi] && im[bi + 1] == col[bi + 1], "WaterFX removed (no effect)");
    // every effect at once (rain + storm + lightning): all shader variants must build
    for (int e = 0; e < psor::E_COUNT; ++e) S.on[e] = true; S.v[19 * 4] = 1.f; S.v[20 * 4 + 2] = 1.f; ++S.gen;
    f.lightning = 1.f; stormFrames(8, 8, 1.f, 3); f.lightning = 0.f; stormFrames(8, 8, 1.f, 3);
    printf("all effects: %s\n", psor::GetStats().status);
    CHECK(psor::GetStats().ok, "all effects together: shaders build and run");
    CHECK(glGetError() == GL_NO_ERROR, "no GL error");
    printf("variants %d, %s\n", psor::GetStats().variants, fails ? "FAILED" : "ALL PASS");
    return fails ? 1 : 0;
}
