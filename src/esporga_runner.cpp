// Copyright © 2026 Danele Murua
// SPDX-License-Identifier: MIT
#define VK_NO_PROTOTYPES
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#else
#include <dlfcn.h>
#endif
#include <vulkan/vulkan.h>
#include <chrono>
#include "lodepng.h"
#ifdef ESPORGA_ADRENOTOOLS
#include <adrenotools/driver.h>
#endif
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "libretro.h"
#include "libretro_vulkan.h"

namespace {

#ifdef _WIN32
constexpr int RTLD_NOW = 0, RTLD_LOCAL = 0, RTLD_GLOBAL = 0;
void* const RTLD_DEFAULT = nullptr;
std::string dlError;

void* dlopen(const char* name, int) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name, -1, w.data(), (int)w.size());
    const bool hasDir = std::strpbrk(name, "/\\") != nullptr;
    HMODULE h = LoadLibraryExW(w.c_str(), nullptr, hasDir ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
    if (!h) dlError = std::string(name) + ": error " + std::to_string(GetLastError());
    return reinterpret_cast<void*>(h);
}
void* dlsym(void* h, const char* name) {
    return h ? reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(h), name)) : nullptr;
}
const char* dlerror() { return dlError.c_str(); }
#endif

#define ESPORGA_VK_GLOBAL(X) X(vkCreateInstance)
#define ESPORGA_VK_INSTANCE(X)                                                                                         \
    X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceProperties)            \
    X(vkGetPhysicalDeviceProperties2) X(vkGetDeviceProcAddr)
#define ESPORGA_VK_DEVICE(X)                                                                                           \
    X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkCreateFence) X(vkUnmapMemory) X(vkDestroyBuffer)          \
    X(vkFreeMemory) X(vkDestroyImage) X(vkCreateImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory)            \
    X(vkBindImageMemory) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory)      \
    X(vkCmdPipelineBarrier) X(vkResetCommandBuffer) X(vkBeginCommandBuffer) X(vkCmdBlitImage)                       \
    X(vkCmdCopyImageToBuffer) X(vkEndCommandBuffer) X(vkResetFences) X(vkQueueSubmit) X(vkWaitForFences)
#define ESPORGA_VK_DECLARE(name) PFN_##name name = nullptr;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
ESPORGA_VK_GLOBAL(ESPORGA_VK_DECLARE)
ESPORGA_VK_INSTANCE(ESPORGA_VK_DECLARE)
ESPORGA_VK_DEVICE(ESPORGA_VK_DECLARE)

using EGLDisplay = void*;
using EGLConfig = void*;
using EGLSurface = void*;
using EGLContext = void*;
using EGLint = int32_t;
using EGLBoolean = unsigned;
using EGLenum = unsigned;
using GLuint = unsigned;
using GLenum = unsigned;
using GLint = int;
using GLsizei = int;
constexpr EGLint EGL_NONE = 0x3038, EGL_RED_SIZE = 0x3024, EGL_GREEN_SIZE = 0x3023, EGL_BLUE_SIZE = 0x3022,
                 EGL_ALPHA_SIZE = 0x3021, EGL_SURFACE_TYPE = 0x3033, EGL_PBUFFER_BIT = 0x0001,
                 EGL_RENDERABLE_TYPE = 0x3040, EGL_OPENGL_ES3_BIT = 0x0040, EGL_WIDTH = 0x3057, EGL_HEIGHT = 0x3056,
                 EGL_CONTEXT_MAJOR_VERSION = 0x3098, EGL_CONTEXT_MINOR_VERSION = 0x30FB, EGL_EXTENSIONS = 0x3055,
                 EGL_VENDOR = 0x3053, EGL_VERSION = 0x3054, EGL_DONT_CARE = -1;
constexpr EGLenum EGL_OPENGL_ES_API = 0x30A0, EGL_PLATFORM_SURFACELESS_MESA = 0x31DD;
constexpr GLenum GL_FRAMEBUFFER = 0x8D40, GL_READ_FRAMEBUFFER = 0x8CA8, GL_RENDERBUFFER = 0x8D41, GL_RGBA8 = 0x8058,
                 GL_DEPTH24_STENCIL8 = 0x88F0, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_STENCIL_ATTACHMENT = 0x821A,
                 GL_FRAMEBUFFER_COMPLETE = 0x8CD5, GL_RGBA = 0x1908, GL_UNSIGNED_BYTE = 0x1401,
                 GL_PACK_ALIGNMENT = 0x0D05, GL_PACK_ROW_LENGTH = 0x0D02, GL_PIXEL_PACK_BUFFER = 0x88EB,
                 GL_PIXEL_PACK_BUFFER_BINDING = 0x88ED, GL_READ_FRAMEBUFFER_BINDING = 0x8CAA, GL_VENDOR = 0x1F00,
                 GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02, GL_SHADING_LANGUAGE_VERSION = 0x8B8C,
                 GL_EXTENSIONS = 0x1F03, GL_NUM_EXTENSIONS = 0x821D;

#define ESPORGA_EGL(X)                                                                                                 \
    X(EGLDisplay, eglGetDisplay, (void*))                                                                              \
    X(EGLBoolean, eglInitialize, (EGLDisplay, EGLint*, EGLint*))                                                       \
    X(const char*, eglQueryString, (EGLDisplay, EGLint))                                                               \
    X(EGLBoolean, eglBindAPI, (EGLenum))                                                                               \
    X(EGLBoolean, eglChooseConfig, (EGLDisplay, const EGLint*, EGLConfig*, EGLint, EGLint*))                           \
    X(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const EGLint*))                                \
    X(EGLSurface, eglCreatePbufferSurface, (EGLDisplay, EGLConfig, const EGLint*))                                     \
    X(EGLBoolean, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext))                                    \
    X(void*, eglGetProcAddress, (const char*))                                                                         \
    X(EGLint, eglGetError, ())
