#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <dlfcn.h>
#include <link.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstddef>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "esp.hpp"
#include "il2cpp_auto.hpp"

#define LOG_TAG "StandoffESP"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

typedef EGLBoolean (*PFN_eglSwapBuffers)(EGLDisplay, EGLSurface);

static PFN_eglSwapBuffers orig_eglSwapBuffers = nullptr;
static bool g_imgui_init = false;
static float g_rainbow = 0.0f;
static double g_lastCfg = 0.0;

struct EspCfg {
    bool esp = false;
    bool box = true;
    bool glow = true;
    bool rainbow = true;
    bool line = false;
    bool hp = true;
    bool name = true;
    bool dist = true;
    bool headDot = true;
    bool weapon = false;
    bool reload = false;
    bool fov = false;
};

static EspCfg g_cfg;

static bool jsonBool(const char* s, const char* key, bool def) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(s, pat);
    if (!p) return def;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t') ++p;
    if (strncmp(p, "true", 4) == 0) return true;
    if (strncmp(p, "false", 5) == 0) return false;
    return def;
}

static void refreshConfig() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = ts.tv_sec + ts.tv_nsec / 1e9;
    if (now - g_lastCfg < 0.4) return;
    g_lastCfg = now;

    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) return;

    sockaddr_un addr {};
    addr.sun_family = AF_UNIX;
    addr.sun_path[0] = '\0';
    strcpy(addr.sun_path + 1, "standoffesp");
    socklen_t len = (socklen_t)(offsetof(sockaddr_un, sun_path) + 1 + strlen("standoffesp"));

    if (connect(s, (sockaddr*)&addr, len) == 0) {
        char status[160];
        il2cppAutoStatus(status, (int)sizeof(status) - 2);
        size_t sl = strlen(status);
        status[sl++] = '\n';
        status[sl] = '\0';
        (void)!write(s, status, sl);

        char buf[512] {};
        ssize_t n = read(s, buf, sizeof(buf) - 1);
        if (n > 0) {
            g_cfg.esp     = jsonBool(buf, "esp", g_cfg.esp);
            g_cfg.box     = jsonBool(buf, "box", g_cfg.box);
            g_cfg.glow    = jsonBool(buf, "glow", g_cfg.glow);
            g_cfg.rainbow = jsonBool(buf, "rainbow", g_cfg.rainbow);
            g_cfg.line    = jsonBool(buf, "line", g_cfg.line);
            g_cfg.hp      = jsonBool(buf, "hp", g_cfg.hp);
            g_cfg.name    = jsonBool(buf, "name", g_cfg.name);
            g_cfg.dist    = jsonBool(buf, "dist", g_cfg.dist);
            g_cfg.headDot = jsonBool(buf, "headDot", g_cfg.headDot);
            g_cfg.weapon  = jsonBool(buf, "weapon", g_cfg.weapon);
            g_cfg.reload  = jsonBool(buf, "reload", g_cfg.reload);
            g_cfg.fov     = jsonBool(buf, "fov", g_cfg.fov);
        }
    }
    close(s);
}

static ImU32 rainbowColor(float off = 0.0f, int alpha = 255) {
    float h = fmodf(g_rainbow + off, 360.0f);
    float c = 1.0f;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float r = 0, g = 0, b = 0;
    if      (h < 60)  { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }
    return IM_COL32((int)(r * 255), (int)(g * 255), (int)(b * 255), alpha);
}

static void drawGlowBox(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
    if (g_cfg.glow) {
        for (int i = 5; i >= 1; --i) {
            ImU32 glow = g_cfg.rainbow
                ? rainbowColor(i * 40.0f, 26 * (6 - i))
                : (col & 0x00FFFFFF) | ((ImU32)(30 * (6 - i)) << 24);
            dl->AddRect({a.x - i, a.y - i}, {b.x + i, b.y + i},
                        glow, 0.0f, 0, 2.0f + i * 1.6f);
        }
    }
    ImU32 main = g_cfg.rainbow ? rainbowColor(0.0f, 255) : col;
    dl->AddRect(a, b, main, 0.0f, 0, 2.0f);

    float c = (b.x - a.x) * 0.2f;
    dl->AddLine(a, {a.x + c, a.y}, main, 3.2f);
    dl->AddLine(a, {a.x, a.y + c}, main, 3.2f);
    dl->AddLine(b, {b.x - c, b.y}, main, 3.2f);
    dl->AddLine(b, {b.x, b.y - c}, main, 3.2f);
}

