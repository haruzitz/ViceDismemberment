#include "config.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace vd {

namespace {
SRWLOCK g_log_lock = SRWLOCK_INIT;
FILE*   g_log_fp   = nullptr;

bool StrEqI(const char* a, const char* b) {
    return _stricmp(a, b) == 0;
}
} // namespace

void LogInit(const char* log_path) {
    AcquireSRWLockExclusive(&g_log_lock);
    if (g_log_fp) fclose(g_log_fp);
    g_log_fp = fopen(log_path, "wb");
    ReleaseSRWLockExclusive(&g_log_lock);
}

void LogShutdown() {
    AcquireSRWLockExclusive(&g_log_lock);
    if (g_log_fp) {
        fclose(g_log_fp);
        g_log_fp = nullptr;
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

void LogInfo(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    AcquireSRWLockExclusive(&g_log_lock);
    if (g_log_fp) {
        fprintf(g_log_fp, "[%02u:%02u:%02u.%03u] %s\n",
            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
        fflush(g_log_fp);
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

void LoadPluginConfig(const char* ini_path, PluginConfig* out_cfg) {
    if (!out_cfg) return;
    *out_cfg = PluginConfig{};
    if (!ini_path) return;

    char buf[128];
    auto get_bool = [&](const char* key, bool def) -> bool {
        GetPrivateProfileStringA("ViceDismemberment", key, def ? "true" : "false", buf, sizeof(buf), ini_path);
        return StrEqI(buf, "true") || StrEqI(buf, "1") || StrEqI(buf, "yes");
    };

    out_cfg->enabled                      = get_bool("Enabled", true);
    out_cfg->preserve_original_appearance = get_bool("PreserveOriginalAppearance", true);
    out_cfg->attach_stump_cap             = get_bool("AttachStumpCap", false);
    out_cfg->blood_trail_ptfx             = get_bool("BloodTrailPtfx", true);
    out_cfg->ground_blood_pools           = get_bool("GroundBloodPools", true);
    out_cfg->bypass_clothing_block        = get_bool("BypassClothingBlock", false);
    out_cfg->debug_hotkeys                = get_bool("DebugHotkeys", true);

    GetPrivateProfileStringA("ViceDismemberment", "Mode", "OriginalNpcClone", buf, sizeof(buf), ini_path);
    if (StrEqI(buf, "PropLimb"))       out_cfg->mode = DetachMode::PropLimb;
    else if (StrEqI(buf, "Hybrid"))    out_cfg->mode = DetachMode::Hybrid;
    else                               out_cfg->mode = DetachMode::OriginalNpcClone;

    out_cfg->max_active_limbs  = GetPrivateProfileIntA("ViceDismemberment", "MaxActiveLimbs", 16, ini_path);
    if (out_cfg->max_active_limbs == 0 || out_cfg->max_active_limbs > 64) out_cfg->max_active_limbs = 16;

    out_cfg->limb_lifetime_sec = GetPrivateProfileIntA("ViceDismemberment", "LimbLifetimeSec", 90, ini_path);

    GetPrivateProfileStringA("ViceDismemberment", "ImpulseScale", "1.0", buf, sizeof(buf), ini_path);
    float imp = static_cast<float>(atof(buf));
    if (imp > 0.05f && imp < 20.0f) out_cfg->impulse_scale = imp;
}

} // namespace vd
