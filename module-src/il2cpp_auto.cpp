#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <cctype>
#include <ctime>

#include "il2cpp_auto.hpp"

#define LOG_TAG "StandoffESP"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

struct IApi {
    void* handle = nullptr;
    void* (*domain_get)() = nullptr;
    void* (*domain_get_assemblies)(void*, size_t*) = nullptr;
    void* (*assembly_get_image)(void*) = nullptr;
    const char* (*image_get_name)(void*) = nullptr;
    size_t (*image_get_class_count)(void*) = nullptr;
    void* (*image_get_class)(void*, size_t) = nullptr;
    const char* (*class_get_name)(void*) = nullptr;
    const char* (*class_get_namespace)(void*) = nullptr;
    void* (*class_get_fields)(void*, void**) = nullptr;
    const char* (*field_get_name)(void*) = nullptr;
    size_t (*field_get_offset)(void*) = nullptr;
    void* (*field_get_type)(void*) = nullptr;
    char* (*type_get_name)(void*) = nullptr;
    void* (*class_from_name)(void*, const char*, const char*) = nullptr;
    const void* (*class_get_method_from_name)(void*, const char*, int) = nullptr;
    void* (*runtime_invoke)(const void*, void*, void**, void**) = nullptr;
    void* (*object_unbox)(void*) = nullptr;
    void (*free_fn)(void*) = nullptr;
};

static IApi A;
static bool g_enumDone = false;
static bool g_threadStarted = false;

static void* g_playerKlass = nullptr;
static size_t g_posOff = 0, g_headOff = 0, g_feetOff = 0, g_healthOff = 0;
static bool g_hasPos = false, g_hasHead = false, g_hasFeet = false, g_hasHealth = false;
static bool g_healthFloat = false;
static int g_playerPrio = 0;

static void* g_camKlass = nullptr;
static const void* g_w2s = nullptr;
static const void* g_getMain = nullptr;

static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;
static AutoPlayer g_players[64];
static int g_playerCount = 0;

static void* g_cameraObj = nullptr;
static double g_lastCam = 0.0;

static int g_memfd = -1;

static bool icontains(const char* hay, const char* needle) {
    if (!hay || !needle) return false;
    size_t nl = strlen(needle);
    if (nl == 0) return true;
    for (const char* p = hay; *p; ++p) {
        size_t i = 0;
        while (i < nl && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            ++i;
        }
        if (i == nl) return true;
    }
    return false;
}

template <typename T>
static void sym(T& out, const char* name) {
    out = reinterpret_cast<T>(dlsym(A.handle, name));
    if (!out) LOGI("il2cpp: missing %s", name);
}

static bool resolveApi() {
    if (A.handle) return true;

    A.handle = dlopen("libil2cpp.so", RTLD_NOW | RTLD_NOLOAD);
    if (!A.handle) A.handle = dlopen("libil2cpp.so", RTLD_NOW);
    if (!A.handle) return false;

    sym(A.domain_get, "il2cpp_domain_get");
    sym(A.domain_get_assemblies, "il2cpp_domain_get_assemblies");
    sym(A.assembly_get_image, "il2cpp_assembly_get_image");
    sym(A.image_get_name, "il2cpp_image_get_name");
    sym(A.image_get_class_count, "il2cpp_image_get_class_count");
    sym(A.image_get_class, "il2cpp_image_get_class");
    sym(A.class_get_name, "il2cpp_class_get_name");
    sym(A.class_get_namespace, "il2cpp_class_get_namespace");
    sym(A.class_get_fields, "il2cpp_class_get_fields");
    sym(A.field_get_name, "il2cpp_field_get_name");
    sym(A.field_get_offset, "il2cpp_field_get_offset");
    sym(A.field_get_type, "il2cpp_field_get_type");
    sym(A.type_get_name, "il2cpp_type_get_name");
    sym(A.class_from_name, "il2cpp_class_from_name");
    sym(A.class_get_method_from_name, "il2cpp_class_get_method_from_name");
    sym(A.runtime_invoke, "il2cpp_runtime_invoke");
    sym(A.object_unbox, "il2cpp_object_unbox");
    sym(A.free_fn, "il2cpp_free");

    return A.domain_get && A.domain_get_assemblies && A.assembly_get_image &&
           A.image_get_class_count && A.image_get_class && A.class_get_name &&
           A.class_get_namespace && A.class_get_fields && A.field_get_name &&
           A.field_get_offset && A.field_get_type;
}