#define ESPORGA_GL(X)                                                                                                  \
    X(void, glGenFramebuffers, (GLsizei, GLuint*))                                                                     \
    X(void, glBindFramebuffer, (GLenum, GLuint))                                                                       \
    X(void, glGenRenderbuffers, (GLsizei, GLuint*))                                                                    \
    X(void, glBindRenderbuffer, (GLenum, GLuint))                                                                      \
    X(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                                 \
    X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                               \
    X(GLenum, glCheckFramebufferStatus, (GLenum))                                                                      \
    X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))                                     \
    X(void, glGetIntegerv, (GLenum, GLint*))                                                                           \
    X(void, glPixelStorei, (GLenum, GLint))                                                                            \
    X(void, glBindBuffer, (GLenum, GLuint))                                                                            \
    X(const unsigned char*, glGetString, (GLenum))                                                                     \
    X(const unsigned char*, glGetStringi, (GLenum, GLuint))
#define ESPORGA_GL_DECLARE(ret, name, args) ret(*name) args = nullptr;
ESPORGA_EGL(ESPORGA_GL_DECLARE)
ESPORGA_GL(ESPORGA_GL_DECLARE)

struct Option {
    std::vector<std::string> values;
    std::string value;
};

struct Runner {
    std::string corePath, romPath, systemDir, saveDir, frameLog;
    std::string driverDir, driverName, hookDir;
    std::map<std::string, std::string> overrides;
    std::map<std::string, Option> options;
    std::map<unsigned, std::string> shots;
    unsigned frames = 70;
    std::string dumpDir;
    unsigned dumpFrom = 0, dumpTo = 0;

    retro_hw_render_callback hw{};
    bool hwVulkan = false;
    const retro_hw_render_context_negotiation_interface_vulkan* negotiation = nullptr;
    retro_hw_render_interface_vulkan iface{};
    retro_vulkan_context ctx{};
    VkInstance instance = VK_NULL_HANDLE;
    bool active = false;

    retro_vulkan_image image{};
    bool haveImage = false;
    std::vector<VkSemaphore> waitSems;
    std::vector<VkCommandBuffer> coreCmds;
    VkSemaphore signalSem = VK_NULL_HANDLE;
    uint32_t syncIndex = 0;
    std::mutex queueMutex;

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkImage conv = VK_NULL_HANDLE;
    VkDeviceMemory convMem = VK_NULL_HANDLE, bufMem = VK_NULL_HANDLE;
    VkBuffer buf = VK_NULL_HANDLE;
    void* ptr = nullptr;
    uint32_t cw = 0, ch = 0;

    bool gles = false, hwGl = false;
    void* eglLib = nullptr;
    void* glesLib = nullptr;
    EGLDisplay dpy = nullptr;
    EGLContext glCtx = nullptr;
    GLuint fbo = 0, colorRb = 0, depthRb = 0;
    unsigned fboW = 0, fboH = 0;

    bool software = false;
    std::vector<uint8_t> swFrame;

    unsigned lastW = 0, lastH = 0;
    bool frameThisRun = false;
};

Runner R;

// The core's threads are still running: leave without static destructors or DLL detach, which can wait on them forever.
[[noreturn]] void quickExit(int code) {
    std::fflush(nullptr);
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT)code);
#endif
    std::_Exit(code);
}

void log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::fprintf(stderr, "[runner] ");
    std::vfprintf(stderr, fmt, ap);
    std::fputc('\n', stderr);
    va_end(ap);
}

void coreLog(enum retro_log_level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::fprintf(stderr, "[core] ");
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
}

void registerVariables(const retro_variable* vars) {
    for (; vars && vars->key; ++vars) {
        Option opt;
        std::string def = vars->value ? vars->value : "";
        size_t semi = def.find("; ");
        std::string list = semi == std::string::npos ? def : def.substr(semi + 2);
        for (size_t pos = 0; pos <= list.size();) {
            size_t bar = list.find('|', pos);
            opt.values.push_back(list.substr(pos, bar == std::string::npos ? std::string::npos : bar - pos));
            if (bar == std::string::npos) break;
            pos = bar + 1;
        }
        opt.value = opt.values.empty() ? "" : opt.values[0];
        auto o = R.overrides.find(vars->key);
        if (o != R.overrides.end()) {
            opt.value = o->second;
            log("core option %s = %s", vars->key, opt.value.c_str());
        }
        R.options[vars->key] = std::move(opt);
    }
}

void SetImage(void*, const retro_vulkan_image* img, uint32_t n, const VkSemaphore* sems, uint32_t) {
    if (!img) {
        R.haveImage = false;
        return;
    }
    R.image = *img;
    R.haveImage = true;
    R.waitSems.assign(sems, sems + n);
}
uint32_t GetSyncIndex(void*) { return R.syncIndex & 1u; }
uint32_t GetSyncIndexMask(void*) { return 0x3u; }
void SetCommandBuffers(void*, uint32_t n, const VkCommandBuffer* c) { R.coreCmds.assign(c, c + n); }
void WaitSyncIndex(void*) {}
void LockQueue(void*) { R.queueMutex.lock(); }
void UnlockQueue(void*) { R.queueMutex.unlock(); }
void SetSignalSemaphore(void*, VkSemaphore s) { R.signalSem = s; }

