#pragma once
// 1.6.25: the GLES 3.0 entry points used by the 64-bit build are resolved at run time with eglGetProcAddress.
//   Linking them directly put glBindSampler / glBlitFramebuffer / glGenSamplers / glSamplerParameteri / glDeleteSamplers
//   into the import table while the library only depends on libGLESv2.so (the NDK exports them from libGLESv3.so): on
//   drivers / linker namespaces where libGLESv2.so does not carry the GLES3 symbols, dlopen of libTyFMCGFX64.so failed,
//   so AML never loaded the mod (no menu, no lighting, no post process - nothing). Every call is a safe no-op when missing.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
namespace psgl3
{
typedef void (*PFN_BlitFB)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef void (*PFN_GenSamplers)(GLsizei, GLuint*);
typedef void (*PFN_DelSamplers)(GLsizei, const GLuint*);
typedef void (*PFN_BindSampler)(GLuint, GLuint);
typedef void (*PFN_SamplerPi)(GLuint, GLenum, GLint);
template <class T> inline T Get(const char* n, T& cache, bool& tried) { if (!tried) { tried = true; cache = (T)eglGetProcAddress(n); } return cache; }
#define PSGL3_FN(name, T) inline T name##_p() { static T f = nullptr; static bool t = false; return Get(#name, f, t); }
PSGL3_FN(glBlitFramebuffer, PFN_BlitFB)
PSGL3_FN(glGenSamplers, PFN_GenSamplers)
PSGL3_FN(glDeleteSamplers, PFN_DelSamplers)
PSGL3_FN(glBindSampler, PFN_BindSampler)
PSGL3_FN(glSamplerParameteri, PFN_SamplerPi)
#undef PSGL3_FN
inline void BlitFramebuffer(GLint a, GLint b, GLint c, GLint d, GLint e, GLint f, GLint g, GLint h, GLbitfield m, GLenum fl) { if (auto p = glBlitFramebuffer_p()) p(a, b, c, d, e, f, g, h, m, fl); }
inline void GenSamplers(GLsizei n, GLuint* s) { if (auto p = glGenSamplers_p()) p(n, s); else for (GLsizei i = 0; i < n; ++i) s[i] = 0; }
inline void DeleteSamplers(GLsizei n, const GLuint* s) { if (auto p = glDeleteSamplers_p()) p(n, s); }
inline void BindSampler(GLuint u, GLuint s) { if (auto p = glBindSampler_p()) p(u, s); }
inline void SamplerParameteri(GLuint s, GLenum e, GLint v) { if (auto p = glSamplerParameteri_p()) p(s, e, v); }
inline bool HaveBlit() { return glBlitFramebuffer_p() != nullptr; }
}
#define glBlitFramebuffer psgl3::BlitFramebuffer
#define glGenSamplers psgl3::GenSamplers
#define glDeleteSamplers psgl3::DeleteSamplers
#define glBindSampler psgl3::BindSampler
#define glSamplerParameteri psgl3::SamplerParameteri