static int playerPriority(const char* name) {
    if (!name) return 0;
    if (strcmp(name, "PlayerController") == 0) return 100;
    if (strcmp(name, "PlayerModel") == 0) return 95;
    if (strcmp(name, "Player") == 0) return 90;
    if (strcmp(name, "Character") == 0) return 80;
    if (icontains(name, "player") &&
        !icontains(name, "list") && !icontains(name, "manager") &&
        !icontains(name, "data") && !icontains(name, "prefs") &&
        !icontains(name, "network") && !icontains(name, "info") &&
        !icontains(name, "setting") && !icontains(name, "config")) {
        return 60;
    }
    return 0;
}

struct FieldScan {
    size_t pos = 0, head = 0, feet = 0, health = 0;
    bool hasPos = false, hasHead = false, hasFeet = false, hasHealth = false;
    bool healthFloat = false;
    bool hasVec = false;
};

static FieldScan scanFields(void* klass) {
    FieldScan r;
    void* iter = nullptr;
    void* f = nullptr;
    while ((f = A.class_get_fields(klass, &iter))) {
        const char* fn = A.field_get_name(f);
        size_t off = A.field_get_offset(f);
        void* t = A.field_get_type(f);
        char* tn = (t && A.type_get_name) ? A.type_get_name(t) : nullptr;

        bool isVec3 = tn && strcmp(tn, "UnityEngine.Vector3") == 0;
        bool isFloat = tn && strcmp(tn, "System.Single") == 0;
        bool isInt = tn && strcmp(tn, "System.Int32") == 0;

        if (isVec3) {
            r.hasVec = true;
            if (fn && icontains(fn, "head")) { r.head = off; r.hasHead = true; }
            else if (fn && (icontains(fn, "feet") || icontains(fn, "foot"))) { r.feet = off; r.hasFeet = true; }
            else if (fn && icontains(fn, "pos") && !r.hasPos) { r.pos = off; r.hasPos = true; }
            else if (!r.hasPos) { r.pos = off; r.hasPos = true; }
        } else if ((isFloat || isInt) && fn && icontains(fn, "health") && !r.hasHealth) {
            r.hasHealth = true;
            r.health = off;
            r.healthFloat = isFloat;
        }

        if (tn && A.free_fn) A.free_fn(tn);
    }
    return r;
}

static bool enumerateAll() {
    if (!resolveApi()) return false;

    void* domain = A.domain_get();
    if (!domain) return false;

    size_t asmCount = 0;
    void** asms = (void**)A.domain_get_assemblies(domain, &asmCount);
    if (!asms || asmCount == 0) return false;

    LOGI("il2cpp: assemblies=%zu", asmCount);

    for (size_t a = 0; a < asmCount; ++a) {
        void* image = A.assembly_get_image(asms[a]);
        if (!image) continue;

        size_t cc = A.image_get_class_count(image);
        for (size_t i = 0; i < cc; ++i) {
            void* klass = A.image_get_class(image, i);
            if (!klass) continue;

            const char* name = A.class_get_name(klass);
            const char* ns = A.class_get_namespace(klass);
            if (!name || !ns) continue;

            if (strcmp(name, "Camera") == 0 && strstr(ns, "UnityEngine")) {
                g_camKlass = klass;
                LOGI("il2cpp: found camera %s.%s", ns, name);
            }

            int prio = playerPriority(name);
            if (prio > 0) {
                FieldScan fs = scanFields(klass);
                LOGI("il2cpp: candidate %s.%s prio=%d vec=%d", ns, name, prio, fs.hasVec ? 1 : 0);
                if (fs.hasVec && prio > g_playerPrio) {
                    g_playerPrio = prio;
                    g_playerKlass = klass;
                    g_posOff = fs.pos;
                    g_headOff = fs.head;
                    g_feetOff = fs.feet;
                    g_healthOff = fs.health;
                    g_hasPos = fs.hasPos;
                    g_hasHead = fs.hasHead;
                    g_hasFeet = fs.hasFeet;
                    g_hasHealth = fs.hasHealth;
                    g_healthFloat = fs.healthFloat;
                    LOGI("il2cpp: picked %s.%s prio=%d pos=0x%zx head=0x%zx feet=0x%zx hp=0x%zx(%s)",
                         ns, name, prio, g_posOff, g_headOff, g_feetOff, g_healthOff,
                         g_healthFloat ? "float" : "int");
                }
            }
        }
    }

    if (g_camKlass && A.class_get_method_from_name) {
        g_getMain = A.class_get_method_from_name(g_camKlass, "get_main", 0);
        g_w2s = A.class_get_method_from_name(g_camKlass, "WorldToScreenPoint", 1);
        LOGI("il2cpp: camera main=%p w2s=%p", g_getMain, g_w2s);
    }

    return true;
}