uintptr_t glFramebuffer() { return R.fbo; }

retro_proc_address_t glProc(const char* name) {
    void* f = R.glesLib ? dlsym(R.glesLib, name) : nullptr;
    if (!f && eglGetProcAddress) f = eglGetProcAddress(name);
    return reinterpret_cast<retro_proc_address_t>(f);
}

void* openFirst(std::initializer_list<const char*> names) {
    for (const char* n : names)
        if (void* h = dlopen(n, RTLD_NOW | RTLD_GLOBAL)) return h;
    return nullptr;
}

bool sizeFbo(unsigned w, unsigned h) {
    if (R.fbo && w <= R.fboW && h <= R.fboH) return true;
    w = std::max(w, R.fboW);
    h = std::max(h, R.fboH);
    GLint prevFb = 0, prevRb = 0;
    glGetIntegerv(0x8CA6, &prevFb);
    glGetIntegerv(0x8CA7, &prevRb);
    if (!R.fbo) {
        glGenFramebuffers(1, &R.fbo);
        glGenRenderbuffers(1, &R.colorRb);
        glGenRenderbuffers(1, &R.depthRb);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, R.colorRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, R.depthRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, R.colorRb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, R.depthRb);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, prevFb);
    glBindRenderbuffer(GL_RENDERBUFFER, prevRb);
    if (!complete) {
        log("framebuffer %ux%u incomplete", w, h);
        return false;
    }
    R.fboW = w;
    R.fboH = h;
    log("framebuffer %ux%u", w, h);
    return true;
}

