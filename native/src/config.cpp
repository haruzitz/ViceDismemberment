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

uint32_t ParseKeyCode(const char* s, uint32_t def) {
    if (!s || !s[0]) return def;
    if (StrEqI(s, "INSERT") || StrEqI(s, "INS"))          return VK_INSERT;
    if (StrEqI(s, "DELETE") || StrEqI(s, "DEL"))          return VK_DELETE;
    if (StrEqI(s, "END"))                                 return VK_END;
    if (StrEqI(s, "HOME"))                                return VK_HOME;
    if (StrEqI(s, "PGUP") || StrEqI(s, "PAGEUP"))         return VK_PRIOR;
    if (StrEqI(s, "PGDN") || StrEqI(s, "PAGEDOWN"))       return VK_NEXT;
    if (StrEqI(s, "F1"))  return VK_F1;
    if (StrEqI(s, "F2"))  return VK_F2;
    if (StrEqI(s, "F3"))  return VK_F3;
    if (StrEqI(s, "F4"))  return VK_F4;
    if (StrEqI(s, "F5"))  return VK_F5;
    if (StrEqI(s, "F6"))  return VK_F6;
    if (StrEqI(s, "F7"))  return VK_F7;
    if (StrEqI(s, "F8"))  return VK_F8;
    if (StrEqI(s, "F9"))  return VK_F9;
    if (StrEqI(s, "F10")) return VK_F10;
    if (StrEqI(s, "F11")) return VK_F11;
    if (StrEqI(s, "F12")) return VK_F12;
    if (StrEqI(s, "NUMPAD0")) return VK_NUMPAD0;
    if (StrEqI(s, "NUMPAD1")) return VK_NUMPAD1;
    if (StrEqI(s, "NUMPAD2")) return VK_NUMPAD2;
    if (StrEqI(s, "NUMPAD3")) return VK_NUMPAD3;
    if (StrEqI(s, "NUMPAD4")) return VK_NUMPAD4;
    if (StrEqI(s, "NUMPAD5")) return VK_NUMPAD5;
    if (StrEqI(s, "NUMPAD6")) return VK_NUMPAD6;
    if (StrEqI(s, "NUMPAD7")) return VK_NUMPAD7;
    if (StrEqI(s, "NUMPAD8")) return VK_NUMPAD8;
    if (StrEqI(s, "NUMPAD9")) return VK_NUMPAD9;
    if (strlen(s) == 1) {
        char c = s[0];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return static_cast<uint32_t>(c);
    }
    char* end = nullptr;
    unsigned long v = strtoul(s, &end, 0);
    if (end != s && v > 0 && v < 256) return static_cast<uint32_t>(v);
    return def;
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

    GetPrivateProfileStringA("ViceDismemberment", "TestSeverKey", "INSERT", buf, sizeof(buf), ini_path);
    out_cfg->test_sever_vk = ParseKeyCode(buf, VK_INSERT);

    GetPrivateProfileStringA("ViceDismemberment", "CycleZoneKey", "DELETE", buf, sizeof(buf), ini_path);
    out_cfg->cycle_zone_vk = ParseKeyCode(buf, VK_DELETE);

    GetPrivateProfileStringA("ViceDismemberment", "DumpAnatomyKey", "END", buf, sizeof(buf), ini_path);
    out_cfg->dump_anatomy_vk = ParseKeyCode(buf, VK_END);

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