static bool preadMem(uintptr_t addr, void* out, size_t len) {
    if (g_memfd < 0) g_memfd = open("/proc/self/mem", O_RDONLY);
    if (g_memfd < 0) return false;
    return pread(g_memfd, out, len, (off_t)addr) == (ssize_t)len;
}

static bool validVec(const float v[3]) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(v[i])) return false;
        if (fabsf(v[i]) > 100000.0f) return false;
    }
    if (fabsf(v[0]) + fabsf(v[1]) + fabsf(v[2]) < 0.0001f) return false;
    return true;
}

static AutoPlayer s_players[64];
static uintptr_t s_addrs[64];
static int s_count = 0;

static void considerObject(uintptr_t objAddr) {
    if (s_count >= 64) return;
    for (int i = 0; i < s_count; ++i) {
        if (s_addrs[i] == objAddr) return;
    }

    float pos[3] = {0, 0, 0}, head[3] = {0, 0, 0}, feet[3] = {0, 0, 0};
    bool ok = false;

    if (g_hasPos && preadMem(objAddr + g_posOff, pos, 12) && validVec(pos)) ok = true;
    if (g_hasHead && preadMem(objAddr + g_headOff, head, 12) && validVec(head)) ok = true;
    if (g_hasFeet && preadMem(objAddr + g_feetOff, feet, 12) && validVec(feet)) ok = true;
    if (!ok) return;

    AutoPlayer p{};
    if (g_hasFeet) {
        p.feetX = feet[0]; p.feetY = feet[1]; p.feetZ = feet[2];
    } else if (g_hasPos) {
        p.feetX = pos[0]; p.feetY = pos[1]; p.feetZ = pos[2];
    }

    if (g_hasHead) {
        p.headX = head[0]; p.headY = head[1]; p.headZ = head[2];
    } else if (g_hasFeet || g_hasPos) {
        p.headX = p.feetX; p.headY = p.feetY + 1.7f; p.headZ = p.feetZ;
    }

    if (!g_hasFeet && !g_hasPos && g_hasHead) {
        p.feetX = p.headX; p.feetY = p.headY - 1.7f; p.feetZ = p.headZ;
    }

    p.health = 100.0f;
    if (g_hasHealth) {
        if (g_healthFloat) {
            float hv = 0;
            if (preadMem(objAddr + g_healthOff, &hv, 4) && std::isfinite(hv)) p.health = hv;
        } else {
            int hv = 0;
            if (preadMem(objAddr + g_healthOff, &hv, 4)) p.health = (float)hv;
        }
    }

    s_addrs[s_count] = objAddr;
    s_players[s_count] = p;
    ++s_count;
}

static void scanRegion(uintptr_t start, uintptr_t end) {
    const size_t CHUNK = 1 << 20;
    uint8_t* buf = (uint8_t*)malloc(CHUNK);
    if (!buf) return;

    uintptr_t target = (uintptr_t)g_playerKlass;

    for (uintptr_t base = start; base < end && s_count < 64; base += CHUNK) {
        size_t len = (end - base < CHUNK) ? (size_t)(end - base) : CHUNK;
        if (!preadMem(base, buf, len)) continue;

        for (size_t i = 0; i + 8 <= len && s_count < 64; i += 8) {
            uint64_t v = 0;
            memcpy(&v, buf + i, 8);
            if ((uintptr_t)v == target) {
                considerObject(base + i - 0x10);
            }
        }
    }
    free(buf);
}