bool createGl(unsigned w, unsigned h) {
    R.eglLib = openFirst({"libEGL.so.1", "libEGL.so"});
    R.glesLib = openFirst({"libGLESv2.so.2", "libGLESv2.so"});
    if (!R.eglLib || !R.glesLib) {
        log("no EGL/GLES library: %s", dlerror());
        return false;
    }
#define ESPORGA_EGL_LOAD(ret, name, args)                                                                              \
    name = reinterpret_cast<ret(*) args>(dlsym(R.eglLib, #name));                                                     \
    if (!name) {                                                                                                       \
        log("missing %s", #name);                                                                                      \
        return false;                                                                                                  \
    }
    ESPORGA_EGL(ESPORGA_EGL_LOAD)
    const char* client = eglQueryString(nullptr, EGL_EXTENSIONS);
    if (client && std::strstr(client, "EGL_MESA_platform_surfaceless")) {
        auto getPlatformDisplay =
            reinterpret_cast<EGLDisplay (*)(EGLenum, void*, const EGLint*)>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        if (getPlatformDisplay) R.dpy = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, nullptr, nullptr);
    }
    if (!R.dpy) R.dpy = eglGetDisplay(nullptr);
    EGLint major = 0, minor = 0;
    if (!R.dpy || !eglInitialize(R.dpy, &major, &minor)) {
        log("eglInitialize failed 0x%x", eglGetError());
        return false;
    }
    log("EGL %d.%d %s %s", major, minor, eglQueryString(R.dpy, EGL_VENDOR), eglQueryString(R.dpy, EGL_VERSION));
    eglBindAPI(EGL_OPENGL_ES_API);
    const char* ext = eglQueryString(R.dpy, EGL_EXTENSIONS);
    const bool surfaceless = ext && std::strstr(ext, "EGL_KHR_surfaceless_context");
    EGLint cfgAttr[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_RENDERABLE_TYPE,
                        EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
    EGLConfig cfg = nullptr;
    EGLint n = 0;
    if ((!eglChooseConfig(R.dpy, cfgAttr, &cfg, 1, &n) || !n) && surfaceless) {
        cfgAttr[11] = EGL_DONT_CARE;
        eglChooseConfig(R.dpy, cfgAttr, &cfg, 1, &n);
    }
    if (!n) {
        log("no GLES3 EGL config 0x%x", eglGetError());
        return false;
    }
    const EGLint v32[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    const EGLint v3[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    R.glCtx = eglCreateContext(R.dpy, cfg, nullptr, v32);
    if (!R.glCtx) {
        log("no GLES 3.2 context (0x%x), asking for 3.x", eglGetError());
        R.glCtx = eglCreateContext(R.dpy, cfg, nullptr, v3);
    }
    if (!R.glCtx) {
        log("eglCreateContext failed 0x%x", eglGetError());
        return false;
    }
    EGLSurface surf = nullptr;
    if (!surfaceless) {
        const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        surf = eglCreatePbufferSurface(R.dpy, cfg, pb);
        if (!surf) {
            log("eglCreatePbufferSurface failed 0x%x", eglGetError());
            return false;
        }
    }
    if (!eglMakeCurrent(R.dpy, surf, surf, R.glCtx)) {
        log("eglMakeCurrent failed 0x%x", eglGetError());
        return false;
    }
#define ESPORGA_GL_LOAD(ret, name, args)                                                                               \
    name = reinterpret_cast<ret(*) args>(glProc(#name));                                                              \
    if (!name) {                                                                                                       \
        log("missing %s", #name);                                                                                      \
        return false;                                                                                                  \
    }
    ESPORGA_GL(ESPORGA_GL_LOAD)
    log("GL %s | %s | %s | %s", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION),
        glGetString(GL_SHADING_LANGUAGE_VERSION));
    if (w && h && !sizeFbo(w, h)) return false;
    R.active = true;
    return true;
}

int glInfo() {
    if (!createGl(0, 0)) return 5;
    std::printf("vendor=%s\nrenderer=%s\nversion=%s\nglsl=%s\negl=%s %s\nextensions=", glGetString(GL_VENDOR),
                glGetString(GL_RENDERER), glGetString(GL_VERSION), glGetString(GL_SHADING_LANGUAGE_VERSION),
                eglQueryString(R.dpy, EGL_VENDOR), eglQueryString(R.dpy, EGL_VERSION));
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) std::printf("%s%s", i ? " " : "", glGetStringi(GL_EXTENSIONS, i));
    std::printf("\n");
    quickExit(0);
}

bool readFrameGl(uint32_t w, uint32_t h, std::vector<uint8_t>& rgb) {
    if (!R.active || !w || !h) return false;
    w = std::min(w, R.fboW);
    h = std::min(h, R.fboH);
    GLint readFb = 0, packBuf = 0, align = 4, rowLen = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFb);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuf);
    glGetIntegerv(GL_PACK_ALIGNMENT, &align);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &rowLen);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, R.fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuf);
    glPixelStorei(GL_PACK_ALIGNMENT, align);
    glPixelStorei(GL_PACK_ROW_LENGTH, rowLen);
    rgb.resize((size_t)w * h * 3);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* src = rgba.data() + (size_t)(R.hw.bottom_left_origin ? h - 1 - y : y) * w * 4;
        uint8_t* dst = rgb.data() + (size_t)y * w * 3;
        for (uint32_t x = 0; x < w; x++) {
            dst[x * 3 + 0] = src[x * 4 + 0];
            dst[x * 3 + 1] = src[x * 4 + 1];
            dst[x * 3 + 2] = src[x * 4 + 2];
        }
    }
    return true;
}

bool env(unsigned cmd, void* data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        if (data) *static_cast<bool*>(data) = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return data && *static_cast<const retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_SET_ROTATION:
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
        *static_cast<const char**>(data) = R.systemDir.c_str();
        return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char**>(data) = R.saveDir.c_str();
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto* var = static_cast<retro_variable*>(data);
        if (!var || !var->key) return false;
        auto it = R.options.find(var->key);
        if (it == R.options.end()) return false;
        var->value = it->second.value.c_str();
        return true;
    }
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        registerVariables(static_cast<const retro_variable*>(data));
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLE:
        if (data) {
            const auto* var = static_cast<const retro_variable*>(data);
            if (var->key && var->value) R.options[var->key].value = var->value;
        }
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        if (data) *static_cast<bool*>(data) = false;
        return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        if (!data) return false;
        static_cast<retro_log_callback*>(data)->log = coreLog;
        return true;
    case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH:
        if (data) *static_cast<const char**>(data) = R.corePath.c_str();
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE:
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
        if (data && *static_cast<const char* const*>(data))
            std::fprintf(stderr, "[core message] %s\n", *static_cast<const char* const*>(data));
        return true;
    case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
        if (data) *static_cast<unsigned*>(data) = R.gles ? RETRO_HW_CONTEXT_OPENGLES3 : RETRO_HW_CONTEXT_VULKAN;
        return true;
    case RETRO_ENVIRONMENT_SET_HW_SHARED_CONTEXT:
        return true;
    case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE: {
        const auto* n = static_cast<const retro_hw_render_context_negotiation_interface_vulkan*>(data);
        if (!n || n->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) return false;
        R.negotiation = n;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT: {
        auto* q = static_cast<retro_hw_render_context_negotiation_interface*>(data);
        if (!q || q->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) return false;
        q->interface_version = 2;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE:
        if (!data || !R.active) return false;
        *static_cast<const retro_hw_render_interface_vulkan**>(data) = &R.iface;
        return true;
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        auto* cb = static_cast<retro_hw_render_callback*>(data);
        if (cb && R.gles && (cb->context_type == RETRO_HW_CONTEXT_OPENGLES3 ||
                             cb->context_type == RETRO_HW_CONTEXT_OPENGLES_VERSION)) {
            cb->get_current_framebuffer = glFramebuffer;
            cb->get_proc_address = glProc;
            R.hw = *cb;
            R.hwGl = true;
            return true;
        }
        if (!cb || cb->context_type != RETRO_HW_CONTEXT_VULKAN) return false;
        cb->get_current_framebuffer = nullptr;
        cb->get_proc_address = nullptr;
        R.hw = *cb;
        R.hwVulkan = true;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        if (data && R.hwGl && R.active) {
            const auto& g = static_cast<const retro_system_av_info*>(data)->geometry;
            sizeFbo(g.base_width, g.base_height);
        }
        return data != nullptr;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
        if (data && R.hwGl && R.active) {
            const auto* g = static_cast<const retro_game_geometry*>(data);
            sizeFbo(g->base_width, g->base_height);
        }
        return data != nullptr;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
    case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
    case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        return true;
    case RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT:
        if (data) *static_cast<int*>(data) = RETRO_SAVESTATE_CONTEXT_NORMAL;
        return true;
    default:
        return false;
    }
}

uint32_t memType(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(R.ctx.gpu, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

void* openVulkan() {
    void* lib = nullptr;
#ifdef ESPORGA_ADRENOTOOLS
    if (!R.hookDir.empty()) {
        if (!R.driverName.empty()) {
            const std::string dir = R.driverDir + "/";
            lib = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr, (R.hookDir + "/").c_str(),
                                             dir.c_str(), R.driverName.c_str(), nullptr, nullptr);
            log("custom driver %s/%s: %s", R.driverDir.c_str(), R.driverName.c_str(), lib ? "loaded" : "failed");
            if (!lib) return nullptr;
        } else {
            lib = adrenotools_open_libvulkan(RTLD_NOW, 0, nullptr, (R.hookDir + "/").c_str(), nullptr, nullptr,
                                             nullptr, nullptr);
        }
    }
#endif
#ifdef _WIN32
    if (!lib) lib = dlopen("vulkan-1.dll", RTLD_NOW | RTLD_LOCAL);
#else
    if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
    return lib;
}

bool loadVulkan() {
    void* lib = openVulkan();
    if (!lib) {
        log("no Vulkan library: %s", dlerror());
        return false;
    }
    vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    if (!vkGetInstanceProcAddr) return false;
#define ESPORGA_VK_LOAD_GLOBAL(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(VK_NULL_HANDLE, #name));
    ESPORGA_VK_GLOBAL(ESPORGA_VK_LOAD_GLOBAL)
    return vkCreateInstance != nullptr;
}

bool createInstance() {
    if (!loadVulkan()) return false;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "esporga";
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    if (vkCreateInstance(&ici, nullptr, &R.instance) != VK_SUCCESS) return false;
#define ESPORGA_VK_LOAD_INSTANCE(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(R.instance, #name));
    ESPORGA_VK_INSTANCE(ESPORGA_VK_LOAD_INSTANCE)
    return true;
}

struct GpuInfo {
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
};

GpuInfo gpuInfo(VkPhysicalDevice gpu) {
    GpuInfo g;
    vkGetPhysicalDeviceProperties(gpu, &g.props);
    if (vkGetPhysicalDeviceProperties2 && g.props.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        p2.pNext = &g.driver;
        vkGetPhysicalDeviceProperties2(gpu, &p2);
        g.props = p2.properties;
    }
    return g;
}

std::string driverVersion(const VkPhysicalDeviceProperties& p) {
    const uint32_t v = p.driverVersion;
    char b[64];
    if (p.vendorID == 0x10DE)
        std::snprintf(b, sizeof b, "%u.%u.%u", (v >> 22) & 0x3ff, (v >> 14) & 0xff, (v >> 6) & 0xff);
#ifdef _WIN32
    else if (p.vendorID == 0x8086)
        std::snprintf(b, sizeof b, "%u.%u", v >> 14, v & 0x3fff);
#endif
    else
        std::snprintf(b, sizeof b, "%u.%u.%u", VK_API_VERSION_MAJOR(v), VK_API_VERSION_MINOR(v), VK_API_VERSION_PATCH(v));
    return b;
}

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::vector<VkPhysicalDevice> physicalDevices() {
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(R.instance, &n, nullptr);
    std::vector<VkPhysicalDevice> gpus(n);
    if (n) vkEnumeratePhysicalDevices(R.instance, &n, gpus.data());
    return gpus;
}

// ESPORGA_VK_DEVICE: index or part of the device name; otherwise the first discrete GPU, then the first integrated one.
int pickGpu(const std::vector<VkPhysicalDevice>& gpus) {
    if (gpus.empty()) return -1;
    if (const char* want = std::getenv("ESPORGA_VK_DEVICE"); want && *want) {
        char* end = nullptr;
        const unsigned long idx = std::strtoul(want, &end, 10);
        if (end && !*end) return idx < gpus.size() ? (int)idx : -1;
        for (size_t i = 0; i < gpus.size(); i++)
            if (lower(gpuInfo(gpus[i]).props.deviceName).find(lower(want)) != std::string::npos) return (int)i;
        return -1;
    }
    for (VkPhysicalDeviceType type : {VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU})
        for (size_t i = 0; i < gpus.size(); i++)
            if (gpuInfo(gpus[i]).props.deviceType == type) return (int)i;
    return 0;
}

const char* typeName(VkPhysicalDeviceType t) {
    switch (t) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "discrete";
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated";
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual";
    case VK_PHYSICAL_DEVICE_TYPE_CPU: return "cpu";
    default: return "other";
    }
}

int vkInfo() {
    if (!createInstance()) {
        std::printf("error=no Vulkan instance\n");
        return 5;
    }
    const auto gpus = physicalDevices();
    const int pick = pickGpu(gpus);
    for (size_t i = 0; i < gpus.size(); i++) {
        const GpuInfo g = gpuInfo(gpus[i]);
        const std::string prefix = (int)i == pick ? "" : "gpu" + std::to_string(i) + ".";
        std::printf("%sindex=%zu\n%sname=%s\n%stype=%s\n%svendor=0x%04x\n%sdevice=0x%04x\n%sapi=%u.%u.%u\n"
                    "%sdriver_version=%s\n%sdriver_name=%s\n%sdriver_info=%s\n",
                    prefix.c_str(), i, prefix.c_str(), g.props.deviceName, prefix.c_str(), typeName(g.props.deviceType),
                    prefix.c_str(), g.props.vendorID, prefix.c_str(), g.props.deviceID, prefix.c_str(),
                    VK_API_VERSION_MAJOR(g.props.apiVersion), VK_API_VERSION_MINOR(g.props.apiVersion),
                    VK_API_VERSION_PATCH(g.props.apiVersion), prefix.c_str(), driverVersion(g.props).c_str(),
                    prefix.c_str(), g.driver.driverName, prefix.c_str(), g.driver.driverInfo);
    }
    std::printf("count=%zu\n", gpus.size());
    quickExit(pick < 0 ? 5 : 0);
}

bool createDevice() {
    if (!createInstance()) return false;
    const auto gpus = physicalDevices();
    const int pick = pickGpu(gpus);
    if (pick < 0) {
        log("no Vulkan device%s%s", std::getenv("ESPORGA_VK_DEVICE") ? " matching " : "",
            std::getenv("ESPORGA_VK_DEVICE") ? std::getenv("ESPORGA_VK_DEVICE") : "");
        return false;
    }
    const GpuInfo g = gpuInfo(gpus[pick]);
    log("gpu %d of %zu: %s (%s), driver %s %s %s", pick, gpus.size(), g.props.deviceName, typeName(g.props.deviceType),
        driverVersion(g.props).c_str(), g.driver.driverName, g.driver.driverInfo);
    const VkPhysicalDeviceFeatures noFeatures{};
    if (!R.negotiation || !R.negotiation->create_device ||
        !R.negotiation->create_device(&R.ctx, R.instance, gpus[pick], VK_NULL_HANDLE, vkGetInstanceProcAddr, nullptr, 0,
                                      nullptr, 0, &noFeatures))
        return false;
#define ESPORGA_VK_LOAD_DEVICE(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(R.ctx.device, #name));
    ESPORGA_VK_DEVICE(ESPORGA_VK_LOAD_DEVICE)
    R.iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
    R.iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    R.iface.handle = &R;
    R.iface.instance = R.instance;
    R.iface.gpu = R.ctx.gpu;
    R.iface.device = R.ctx.device;
    R.iface.get_device_proc_addr = vkGetDeviceProcAddr;
    R.iface.get_instance_proc_addr = vkGetInstanceProcAddr;
    R.iface.queue = R.ctx.queue;
    R.iface.queue_index = R.ctx.queue_family_index;
    R.iface.set_image = SetImage;
    R.iface.get_sync_index = GetSyncIndex;
    R.iface.get_sync_index_mask = GetSyncIndexMask;
    R.iface.set_command_buffers = SetCommandBuffers;
    R.iface.wait_sync_index = WaitSyncIndex;
    R.iface.lock_queue = LockQueue;
    R.iface.unlock_queue = UnlockQueue;
    R.iface.set_signal_semaphore = SetSignalSemaphore;
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = R.ctx.queue_family_index;
    vkCreateCommandPool(R.ctx.device, &pci, nullptr, &R.pool);
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = R.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers(R.ctx.device, &cai, &R.cmd);
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vkCreateFence(R.ctx.device, &fci, nullptr, &R.fence);
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(R.ctx.gpu, &props);
    log("device %s", props.deviceName);
    R.active = true;
    return true;
}

bool ensureTargets(uint32_t w, uint32_t h) {
    if (R.conv && w <= R.cw && h <= R.ch) return true;
    VkDevice d = R.ctx.device;
    if (R.ptr) vkUnmapMemory(d, R.bufMem);
    if (R.buf) vkDestroyBuffer(d, R.buf, nullptr);
    if (R.bufMem) vkFreeMemory(d, R.bufMem, nullptr);
    if (R.conv) vkDestroyImage(d, R.conv, nullptr);
    if (R.convMem) vkFreeMemory(d, R.convMem, nullptr);
    R.cw = w;
    R.ch = h;
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = {w, h, 1};
    ici.mipLevels = ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateImage(d, &ici, nullptr, &R.conv) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(d, R.conv, &mr);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = memType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(d, &mai, nullptr, &R.convMem) != VK_SUCCESS) return false;
    vkBindImageMemory(d, R.conv, R.convMem, 0);
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = (VkDeviceSize)w * h * 4;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(d, &bci, nullptr, &R.buf) != VK_SUCCESS) return false;
    vkGetBufferMemoryRequirements(d, R.buf, &mr);
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = memType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(d, &mai, nullptr, &R.bufMem) != VK_SUCCESS) return false;
    vkBindBufferMemory(d, R.buf, R.bufMem, 0);
    return vkMapMemory(d, R.bufMem, 0, VK_WHOLE_SIZE, 0, &R.ptr) == VK_SUCCESS;
}

