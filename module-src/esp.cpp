#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "esp.hpp"

#define LOG_TAG "StandoffESP"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

typedef EGLBoolean (*PFN_eglSwapBuffers)(EGLDisplay, EGLSurface);
static PFN_eglSwapBuffers orig_eglSwapBuffers = nullptr;
static bool g_imgui_init = false;
static float g_rainbow = 0.0f;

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

static ImU32 rainbowColor(float off = 0.0f, int alpha = 255) {
    float h = fmodf(g_rainbow + off, 360.0f);
    float c = 1.0f;
    float x = c * (1 - fabsf(fmodf(h / 60.0f, 2.0f) - 1));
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

static void drawEsp(ImDrawList* dl, int w, int h, float dt) {
    g_rainbow = fmodf(g_rainbow + dt * 90.0f, 360.0f);

    if (!g_cfg.esp) return;

    if (g_cfg.fov) {
        float r = (w * 0.5f) * 0.96f;
        dl->AddCircle({w * 0.5f, h * 0.5f}, r, rainbowColor(200.0f, 120), 64, 1.2f);
    }

    // TODO: gercek oyuncu verisi IL2CPP offsetleriyle degistirilecek.
    // Su an overlay'in calistigini dogrulamak icin ornek kare ciziliyor.
    ImVec2 a{60, 80};
    ImVec2 b{140, 260};
    if (g_cfg.box) drawGlowBox(dl, a, b, IM_COL32(0, 255, 0, 255));

    if (g_cfg.hp) {
        dl->AddRectFilled({b.x + 5, a.y + (b.y - a.y) * 0.4f}, {b.x + 8, b.y},
                          IM_COL32(0, 255, 0, 255));
    }
    if (g_cfg.headDot) {
        dl->AddCircleFilled({a.x + (b.x - a.x) * 0.5f, a.y}, 3.0f,
                            rainbowColor(120.0f, 255));
    }
    if (g_cfg.name) {
        dl->AddText({a.x, a.y - 20}, IM_COL32(255, 255, 255, 255), "STANDOFF ESP");
    }
    if (g_cfg.dist) {
        dl->AddText({a.x, b.y + 4}, IM_COL32(255, 255, 0, 255), "0m");
    }
}

static EGLBoolean hk_eglSwapBuffers(EGLDisplay dpy, EGLSurface surf) {
    if (!orig_eglSwapBuffers)
        orig_eglSwapBuffers = (PFN_eglSwapBuffers)dlsym(RTLD_NEXT, "eglSwapBuffers");
    if (!orig_eglSwapBuffers) return EGL_FALSE;

    static double last = 0.0;
    struct timespec ts{};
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

void espStart() {
    LOGI("espStart called");
    // Gercek entegrasyon: Zygisk API pltHookRegister ile eglSwapBuffers -> hk_eglSwapBuffers
    // ve IL2CPP offsetleri ile oyuncu/kamera verisi baglanmali.
}