static void drawPlayers(ImDrawList* dl, int w, int h) {
    AutoPlayer ps[64];
    int n = il2cppAutoGetPlayers(ps, 64);
    if (n <= 0) return;

    for (int i = 0; i < n; ++i) {
        float hx = 0, hy = 0, fx = 0, fy = 0;
        if (!il2cppAutoWorldToScreen(ps[i].headX, ps[i].headY, ps[i].headZ, w, h, &hx, &hy))
            continue;
        if (!il2cppAutoWorldToScreen(ps[i].feetX, ps[i].feetY, ps[i].feetZ, w, h, &fx, &fy))
            continue;

        float bh = fy - hy;
        if (bh < 4.0f) continue;
        float bw = bh * 0.55f;
        ImVec2 a{hx - bw * 0.5f, hy};
        ImVec2 b{hx + bw * 0.5f, fy};

        if (g_cfg.box) drawGlowBox(dl, a, b, IM_COL32(0, 255, 0, 255));

        if (g_cfg.line) {
            ImU32 lc = g_cfg.rainbow ? rainbowColor(60.0f, 220) : IM_COL32(255, 255, 255, 200);
            dl->AddLine({w * 0.5f, (float)h}, {hx, fy}, lc, 1.3f);
        }

        if (g_cfg.hp) {
            float p = ps[i].health / 100.0f;
            if (p < 0) p = 0;
            if (p > 1) p = 1;
            float px = b.x + 5;
            dl->AddRectFilled({px, b.y - bh * p}, {px + 3, b.y},
                              IM_COL32(255 - (int)(p * 255), (int)(p * 255), 0, 255));
            dl->AddRect({px - 1, a.y}, {px + 4, b.y}, IM_COL32(0, 0, 0, 160), 0, 0, 1.0f);
        }

        if (g_cfg.headDot) {
            dl->AddCircleFilled({hx, hy}, 3.0f, rainbowColor(120.0f, 255));
        }

        if (g_cfg.name) {
            dl->AddText({a.x, a.y - 18}, IM_COL32(255, 255, 255, 255), "PLAYER");
        }
    }
}

static void drawDemo(ImDrawList* dl, int w, int h) {
    float bh = h * 0.42f;
    float bw = bh * 0.55f;
    float cx = w * 0.32f;
    float top = h * 0.30f;
    ImVec2 a{cx - bw * 0.5f, top};
    ImVec2 b{cx + bw * 0.5f, top + bh};

    if (g_cfg.box) drawGlowBox(dl, a, b, IM_COL32(0, 255, 0, 255));
    if (g_cfg.hp) {
        float px = b.x + 5, ph = (b.y - a.y) * 0.55f;
        dl->AddRectFilled({px, b.y - ph}, {px + 3, b.y}, IM_COL32(0, 255, 0, 255));
    }
    if (g_cfg.headDot) {
        dl->AddCircleFilled({a.x + (b.x - a.x) * 0.5f, a.y}, 3.0f, rainbowColor(120.0f, 255));
    }
    if (g_cfg.name) {
        dl->AddText({a.x, a.y - 18}, IM_COL32(255, 255, 255, 255), "AUTO-SCAN DEMO");
    }
}

static void drawEsp(ImDrawList* dl, int w, int h, float dt) {
    g_rainbow = fmodf(g_rainbow + dt * 90.0f, 360.0f);
    if (!g_cfg.esp) return;

    if (g_cfg.fov) {
        float r = (w * 0.5f) * 0.96f;
        dl->AddCircle({w * 0.5f, h * 0.5f}, r, rainbowColor(200.0f, 120), 64, 1.2f);
    }

    AutoPlayer probe[1];
    int n = il2cppAutoGetPlayers(probe, 1);
    if (n > 0) drawPlayers(dl, w, h);
    else drawDemo(dl, w, h);
}

static EGLBoolean hk_eglSwapBuffers(EGLDisplay dpy, EGLSurface surf) {
    if (!orig_eglSwapBuffers) {
        orig_eglSwapBuffers = (PFN_eglSwapBuffers)dlsym(RTLD_NEXT, "eglSwapBuffers");
        if (!orig_eglSwapBuffers) return EGL_FALSE;
    }

    refreshConfig();

    static bool autoStarted = false;
    if (!autoStarted) {
        autoStarted = true;
        il2cppAutoStart();
    }

    static double last = 0.0;
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = ts.tv_sec + ts.tv_nsec / 1e9;
    float dt = last == 0.0 ? 0.016f : (float)(now - last);
    last = now;

    if (!g_imgui_init) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui_ImplOpenGL3_Init("#version 300 es");
        g_imgui_init = true;
        LOGI("ImGui initialized");
    }

    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    drawEsp(ImGui::GetBackgroundDrawList(), w, h, dt);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    return orig_eglSwapBuffers(dpy, surf);
}

struct EglLocate {
    dev_t dev = 0;
    ino_t ino = 0;
    bool found = false;
};

static int eglCallback(struct dl_phdr_info* info, size_t, void* data) {
    EglLocate* loc = (EglLocate*)data;
    const char* name = info->dlpi_name;
    if (!name || !strstr(name, "libEGL")) return 0;
    struct stat st {};
    if (stat(name, &st) == 0) {
        loc->dev = st.st_dev;
        loc->ino = st.st_ino;
        loc->found = true;
        return 1;
    }
    return 0;
}

void espStart(zygisk::Api* api) {
    if (!api) {
        LOGI("espStart: api null");
        return;
    }

    EglLocate loc {};
    dl_iterate_phdr(eglCallback, &loc);
    if (!loc.found) {
        LOGI("espStart: libEGL not found, hook skipped");
        return;
    }

    api->pltHookRegister(loc.dev, loc.ino, "eglSwapBuffers",
                         (void*)hk_eglSwapBuffers, (void**)&orig_eglSwapBuffers);
    bool ok = api->pltHookCommit();
    LOGI("espStart: eglSwapBuffers hook %s", ok ? "installed" : "failed");
}