void barrier(VkCommandBuffer c, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags srcA, VkAccessFlags dstA,
             const VkImageSubresourceRange& range) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = srcA;
    b.dstAccessMask = dstA;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = range;
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                         1, &b);
}

bool readFrame(uint32_t w, uint32_t h, std::vector<uint8_t>& rgb) {
    if (R.hwGl) return readFrameGl(w, h, rgb);
    if (R.software) {
        if (R.swFrame.size() != (size_t)w * h * 3) return false;
        rgb = R.swFrame;
        return true;
    }
    if (!R.active || !R.haveImage || !w || !h || !ensureTargets(w, h)) return false;
    VkCommandBuffer c = R.cmd;
    const VkImage src = R.image.create_info.image;
    VkImageSubresourceRange range = R.image.create_info.subresourceRange;
    range.levelCount = 1;
    range.layerCount = 1;
    const VkImageSubresourceRange convRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkResetCommandBuffer(c, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(c, &bi);
    barrier(c, src, R.image.image_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT, range);
    barrier(c, R.conv, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, convRange);
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, range.baseMipLevel, range.baseArrayLayer, 1};
    blit.srcOffsets[1] = {(int32_t)w, (int32_t)h, 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstOffsets[1] = {(int32_t)w, (int32_t)h, 1};
    vkCmdBlitImage(c, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, R.conv, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                   VK_FILTER_NEAREST);
    barrier(c, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, R.image.image_layout, VK_ACCESS_TRANSFER_READ_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, range);
    barrier(c, R.conv, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT, convRange);
    VkBufferImageCopy copy{};
    copy.bufferRowLength = w;
    copy.bufferImageHeight = h;
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(c, R.conv, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, R.buf, 1, &copy);
    VkBufferMemoryBarrier hb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hb.srcQueueFamilyIndex = hb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hb.buffer = R.buf;
    hb.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &hb, 0, nullptr);
    vkEndCommandBuffer(c);

    std::vector<VkCommandBuffer> cmds = R.coreCmds;
    cmds.push_back(c);
    std::vector<VkPipelineStageFlags> stages(R.waitSems.size(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = (uint32_t)R.waitSems.size();
    si.pWaitSemaphores = R.waitSems.data();
    si.pWaitDstStageMask = stages.data();
    si.commandBufferCount = (uint32_t)cmds.size();
    si.pCommandBuffers = cmds.data();
    if (R.signalSem) {
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &R.signalSem;
    }
    vkResetFences(R.ctx.device, 1, &R.fence);
    VkResult r;
    {
        std::lock_guard<std::mutex> lock(R.queueMutex);
        r = vkQueueSubmit(R.ctx.queue, 1, &si, R.fence);
    }
    R.waitSems.clear();
    R.coreCmds.clear();
    R.signalSem = VK_NULL_HANDLE;
    R.syncIndex++;
    if (r != VK_SUCCESS || vkWaitForFences(R.ctx.device, 1, &R.fence, VK_TRUE, 600000000000ull) != VK_SUCCESS) return false;
    const uint8_t* s = static_cast<const uint8_t*>(R.ptr);
    rgb.resize((size_t)w * h * 3);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        rgb[i * 3 + 0] = s[i * 4 + 0];
        rgb[i * 3 + 1] = s[i * 4 + 1];
        rgb[i * 3 + 2] = s[i * 4 + 2];
    }
    return true;
}

bool writePng(const std::string& path, uint32_t w, uint32_t h, const std::vector<uint8_t>& rgb) {
    const std::string tmp = path + ".tmp";
    if (lodepng::encode(tmp, rgb, w, h, LCT_RGB, 8) != 0) return false;
#ifdef _WIN32
    std::remove(path.c_str());
#endif
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

void videoRefresh(const void* data, unsigned w, unsigned h, size_t pitch) {
    if (!data) return;
    if (data != RETRO_HW_FRAME_BUFFER_VALID && R.software) {
        R.swFrame.resize((size_t)w * h * 3);
        for (unsigned y = 0; y < h; y++) {
            const auto* src = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(data) + y * pitch);
            for (unsigned x = 0; x < w; x++) {
                const uint32_t px = src[x];
                uint8_t* d = &R.swFrame[((size_t)y * w + x) * 3];
                d[0] = px >> 16;
                d[1] = px >> 8;
                d[2] = px;
            }
        }
    }
    R.lastW = w;
    R.lastH = h;
    R.frameThisRun = true;
}
void audioSample(int16_t, int16_t) {}
size_t audioBatch(const int16_t*, size_t frames) { return frames; }
void inputPoll() {}
int16_t inputState(unsigned, unsigned, unsigned, unsigned) { return 0; }

void readOptionsFile(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '"')) v.pop_back();
        size_t b = v.find_first_not_of(" \"");
        return b == std::string::npos ? std::string() : v.substr(b);
    };
    while (std::getline(f, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        R.overrides[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
}

template <typename T> T sym(void* h, const char* name) {
    void* p = dlsym(h, name);
    if (!p) {
        log("missing %s", name);
        std::exit(3);
    }
    return reinterpret_cast<T>(p);
}

int usage() {
    std::fprintf(stderr, "usage: esporga_runner --core <so> --rom <file> --system <dir> --saves <dir> [--frames N]\n"
                         "       [--shot N:<png>]... [--option key=value]... [--options <cfg>] [--dump A:B:<dir>]\n"
                         "       [--frame-log <file>] [--hook-dir <dir> [--driver-dir <dir> --driver-name <lib>]]\n"
                         "       [--api vulkan|gles|software]\n"
                         "       esporga_runner --gl-info | --vk-info\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    timeBeginPeriod(1);
#endif
    if (argc == 2 && std::string(argv[1]) == "--gl-info") return glInfo();
    if (argc == 2 && std::string(argv[1]) == "--vk-info") return vkInfo();
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (i + 1 >= argc) return usage();
        std::string v = argv[++i];
        if (a == "--core") R.corePath = v;
        else if (a == "--rom") R.romPath = v;
        else if (a == "--system") R.systemDir = v;
        else if (a == "--saves") R.saveDir = v;
        else if (a == "--frame-log") R.frameLog = v;
        else if (a == "--driver-dir") R.driverDir = v;
        else if (a == "--driver-name") R.driverName = v;
        else if (a == "--hook-dir") R.hookDir = v;
        else if (a == "--api") {
            R.gles = v == "gles";
            R.software = v == "software";
            if (R.software) R.overrides.emplace("citra_graphics_api", "Software");
        }
        else if (a == "--frames") R.frames = (unsigned)std::strtoul(v.c_str(), nullptr, 10);
        else if (a == "--shot") {
            size_t c = v.find(':');
            if (c == std::string::npos) return usage();
            R.shots[(unsigned)std::strtoul(v.c_str(), nullptr, 10)] = v.substr(c + 1);
        } else if (a == "--option") {
            size_t e = v.find('=');
            if (e == std::string::npos) return usage();
            R.overrides[v.substr(0, e)] = v.substr(e + 1);
        } else if (a == "--options") readOptionsFile(v);
        else if (a == "--dump") {
            unsigned from = 0, to = 0;
            char dir[4096] = {};
            if (std::sscanf(v.c_str(), "%u:%u:%4095[^\n]", &from, &to, dir) != 3) return usage();
            R.dumpFrom = from;
            R.dumpTo = to;
            R.dumpDir = dir;
        } else return usage();
    }
    if (R.corePath.empty() || R.romPath.empty() || R.systemDir.empty() || R.saveDir.empty()) return usage();

    void* h = dlopen(R.corePath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        log("dlopen: %s", dlerror());
        return 3;
    }
    auto retro_set_environment = sym<void (*)(retro_environment_t)>(h, "retro_set_environment");
    auto retro_set_video_refresh = sym<void (*)(retro_video_refresh_t)>(h, "retro_set_video_refresh");
    auto retro_set_audio_sample = sym<void (*)(retro_audio_sample_t)>(h, "retro_set_audio_sample");
    auto retro_set_audio_sample_batch = sym<void (*)(retro_audio_sample_batch_t)>(h, "retro_set_audio_sample_batch");
    auto retro_set_input_poll = sym<void (*)(retro_input_poll_t)>(h, "retro_set_input_poll");
    auto retro_set_input_state = sym<void (*)(retro_input_state_t)>(h, "retro_set_input_state");
    auto retro_init = sym<void (*)()>(h, "retro_init");
    auto retro_get_system_info = sym<void (*)(retro_system_info*)>(h, "retro_get_system_info");
    auto retro_get_system_av_info = sym<void (*)(retro_system_av_info*)>(h, "retro_get_system_av_info");
    auto retro_set_controller_port_device = sym<void (*)(unsigned, unsigned)>(h, "retro_set_controller_port_device");
    auto retro_load_game = sym<bool (*)(const retro_game_info*)>(h, "retro_load_game");
    auto retro_run = sym<void (*)()>(h, "retro_run");

    retro_system_info sys{};
    retro_get_system_info(&sys);
    log("core %s %s", sys.library_name ? sys.library_name : "?", sys.library_version ? sys.library_version : "");
    retro_set_environment(env);
    retro_init();
    retro_set_video_refresh(videoRefresh);
    retro_set_audio_sample(audioSample);
    retro_set_audio_sample_batch(audioBatch);
    retro_set_input_poll(inputPoll);
    retro_set_input_state(inputState);

    retro_game_info game{};
    game.path = R.romPath.c_str();
    std::vector<char> bytes;
    if (!sys.need_fullpath) {
        std::ifstream f(R.romPath, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(f), {});
        game.data = bytes.data();
        game.size = bytes.size();
    }
    if (!retro_load_game(&game)) {
        log("the core did not load the game");
        return 4;
    }
    retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    retro_system_av_info av{};
    retro_get_system_av_info(&av);
    if (R.hwGl) {
        if (!createGl(std::max(av.geometry.base_width, 1u), std::max(av.geometry.base_height, 1u))) {
            log("no GLES context for the core");
            return 5;
        }
    } else if (R.software) {
        log("software framebuffer");
    } else if (!R.hwVulkan || !createDevice()) {
        log("no Vulkan device for the core");
        return 5;
    }
    if (R.hw.context_reset) R.hw.context_reset();

    std::vector<uint8_t> rgb;
    int missing = 0;
    FILE* frameLog = R.frameLog.empty() ? nullptr : std::fopen(R.frameLog.c_str(), "w");
    for (unsigned k = 1; k <= R.frames; k++) {
        R.frameThisRun = false;
        const auto t0 = std::chrono::steady_clock::now();
        retro_run();
        if (frameLog)
            std::fprintf(frameLog, "%u %lld\n", k,
                         static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
                                                    std::chrono::steady_clock::now() - t0)
                                                    .count()));
        const unsigned next = k + 1;
        const bool dump = !R.dumpDir.empty() && k >= R.dumpFrom && k <= R.dumpTo;
        auto shot = R.shots.find(next);
        if (shot == R.shots.end() && !dump) continue;
        if (!readFrame(R.lastW, R.lastH, rgb)) {
            log("frame %u: no picture", next);
            missing++;
            continue;
        }
        if (dump) writePng(R.dumpDir + "/" + std::to_string(k) + ".png", R.lastW, R.lastH, rgb);
        if (shot != R.shots.end()) {
            if (writePng(shot->second, R.lastW, R.lastH, rgb))
                log("frame %u %ux%u %s", next, R.lastW, R.lastH, shot->second.c_str());
            else
                missing++;
        }
    }
    log("done %u frames", R.frames);
    if (std::getenv("ESPORGA_CLEAN_EXIT")) {
        sym<void (*)()>(h, "retro_unload_game")();
        sym<void (*)()>(h, "retro_deinit")();
        log("unloaded");
    }
    if (auto stop = reinterpret_cast<void (*)()>(dlsym(RTLD_DEFAULT, "ProfilerStop")))
        stop();
    if (frameLog) std::fclose(frameLog);
    quickExit(missing ? 6 : 0);
}
