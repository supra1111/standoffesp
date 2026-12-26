#include <jni.h>
#include <string.h>
#include <android/log.h>

#include "esp.hpp"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "StandoffESP", __VA_ARGS__)

class StandoffEsp : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        this->api = api;
        this->env = env;
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        const char* pkg = env->GetStringUTFChars(args->nice_name, nullptr);
        active = pkg && strcmp(pkg, "com.axlebolt.standoff2") == 0;
        if (pkg) env->ReleaseStringUTFChars(args->nice_name, pkg);
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!active) return;
        LOGI("Standoff 2 detected, installing overlay hook");
        espStart(api);
    }

private:
    zygisk::Api* api = nullptr;
    JNIEnv* env = nullptr;
    bool active = false;
};

REGISTER_ZYGISK_MODULE(StandoffEsp)