static void scanPlayers() {
    if (!g_playerKlass || (!g_hasPos && !g_hasHead && !g_hasFeet)) return;

    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return;

    char line[512];
    s_count = 0;
    size_t totalScanned = 0;
    const size_t MAX_TOTAL = 512ull << 20;

    while (fgets(line, sizeof(line), f)) {
        unsigned long start = 0, end = 0;
        char perms[8] = {};
        char path[300] = {};

        int got = sscanf(line, "%lx-%lx %7s %*s %*s %*s %299[^\n]",
                         &start, &end, perms, path);
        if (got < 3) continue;

        if (perms[0] != 'r' || perms[1] != 'w') continue;
        if (path[0] != 0 && path[0] != '[') continue;
        if (strstr(path, "[stack]") || strstr(path, "[vdso]") || strstr(path, "[vvar]")) continue;

        size_t regionLen = (size_t)(end - start);
        if (regionLen > (128ull << 20)) continue;
        totalScanned += regionLen;
        if (totalScanned > MAX_TOTAL) break;

        scanRegion((uintptr_t)start, (uintptr_t)end);
    }
    fclose(f);

    pthread_mutex_lock(&g_mtx);
    memcpy(g_players, s_players, sizeof(AutoPlayer) * (size_t)s_count);
    g_playerCount = s_count;
    pthread_mutex_unlock(&g_mtx);
}

static void* autoThread(void*) {
    for (;;) {
        usleep(1000 * 1000);

        if (!resolveApi()) continue;

        if (!g_enumDone) {
            if (enumerateAll()) {
                g_enumDone = true;
                LOGI("il2cpp: enum done player=%p cam=%p", g_playerKlass, g_camKlass);
            } else {
                continue;
            }
        }

        if (g_playerKlass) scanPlayers();
    }
    return nullptr;
}

void il2cppAutoStart() {
    if (g_threadStarted) return;
    g_threadStarted = true;

    pthread_t th;
    if (pthread_create(&th, nullptr, autoThread, nullptr) == 0) {
        pthread_detach(th);
    } else {
        LOGI("il2cpp: thread create failed");
    }
}

void il2cppAutoStatus(char* out, int len) {
    if (!out || len <= 0) return;
    int cnt = 0;
    pthread_mutex_lock(&g_mtx);
    cnt = g_playerCount;
    pthread_mutex_unlock(&g_mtx);
    snprintf(out, (size_t)len, "PLAYER:%d CAM:%d W2S:%d CNT:%d",
             g_playerKlass ? 1 : 0,
             g_camKlass ? 1 : 0,
             g_w2s ? 1 : 0,
             cnt);
}

int il2cppAutoGetPlayers(AutoPlayer* out, int max) {
    if (!out || max <= 0) return 0;
    pthread_mutex_lock(&g_mtx);
    int n = g_playerCount < max ? g_playerCount : max;
    if (n > 0) memcpy(out, g_players, sizeof(AutoPlayer) * (size_t)n);
    pthread_mutex_unlock(&g_mtx);
    return n;
}

static double nowSec() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

bool il2cppAutoWorldToScreen(float x, float y, float z, int sw, int sh,
                             float* outX, float* outY) {
    if (!g_camKlass || !g_w2s || !A.runtime_invoke) return false;

    double now = nowSec();
    if (!g_cameraObj || now - g_lastCam > 1.0) {
        g_lastCam = now;
        if (g_getMain) {
            void* exc = nullptr;
            g_cameraObj = A.runtime_invoke(g_getMain, nullptr, nullptr, &exc);
        }
    }
    if (!g_cameraObj) return false;

    struct Vec3 { float x, y, z; };
    Vec3 pos { x, y, z };
    void* args[1] = { &pos };
    void* exc = nullptr;
    void* ret = A.runtime_invoke(g_w2s, g_cameraObj, args, &exc);
    if (!ret || exc) return false;

    float* r;
    if (A.object_unbox) {
        r = (float*)A.object_unbox(ret);
    } else {
        r = (float*)((char*)ret + 0x10);
    }
    if (!r || !std::isfinite(r[0]) || !std::isfinite(r[1])) return false;
    if (r[2] <= 0.01f) return false;

    *outX = r[0];
    *outY = (float)sh - r[1];
    return true;
}
