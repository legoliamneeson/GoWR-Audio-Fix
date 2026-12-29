#include <intrin.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <spatialaudioclient.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "audio_logger.h"

namespace {

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------
CRITICAL_SECTION g_logLock;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
wchar_t g_logPath[MAX_PATH]{};
wchar_t g_iniPath[MAX_PATH]{};
ULONGLONG g_startTick = 0;
enum class OutputMode { Auto = 0, HomeTheater = 1, Headphones = 2 };
enum class DialogueBusMode { Game = 0, Front3 = 1, Center = 2 };

struct AudioProfile {
    bool  elevationLift;
    bool  closeFrontFocus;
    bool  pcmSurroundBalance;
    bool  smoothTurns;
    bool  softLimiter;
    float bedGainDb;
    float fcGainDb;
    float fcLevelerDb;
    float dynGainDb;
    float heightGainDb;
    float wasapiGainDb;
    float lfeExtract;
    float objectSpreadBlend;
    float centerToLR;
    float frontToCenter;
    float minObjRadius;
    float smoothTauSec;
};

OutputMode g_outputMode = OutputMode::Auto;
DialogueBusMode g_dialogueBusMode = DialogueBusMode::Game;
bool g_cameraPanningListener = true;
bool g_kratosObstructionListener = true;
bool g_activeHeadphones = false;
using Fn_AkSetBusConfig = int32_t (__fastcall*)(const char* busName, uint32_t channelConfig);
Fn_AkSetBusConfig g_akSetBusConfig = nullptr;
AudioProfile g_htProfile{};
AudioProfile g_hpProfile{};

bool g_logEnabled = true;
bool g_fixHomeTheaterDyn = true;
bool g_elevationLift = true;
bool g_closeFrontFocus = true;
bool g_pcmSurroundBalance = true;
bool g_smoothTurns = true;
bool g_softLimiter = true;
float g_bedGainDb = 6.0f;
float g_fcGainDb = 3.5f;
float g_fcLevelerDb = 6.0f;
float g_dynGainDb = 7.5f;
float g_heightGainDb = 2.0f;
float g_wasapiGainDb = 1.5f;
float g_bedGainLin = 1.0f;
float g_fcGainLin = 1.0f;
float g_fcLevelerMaxLin = 1.0f;
float g_dynGainLin = 1.0f;
float g_heightGainLin = 1.0f;
float g_wasapiGainLin = 1.0f;
float g_curBedGain = 1.0f;
float g_curFcGain = 1.0f;
float g_curDynGain = 1.0f;
float g_curHeightGain = 1.0f;
float g_curWasapiGain = 1.0f;
float g_lfeExtract = 0.85f;
float g_objectSpreadBlend = 0.25f;
float g_centerToLR = 0.0f;
float g_frontToCenter = 0.0f;
float g_minObjRadius = 1.0f;
float g_smoothTauSec = 0.025f;
// 4th-order Linkwitz-Riley (24 dB/oct) 75 Hz LPF state (two cascaded double-precision biquads)
double g_lfeBq1z1 = 0.0, g_lfeBq1z2 = 0.0;
double g_lfeBq2z1 = 0.0, g_lfeBq2z2 = 0.0;
float g_lfeEnv = 0.0f;
float g_fcEnv = 0.0f;
float g_fcLevelerGain = 1.0f;
float g_frontCorr = 0.0f;
float g_busGain = 1.0f;
std::atomic<bool> g_spatialStreamActive{false};

const char* OutputModeName(OutputMode m)
{
    switch (m) {
    case OutputMode::HomeTheater: return "HomeTheater";
    case OutputMode::Headphones:  return "Headphones";
    default:                      return "Auto";
    }
}

const char* DialogueBusModeName(DialogueBusMode m)
{
    switch (m) {
    case DialogueBusMode::Front3: return "Front3 (3.0 FL|FC|FR)";
    case DialogueBusMode::Center: return "Center (1.0 FC)";
    default:                      return "Game";
    }
}

DialogueBusMode ParseDialogueBusMode(const wchar_t* sec, const wchar_t* key)
{
    wchar_t buf[64]{};
    GetPrivateProfileStringW(sec, key, L"Game", buf, 64, g_iniPath);
    if (_wcsicmp(buf, L"Center") == 0 || _wcsicmp(buf, L"Mono") == 0 || _wcsicmp(buf, L"1.0") == 0 || _wcsicmp(buf, L"2") == 0)
        return DialogueBusMode::Center;
    if (_wcsicmp(buf, L"Front3") == 0 || _wcsicmp(buf, L"3.0") == 0 || _wcsicmp(buf, L"1") == 0)
        return DialogueBusMode::Front3;
    return DialogueBusMode::Game;
}

OutputMode ParseOutputMode(const wchar_t* sec, const wchar_t* key)
{
    wchar_t buf[64]{};
    GetPrivateProfileStringW(sec, key, L"Auto", buf, 64, g_iniPath);
    if (_wcsicmp(buf, L"Headphones") == 0 || _wcsicmp(buf, L"Headphone") == 0 || _wcsicmp(buf, L"2") == 0)
        return OutputMode::Headphones;
    if (_wcsicmp(buf, L"HomeTheater") == 0 || _wcsicmp(buf, L"Speakers") == 0 || _wcsicmp(buf, L"1") == 0)
        return OutputMode::HomeTheater;
    return OutputMode::Auto;
}

float IniFloat(const wchar_t* sec, const wchar_t* key, float defVal, float minVal, float maxVal)
{
    wchar_t buf[64]{};
    GetPrivateProfileStringW(sec, key, L"", buf, 64, g_iniPath);
    if (!buf[0]) return defVal;
    wchar_t* end = nullptr;
    float v = static_cast<float>(wcstod(buf, &end));
    if (end == buf || !std::isfinite(v)) return defVal;
    return std::clamp(v, minVal, maxVal);
}

float DbToLin(float db) { return std::pow(10.0f, db / 20.0f); }

void ApplyProfile(bool headphones)
{
    const AudioProfile& p = headphones ? g_hpProfile : g_htProfile;
    g_activeHeadphones = headphones;
    g_elevationLift      = p.elevationLift;
    g_closeFrontFocus    = p.closeFrontFocus;
    g_pcmSurroundBalance = p.pcmSurroundBalance;
    g_smoothTurns        = p.smoothTurns;
    g_softLimiter      = p.softLimiter;
    g_bedGainDb        = p.bedGainDb;
    g_fcGainDb         = p.fcGainDb;
    g_fcLevelerDb      = p.fcLevelerDb;
    g_dynGainDb        = p.dynGainDb;
    g_heightGainDb     = p.heightGainDb;
    g_wasapiGainDb     = p.wasapiGainDb;
    g_lfeExtract        = p.lfeExtract;
    g_objectSpreadBlend = p.objectSpreadBlend;
    g_centerToLR        = p.centerToLR;
    g_frontToCenter     = p.frontToCenter;
    g_minObjRadius      = p.minObjRadius;
    g_smoothTauSec      = p.smoothTauSec;
    g_bedGainLin        = DbToLin(g_bedGainDb);
    g_fcGainLin         = DbToLin(g_fcGainDb);
    g_fcLevelerMaxLin   = DbToLin(g_fcLevelerDb);
    g_dynGainLin        = DbToLin(g_dynGainDb);
    g_heightGainLin     = DbToLin(g_heightGainDb);
    g_wasapiGainLin     = DbToLin(g_wasapiGainDb);
    g_curBedGain        = g_bedGainLin;
    g_curFcGain         = g_fcGainLin;
    g_curDynGain        = g_dynGainLin;
    g_curHeightGain     = g_heightGainLin;
    g_curWasapiGain     = g_wasapiGainLin;
}

void LogInitPath(HMODULE self)
{
    wchar_t dir[MAX_PATH]{};
    GetModuleFileNameW(self, dir, MAX_PATH);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (slash) *(slash + 1) = L'\0';
    _snwprintf_s(g_logPath, _TRUNCATE, L"%sGoWRAudioLog.log", dir);
    _snwprintf_s(g_iniPath, _TRUNCATE, L"%sGoWRAudioFix.ini", dir);

    g_outputMode                = ParseOutputMode(L"Audio", L"OutputMode");
    g_dialogueBusMode           = ParseDialogueBusMode(L"Audio", L"DialogueBusMode");
    g_cameraPanningListener     = GetPrivateProfileIntW(L"Audio", L"CameraPanningListener", 1, g_iniPath) != 0;
    g_kratosObstructionListener = GetPrivateProfileIntW(L"Audio", L"KratosObstructionListener", 1, g_iniPath) != 0;
    g_fixHomeTheaterDyn         = GetPrivateProfileIntW(L"Audio", L"FixHomeTheaterDynamicObjects", 1, g_iniPath) != 0;

    // Home Theater profile ([Audio] section) — calibrated directly against 7.1 PCM measurements
    g_htProfile.elevationLift      = GetPrivateProfileIntW(L"Audio", L"ElevationLift", 1, g_iniPath) != 0;
    g_htProfile.closeFrontFocus    = GetPrivateProfileIntW(L"Audio", L"CloseFrontFocus", 1, g_iniPath) != 0;
    g_htProfile.pcmSurroundBalance = GetPrivateProfileIntW(L"Audio", L"PcmSurroundBalance", 1, g_iniPath) != 0;
    g_htProfile.smoothTurns        = GetPrivateProfileIntW(L"Audio", L"SmoothTurns", 1, g_iniPath) != 0;
    g_htProfile.softLimiter        = GetPrivateProfileIntW(L"Audio", L"SoftLimiter", 1, g_iniPath) != 0;
    g_htProfile.bedGainDb          = IniFloat(L"Audio", L"SpatialBedGainDb",       9.0f, -12.0f, 24.0f);
    g_htProfile.fcGainDb           = IniFloat(L"Audio", L"DialogueCenterGainDb",   1.5f, -12.0f, 18.0f);
    g_htProfile.fcLevelerDb        = IniFloat(L"Audio", L"CenterDialogueLevelerDb", 2.0f,  0.0f, 12.0f);
    g_htProfile.dynGainDb          = IniFloat(L"Audio", L"DynamicObjectGainDb",    0.0f, -12.0f, 24.0f);
    g_htProfile.heightGainDb       = IniFloat(L"Audio", L"HeightBedGainDb",        1.0f, -12.0f, 18.0f);
    g_htProfile.wasapiGainDb       = IniFloat(L"Audio", L"WasapiStereoGainDb",     0.0f, -24.0f, 12.0f);
    g_htProfile.lfeExtract         = IniFloat(L"Audio", L"LfeBassExtract",         0.85f,  0.0f,  2.0f);
    g_htProfile.objectSpreadBlend  = IniFloat(L"Audio", L"ObjectSpreadBlend",      0.25f,  0.0f,  0.60f);
    g_htProfile.centerToLR         = IniFloat(L"Audio", L"CenterToLR",             0.0f,   0.0f,  1.0f);
    g_htProfile.frontToCenter      = IniFloat(L"Audio", L"FrontToCenter",          0.0f,   0.0f,  0.85f);
    g_htProfile.minObjRadius       = IniFloat(L"Audio", L"MinObjectRadius",        1.0f,   0.0f,  5.0f);
    g_htProfile.smoothTauSec       = 0.025f;

    // Dolby Atmos for Headphones profile ([Headphones] section):
    // Natural spherical elevation (no ceiling warp / pinna coloration), zero LFE bass duplication,
    // zero phantom-center bleed (DAfH renders discrete FC natively), clean binaural headroom,
    // closer natural radius (0.40m), crisp 25ms spherical turn tracking, and companion dialogue lift.
    g_hpProfile.elevationLift      = GetPrivateProfileIntW(L"Headphones", L"ElevationLift", 0, g_iniPath) != 0;
    g_hpProfile.closeFrontFocus    = GetPrivateProfileIntW(L"Headphones", L"CloseFrontFocus", 0, g_iniPath) != 0;
    g_hpProfile.pcmSurroundBalance = GetPrivateProfileIntW(L"Headphones", L"PcmSurroundBalance", 0, g_iniPath) != 0;
    g_hpProfile.smoothTurns        = GetPrivateProfileIntW(L"Headphones", L"SmoothTurns", 1, g_iniPath) != 0;
    g_hpProfile.softLimiter        = GetPrivateProfileIntW(L"Headphones", L"SoftLimiter", 1, g_iniPath) != 0;
    g_hpProfile.bedGainDb          = IniFloat(L"Headphones", L"SpatialBedGainDb",       1.5f, -12.0f, 24.0f);
    g_hpProfile.fcGainDb           = IniFloat(L"Headphones", L"DialogueCenterGainDb",   1.0f, -12.0f, 18.0f);
    g_hpProfile.fcLevelerDb        = IniFloat(L"Headphones", L"CenterDialogueLevelerDb", 0.0f,  0.0f, 12.0f);
    g_hpProfile.dynGainDb          = IniFloat(L"Headphones", L"DynamicObjectGainDb",    1.5f, -12.0f, 24.0f);
    g_hpProfile.heightGainDb       = IniFloat(L"Headphones", L"HeightBedGainDb",        0.0f, -12.0f, 18.0f);
    g_hpProfile.wasapiGainDb       = IniFloat(L"Headphones", L"WasapiStereoGainDb",     0.0f, -24.0f, 12.0f);
    g_hpProfile.lfeExtract         = IniFloat(L"Headphones", L"LfeBassExtract",         0.0f,   0.0f,  2.0f);
    g_hpProfile.objectSpreadBlend  = IniFloat(L"Headphones", L"ObjectSpreadBlend",      0.0f,   0.0f,  0.60f);
    g_hpProfile.centerToLR         = IniFloat(L"Headphones", L"CenterToLR",             0.0f,   0.0f,  1.0f);
    g_hpProfile.frontToCenter      = IniFloat(L"Headphones", L"FrontToCenter",          0.0f,   0.0f,  0.85f);
    g_hpProfile.minObjRadius       = IniFloat(L"Headphones", L"MinObjectRadius",        0.40f,  0.0f,  5.0f);
    g_hpProfile.smoothTauSec       = 0.025f;

    ApplyProfile(g_outputMode == OutputMode::Headphones);
    g_logEnabled        = GetPrivateProfileIntW(L"Debug", L"LogFile", 0, g_iniPath) != 0;
}

void LogLine(const char* fmt, ...)
{
    if (!g_logEnabled) return;
    char buf[2048];
    ULONGLONG ms = GetTickCount64() - g_startTick;
    int off = _snprintf_s(buf, sizeof(buf), _TRUNCATE, "[%7llu.%03llu] ",
                          ms / 1000ULL, ms % 1000ULL);
    if (off < 0) off = 0;
    va_list ap;
    va_start(ap, fmt);
    int m = _vsnprintf_s(buf + off, sizeof(buf) - off - 3, _TRUNCATE, fmt, ap);
    va_end(ap);
    if (m < 0) m = static_cast<int>(strlen(buf + off));
    int total = off + m;
    if (total > static_cast<int>(sizeof(buf)) - 3) total = static_cast<int>(sizeof(buf)) - 3;
    buf[total++] = '\r';
    buf[total++] = '\n';

    EnterCriticalSection(&g_logLock);
    if (g_logFile == INVALID_HANDLE_VALUE && g_logPath[0]) {
        g_logFile = CreateFileW(g_logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (g_logFile != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_logFile, buf, static_cast<DWORD>(total), &written, nullptr);
    }
    LeaveCriticalSection(&g_logLock);
}

// ---------------------------------------------------------------------------
// Formatting helpers
// ---------------------------------------------------------------------------
const char* AudioCategoryName(AUDIO_STREAM_CATEGORY c)
{
    switch (c) {
    case AudioCategory_Other: return "Other";
    case AudioCategory_ForegroundOnlyMedia: return "ForegroundOnlyMedia";
    case AudioCategory_Communications: return "Communications";
    case AudioCategory_Alerts: return "Alerts";
    case AudioCategory_SoundEffects: return "SoundEffects";
    case AudioCategory_GameEffects: return "GameEffects";
    case AudioCategory_GameMedia: return "GameMedia";
    case AudioCategory_GameChat: return "GameChat";
    case AudioCategory_Speech: return "Speech";
    case AudioCategory_Movie: return "Movie";
    case AudioCategory_Media: return "Media";
    default: return "Unknown";
    }
}

void FormatSpatialMask(AudioObjectType mask, char* out, size_t outSz)
{
    struct Entry { AudioObjectType bit; const char* name; };
    static const Entry kBits[] = {
        { AudioObjectType_Dynamic,           "DYN" },
        { AudioObjectType_FrontLeft,         "FL"  },
        { AudioObjectType_FrontRight,        "FR"  },
        { AudioObjectType_FrontCenter,       "FC"  },
        { AudioObjectType_LowFrequency,      "LFE" },
        { AudioObjectType_SideLeft,          "SL"  },
        { AudioObjectType_SideRight,         "SR"  },
        { AudioObjectType_BackLeft,          "BL"  },
        { AudioObjectType_BackRight,         "BR"  },
        { AudioObjectType_TopFrontLeft,      "TFL" },
        { AudioObjectType_TopFrontRight,     "TFR" },
        { AudioObjectType_TopBackLeft,       "TBL" },
        { AudioObjectType_TopBackRight,      "TBR" },
        { AudioObjectType_BottomFrontLeft,   "BFL" },
        { AudioObjectType_BottomFrontRight,  "BFR" },
        { AudioObjectType_BottomBackLeft,    "BBL" },
        { AudioObjectType_BottomBackRight,   "BBR" },
        { AudioObjectType_BackCenter,        "BC"  },
    };
    out[0] = '\0';
    size_t pos = 0;
    for (const auto& e : kBits) {
        if ((mask & e.bit) == e.bit) {
            int n = _snprintf_s(out + pos, outSz - pos, _TRUNCATE, "%s%s", pos ? "|" : "", e.name);
            if (n > 0) pos += static_cast<size_t>(n);
        }
    }
    if (pos == 0) _snprintf_s(out, outSz, _TRUNCATE, "None");
}

void FormatWaveFormat(const WAVEFORMATEX* wf, char* out, size_t outSz)
{
    if (!wf) { _snprintf_s(out, outSz, _TRUNCATE, "(null)"); return; }
    if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wf);
        const char* sub = "Other";
        if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) sub = "IEEE_FLOAT";
        else if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) sub = "PCM";
        _snprintf_s(out, outSz, _TRUNCATE,
            "EXT(%s, ch=%u, rate=%luHz, bits=%u/%u, mask=0x%08lX)",
            sub, wf->nChannels, static_cast<unsigned long>(wf->nSamplesPerSec),
            ext->Samples.wValidBitsPerSample, wf->wBitsPerSample,
            static_cast<unsigned long>(ext->dwChannelMask));
    } else {
        const char* tag = (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) ? "IEEE_FLOAT" :
                          (wf->wFormatTag == WAVE_FORMAT_PCM) ? "PCM" : "OTHER";
        _snprintf_s(out, outSz, _TRUNCATE,
            "%s(tag=0x%X, ch=%u, rate=%luHz, bits=%u)",
            tag, wf->wFormatTag, wf->nChannels,
            static_cast<unsigned long>(wf->nSamplesPerSec), wf->wBitsPerSample);
    }
}

void FormatDeviceName(IMMDevice* dev, char* out, size_t outSz)
{
    out[0] = '\0';
    if (!dev) { _snprintf_s(out, outSz, _TRUNCATE, "(null)"); return; }
    IPropertyStore* props = nullptr;
    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)) && props) {
        PROPVARIANT pv;
        PropVariantInit(&pv);
        if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
            WideCharToMultiByte(CP_UTF8, 0, pv.pwszVal, -1, out, static_cast<int>(outSz), nullptr, nullptr);
        }
        PropVariantClear(&pv);
        props->Release();
    }
    if (!out[0]) _snprintf_s(out, outSz, _TRUNCATE, "(unnamed)");
}

// ---------------------------------------------------------------------------
// Generic Per-Vtable Hook Helper (safe across multiple COM implementations)
// ---------------------------------------------------------------------------
CRITICAL_SECTION g_hookLock;

constexpr int kMaxVtableHooks = 128;
struct VtableHookEntry {
    void** vtbl;
    size_t slot;
    void* orig;
};
VtableHookEntry g_vtblHooks[kMaxVtableHooks]{};
std::atomic<int> g_vtblHookCount{0};

void* GetOrigVtableFn(void* iface, size_t slot)
{
    void** vtbl = *reinterpret_cast<void***>(iface);
    int n = g_vtblHookCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        if (g_vtblHooks[i].vtbl == vtbl && g_vtblHooks[i].slot == slot) {
            return g_vtblHooks[i].orig;
        }
    }
    return nullptr;
}

bool HookVtableSlot(void* iface, size_t slot, void* detour)
{
    if (!iface || !detour) return false;
    EnterCriticalSection(&g_hookLock);
    void** vtbl = *reinterpret_cast<void***>(iface);
    void* cur = vtbl[slot];
    if (cur == detour) {
        LeaveCriticalSection(&g_hookLock);
        return true;
    }
    int n = g_vtblHookCount.load(std::memory_order_relaxed);
    if (n >= kMaxVtableHooks) {
        LeaveCriticalSection(&g_hookLock);
        return false;
    }
    g_vtblHooks[n] = { vtbl, slot, cur };
    g_vtblHookCount.store(n + 1, std::memory_order_release);

    DWORD oldProt = 0;
    bool ok = false;
    if (VirtualProtect(&vtbl[slot], sizeof(void*), PAGE_READWRITE, &oldProt)) {
        vtbl[slot] = detour;
        VirtualProtect(&vtbl[slot], sizeof(void*), oldProt, &oldProt);
        ok = true;
    }
    LeaveCriticalSection(&g_hookLock);
    return ok;
}

// ---------------------------------------------------------------------------
// Spatial Audio Object Telemetry
// ---------------------------------------------------------------------------
constexpr int kMaxTrackedObjs = 256;
#include "dialogue_diag.h"

constexpr int kBedChanCount = 12;

float ToDb(float v)
{
    return (v > 1e-6f) ? 20.0f * std::log10(v) : -120.0f;
}

int BedChannelIndex(AudioObjectType t)
{
    switch (t) {
    case AudioObjectType_FrontLeft:     return 0;
    case AudioObjectType_FrontRight:    return 1;
    case AudioObjectType_FrontCenter:   return 2;
    case AudioObjectType_LowFrequency:  return 3;
    case AudioObjectType_SideLeft:      return 4;
    case AudioObjectType_SideRight:     return 5;
    case AudioObjectType_BackLeft:      return 6;
    case AudioObjectType_BackRight:     return 7;
    case AudioObjectType_TopFrontLeft:  return 8;
    case AudioObjectType_TopFrontRight: return 9;
    case AudioObjectType_TopBackLeft:   return 10;
    case AudioObjectType_TopBackRight:  return 11;
    default: return -1;
    }
}

// Pre/post spatial meters. 48 kHz constant-peak bandpass with half-power
// points at 2 and 5 kHz. One state per object slot and tap.
struct SpeechMeter {
    double z1,z2,energy,band;
    unsigned samples;
    void read(const char* tap, const float* buf, unsigned n, int slot, int channel,
              float x,float y,float z,bool end,unsigned stride=1) {
        for(unsigned j=0;j<n;j++){
            double v=buf[j*stride], y0=0.16591068*v+z1;
            z1=1.52545514*y0+z2;
            z2=-0.16591068*v-0.66817864*y0;
            energy+=v*v;band+=y0*y0;
        }
        samples+=n;
        if(samples>=12000 || end){
            if(samples && energy>1e-9) {
                diag::push({tap,diag::Id(slot),diag::Id(channel),ToDb(float(std::sqrt(energy/samples))),
                    ToDb(float(std::sqrt(band/samples))),float(samples)});
                if(channel==12 && strcmp(tap,"PRE")==0)
                    diag::push({"XYZ",diag::Id(slot),12,x,y,z});
            }
            samples=0;energy=band=0;
            if(end) z1=z2=0;
        }
    }
};
struct TrackedObj {
    SpeechMeter pre,post;
    ISpatialAudioObject* ptr;
    AudioObjectType type;
    float* buf;
    UINT32 bufBytes;
    float x, y, z;
    float outX, outY, outZ;
    float prevX, prevY, prevZ;
    float smoothAz, smoothEl, smoothR;
    float spreadGain[kBedChanCount];
    float elevGain;
    float curElevGain;
    float vol;
    bool hasPos;
    bool hasPrevPos;
    bool hasSmoothPos;
    bool hasSpreadInit;
    bool activeThisQuantum;
    bool endingThisQuantum;
};

CRITICAL_SECTION g_statLock;
CRITICAL_SECTION g_wasapiLock;
TrackedObj g_objs[kMaxTrackedObjs]{};

struct TelemetryWindow {
    ULONGLONG lastFlushMs = 0;
    ULONGLONG lastQuantumUs = 0;
    UINT64 quanta = 0;
    UINT64 lateQuanta = 0; // > 15ms gap (dropout/stutter risk)
    double minDtMs = 1e9, maxDtMs = 0.0;
    UINT32 lastFrames = 0;
    UINT32 minAvailDyn = 0xFFFFFFFFu;
    UINT32 maxAvailDyn = 0;
    UINT64 sumActiveDyn = 0;
    UINT32 peakActiveDyn = 0;
    UINT32 peakAudibleDyn = 0;
    UINT64 dynActivated = 0;
    UINT64 staticActivated = 0;
    UINT64 endOfStreamCalls = 0;
    UINT64 setPosCalls = 0;
    UINT64 setPosElevatedPos = 0;  // el > 0.10
    UINT64 setPosElevatedHigh = 0; // el > 0.25
    UINT64 setPosElevatedNeg = 0;  // el < -0.10
    UINT64 setPosFlat = 0;         // |el| <= 0.10
    UINT64 setPosFront = 0;        // z < -0.05
    UINT64 setPosBack = 0;         // z > 0.05
    UINT64 setPosLeft = 0;         // x < -0.05
    UINT64 setPosRight = 0;        // x > 0.05
    UINT64 setPosZeroOrNan = 0;
    float minEl = 1.0f, maxEl = -1.0f;
    float minR = 1e9f, maxR = 0.0f;
    float maxJumpDeg = 0.0f;
    UINT64 setVolCalls = 0;
    UINT64 setVolZero = 0;
    float minVol = 1e9f, maxVol = 0.0f;
    float bedPeak[kBedChanCount]{};
    double bedSqSum[kBedChanCount]{};
    UINT64 bedSamples[kBedChanCount]{};
    UINT64 bedClipQuanta[kBedChanCount]{};
    UINT64 heightAudibleQuanta = 0;
    float dynPeak = 0.0f;
    double dynSqSum = 0.0;
    UINT64 dynSamples = 0;
    float maxBusSumPeak = 0.0f;
    float minBusGain = 1.0f;
    UINT64 dynClipQuanta = 0;
    UINT32 detailedPosLogged = 0;
} g_win;

LARGE_INTEGER g_qpcFreq{};
ULONGLONG NowUs()
{
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return g_qpcFreq.QuadPart ? static_cast<ULONGLONG>((c.QuadPart * 1000000LL) / g_qpcFreq.QuadPart) : 0ULL;
}

TrackedObj* FindOrAllocObj(ISpatialAudioObject* ptr, AudioObjectType type, bool create)
{
    int freeIdx = -1;
    for (int i = 0; i < kMaxTrackedObjs; ++i) {
        if (g_objs[i].ptr == ptr) return &g_objs[i];
        if (!g_objs[i].ptr && freeIdx < 0) freeIdx = i;
    }
    if (!create || freeIdx < 0) return nullptr;
    g_objs[freeIdx] = {};
    g_objs[freeIdx].ptr = ptr;
    g_objs[freeIdx].type = type;
    g_objs[freeIdx].vol = 1.0f;
    g_objs[freeIdx].elevGain = 1.0f;
    g_objs[freeIdx].curElevGain = 1.0f;
    return &g_objs[freeIdx];
}

void LogTelemetrySnapshot(const TelemetryWindow& w, const char* reason)
{
    if (w.quanta == 0) return;
    double avgDyn = static_cast<double>(w.sumActiveDyn) / static_cast<double>(w.quanta);
    LogLine("[SpatialStats:%s] quanta=%llu frames=%u dt=[%.1f..%.1f]ms late(>15ms)=%llu availDyn=%u..%u activeDyn(avg=%.1f peak=%u audiblePeak=%u) act(dyn=%llu stat=%llu) eos=%llu",
            reason,
            static_cast<unsigned long long>(w.quanta),
            w.lastFrames,
            w.minDtMs > 1e8 ? 0.0 : w.minDtMs, w.maxDtMs,
            static_cast<unsigned long long>(w.lateQuanta),
            w.minAvailDyn == 0xFFFFFFFFu ? 0u : w.minAvailDyn,
            w.maxAvailDyn,
            avgDyn, w.peakActiveDyn, w.peakAudibleDyn,
            static_cast<unsigned long long>(w.dynActivated),
            static_cast<unsigned long long>(w.staticActivated),
            static_cast<unsigned long long>(w.endOfStreamCalls));

    if (w.setPosCalls > 0) {
        LogLine("  SetPosition: calls=%llu flat=%llu el>0.10=%llu el>0.25=%llu el<-0.10=%llu zero/NaN=%llu | F=%llu B=%llu L=%llu R=%llu | el=[%.2f..%.2f] r=[%.2f..%.2f] maxJump=%.1fdeg",
                static_cast<unsigned long long>(w.setPosCalls),
                static_cast<unsigned long long>(w.setPosFlat),
                static_cast<unsigned long long>(w.setPosElevatedPos),
                static_cast<unsigned long long>(w.setPosElevatedHigh),
                static_cast<unsigned long long>(w.setPosElevatedNeg),
                static_cast<unsigned long long>(w.setPosZeroOrNan),
                static_cast<unsigned long long>(w.setPosFront),
                static_cast<unsigned long long>(w.setPosBack),
                static_cast<unsigned long long>(w.setPosLeft),
                static_cast<unsigned long long>(w.setPosRight),
                w.minEl, w.maxEl,
                w.minR > 1e8f ? 0.0f : w.minR, w.maxR,
                w.maxJumpDeg);
    }
    if (w.setVolCalls > 0) {
        LogLine("  SetVolume:   calls=%llu zero=%llu range=[%.3f..%.3f]",
                static_cast<unsigned long long>(w.setVolCalls),
                static_cast<unsigned long long>(w.setVolZero),
                w.minVol > 1e8f ? 0.0f : w.minVol, w.maxVol);
    }

    float rms[kBedChanCount]{};
    for (int c = 0; c < kBedChanCount; ++c) {
        rms[c] = w.bedSamples[c] > 0
            ? static_cast<float>(std::sqrt(w.bedSqSum[c] / static_cast<double>(w.bedSamples[c])))
            : 0.0f;
    }
    float lrRms = 0.5f * (rms[0] + rms[1]);
    float surRms = 0.25f * (rms[4] + rms[5] + rms[6] + rms[7]);
    float topRms = 0.25f * (rms[8] + rms[9] + rms[10] + rms[11]);
    LogLine("  BedPeaks:    FL=%.3f FR=%.3f FC=%.3f LFE=%.3f SL=%.3f SR=%.3f BL=%.3f BR=%.3f | TFL=%.3f TFR=%.3f TBL=%.3f TBR=%.3f | DynPeak=%.3f (dynClips=%llu) SumPeak=%.2f BusGR=%.1fdB",
            w.bedPeak[0], w.bedPeak[1], w.bedPeak[2], w.bedPeak[3],
            w.bedPeak[4], w.bedPeak[5], w.bedPeak[6], w.bedPeak[7],
            w.bedPeak[8], w.bedPeak[9], w.bedPeak[10], w.bedPeak[11],
            w.dynPeak, static_cast<unsigned long long>(w.dynClipQuanta),
            w.maxBusSumPeak, ToDb(w.minBusGain));
    float dynRms = w.dynSamples > 0
        ? static_cast<float>(std::sqrt(w.dynSqSum / static_cast<double>(w.dynSamples)))
        : 0.0f;
    LogLine("  BedRMS(dB):  LR=%.1f FC=%.1f LFE=%.1f Sur=%.1f Top=%.1f Dyn=%.1f | HeightAudible=%llu/%llu quanta",
            ToDb(lrRms), ToDb(rms[2]), ToDb(rms[3]), ToDb(surRms), ToDb(topRms), ToDb(dynRms),
            static_cast<unsigned long long>(w.heightAudibleQuanta),
            static_cast<unsigned long long>(w.quanta));

    UINT64 totalBedClips = 0;
    for (int c = 0; c < kBedChanCount; ++c) totalBedClips += w.bedClipQuanta[c];
    if (totalBedClips > 0) {
        LogLine("  BedClips:    FL=%llu FR=%llu FC=%llu LFE=%llu SL=%llu SR=%llu BL=%llu BR=%llu TFL=%llu TFR=%llu TBL=%llu TBR=%llu",
                (unsigned long long)w.bedClipQuanta[0], (unsigned long long)w.bedClipQuanta[1],
                (unsigned long long)w.bedClipQuanta[2], (unsigned long long)w.bedClipQuanta[3],
                (unsigned long long)w.bedClipQuanta[4], (unsigned long long)w.bedClipQuanta[5],
                (unsigned long long)w.bedClipQuanta[6], (unsigned long long)w.bedClipQuanta[7],
                (unsigned long long)w.bedClipQuanta[8], (unsigned long long)w.bedClipQuanta[9],
                (unsigned long long)w.bedClipQuanta[10], (unsigned long long)w.bedClipQuanta[11]);
    }
}

TelemetryWindow TakeTelemetrySnapshotLocked()
{
    TelemetryWindow snap = g_win;
    UINT32 keepLogged = g_win.detailedPosLogged;
    ULONGLONG keepLastQ = g_win.lastQuantumUs;
    g_win = {};
    g_win.detailedPosLogged = keepLogged;
    g_win.lastQuantumUs = keepLastQ;
    g_win.lastFlushMs = GetTickCount64();
    return snap;
}

// ---------------------------------------------------------------------------
// ISpatialAudioObject hooks
// ---------------------------------------------------------------------------
using Fn_Obj_GetBuffer          = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObject*, BYTE**, UINT32*);
using Fn_Obj_SetEndOfStream     = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObject*, UINT32);
using Fn_Obj_SetPosition        = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObject*, float, float, float);
using Fn_Obj_SetVolume          = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObject*, float);

HRESULT STDMETHODCALLTYPE Hook_Obj_GetBuffer(ISpatialAudioObject* self, BYTE** buf, UINT32* bytes)
{
    auto orig = reinterpret_cast<Fn_Obj_GetBuffer>(GetOrigVtableFn(self, 3));
    HRESULT hr = orig(self, buf, bytes);
    if (SUCCEEDED(hr) && buf && *buf && bytes && *bytes >= sizeof(float)) {
        EnterCriticalSection(&g_statLock);
        TrackedObj* t = FindOrAllocObj(self, AudioObjectType_None, false);
        if (t) {
            t->buf = reinterpret_cast<float*>(*buf);
            t->bufBytes = *bytes;
            t->activeThisQuantum = true;
        }
        LeaveCriticalSection(&g_statLock);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Obj_SetEndOfStream(ISpatialAudioObject* self, UINT32 frameCount)
{
    auto orig = reinterpret_cast<Fn_Obj_SetEndOfStream>(GetOrigVtableFn(self, 4));
    HRESULT hr = orig(self, frameCount);
    EnterCriticalSection(&g_statLock);
    g_win.endOfStreamCalls++;
    TrackedObj* t = FindOrAllocObj(self, AudioObjectType_None, false);
    if (t) t->endingThisQuantum = true;
    LeaveCriticalSection(&g_statLock);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Obj_SetPosition(ISpatialAudioObject* self, float x, float y, float z)
{
    auto orig = reinterpret_cast<Fn_Obj_SetPosition>(GetOrigVtableFn(self, 7));
    float outX = x, outY = y, outZ = z;

    EnterCriticalSection(&g_statLock);
    g_win.setPosCalls++;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        g_win.setPosZeroOrNan++;
    } else {
        float r = std::sqrt(x * x + y * y + z * z);
        if (r < 1e-4f) {
            g_win.setPosZeroOrNan++;
            if (TrackedObj* t = FindOrAllocObj(self, AudioObjectType_Dynamic, false)) {
                t->hasSmoothPos = false;
                t->elevGain = 1.0f;
            }
        } else {
            float el = y / r;
            if (el < g_win.minEl) g_win.minEl = el;
            if (el > g_win.maxEl) g_win.maxEl = el;
            if (r < g_win.minR) g_win.minR = r;
            if (r > g_win.maxR) g_win.maxR = r;
            if (el > 0.25f) g_win.setPosElevatedHigh++;
            if (el > 0.10f) g_win.setPosElevatedPos++;
            else if (el < -0.10f) g_win.setPosElevatedNeg++;
            else g_win.setPosFlat++;
            if (z < -0.05f) g_win.setPosFront++;
            else if (z > 0.05f) g_win.setPosBack++;
            if (x < -0.05f) g_win.setPosLeft++;
            else if (x > 0.05f) g_win.setPosRight++;

            float jumpDeg = 0.0f;
            TrackedObj* t = FindOrAllocObj(self, AudioObjectType_Dynamic, false);
            if (t) {
                if (t->hasPos) {
                    float pr = std::sqrt(t->x * t->x + t->y * t->y + t->z * t->z);
                    if (pr > 1e-4f) {
                        float dot = (x * t->x + y * t->y + z * t->z) / (r * pr);
                        dot = std::clamp(dot, -1.0f, 1.0f);
                        jumpDeg = std::acos(dot) * 57.2957795f;
                        if (jumpDeg > g_win.maxJumpDeg) g_win.maxJumpDeg = jumpDeg;
                    }
                }
                t->prevX = t->x; t->prevY = t->y; t->prevZ = t->z;
                t->x = x; t->y = y; t->z = z;
                t->hasPrevPos = t->hasPos;
                t->hasPos = true;

                // 0. Dolby Atmos Home Theater coordinate sanity (verified Dolby MAT room bounds):
                // GoWR passes raw game-world meters (up to 187m!) and extreme negative elevations
                // (el = -0.98 straight under the floor) directly to ISpatialAudioObject::SetPosition.
                // Home Theater Atmos has no floor speakers, so below-floor south-pole coordinates
                // collapse horiz -> 0 and cause 179-deg azimuth snaps into rear speakers.
                // Clamp el >= -0.25 on Home Theater and cap r <= 20m while preserving exact direction.
                if (r > 20.0f) {
                    float sc = 20.0f / r;
                    outX *= sc; outY *= sc; outZ *= sc;
                    r = 20.0f;
                }
                if (!g_activeHeadphones && el < -0.25f) {
                    float horiz0 = std::hypot(outX, outZ);
                    if (horiz0 > 1e-4f) {
                        constexpr float kMinEl = -0.25f;
                        float sc = r * std::sqrt(1.0f - kMinEl * kMinEl) / horiz0;
                        outX *= sc;
                        outZ *= sc;
                        outY = r * kMinEl;
                        el = kMinEl;
                    }
                }

                // 1. 3rd-person camera perceptual elevation lift (GearsSpatial-aligned):
                // GoWR's behind-the-shoulder camera pitches down 8-15 deg, placing distant ground-level
                // combat (e.g. Flame Wave bursts 3-6) at el = 0.12..0.22. Only lift true overhead cues
                // above el > 0.22 (~13 deg) with a smooth S-curve and subtle <= +10% presence boost
                // above el > 0.35 (~20 deg) so ground combat stays cleanly anchored at ear level.
                float horiz = std::hypot(outX, outZ);
                if (g_elevationLift) {
                    if (el > 0.22f && horiz > 1e-4f) {
                        float u = std::clamp((el - 0.22f) / 0.60f, 0.0f, 1.0f);
                        float s = u * u * (3.0f - 2.0f * u);
                        float up = el + (0.95f - el) * (0.45f * s);
                        float sc = r * std::sqrt(std::max(0.0f, 1.0f - up * up)) / horiz;
                        outX *= sc;
                        outZ *= sc;
                        outY = r * up;
                        el = up;
                    }
                    float lift = std::clamp((el - 0.35f) / 0.45f, 0.0f, 1.0f);
                    lift = lift * lift * (3.0f - 2.0f * lift);
                    t->elevGain = 1.0f + 0.10f * lift;
                } else {
                    t->elevGain = 1.0f;
                }

                // 1b. Home Theater close-range front focus (monotonically tapered out to r = 3.8m):
                // Smoothly narrows ultra-close front-hemisphere dynamic objects (e.g. dodge-back Blades
                // and Flame Wave bursts 1-2) toward FL/FR without any sudden widening step at 2.2m,
                // while leaving side/rear sounds and distant world objects untouched.
                if (g_closeFrontFocus && r < 3.8f) {
                    float h2 = std::hypot(outX, outZ);
                    if (h2 > 1e-4f && outZ < 0.0f) {
                        float az = std::atan2(outX, -outZ);
                        float absAz = std::fabs(az);
                        constexpr float kPiHalf = 1.57079632679f;
                        constexpr float kKneeAz = 1.30899693900f; // 75 deg
                        if (absAz < kPiHalf) {
                            float du = std::clamp((3.8f - r) / 2.8f, 0.0f, 1.0f);
                            float distW = du * du * (3.0f - 2.0f * du);
                            float frontW = 1.0f;
                            if (absAz > kKneeAz) {
                                float au = std::clamp((kPiHalf - absAz) / (kPiHalf - kKneeAz), 0.0f, 1.0f);
                                frontW = au * au * (3.0f - 2.0f * au);
                            }
                            float newAz = az * (1.0f - 0.42f * distW * frontW);
                            outX = h2 * std::sin(newAz);
                            outZ = -h2 * std::cos(newAz);
                        }
                    }
                }

                // 2. Spherical angular smoothing (auto-resets on slot recycling > 45 deg, radial > 1.5m, or vol == 0)
                if (g_smoothTurns) {
                    float sh = std::hypot(outX, outZ);
                    float sr = std::hypot(sh, outY);
                    if (g_minObjRadius > 0.0f && sr < g_minObjRadius) sr = g_minObjRadius;
                    float saz = sh > 1e-4f ? std::atan2(outX, -outZ) : t->smoothAz;
                    float sel = std::atan2(outY, sh);
                    bool radialJump = t->hasSmoothPos && std::fabs(sr - t->smoothR) > 1.5f;
                    if (!t->hasSmoothPos || t->vol <= 0.0f || jumpDeg > 45.0f || radialJump) {
                        t->smoothAz = saz;
                        t->smoothEl = sel;
                        t->smoothR = sr;
                        t->hasSmoothPos = true;
                        t->hasSpreadInit = false;
                    } else {
                        float dt = (g_win.lastFrames > 0 ? static_cast<float>(g_win.lastFrames) : 480.0f) / 48000.0f;
                        float alpha = 1.0f - std::exp(-dt / g_smoothTauSec);
                        float delta = std::remainder(saz - t->smoothAz, 6.283185307f);
                        float limit = 24.0f * dt;
                        t->smoothAz += std::clamp(delta * alpha, -limit, limit);
                        t->smoothEl += (sel - t->smoothEl) * alpha;
                        t->smoothR += (sr - t->smoothR) * alpha;
                    }
                    float plane = t->smoothR * std::cos(t->smoothEl);
                    outX = plane * std::sin(t->smoothAz);
                    outY = t->smoothR * std::sin(t->smoothEl);
                    outZ = -plane * std::cos(t->smoothAz);
                } else if (g_minObjRadius > 0.0f && r < g_minObjRadius) {
                    float sc = g_minObjRadius / r;
                    outX *= sc; outY *= sc; outZ *= sc;
                }
                t->outX = outX; t->outY = outY; t->outZ = outZ;
            }
            if (g_win.detailedPosLogged < 25) {
                g_win.detailedPosLogged++;
                LogLine("[ISpatialAudioObject::SetPosition] obj=%p raw=(%.2f,%.2f,%.2f) out=(%.2f,%.2f,%.2f) r=%.2f el=%.3f",
                        self, x, y, z, outX, outY, outZ, r, el);
            }
        }
    }
    LeaveCriticalSection(&g_statLock);
    return orig(self, outX, outY, outZ);
}

HRESULT STDMETHODCALLTYPE Hook_Obj_SetVolume(ISpatialAudioObject* self, float vol)
{
    auto orig = reinterpret_cast<Fn_Obj_SetVolume>(GetOrigVtableFn(self, 8));
    HRESULT hr = orig(self, vol);
    EnterCriticalSection(&g_statLock);
    g_win.setVolCalls++;
    if (vol <= 0.0f) g_win.setVolZero++;
    if (vol < g_win.minVol) g_win.minVol = vol;
    if (vol > g_win.maxVol) g_win.maxVol = vol;
    TrackedObj* t = FindOrAllocObj(self, AudioObjectType_Dynamic, false);
    if (t) {
        t->vol = vol;
        if (vol <= 0.0f) t->hasSmoothPos = false;
    }
    LeaveCriticalSection(&g_statLock);
    return hr;
}

void HookSpatialAudioObject(ISpatialAudioObject* obj)
{
    if (!obj) return;
    HookVtableSlot(obj, 3, reinterpret_cast<void*>(Hook_Obj_GetBuffer));
    HookVtableSlot(obj, 4, reinterpret_cast<void*>(Hook_Obj_SetEndOfStream));
    HookVtableSlot(obj, 7, reinterpret_cast<void*>(Hook_Obj_SetPosition));
    HookVtableSlot(obj, 8, reinterpret_cast<void*>(Hook_Obj_SetVolume));
}

// ---------------------------------------------------------------------------
// ISpatialAudioObjectRenderStream hooks
// ---------------------------------------------------------------------------
using Fn_Stream_Start    = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*);
using Fn_Stream_Stop     = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*);
using Fn_Stream_Reset    = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*);
using Fn_Stream_Begin    = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*, UINT32*, UINT32*);
using Fn_Stream_End      = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*);
using Fn_Stream_ActObj   = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*, AudioObjectType, ISpatialAudioObject**);

HRESULT STDMETHODCALLTYPE Hook_Stream_Start(ISpatialAudioObjectRenderStream* self)
{
    auto orig = reinterpret_cast<Fn_Stream_Start>(GetOrigVtableFn(self, 5));
    HRESULT hr = orig(self);
    LogLine("[ISpatialAudioObjectRenderStream::Start] stream=%p hr=0x%08lX", self, static_cast<unsigned long>(hr));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Stream_Stop(ISpatialAudioObjectRenderStream* self)
{
    g_spatialStreamActive.store(false, std::memory_order_release);
    EnterCriticalSection(&g_statLock);
    TelemetryWindow snap = TakeTelemetrySnapshotLocked();
    LeaveCriticalSection(&g_statLock);
    LogTelemetrySnapshot(snap, "Stop");
    auto orig = reinterpret_cast<Fn_Stream_Stop>(GetOrigVtableFn(self, 6));
    HRESULT hr = orig(self);
    LogLine("[ISpatialAudioObjectRenderStream::Stop] stream=%p hr=0x%08lX", self, static_cast<unsigned long>(hr));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Stream_Reset(ISpatialAudioObjectRenderStream* self)
{
    g_spatialStreamActive.store(false, std::memory_order_release);
    EnterCriticalSection(&g_statLock);
    TelemetryWindow snap = TakeTelemetrySnapshotLocked();
    memset(g_objs, 0, sizeof(g_objs));
    LeaveCriticalSection(&g_statLock);
    LogTelemetrySnapshot(snap, "Reset");
    auto orig = reinterpret_cast<Fn_Stream_Reset>(GetOrigVtableFn(self, 7));
    HRESULT hr = orig(self);
    LogLine("[ISpatialAudioObjectRenderStream::Reset] stream=%p hr=0x%08lX", self, static_cast<unsigned long>(hr));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Stream_Begin(ISpatialAudioObjectRenderStream* self, UINT32* availDyn, UINT32* frames)
{
    auto orig = reinterpret_cast<Fn_Stream_Begin>(GetOrigVtableFn(self, 8));
    HRESULT hr = orig(self, availDyn, frames);
    if (SUCCEEDED(hr)) {
        EnterCriticalSection(&g_statLock);
        ULONGLONG nowUs = NowUs();
        if (g_win.lastQuantumUs > 0 && nowUs > g_win.lastQuantumUs) {
            double dtMs = static_cast<double>(nowUs - g_win.lastQuantumUs) / 1000.0;
            if (dtMs < g_win.minDtMs) g_win.minDtMs = dtMs;
            if (dtMs > g_win.maxDtMs) g_win.maxDtMs = dtMs;
            if (dtMs > 15.0) g_win.lateQuanta++;
        }
        g_win.lastQuantumUs = nowUs;
        for (int i = 0; i < kMaxTrackedObjs; ++i) {
            g_objs[i].activeThisQuantum = false;
            g_objs[i].buf = nullptr;
            g_objs[i].bufBytes = 0;
        }
        if (availDyn) {
            if (*availDyn < g_win.minAvailDyn) g_win.minAvailDyn = *availDyn;
            if (*availDyn > g_win.maxAvailDyn) g_win.maxAvailDyn = *availDyn;
        }
        if (frames) g_win.lastFrames = *frames;
        LeaveCriticalSection(&g_statLock);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Stream_ActObj(ISpatialAudioObjectRenderStream* self, AudioObjectType type, ISpatialAudioObject** outObj)
{
    auto orig = reinterpret_cast<Fn_Stream_ActObj>(GetOrigVtableFn(self, 10));
    HRESULT hr = orig(self, type, outObj);
    if (SUCCEEDED(hr) && outObj && *outObj) {
        HookSpatialAudioObject(*outObj);
        EnterCriticalSection(&g_statLock);
        TrackedObj* t = FindOrAllocObj(*outObj, type, true);
        if (t) t->type = type;
        if (type == AudioObjectType_Dynamic) {
            g_win.dynActivated++;
            if (g_win.dynActivated <= 10) {
                LogLine("[ActivateSpatialAudioObject] Dynamic obj=%p (count=%llu)", *outObj, (unsigned long long)g_win.dynActivated);
            }
        } else {
            g_win.staticActivated++;
            if (g_win.staticActivated <= 24) {
                char maskStr[128];
                FormatSpatialMask(type, maskStr, sizeof(maskStr));
                LogLine("[ActivateSpatialAudioObject] Static %s (0x%X) obj=%p", maskStr, static_cast<unsigned>(type), *outObj);
            }
        }
        LeaveCriticalSection(&g_statLock);
    } else {
        char maskStr[128];
        FormatSpatialMask(type, maskStr, sizeof(maskStr));
        LogLine("[ActivateSpatialAudioObject] FAILED type=%s (0x%X) hr=0x%08lX",
                maskStr, static_cast<unsigned>(type), static_cast<unsigned long>(hr));
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Stream_End(ISpatialAudioObjectRenderStream* self)
{
    EnterCriticalSection(&g_statLock);
    g_win.quanta++;
    UINT32 activeDyn = 0;
    UINT32 audibleDyn = 0;
    bool dynClippedThisQuantum = false;
    bool heightAudible = false;

    float* bedBufs[kBedChanCount]{};
    UINT32 bedCounts[kBedChanCount]{};
    float* dynBufs[64]{};
    UINT32 dynCounts[64]{};
    TrackedObj* dynObjs[64]{};
    int dynBufCount = 0;

    // Smooth gain targets across the quantum so live F10 slider drags never click or zipper.
    float startBedG    = g_curBedGain,    targetBedG    = g_bedGainLin;
    float startFcG     = g_curFcGain,     targetFcG     = g_fcGainLin;
    float startDynG    = g_curDynGain,    targetDynG    = g_dynGainLin;
    float startHeightG = g_curHeightGain, targetHeightG = g_heightGainLin;

    // Pass 1: apply smoothed gain trims to dynamic objects & static bed channels
    // (no independent per-channel tanh clipping; linked peak limiting runs cleanly in Pass 2b)
    for (int i = 0; i < kMaxTrackedObjs; ++i) {
        TrackedObj& t = g_objs[i];
        if (!t.ptr || !t.activeThisQuantum || !t.buf || t.bufBytes < sizeof(float)) continue;
        UINT32 count = t.bufBytes / sizeof(float);
        if (g_win.lastFrames > 0 && count > g_win.lastFrames) count = g_win.lastFrames;
        float invN = count > 0 ? (1.0f / static_cast<float>(count)) : 0.0f;

        if(diag::enabled) t.pre.read("PRE",t.buf,count,i,t.type==AudioObjectType_Dynamic?12:BedChannelIndex(t.type),t.x,t.y,t.z,t.endingThisQuantum);
        if (t.type == AudioObjectType_Dynamic) {
            float targetElev = g_elevationLift ? t.elevGain : 1.0f;
            float startElev = t.curElevGain;
            float peak = 0.0f;
            for (UINT32 f = 0; f < count; ++f) {
                float frac = static_cast<float>(f + 1) * invN;
                float e = startElev + (targetElev - startElev) * frac;
                float dg = startDynG + (targetDynG - startDynG) * frac;
                float v = t.buf[f] * (dg * e);
                t.buf[f] = v;
                float a = std::fabs(v);
                if (a > peak) peak = a;
            }
            t.curElevGain = targetElev;
            activeDyn++;
            if (peak > 1e-5f) {
                audibleDyn++;
                if (dynBufCount < 64) {
                    dynBufs[dynBufCount] = t.buf;
                    dynCounts[dynBufCount] = count;
                    dynObjs[dynBufCount] = &t;
                    dynBufCount++;
                }
            }
        } else {
            int idx = BedChannelIndex(t.type);
            if (idx >= 0 && idx < kBedChanCount) {
                bedBufs[idx] = t.buf;
                bedCounts[idx] = count;
                if (idx != 3) { // non-LFE
                    float g0 = startBedG, g1 = targetBedG;
                    if (idx == 2) { g0 *= startFcG; g1 *= targetFcG; }
                    else if (idx >= 8) { g0 *= startHeightG; g1 *= targetHeightG; }
                    for (UINT32 f = 0; f < count; ++f) {
                        float g = g0 + (g1 - g0) * (static_cast<float>(f + 1) * invN);
                        t.buf[f] *= g;
                    }
                }
            }
        }
        if (t.endingThisQuantum) t.ptr = nullptr;
    }
    g_curBedGain    = targetBedG;
    g_curFcGain     = targetFcG;
    g_curDynGain    = targetDynG;
    g_curHeightGain = targetHeightG;

    // Pass 1a: Correlated Spatial-Bed Front-to-Center steering + close front Dynamic Object anchoring.
    // Pulls correlated front-stage content (including companion dialogue when Center Pan Dialogue is OFF)
    // OUT of wide L/R satellites and INTO the discrete Center speaker without touching 2D WASAPI music
    // or hard-panned L/R effects.
    if (g_frontToCenter > 0.0f && g_centerToLR <= 0.0f && bedBufs[0] && bedBufs[1] && bedBufs[2]) {
        UINT32 n = std::min({ bedCounts[0], bedCounts[1], bedCounts[2] });
        if (n > 0) {
            float eMid = 0.0f, eSide = 0.0f;
            for (UINT32 f = 0; f < n; ++f) {
                float m = 0.5f * (bedBufs[0][f] + bedBufs[1][f]);
                float s = 0.5f * (bedBufs[0][f] - bedBufs[1][f]);
                eMid += m * m;
                eSide += s * s;
            }
            float rawCorr = std::clamp((eMid - eSide) / (eMid + eSide + 1e-9f), 0.0f, 1.0f);
            float startCorr = g_frontCorr;
            float targetCorr = startCorr + (rawCorr > startCorr ? 0.25f : 0.10f) * (rawCorr - startCorr);
            g_frontCorr = targetCorr;
            float invN = 1.0f / static_cast<float>(n);
            for (UINT32 f = 0; f < n; ++f) {
                float corr = startCorr + (targetCorr - startCorr) * (static_cast<float>(f + 1) * invN);
                float steer = std::min(0.85f, g_frontToCenter * corr);
                if (steer <= 1e-4f) continue;
                float l = bedBufs[0][f];
                float r = bedBufs[1][f];
                float extracted = 0.5f * (l + r) * steer;
                bedBufs[0][f] = l - extracted;
                bedBufs[1][f] = r - extracted;
                bedBufs[2][f] += extracted * 1.25f;
            }
        }
        // Gently anchor close, ear-level front-of-camera dynamic objects (e.g. companions speaking in front) into FC
        for (int d = 0; d < dynBufCount; ++d) {
            TrackedObj* obj = dynObjs[d];
            if (!obj || !obj->hasPos || obj->outZ >= 0.0f) continue;
            float horiz = std::hypot(obj->outX, obj->outZ);
            float r = std::hypot(horiz, obj->outY);
            if (horiz < 1e-4f || r >= 12.0f) continue;
            float el = std::fabs(obj->outY) / r;
            if (el >= 0.35f) continue; // keep overhead/floor Atmos effects 100% discrete
            float frontCos = -obj->outZ / horiz;
            float frontWeight = std::clamp((frontCos - 0.75f) / 0.25f, 0.0f, 1.0f);
            if (frontWeight <= 0.0f) continue;
            float distWeight = std::clamp((12.0f - r) / 8.0f, 0.0f, 1.0f);
            float steerDyn = g_frontToCenter * frontWeight * distWeight * 0.45f;
            float dynKeep = 1.0f - steerDyn * 0.65f;
            UINT32 n = std::min(dynCounts[d], bedCounts[2]);
            float* db = dynBufs[d];
            for (UINT32 f = 0; f < n; ++f) {
                float s = db[f];
                db[f] = s * dynKeep;
                bedBufs[2][f] += s * steerDyn;
            }
        }
    }

    // Pass 1a-2: Upward companion dialogue leveler on Static FC (lifts quiet companion lines in FC
    // including steered front-stage companion voices when Center Pan Dialogue is OFF).
    if (g_fcLevelerDb > 0.05f && bedBufs[2] && bedCounts[2] > 0) {
        auto smoothstep = [](float lo, float hi, float x) {
            float t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        };
        float env = g_fcEnv;
        float lg = g_fcLevelerGain;
        constexpr float kEnvAtk = 0.0020f; // ~10 ms @ 48 kHz
        constexpr float kEnvRel = 0.00015f; // ~140 ms @ 48 kHz
        constexpr float kGainAtk = 0.0010f; // ~20 ms
        constexpr float kGainRel = 0.000083f; // ~250 ms
        UINT32 count = bedCounts[2];
        for (UINT32 f = 0; f < count; ++f) {
            float base = bedBufs[2][f];
            float a = std::fabs(base);
            env += (a > env ? kEnvAtk : kEnvRel) * (a - env);
            float gate = smoothstep(0.0035f, 0.010f, env);
            float loudTaper = 1.0f - smoothstep(0.035f, 0.14f, env);
            float targetLg = 1.0f + (g_fcLevelerMaxLin - 1.0f) * gate * loudTaper;
            lg += (targetLg < lg ? kGainAtk : kGainRel) * (targetLg - lg);
            bedBufs[2][f] = base * lg;
        }
        g_fcEnv = env;
        g_fcLevelerGain = lg;
    }

    // Pass 1b: CenterToLR phantom-center fill for Static FC AND front-center Dynamic Objects
    // (reinforces front-of-camera dialogue, Kratos combat lines, and hit sounds into FL/FR
    // so they remain loud & centered even when discrete Dolby MAT FC is attenuated or missing)
    if (g_centerToLR > 0.0f && bedBufs[0] && bedBufs[1]) {
        if (bedBufs[2] && bedCounts[2] > 0) {
            UINT32 n = std::min({ bedCounts[2], bedCounts[0], bedCounts[1] });
            for (UINT32 f = 0; f < n; ++f) {
                float c = bedBufs[2][f] * g_centerToLR;
                bedBufs[0][f] += c;
                bedBufs[1][f] += c;
            }
        }
        for (int d = 0; d < dynBufCount; ++d) {
            TrackedObj* obj = dynObjs[d];
            if (!obj || !obj->hasPos || obj->outZ >= 0.0f) continue;
            float horiz = std::hypot(obj->outX, obj->outZ);
            if (horiz < 1e-4f) continue;
            float frontCos = -obj->outZ / horiz; // 1.0 dead-center in front
            float fcWeight = std::clamp((frontCos - 0.5f) / 0.5f, 0.0f, 1.0f);
            if (fcWeight <= 0.0f) continue;
            float nx = obj->outX / horiz; // -1 left, +1 right
            float panL = std::clamp(0.5f - 0.5f * nx, 0.15f, 0.85f) * 2.0f;
            float panR = std::clamp(0.5f + 0.5f * nx, 0.15f, 0.85f) * 2.0f;
            float sendL = g_centerToLR * fcWeight * 0.70f * panL;
            float sendR = g_centerToLR * fcWeight * 0.70f * panR;
            UINT32 n = std::min({ dynCounts[d], bedCounts[0], bedCounts[1] });
            float* db = dynBufs[d];
            for (UINT32 f = 0; f < n; ++f) {
                float s = db[f];
                bedBufs[0][f] += s * sendL;
                bedBufs[1][f] += s * sendR;
            }
        }
    }

    // Pass 1c: PCM-matched surround bed balance (SL/SR vs BL/BR).
    // In 7.1 PCM, GoWR puts primary wrap-around ambience in SL/SR (+8 dB louder than BL/BR).
    // In Dolby Atmos 7.1.4, Wwise's spatial sink inverts this (BL/BR is +9 dB louder than SL/SR).
    // Power-preservingly shift part of BL/BR forward into SL/SR (0.65^2 + 0.75^2 = 0.985) so the
    // spatial bed wraps smoothly through Sides first and Rears second, matching 7.1 PCM.
    if (g_pcmSurroundBalance && bedBufs[4] && bedBufs[5] && bedBufs[6] && bedBufs[7]) {
        UINT32 n = std::min({ bedCounts[4], bedCounts[5], bedCounts[6], bedCounts[7] });
        for (UINT32 f = 0; f < n; ++f) {
            float bl = bedBufs[6][f];
            float br = bedBufs[7][f];
            bedBufs[4][f] += bl * 0.65f;
            bedBufs[5][f] += br * 0.65f;
            bedBufs[6][f] = bl * 0.75f;
            bedBufs[7][f] = br * 0.75f;
        }
    }

    // Pass 2: PCM-matched 4th-order Linkwitz-Riley (24 dB/oct) 75 Hz LPF bass extraction with impact gate.
    // Runs BEFORE ObjectSpreadBlend and compensates for bed/dynamic gains so subwoofer punch stays
    // independent of SpatialBedGainDb/DynamicObjectGainDb and rejects male voice fundamentals (100-140 Hz).
    if (g_lfeExtract > 0.0f && bedBufs[3] && bedCounts[3] > 0) {
        UINT32 n = bedCounts[3];
        // Butterworth 2nd-order LPF @ 75 Hz / 48 kHz (cascaded twice = LR4 24 dB/oct, -20 dB @ 120 Hz)
        constexpr double b0 = 2.392971e-5, b1 = 4.785942e-5, b2 = 2.392971e-5;
        constexpr double a1 = -1.98611621, a2 = 0.98621193;
        constexpr float kLfeAtk = 0.0040f;   // ~5 ms attack @ 48 kHz
        constexpr float kLfeRel = 0.00018f;  // ~115 ms release @ 48 kHz
        float invBed = 1.0f / std::max(0.25f, targetBedG);
        float invFc  = invBed / std::max(0.25f, targetFcG);
        float invDyn = 1.0f / std::max(0.25f, targetDynG);
        double z11 = g_lfeBq1z1, z12 = g_lfeBq1z2;
        double z21 = g_lfeBq2z1, z22 = g_lfeBq2z2;
        float lfeEnv = g_lfeEnv;
        for (UINT32 f = 0; f < n; ++f) {
            float s = 0.0f;
            if (bedBufs[0] && f < bedCounts[0]) s += bedBufs[0][f] * (0.45f * invBed);
            if (bedBufs[1] && f < bedCounts[1]) s += bedBufs[1][f] * (0.45f * invBed);
            if (bedBufs[2] && f < bedCounts[2]) s += bedBufs[2][f] * (0.05f * invFc);
            for (int d = 0; d < dynBufCount; ++d) {
                if (f < dynCounts[d]) s += dynBufs[d][f] * (0.38f * invDyn);
            }
            double x = static_cast<double>(s);
            double y1 = b0 * x + z11;
            z11 = b1 * x - a1 * y1 + z12;
            z12 = b2 * x - a2 * y1;
            double y2 = b0 * y1 + z21;
            z21 = b1 * y1 - a1 * y2 + z22;
            z22 = b2 * y1 - a2 * y2;
            float lp = static_cast<float>(y2);
            float a = std::fabs(lp);
            lfeEnv += (a > lfeEnv ? kLfeAtk : kLfeRel) * (a - lfeEnv);
            float gu = std::clamp((lfeEnv - 0.0035f) / 0.0085f, 0.0f, 1.0f);
            float gate = gu * gu * (3.0f - 2.0f * gu);
            bedBufs[3][f] += lp * g_lfeExtract * gate;
        }
        g_lfeBq1z1 = z11; g_lfeBq1z2 = z12;
        g_lfeBq2z1 = z21; g_lfeBq2z2 = z22;
        g_lfeEnv = lfeEnv;
    }

    // Pass 2a: Power-preserving ObjectSpreadBlend (reconstructs PS5 Tempest / 7.1 PCM speaker spread
    // on zero-spread Microsoft Spatial Sound dynamic objects). Scales each dynamic object by sqrt(1-b)
    // and smoothly pans sqrt(b) across the nearest 2-3 static 7.1.4 bed channels (total power = 1.0).
    if (g_objectSpreadBlend > 0.005f && dynBufCount > 0) {
        static constexpr float kSpkDir[kBedChanCount][3] = {
            { -0.5000f,  0.0000f, -0.8660f }, // 0: FL
            {  0.5000f,  0.0000f, -0.8660f }, // 1: FR
            {  0.0000f,  0.0000f, -1.0000f }, // 2: FC
            {  0.0000f,  0.0000f,  0.0000f }, // 3: LFE (excluded)
            { -1.0000f,  0.0000f,  0.0000f }, // 4: SL
            {  1.0000f,  0.0000f,  0.0000f }, // 5: SR
            { -0.7071f,  0.0000f,  0.7071f }, // 6: BL
            {  0.7071f,  0.0000f,  0.7071f }, // 7: BR
            { -0.5000f,  0.7071f, -0.5000f }, // 8: TFL
            {  0.5000f,  0.7071f, -0.5000f }, // 9: TFR
            { -0.5000f,  0.7071f,  0.5000f }, // 10: TBL
            {  0.5000f,  0.7071f,  0.5000f }, // 11: TBR
        };
        float blend = std::clamp(g_objectSpreadBlend, 0.0f, 0.60f);
        float dynKeep = std::sqrt(1.0f - blend);
        float bedSend = std::sqrt(blend);
        for (int d = 0; d < dynBufCount; ++d) {
            TrackedObj* obj = dynObjs[d];
            if (!obj || !obj->hasPos) continue;
            float ox = obj->outX, oy = obj->outY, oz = obj->outZ;
            float r = std::sqrt(ox * ox + oy * oy + oz * oz);
            if (r < 1e-4f) continue;
            float nx = ox / r, ny = oy / r, nz = oz / r;
            float topGate = std::clamp(ny * 2.2f, 0.0f, 1.0f);
            float w[kBedChanCount]{};
            float power = 0.0f;
            for (int c = 0; c < kBedChanCount; ++c) {
                if (c == 3 || !bedBufs[c] || bedCounts[c] == 0) continue;
                float dp = nx * kSpkDir[c][0] + ny * kSpkDir[c][1] + nz * kSpkDir[c][2];
                if (dp <= 0.0f) continue;
                if (c >= 8) dp *= topGate;
                float g = dp * dp;
                w[c] = g;
                power += g * g;
            }
            if (power <= 1e-10f) continue;
            float norm = bedSend / std::sqrt(power);
            UINT32 n = dynCounts[d];
            float invN = n > 0 ? (1.0f / static_cast<float>(n)) : 0.0f;
            float* db = dynBufs[d];
            for (int c = 0; c < kBedChanCount; ++c) {
                float target = w[c] * norm;
                float start = obj->hasSpreadInit ? obj->spreadGain[c] : target;
                obj->spreadGain[c] = target;
                if (start < 1e-5f && target < 1e-5f) continue;
                if (!bedBufs[c]) continue;
                UINT32 m = std::min(n, bedCounts[c]);
                float* bb = bedBufs[c];
                for (UINT32 f = 0; f < m; ++f) {
                    float g = start + (target - start) * (static_cast<float>(f + 1) * invN);
                    bb[f] += db[f] * g;
                }
            }
            obj->hasSpreadInit = true;
            for (UINT32 f = 0; f < n; ++f) db[f] *= dynKeep;
        }
    }

    // Pass 2b: Linked multi-channel headroom limiter (GearsSpatial-aligned).
    // Applies one single linked gain across all 12 bed channels + all active dynamic objects so
    // instantaneous stereo/3D imaging never shifts and zero harmonic distortion is introduced.
    if (g_softLimiter) {
        UINT32 maxFrames = g_win.lastFrames > 0 ? g_win.lastFrames : 480;
        if (maxFrames > 2048) maxFrames = 2048;
        float busGain = g_busGain;
        float sumPeakMax = 0.0f;
        float minGainThisQ = busGain;
        constexpr float kBusCeiling = 0.90f;
        constexpr float kChCeiling  = 0.96f;
        constexpr float kAtk = 0.045f;   // ~0.46 ms fast attack @ 48 kHz
        constexpr float kRel = 0.00024f; // ~86 ms smooth release @ 48 kHz
        for (UINT32 f = 0; f < maxFrames; ++f) {
            float chMax = 0.0f;
            for (int idx = 0; idx < kBedChanCount; ++idx) {
                if (bedBufs[idx] && f < bedCounts[idx]) {
                    float a = std::fabs(bedBufs[idx][f]);
                    if (a > chMax) chMax = a;
                }
            }
            float dynSum = 0.0f;
            for (int d = 0; d < dynBufCount; ++d) {
                if (f < dynCounts[d]) {
                    float s = dynBufs[d][f];
                    float a = std::fabs(s);
                    if (a > chMax) chMax = a;
                    dynSum += s * 0.5f;
                }
            }
            float sumL = 0.0f, sumR = 0.0f, sumC = 0.0f;
            if (bedBufs[0] && f < bedCounts[0]) sumL += bedBufs[0][f];
            if (bedBufs[1] && f < bedCounts[1]) sumR += bedBufs[1][f];
            if (bedBufs[2] && f < bedCounts[2]) sumC += bedBufs[2][f];
            if (bedBufs[4] && f < bedCounts[4]) sumL += bedBufs[4][f] * 0.7f;
            if (bedBufs[5] && f < bedCounts[5]) sumR += bedBufs[5][f] * 0.7f;
            if (bedBufs[6] && f < bedCounts[6]) sumL += bedBufs[6][f] * 0.7f;
            if (bedBufs[7] && f < bedCounts[7]) sumR += bedBufs[7][f] * 0.7f;
            if (bedBufs[8] && f < bedCounts[8]) sumL += bedBufs[8][f] * 0.5f;
            if (bedBufs[9] && f < bedCounts[9]) sumR += bedBufs[9][f] * 0.5f;
            if (bedBufs[10] && f < bedCounts[10]) sumL += bedBufs[10][f] * 0.5f;
            if (bedBufs[11] && f < bedCounts[11]) sumR += bedBufs[11][f] * 0.5f;
            float est = std::max({ std::fabs(sumL + dynSum), std::fabs(sumR + dynSum), std::fabs(sumC + dynSum * 0.5f) });
            if (est > sumPeakMax) sumPeakMax = est;
            float desiredBus = (est > kBusCeiling) ? (kBusCeiling / est) : 1.0f;
            float desiredCh  = (chMax > kChCeiling) ? (kChCeiling / chMax) : 1.0f;
            float desired = std::min(desiredBus, desiredCh);
            if (chMax * busGain > 0.99f) {
                busGain = 0.99f / chMax; // instant peak guard: guarantees < 1.0
            } else if (desired < busGain) {
                busGain += kAtk * (desired - busGain);
            } else {
                busGain += kRel * (desired - busGain);
            }
            if (busGain < minGainThisQ) minGainThisQ = busGain;
            if (busGain < 0.9999f) {
                for (int idx = 0; idx < kBedChanCount; ++idx) {
                    if (bedBufs[idx] && f < bedCounts[idx]) bedBufs[idx][f] *= busGain;
                }
                for (int d = 0; d < dynBufCount; ++d) {
                    if (f < dynCounts[d]) dynBufs[d][f] *= busGain;
                }
            }
        }
        g_busGain = busGain;
        if (sumPeakMax > g_win.maxBusSumPeak) g_win.maxBusSumPeak = sumPeakMax;
        if (minGainThisQ < g_win.minBusGain) g_win.minBusGain = minGainThisQ;
    }

    // Pass 3: measure final post-processed bed & dynamic peaks + RMS
    for (int idx = 0; idx < kBedChanCount; ++idx) {
        if (!bedBufs[idx] || bedCounts[idx] == 0) continue;
        float peak = 0.0f;
        double sq = 0.0;
        for (UINT32 f = 0; f < bedCounts[idx]; ++f) {
            float s = bedBufs[idx][f];
            float a = std::fabs(s);
            if (a > peak) peak = a;
            sq += static_cast<double>(s) * static_cast<double>(s);
        }
        if (peak > g_win.bedPeak[idx]) g_win.bedPeak[idx] = peak;
        g_win.bedSqSum[idx] += sq;
        g_win.bedSamples[idx] += bedCounts[idx];
        if (peak >= 1.0f) g_win.bedClipQuanta[idx]++;
        if (idx >= 8 && peak > 1e-3f) heightAudible = true;
    }
    for (int d = 0; d < dynBufCount; ++d) {
        if (!dynBufs[d] || dynCounts[d] == 0) continue;
        float peak = 0.0f;
        double sq = 0.0;
        for (UINT32 f = 0; f < dynCounts[d]; ++f) {
            float s = dynBufs[d][f];
            float a = std::fabs(s);
            if (a > peak) peak = a;
            sq += static_cast<double>(s) * static_cast<double>(s);
        }
        if (peak > g_win.dynPeak) g_win.dynPeak = peak;
        if (peak >= 1.0f) dynClippedThisQuantum = true;
        g_win.dynSqSum += sq;
        if (dynCounts[d] > 0 && d == 0) g_win.dynSamples += dynCounts[d];
    }
    if (dynBufCount == 0 && g_win.lastFrames > 0) g_win.dynSamples += g_win.lastFrames;
    if (heightAudible) g_win.heightAudibleQuanta++;
    g_win.sumActiveDyn += activeDyn;
    if (activeDyn > g_win.peakActiveDyn) g_win.peakActiveDyn = activeDyn;
    if (audibleDyn > g_win.peakAudibleDyn) g_win.peakAudibleDyn = audibleDyn;
    if (diag::enabled) for(int i=0;i<kMaxTrackedObjs;i++){
        auto& t=g_objs[i];
        if(!t.activeThisQuantum || !t.buf || (!t.ptr && !t.endingThisQuantum)) continue;
        UINT32 n=t.bufBytes/sizeof(float);
        if(g_win.lastFrames) n=std::min(n,g_win.lastFrames);
        t.post.read("POST",t.buf,n,i,t.type==AudioObjectType_Dynamic?12:BedChannelIndex(t.type),t.x,t.y,t.z,t.endingThisQuantum);
    }
    if (dynClippedThisQuantum) g_win.dynClipQuanta++;

    bool doFlush = false;
    TelemetryWindow snap{};
    ULONGLONG now = GetTickCount64();
    if (g_win.lastFlushMs == 0) g_win.lastFlushMs = now;
    if (now - g_win.lastFlushMs >= 2000ULL) {
        snap = TakeTelemetrySnapshotLocked();
        doFlush = true;
    }
    LeaveCriticalSection(&g_statLock);

    auto orig = reinterpret_cast<Fn_Stream_End>(GetOrigVtableFn(self, 9));
    HRESULT hr = orig(self);
    if (doFlush) LogTelemetrySnapshot(snap, "2s");
    return hr;
}

void HookSpatialStream(ISpatialAudioObjectRenderStream* stream)
{
    if (!stream) return;
    HookVtableSlot(stream, 5,  reinterpret_cast<void*>(Hook_Stream_Start));
    HookVtableSlot(stream, 6,  reinterpret_cast<void*>(Hook_Stream_Stop));
    HookVtableSlot(stream, 7,  reinterpret_cast<void*>(Hook_Stream_Reset));
    HookVtableSlot(stream, 8,  reinterpret_cast<void*>(Hook_Stream_Begin));
    HookVtableSlot(stream, 9,  reinterpret_cast<void*>(Hook_Stream_End));
    HookVtableSlot(stream, 10, reinterpret_cast<void*>(Hook_Stream_ActObj));
}

// ---------------------------------------------------------------------------
// ISpatialAudioClient hooks
// ---------------------------------------------------------------------------
using Fn_SAC_GetNativeMask = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioClient*, AudioObjectType*);
using Fn_SAC_GetMaxDyn     = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioClient*, UINT32*);
using Fn_SAC_GetMaxFrames  = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioClient*, const WAVEFORMATEX*, UINT32*);
using Fn_SAC_IsFmtSupp     = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioClient*, const WAVEFORMATEX*);
using Fn_SAC_Activate      = HRESULT (STDMETHODCALLTYPE*)(ISpatialAudioClient*, const PROPVARIANT*, REFIID, void**);

HRESULT STDMETHODCALLTYPE Hook_SAC_GetNativeMask(ISpatialAudioClient* self, AudioObjectType* mask)
{
    auto orig = reinterpret_cast<Fn_SAC_GetNativeMask>(GetOrigVtableFn(self, 4));
    HRESULT hr = orig(self, mask);
    char maskStr[256];
    FormatSpatialMask(mask ? *mask : AudioObjectType_None, maskStr, sizeof(maskStr));
    LogLine("[ISpatialAudioClient::GetNativeStaticObjectTypeMask] hr=0x%08lX mask=0x%08X (%s)",
            static_cast<unsigned long>(hr), mask ? static_cast<unsigned>(*mask) : 0u, maskStr);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_SAC_GetMaxDyn(ISpatialAudioClient* self, UINT32* value)
{
    auto orig = reinterpret_cast<Fn_SAC_GetMaxDyn>(GetOrigVtableFn(self, 5));
    HRESULT hr = orig(self, value);
    LogLine("[ISpatialAudioClient::GetMaxDynamicObjectCount] hr=0x%08lX maxDyn=%u",
            static_cast<unsigned long>(hr), value ? *value : 0u);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_SAC_GetMaxFrames(ISpatialAudioClient* self, const WAVEFORMATEX* fmt, UINT32* frames)
{
    auto orig = reinterpret_cast<Fn_SAC_GetMaxFrames>(GetOrigVtableFn(self, 7));
    HRESULT hr = orig(self, fmt, frames);
    char fmtStr[160];
    FormatWaveFormat(fmt, fmtStr, sizeof(fmtStr));
    LogLine("[ISpatialAudioClient::GetMaxFrameCount] hr=0x%08lX frames=%u fmt=%s",
            static_cast<unsigned long>(hr), frames ? *frames : 0u, fmtStr);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_SAC_IsFmtSupp(ISpatialAudioClient* self, const WAVEFORMATEX* fmt)
{
    auto orig = reinterpret_cast<Fn_SAC_IsFmtSupp>(GetOrigVtableFn(self, 8));
    HRESULT hr = orig(self, fmt);
    char fmtStr[160];
    FormatWaveFormat(fmt, fmtStr, sizeof(fmtStr));
    LogLine("[ISpatialAudioClient::IsAudioObjectFormatSupported] hr=0x%08lX fmt=%s",
            static_cast<unsigned long>(hr), fmtStr);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_SAC_Activate(ISpatialAudioClient* self, const PROPVARIANT* params, REFIID riid, void** stream)
{
    if (params && params->vt == VT_BLOB && params->blob.pBlobData &&
        params->blob.cbSize >= sizeof(SpatialAudioObjectRenderStreamActivationParams)) {
        const auto* p = reinterpret_cast<const SpatialAudioObjectRenderStreamActivationParams*>(params->blob.pBlobData);
        char maskStr[256], fmtStr[160];
        FormatSpatialMask(p->StaticObjectTypeMask, maskStr, sizeof(maskStr));
        FormatWaveFormat(p->ObjectFormat, fmtStr, sizeof(fmtStr));
        LogLine("[ISpatialAudioClient::ActivateSpatialAudioStream] REQUEST:");
        LogLine("  StaticMask = 0x%08X (%s)", static_cast<unsigned>(p->StaticObjectTypeMask), maskStr);
        LogLine("  MinDyn     = %u, MaxDyn = %u", p->MinDynamicObjectCount, p->MaxDynamicObjectCount);
        LogLine("  Category   = %d (%s), NotifyObj = %p, Event = %p",
                static_cast<int>(p->Category), AudioCategoryName(p->Category), p->NotifyObject, p->EventHandle);
        LogLine("  Format     = %s", fmtStr);
    } else {
        LogLine("[ISpatialAudioClient::ActivateSpatialAudioStream] REQUEST (vt=%u, cb=%lu)",
                params ? params->vt : 0u, params ? static_cast<unsigned long>(params->blob.cbSize) : 0ul);
    }

    auto orig = reinterpret_cast<Fn_SAC_Activate>(GetOrigVtableFn(self, 10));
    UINT32 winMaxDyn = 0;
    AudioObjectType winStaticMask = AudioObjectType_None;
    if (auto getMax = reinterpret_cast<Fn_SAC_GetMaxDyn>(GetOrigVtableFn(self, 5))) {
        getMax(self, &winMaxDyn);
    }
    if (auto getMask = reinterpret_cast<Fn_SAC_GetNativeMask>(GetOrigVtableFn(self, 4))) {
        getMask(self, &winStaticMask);
    }
    bool detectedHeadphones = (winMaxDyn >= 64) || ((static_cast<unsigned>(winStaticMask) & 0x3C000u) != 0);
    bool useHeadphones = (g_outputMode == OutputMode::Headphones) ||
                         (g_outputMode == OutputMode::Auto && detectedHeadphones);
    EnterCriticalSection(&g_statLock);
    ApplyProfile(useHeadphones);
    LeaveCriticalSection(&g_statLock);
    LogLine("  [OutputMode] Config=%s Detected=%s (maxDyn=%u staticMask=0x%08X) -> Active=%s",
            OutputModeName(g_outputMode), detectedHeadphones ? "Headphones" : "HomeTheater",
            winMaxDyn, static_cast<unsigned>(winStaticMask),
            useHeadphones ? "Headphones (Dolby Atmos for Headphones)" : "HomeTheater");
    LogLine("  [ActiveProfile] ElevationLift=%d CloseFrontFocus=%d PcmSurround=%d SpreadBlend=%.2f SmoothTurns=%d(%.0fms) SoftLimiter=%d Bed=%+.1fdB FC=%+.1fdB(Lvl=+%.1fdB) Dyn=%+.1fdB Height=%+.1fdB WasapiStereo=%+.1fdB LfeExtract=%.2f CenterToLR=%.2f FrontToCenter=%.2f MinRadius=%.2f",
            g_elevationLift ? 1 : 0, g_closeFrontFocus ? 1 : 0, g_pcmSurroundBalance ? 1 : 0, g_objectSpreadBlend,
            g_smoothTurns ? 1 : 0, g_smoothTauSec * 1000.0f, g_softLimiter ? 1 : 0,
            g_bedGainDb, g_fcGainDb, g_fcLevelerDb, g_dynGainDb, g_heightGainDb, g_wasapiGainDb, g_lfeExtract, g_centerToLR, g_frontToCenter, g_minObjRadius);
    if (params && params->vt == VT_BLOB && params->blob.pBlobData &&
        params->blob.cbSize >= sizeof(SpatialAudioObjectRenderStreamActivationParams)) {
        const auto* p = reinterpret_cast<const SpatialAudioObjectRenderStreamActivationParams*>(params->blob.pBlobData);
        if (winMaxDyn > 0 && p->MaxDynamicObjectCount == 0) {
            LogLine("  [DIAGNOSTIC] *** WWISE DROPPED ALL DYNAMIC OBJECTS! Windows offers %u dyn objects, but GoWR requested MaxDyn=0 (static bed only)! ***",
                    winMaxDyn);
        } else if (winMaxDyn == 0) {
            LogLine("  [DIAGNOSTIC] Windows Spatial Sound / Dolby Atmos is NOT active on this endpoint (maxDyn=0).");
        } else {
            LogLine("  [DIAGNOSTIC] Windows Spatial Sound ACTIVE (%s-class, winMaxDyn=%u, GoWR requested=%u).",
                    winMaxDyn >= 100 ? "Headphones/Sonic" : "HomeTheater/Atmos",
                    winMaxDyn, p->MaxDynamicObjectCount);
        }
    }
    HRESULT hr = orig(self, params, riid, stream);
    LogLine("[ISpatialAudioClient::ActivateSpatialAudioStream] RESULT hr=0x%08lX stream=%p",
            static_cast<unsigned long>(hr), (stream ? *stream : nullptr));
    if (SUCCEEDED(hr) && stream && *stream && IsEqualIID(riid, __uuidof(ISpatialAudioObjectRenderStream))) {
        EnterCriticalSection(&g_statLock);
        memset(g_objs, 0, sizeof(g_objs));
        LeaveCriticalSection(&g_statLock);
        g_spatialStreamActive.store(true, std::memory_order_release);
        HookSpatialStream(reinterpret_cast<ISpatialAudioObjectRenderStream*>(*stream));
    }
    return hr;
}

void HookSpatialAudioClient(ISpatialAudioClient* sac)
{
    if (!sac) return;
    HookVtableSlot(sac, 4,  reinterpret_cast<void*>(Hook_SAC_GetNativeMask));
    HookVtableSlot(sac, 5,  reinterpret_cast<void*>(Hook_SAC_GetMaxDyn));
    HookVtableSlot(sac, 7,  reinterpret_cast<void*>(Hook_SAC_GetMaxFrames));
    HookVtableSlot(sac, 8,  reinterpret_cast<void*>(Hook_SAC_IsFmtSupp));
    HookVtableSlot(sac, 10, reinterpret_cast<void*>(Hook_SAC_Activate));
}

// ---------------------------------------------------------------------------
// IAudioClient + IAudioRenderClient hooks (plain WASAPI fallback diagnostics)
// ---------------------------------------------------------------------------
constexpr int kMaxWasapiClients = 16;
struct WasapiTrack {
    SpeechMeter meter[2];
    unsigned rate;
    IAudioClient* client;
    IAudioRenderClient* render;
    UINT32 channels;
    bool isFloat;
    BYTE* curBuf;
    UINT32 curFrames;
    UINT64 buffers;
    UINT64 samples;
    float peak[8];
    double sqSum[8];
    ULONGLONG lastFlushMs;
};
WasapiTrack g_wasapi[kMaxWasapiClients]{};

WasapiTrack* FindWasapiByClient(IAudioClient* ac, bool create)
{
    int freeIdx = -1;
    for (int i = 0; i < kMaxWasapiClients; ++i) {
        if (g_wasapi[i].client == ac) return &g_wasapi[i];
        if (!g_wasapi[i].client && freeIdx < 0) freeIdx = i;
    }
    if (!create || freeIdx < 0) return nullptr;
    g_wasapi[freeIdx] = {};
    g_wasapi[freeIdx].client = ac;
    return &g_wasapi[freeIdx];
}

WasapiTrack* FindWasapiByRender(IAudioRenderClient* rc)
{
    for (int i = 0; i < kMaxWasapiClients; ++i) {
        if (g_wasapi[i].render == rc) return &g_wasapi[i];
    }
    return nullptr;
}

using Fn_RC_GetBuf = HRESULT (STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, BYTE**);
using Fn_RC_RelBuf = HRESULT (STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, DWORD);

HRESULT STDMETHODCALLTYPE Hook_RC_GetBuf(IAudioRenderClient* self, UINT32 numFrames, BYTE** data)
{
    auto orig = reinterpret_cast<Fn_RC_GetBuf>(GetOrigVtableFn(self, 3));
    HRESULT hr = orig(self, numFrames, data);
    if (SUCCEEDED(hr) && data && *data) {
        EnterCriticalSection(&g_wasapiLock);
        if (WasapiTrack* w = FindWasapiByRender(self)) {
            w->curBuf = *data;
            w->curFrames = numFrames;
        }
        LeaveCriticalSection(&g_wasapiLock);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_RC_RelBuf(IAudioRenderClient* self, UINT32 numFrames, DWORD flags)
{
    bool doLog = false;
    IAudioClient* logClient = nullptr;
    UINT32 logCh = 0;
    UINT64 logBufs = 0, logSamples = 0;
    float logPeak[8]{};
    double logSqSum[8]{};

    EnterCriticalSection(&g_wasapiLock);
    if (WasapiTrack* w = FindWasapiByRender(self)) {
        w->buffers++;
        if (w->curBuf && numFrames > 0 && w->isFloat && w->channels > 0 && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
            float* f = reinterpret_cast<float*>(w->curBuf);
            UINT32 ch = w->channels > 8 ? 8 : w->channels;
            if(diag::enabled && w->rate==48000 && numFrames<=w->curFrames)
                for(unsigned c=0;c<std::min<UINT32>(2,ch);c++)
                    w->meter[c].read("WASAPI",f+c,numFrames,int(w-g_wasapi),c,0,0,0,false,w->channels);
            bool spatialOn = g_spatialStreamActive.load(std::memory_order_acquire);
            float targetW = spatialOn ? g_wasapiGainLin : 1.0f;
            float startW  = g_curWasapiGain;
            bool applyTrim = spatialOn && (std::fabs(startW - 1.0f) > 1e-4f || std::fabs(targetW - 1.0f) > 1e-4f);
            float invN = 1.0f / static_cast<float>(numFrames);
            w->samples += numFrames;
            for (UINT32 i = 0; i < numFrames; ++i) {
                float* frame = f + static_cast<size_t>(i) * w->channels;
                float g = startW + (targetW - startW) * (static_cast<float>(i + 1) * invN);
                for (UINT32 c = 0; c < ch; ++c) {
                    float v = applyTrim ? (frame[c] * g) : frame[c];
                    if (applyTrim) {
                        if (g_softLimiter && std::fabs(v) > 0.96f)
                            v = std::copysign(0.96f + 0.04f * std::tanh((std::fabs(v) - 0.96f) * 25.0f), v);
                        frame[c] = v;
                    }
                    float a = std::fabs(v);
                    if (a > w->peak[c]) w->peak[c] = a;
                    w->sqSum[c] += static_cast<double>(v) * static_cast<double>(v);
                }
            }
            g_curWasapiGain = targetW;
        }
        w->curBuf = nullptr;
        ULONGLONG now = GetTickCount64();
        if (w->lastFlushMs == 0) w->lastFlushMs = now;
        if (now - w->lastFlushMs >= 2000ULL) {
            float maxAll = 0.0f;
            for (int c = 0; c < 8; ++c) if (w->peak[c] > maxAll) maxAll = w->peak[c];
            if (maxAll > 1e-5f || w->buffers > 0) {
                doLog = true;
                logClient = w->client;
                logCh = w->channels;
                logBufs = w->buffers;
                logSamples = w->samples;
                memcpy(logPeak, w->peak, sizeof(logPeak));
                memcpy(logSqSum, w->sqSum, sizeof(logSqSum));
            }
            w->buffers = 0;
            w->samples = 0;
            memset(w->peak, 0, sizeof(w->peak));
            memset(w->sqSum, 0, sizeof(w->sqSum));
            w->lastFlushMs = now;
        }
    }
    LeaveCriticalSection(&g_wasapiLock);
    auto orig = reinterpret_cast<Fn_RC_RelBuf>(GetOrigVtableFn(self, 4));
    HRESULT hr = orig(self, numFrames, flags);
    if (doLog) {
        LogLine("[WasapiStats:2s] client=%p ch=%u bufs=%llu Peaks: FL=%.3f FR=%.3f FC=%.3f LFE=%.3f BL=%.3f BR=%.3f SL=%.3f SR=%.3f",
                logClient, logCh, static_cast<unsigned long long>(logBufs),
                logPeak[0], logPeak[1], logPeak[2], logPeak[3],
                logPeak[4], logPeak[5], logPeak[6], logPeak[7]);
        float maxAll = 0.0f;
        for (int c = 0; c < 8; ++c) if (logPeak[c] > maxAll) maxAll = logPeak[c];
        if (logSamples > 0 && maxAll > 1e-5f) {
            float wrms[8]{};
            for (int c = 0; c < 8; ++c)
                wrms[c] = static_cast<float>(std::sqrt(logSqSum[c] / static_cast<double>(logSamples)));
            float wLR = 0.5f * (wrms[0] + wrms[1]);
            float wSur = 0.25f * (wrms[4] + wrms[5] + wrms[6] + wrms[7]);
            LogLine("  WasapiRMS(dB): LR=%.1f FC=%.1f LFE=%.1f Sur=%.1f (BL=%.1f BR=%.1f SL=%.1f SR=%.1f)",
                    ToDb(wLR), ToDb(wrms[2]), ToDb(wrms[3]), ToDb(wSur),
                    ToDb(wrms[4]), ToDb(wrms[5]), ToDb(wrms[6]), ToDb(wrms[7]));
        }
    }
    return hr;
}

void HookAudioRenderClient(IAudioRenderClient* rc)
{
    if (!rc) return;
    HookVtableSlot(rc, 3, reinterpret_cast<void*>(Hook_RC_GetBuf));
    HookVtableSlot(rc, 4, reinterpret_cast<void*>(Hook_RC_RelBuf));
}

using Fn_AC_Init    = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*, AUDCLNT_SHAREMODE, DWORD, REFERENCE_TIME, REFERENCE_TIME, const WAVEFORMATEX*, LPCGUID);
using Fn_AC_IsSupp  = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*, AUDCLNT_SHAREMODE, const WAVEFORMATEX*, WAVEFORMATEX**);
using Fn_AC_GetMix  = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*, WAVEFORMATEX**);
using Fn_AC_Start   = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*);
using Fn_AC_Stop    = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*);
using Fn_AC_GetSvc  = HRESULT (STDMETHODCALLTYPE*)(IAudioClient*, REFIID, void**);

HRESULT STDMETHODCALLTYPE Hook_AC_Init(IAudioClient* self, AUDCLNT_SHAREMODE mode, DWORD flags,
                                       REFERENCE_TIME bufDur, REFERENCE_TIME period,
                                       const WAVEFORMATEX* fmt, LPCGUID session)
{
    auto orig = reinterpret_cast<Fn_AC_Init>(GetOrigVtableFn(self, 3));
    HRESULT hr = orig(self, mode, flags, bufDur, period, fmt, session);
    char fmtStr[160];
    FormatWaveFormat(fmt, fmtStr, sizeof(fmtStr));
    LogLine("[IAudioClient::Initialize] client=%p mode=%s flags=0x%08lX buf=%lld period=%lld fmt=%s -> hr=0x%08lX",
            self, mode == AUDCLNT_SHAREMODE_SHARED ? "SHARED" : "EXCLUSIVE",
            static_cast<unsigned long>(flags), static_cast<long long>(bufDur),
            static_cast<long long>(period), fmtStr, static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr) && fmt) {
        bool isFloat = (fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT);
        if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE && fmt->cbSize >= 22) {
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(fmt);
            isFloat = IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) != 0;
        }
        EnterCriticalSection(&g_wasapiLock);
        if (WasapiTrack* w = FindWasapiByClient(self, true)) {
            w->channels = fmt->nChannels;
            w->rate = fmt->nSamplesPerSec;
            w->isFloat = isFloat && fmt->wBitsPerSample == 32;
        }
        LeaveCriticalSection(&g_wasapiLock);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_AC_IsSupp(IAudioClient* self, AUDCLNT_SHAREMODE mode,
                                         const WAVEFORMATEX* fmt, WAVEFORMATEX** closest)
{
    auto orig = reinterpret_cast<Fn_AC_IsSupp>(GetOrigVtableFn(self, 7));
    HRESULT hr = orig(self, mode, fmt, closest);
    char fmtStr[160], closeStr[160];
    FormatWaveFormat(fmt, fmtStr, sizeof(fmtStr));
    FormatWaveFormat((closest && *closest) ? *closest : nullptr, closeStr, sizeof(closeStr));
    LogLine("[IAudioClient::IsFormatSupported] mode=%s req=%s -> hr=0x%08lX closest=%s",
            mode == AUDCLNT_SHAREMODE_SHARED ? "SHARED" : "EXCLUSIVE",
            fmtStr, static_cast<unsigned long>(hr), closeStr);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_AC_GetMix(IAudioClient* self, WAVEFORMATEX** fmt)
{
    auto orig = reinterpret_cast<Fn_AC_GetMix>(GetOrigVtableFn(self, 8));
    HRESULT hr = orig(self, fmt);
    char fmtStr[160];
    FormatWaveFormat((SUCCEEDED(hr) && fmt) ? *fmt : nullptr, fmtStr, sizeof(fmtStr));
    LogLine("[IAudioClient::GetMixFormat] client=%p hr=0x%08lX mix=%s",
            self, static_cast<unsigned long>(hr), fmtStr);
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_AC_Start(IAudioClient* self)
{
    auto orig = reinterpret_cast<Fn_AC_Start>(GetOrigVtableFn(self, 10));
    HRESULT hr = orig(self);
    LogLine("[IAudioClient::Start] client=%p hr=0x%08lX", self, static_cast<unsigned long>(hr));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_AC_Stop(IAudioClient* self)
{
    auto orig = reinterpret_cast<Fn_AC_Stop>(GetOrigVtableFn(self, 11));
    HRESULT hr = orig(self);
    LogLine("[IAudioClient::Stop] client=%p hr=0x%08lX", self, static_cast<unsigned long>(hr));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_AC_GetSvc(IAudioClient* self, REFIID riid, void** ppv)
{
    auto orig = reinterpret_cast<Fn_AC_GetSvc>(GetOrigVtableFn(self, 14));
    HRESULT hr = orig(self, riid, ppv);
    if (SUCCEEDED(hr) && ppv && *ppv && IsEqualIID(riid, __uuidof(IAudioRenderClient))) {
        auto* rc = reinterpret_cast<IAudioRenderClient*>(*ppv);
        EnterCriticalSection(&g_wasapiLock);
        if (WasapiTrack* w = FindWasapiByClient(self, true)) {
            w->render = rc;
        }
        LeaveCriticalSection(&g_wasapiLock);
        HookAudioRenderClient(rc);
        LogLine("[IAudioClient::GetService] client=%p IAudioRenderClient=%p", self, rc);
    }
    return hr;
}

void HookAudioClient(IAudioClient* ac)
{
    if (!ac) return;
    HookVtableSlot(ac, 3,  reinterpret_cast<void*>(Hook_AC_Init));
    HookVtableSlot(ac, 7,  reinterpret_cast<void*>(Hook_AC_IsSupp));
    HookVtableSlot(ac, 8,  reinterpret_cast<void*>(Hook_AC_GetMix));
    HookVtableSlot(ac, 10, reinterpret_cast<void*>(Hook_AC_Start));
    HookVtableSlot(ac, 11, reinterpret_cast<void*>(Hook_AC_Stop));
    HookVtableSlot(ac, 14, reinterpret_cast<void*>(Hook_AC_GetSvc));
}

// ---------------------------------------------------------------------------
// IMMDevice / IMMDeviceCollection / IMMDeviceEnumerator hooks
// ---------------------------------------------------------------------------
using Fn_Dev_Activate = HRESULT (STDMETHODCALLTYPE*)(IMMDevice*, REFIID, DWORD, PROPVARIANT*, void**);

HRESULT STDMETHODCALLTYPE Hook_Dev_Activate(IMMDevice* self, REFIID iid, DWORD clsCtx, PROPVARIANT* params, void** outIface)
{
    auto orig = reinterpret_cast<Fn_Dev_Activate>(GetOrigVtableFn(self, 3));
    HRESULT hr = orig(self, iid, clsCtx, params, outIface);
    const char* name = nullptr;
    if (IsEqualIID(iid, __uuidof(ISpatialAudioClient))) name = "ISpatialAudioClient";
    else if (IsEqualIID(iid, __uuidof(IAudioClient)))   name = "IAudioClient";
    else if (IsEqualIID(iid, __uuidof(IAudioClient2)))  name = "IAudioClient2";
    else if (IsEqualIID(iid, __uuidof(IAudioClient3)))  name = "IAudioClient3";

    if (name) {
        char devName[256];
        FormatDeviceName(self, devName, sizeof(devName));
        LogLine("[IMMDevice::Activate] dev=\"%s\" iid=%s hr=0x%08lX ptr=%p",
                devName, name, static_cast<unsigned long>(hr), outIface ? *outIface : nullptr);
        if (SUCCEEDED(hr) && outIface && *outIface) {
            if (IsEqualIID(iid, __uuidof(ISpatialAudioClient))) {
                HookSpatialAudioClient(reinterpret_cast<ISpatialAudioClient*>(*outIface));
            } else {
                HookAudioClient(reinterpret_cast<IAudioClient*>(*outIface));
            }
        }
    }
    return hr;
}

void HookMMDevice(IMMDevice* dev)
{
    if (!dev) return;
    HookVtableSlot(dev, 3, reinterpret_cast<void*>(Hook_Dev_Activate));
}

using Fn_Col_Item = HRESULT (STDMETHODCALLTYPE*)(IMMDeviceCollection*, UINT, IMMDevice**);

HRESULT STDMETHODCALLTYPE Hook_Col_Item(IMMDeviceCollection* self, UINT idx, IMMDevice** dev)
{
    auto orig = reinterpret_cast<Fn_Col_Item>(GetOrigVtableFn(self, 4));
    HRESULT hr = orig(self, idx, dev);
    if (SUCCEEDED(hr) && dev && *dev) HookMMDevice(*dev);
    return hr;
}

using Fn_Enum_Enum   = HRESULT (STDMETHODCALLTYPE*)(IMMDeviceEnumerator*, EDataFlow, DWORD, IMMDeviceCollection**);
using Fn_Enum_GetDef = HRESULT (STDMETHODCALLTYPE*)(IMMDeviceEnumerator*, EDataFlow, ERole, IMMDevice**);
using Fn_Enum_GetDev = HRESULT (STDMETHODCALLTYPE*)(IMMDeviceEnumerator*, LPCWSTR, IMMDevice**);

HRESULT STDMETHODCALLTYPE Hook_Enum_Enum(IMMDeviceEnumerator* self, EDataFlow flow, DWORD mask, IMMDeviceCollection** col)
{
    auto orig = reinterpret_cast<Fn_Enum_Enum>(GetOrigVtableFn(self, 3));
    HRESULT hr = orig(self, flow, mask, col);
    if (SUCCEEDED(hr) && col && *col) {
        HookVtableSlot(*col, 4, reinterpret_cast<void*>(Hook_Col_Item));
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Enum_GetDef(IMMDeviceEnumerator* self, EDataFlow flow, ERole role, IMMDevice** dev)
{
    auto orig = reinterpret_cast<Fn_Enum_GetDef>(GetOrigVtableFn(self, 4));
    HRESULT hr = orig(self, flow, role, dev);
    if (SUCCEEDED(hr) && dev && *dev) {
        char devName[256];
        FormatDeviceName(*dev, devName, sizeof(devName));
        LogLine("[IMMDeviceEnumerator::GetDefaultAudioEndpoint] flow=%d role=%d dev=\"%s\"",
                static_cast<int>(flow), static_cast<int>(role), devName);
        HookMMDevice(*dev);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_Enum_GetDev(IMMDeviceEnumerator* self, LPCWSTR id, IMMDevice** dev)
{
    auto orig = reinterpret_cast<Fn_Enum_GetDev>(GetOrigVtableFn(self, 5));
    HRESULT hr = orig(self, id, dev);
    if (SUCCEEDED(hr) && dev && *dev) {
        HookMMDevice(*dev);
    }
    return hr;
}

void HookMMDeviceEnumerator(IMMDeviceEnumerator* enm)
{
    if (!enm) return;
    HookVtableSlot(enm, 3, reinterpret_cast<void*>(Hook_Enum_Enum));
    HookVtableSlot(enm, 4, reinterpret_cast<void*>(Hook_Enum_GetDef));
    HookVtableSlot(enm, 5, reinterpret_cast<void*>(Hook_Enum_GetDev));
}

// ---------------------------------------------------------------------------
// IAT hook for ole32!CoCreateInstance
// ---------------------------------------------------------------------------
using Fn_CoCreateInstance = HRESULT (WINAPI*)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
Fn_CoCreateInstance oCoCreateInstance = nullptr;

HRESULT WINAPI Hook_CoCreateInstance(REFCLSID rclsid, LPUNKNOWN pUnkOuter, DWORD dwClsContext,
                                     REFIID riid, LPVOID* ppv)
{
    HRESULT hr = oCoCreateInstance(rclsid, pUnkOuter, dwClsContext, riid, ppv);
    if (SUCCEEDED(hr) && ppv && *ppv &&
        IsEqualCLSID(rclsid, __uuidof(MMDeviceEnumerator)) &&
        IsEqualIID(riid, __uuidof(IMMDeviceEnumerator))) {
        LogLine("[CoCreateInstance] MMDeviceEnumerator created (%p)", *ppv);
        HookMMDeviceEnumerator(reinterpret_cast<IMMDeviceEnumerator*>(*ppv));
    }
    return hr;
}

bool PatchIatImport(HMODULE mod, const char* dllName, const char* fnName, void* detour, void** origOut)
{
    auto* base = reinterpret_cast<BYTE*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;

    auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; imp->Name; ++imp) {
        const char* name = reinterpret_cast<const char*>(base + imp->Name);
        if (_stricmp(name, dllName) != 0) continue;

        auto* oft = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto* ft  = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; oft->u1.AddressOfData; ++oft, ++ft) {
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + oft->u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char*>(ibn->Name), fnName) != 0) continue;

            DWORD oldProt = 0;
            if (VirtualProtect(&ft->u1.Function, sizeof(void*), PAGE_READWRITE, &oldProt)) {
                if (!*origOut) *origOut = reinterpret_cast<void*>(ft->u1.Function);
                ft->u1.Function = reinterpret_cast<ULONG_PTR>(detour);
                VirtualProtect(&ft->u1.Function, sizeof(void*), oldProt, &oldProt);
                return true;
            }
        }
    }
    return false;
}

bool ResolveAkSetBusConfig(HMODULE mod)
{
    auto* base = reinterpret_cast<BYTE*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    // Inside ApplyCenterPanDialogue: builds AkChannelConfig(1, AK_SPEAKER_FRONT_CENTER)=0x4101,
    // loads "VO" into RCX, and tail-jumps to AK::SoundEngine::SetBusConfig(const char*, AkChannelConfig).
    static constexpr BYTE kSig[] = {
        0xB9, 0x04, 0x00, 0x00, 0x00,       // mov ecx, 4
        0xFE, 0xC2,                         // inc dl
        0x8D, 0x41, 0xFF,                   // lea eax, [rcx-1]
        0x23, 0xC8,                         // and ecx, eax
        0x75, 0xF7,                         // jne -9
        0x0F, 0xB6, 0xD2,                   // movzx edx, dl
        0x81, 0xCA, 0x00, 0x41, 0x00, 0x00  // or edx, 0x4100
    };

    // Site 2: Startup Wwise init caller of SetBusConfig("VO", ...) right after Init.bnk loads
    static constexpr BYTE kInitSig[] = {
        0x74, 0x1A,                         // je +0x1A (-> mov edx, ebx)
        0xB9, 0x04, 0x00, 0x00, 0x00,       // mov ecx, 4
        0x32, 0xD2,                         // xor dl, dl
        0x90,                               // nop
        0xFE, 0xC2,                         // inc dl
        0x8D, 0x41, 0xFF,                   // lea eax, [rcx-1]
        0x23, 0xC8,                         // and ecx, eax
        0x75, 0xF7,                         // jne -9
        0x0F, 0xB6, 0xDA,                   // movzx ebx, dl
        0x81, 0xCB, 0x00, 0x41, 0x00, 0x00  // or ebx, 0x4100
    };

    uint32_t cfg = (g_dialogueBusMode == DialogueBusMode::Center) ? 0x00004101u : 0x00007103u;
    bool patchedApply = false;
    bool patchedInit = false;

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE* start = base + sec->VirtualAddress;
        size_t len = sec->Misc.VirtualSize;
        if (len < sizeof(kInitSig) + 16) continue;
        for (size_t i = 0; i + sizeof(kSig) + 12 <= len; ++i) {
            if (!patchedApply && memcmp(start + i, kSig, sizeof(kSig)) == 0) {
                BYTE* after = start + i + sizeof(kSig);
                if (after[0] == 0x48 && after[1] == 0x8D && after[2] == 0x0D && after[7] == 0xE9) {
                    int32_t strDisp = 0, jmpDisp = 0;
                    memcpy(&strDisp, after + 3, 4);
                    memcpy(&jmpDisp, after + 8, 4);
                    const char* busStr = reinterpret_cast<const char*>(after + 7 + strDisp);
                    if (busStr[0] == 'V' && busStr[1] == 'O' && busStr[2] == '\0') {
                        BYTE* target = after + 12 + jmpDisp;
                        g_akSetBusConfig = reinterpret_cast<Fn_AkSetBusConfig>(target);
                        LogLine("[Wwise] Resolved AK::SoundEngine::SetBusConfig at RVA 0x%llX (bus=\"VO\")",
                                static_cast<unsigned long long>(target - base));
                        if (i >= 6) {
                            BYTE* p = start + i - 6;
                            if (p[0] == 0x33 && p[1] == 0xD2 && p[2] == 0x84 && p[3] == 0xC9 && p[4] == 0x74 && p[5] == 0x17) {
                                BYTE patch[7] = { 0xBA, 0, 0, 0, 0, 0xEB, 0x16 }; // mov edx, cfg; jmp +0x16
                                memcpy(patch + 1, &cfg, 4);
                                DWORD oldProt = 0;
                                if (VirtualProtect(p, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProt)) {
                                    memcpy(p, patch, sizeof(patch));
                                    VirtualProtect(p, sizeof(patch), oldProt, &oldProt);
                                    FlushInstructionCache(GetCurrentProcess(), p, sizeof(patch));
                                    patchedApply = true;
                                    LogLine("[Wwise] Patched ApplyCenterPanDialogue at RVA 0x%llX -> VO=0x%08X (%s)",
                                            static_cast<unsigned long long>(p - base), cfg, DialogueBusModeName(g_dialogueBusMode));
                                }
                            }
                        }
                    }
                }
            }
            if (!patchedInit && i + sizeof(kInitSig) + 14 <= len && memcmp(start + i, kInitSig, sizeof(kInitSig)) == 0) {
                BYTE* after = start + i + sizeof(kInitSig);
                // Expect: 8B D3 (mov edx, ebx), 48 8D 0D <disp32> (lea rcx, ["VO"]), E8 <disp32> (call SetBusConfig)
                if (after[0] == 0x8B && after[1] == 0xD3 && after[2] == 0x48 && after[3] == 0x8D && after[4] == 0x0D && after[9] == 0xE8) {
                    int32_t strDisp = 0;
                    memcpy(&strDisp, after + 5, 4);
                    const char* busStr = reinterpret_cast<const char*>(after + 9 + strDisp);
                    if (busStr[0] == 'V' && busStr[1] == 'O' && busStr[2] == '\0') {
                        BYTE* p = start + i;
                        BYTE patch[7] = { 0xBB, 0, 0, 0, 0, 0xEB, 0x15 }; // mov ebx, cfg; jmp +0x15 (-> mov edx, ebx)
                        memcpy(patch + 1, &cfg, 4);
                        DWORD oldProt = 0;
                        if (VirtualProtect(p, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProt)) {
                            memcpy(p, patch, sizeof(patch));
                            VirtualProtect(p, sizeof(patch), oldProt, &oldProt);
                            FlushInstructionCache(GetCurrentProcess(), p, sizeof(patch));
                            patchedInit = true;
                            LogLine("[Wwise] Patched WwiseInit VO bus at RVA 0x%llX -> VO=0x%08X (%s)",
                                    static_cast<unsigned long long>(p - base), cfg, DialogueBusModeName(g_dialogueBusMode));
                        }
                    }
                }
            }
            if (patchedApply && patchedInit) return true;
        }
    }
    if (!patchedApply || !patchedInit) {
        LogLine("[Wwise] DialogueBusMode patch status: apply=%d init=%d", patchedApply ? 1 : 0, patchedInit ? 1 : 0);
    }
    return patchedApply || patchedInit;
}

BYTE* g_panPatchAddr = nullptr;
BYTE* g_obsPatchAddr = nullptr;

void SetListenerPatchesLive(bool camPan, bool kratosObs)
{
    g_cameraPanningListener = camPan;
    g_kratosObstructionListener = kratosObs;
    if (g_panPatchAddr) {
        DWORD oldProt = 0;
        if (VirtualProtect(g_panPatchAddr, 3, PAGE_EXECUTE_READWRITE, &oldProt)) {
            g_panPatchAddr[0] = 0x0F;
            g_panPatchAddr[1] = camPan ? 0x28 : 0x59;
            g_panPatchAddr[2] = 0xCF;
            VirtualProtect(g_panPatchAddr, 3, oldProt, &oldProt);
            FlushInstructionCache(GetCurrentProcess(), g_panPatchAddr, 3);
        }
    }
    if (g_obsPatchAddr) {
        DWORD oldProt = 0;
        if (VirtualProtect(g_obsPatchAddr, 3, PAGE_EXECUTE_READWRITE, &oldProt)) {
            g_obsPatchAddr[0] = 0x0F;
            g_obsPatchAddr[1] = kratosObs ? 0x57 : 0x59;
            g_obsPatchAddr[2] = kratosObs ? 0xC9 : 0xCF;
            VirtualProtect(g_obsPatchAddr, 3, oldProt, &oldProt);
            FlushInstructionCache(GetCurrentProcess(), g_obsPatchAddr, 3);
        }
    }
}

bool PatchListenerPositions(HMODULE mod)
{
    auto* base = reinterpret_cast<BYTE*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    // Inside ListenerManager::Update:
    //   +0x00: subps xmm7, xmm9          ; xmm7 = cameraPos - kratosHeadPos
    //   +0x38: mulps xmm1, xmm7          ; 0F 59 CF -> 0F 28 CF (movaps xmm1, xmm7) => listenerPanningPos = cameraPos
    //   +0x62: mulps xmm1, xmm7          ; 0F 59 CF -> 0F 57 C9 (xorps xmm1, xmm1)  => listenerObstructionPos = kratosHeadPos
    // Keeps listenerAttenuationPos and listenerPropagationPos 100% untouched.
    static constexpr BYTE kSig[] = {
        0x41, 0x0F, 0x5C, 0xF9,             // subps xmm7, xmm9
        0x44, 0x0F, 0x29, 0x5C, 0x24, 0x70, // movaps [rsp+70h], xmm11
        0x41, 0x0F, 0x28, 0xC0,             // movaps xmm0, xmm8
        0x44, 0x0F, 0x29, 0x5C, 0x24, 0x40, // movaps [rsp+40h], xmm11
        0x0F, 0xC6, 0xC0, 0x00,             // shufps xmm0, xmm0, 0
        0x4C, 0x8D, 0x4C, 0x24, 0x30,       // lea r9, [rsp+30h]
        0x0F, 0x28, 0xCD                    // movaps xmm1, xmm5
    };

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE* start = base + sec->VirtualAddress;
        size_t len = sec->Misc.VirtualSize;
        if (len < sizeof(kSig) + 0x70) continue;
        for (size_t i = 0; i + sizeof(kSig) + 0x70 <= len; ++i) {
            if (memcmp(start + i, kSig, sizeof(kSig)) != 0) continue;
            BYTE* panP = start + i + 0x38;
            BYTE* obsP = start + i + 0x62;
            if (panP[0] == 0x0F && panP[1] == 0x59 && panP[2] == 0xCF) g_panPatchAddr = panP;
            if (obsP[0] == 0x0F && obsP[1] == 0x59 && obsP[2] == 0xCF) g_obsPatchAddr = obsP;
            SetListenerPatchesLive(g_cameraPanningListener, g_kratosObstructionListener);
            if (g_cameraPanningListener && g_panPatchAddr) {
                LogLine("[Patch] CameraPanningListener APPLIED at RVA 0x%llX (0F 59 CF -> 0F 28 CF: listenerPanningPos = cameraPos)",
                        static_cast<unsigned long long>(g_panPatchAddr - base));
            }
            if (g_kratosObstructionListener && g_obsPatchAddr) {
                LogLine("[Patch] KratosObstructionListener APPLIED at RVA 0x%llX (0F 59 CF -> 0F 57 C9: listenerObstructionPos = kratosHeadPos)",
                        static_cast<unsigned long long>(g_obsPatchAddr - base));
            }
            return g_panPatchAddr || g_obsPatchAddr;
        }
    }
    LogLine("[Patch] ListenerPositions signature not found; skipped.");
    return false;
}

bool PatchHomeTheaterDynamicObjects(HMODULE mod)
{
    auto* base = reinterpret_cast<BYTE*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    static constexpr BYTE kSig[] = {
        0x3B, 0x4D, 0x97,             // cmp ecx, dword ptr [rbp-69h]
        0x73, 0x50,                   // jae +0x50  -> patch 0x73 to 0xEB (jmp +0x50)
        0x48, 0x8B, 0x47, 0x18,       // mov rax, qword ptr [rdi+18h]
        0x80, 0x78, 0x14, 0x00,       // cmp byte ptr [rax+14h], 0
        0x74, 0x44,                   // je +0x44
        0x48, 0x8B, 0x4F, 0x08        // mov rcx, qword ptr [rdi+8]
    };

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE* start = base + sec->VirtualAddress;
        size_t len = sec->Misc.VirtualSize;
        if (len < sizeof(kSig)) continue;

        BYTE* match = nullptr;
        int matchCount = 0;
        for (size_t i = 0; i + sizeof(kSig) <= len; ++i) {
            if (memcmp(start + i, kSig, sizeof(kSig)) == 0) {
                match = start + i;
                matchCount++;
                if (matchCount > 1) break;
            }
        }
        if (matchCount == 1 && match) {
            BYTE* target = match + 3;
            DWORD oldProt = 0;
            if (VirtualProtect(target, 1, PAGE_EXECUTE_READWRITE, &oldProt)) {
                *target = 0xEB; // jae -> jmp (preserve Windows' maxDyn instead of zeroing ecx)
                VirtualProtect(target, 1, oldProt, &oldProt);
                FlushInstructionCache(GetCurrentProcess(), target, 1);
                LogLine("[Patch] FixHomeTheaterDynamicObjects APPLIED at RVA 0x%llX (0x73 -> 0xEB)",
                        static_cast<unsigned long long>(target - base));
                return true;
            }
            LogLine("[Patch] FixHomeTheaterDynamicObjects FAILED: VirtualProtect error %lu", GetLastError());
            return false;
        }
    }
    LogLine("[Patch] FixHomeTheaterDynamicObjects NOT APPLIED: signature not found (or non-unique)");
    return false;
}

#include "overlay_ui.h"

bool g_initialized = false;

} // namespace

void AudioLogger_Init(HMODULE selfModule)
{
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    const wchar_t* exeName = wcsrchr(exePath, L'\\');
    exeName = exeName ? exeName + 1 : exePath;

    wchar_t envBuf[16]{};
    bool forceOn = GetEnvironmentVariableW(L"GOWR_AUDIOLOG_ALWAYS", envBuf, 16) > 0 && envBuf[0] == L'1';
    if (!forceOn && _wcsicmp(exeName, L"GoWR.exe") != 0) {
        return;
    }

    InitializeCriticalSection(&g_logLock);
    InitializeCriticalSection(&g_hookLock);
    InitializeCriticalSection(&g_statLock);
    InitializeCriticalSection(&g_wasapiLock);
    QueryPerformanceFrequency(&g_qpcFreq);
    g_startTick = GetTickCount64();
    LogInitPath(selfModule);
    g_initialized = true;

    char exeUtf8[MAX_PATH]{};
    WideCharToMultiByte(CP_UTF8, 0, exeName, -1, exeUtf8, sizeof(exeUtf8), nullptr, nullptr);
    LogLine("=== GoWR Audio Fix & Logger v2.15 attached to %s ===", exeUtf8);
    LogLine("[Config] OutputMode=%s Active=%s DialogueBusMode=%s CameraPanningListener=%d KratosObstructionListener=%d FixHomeTheaterDyn=%d ElevationLift=%d CloseFrontFocus=%d PcmSurround=%d SpreadBlend=%.2f SmoothTurns=%d SoftLimiter=%d Bed=%.1fdB FC=%+.1fdB(Lvl=+%.1fdB) Dyn=%.1fdB Height=%+.1fdB WasapiStereo=%+.1fdB LfeExtract=%.2f CenterToLR=%.2f FrontToCenter=%.2f MinRadius=%.2f",
            OutputModeName(g_outputMode), g_activeHeadphones ? "Headphones" : "HomeTheater",
            DialogueBusModeName(g_dialogueBusMode), g_cameraPanningListener ? 1 : 0, g_kratosObstructionListener ? 1 : 0,
            g_fixHomeTheaterDyn ? 1 : 0, g_elevationLift ? 1 : 0, g_closeFrontFocus ? 1 : 0,
            g_pcmSurroundBalance ? 1 : 0, g_objectSpreadBlend, g_smoothTurns ? 1 : 0, g_softLimiter ? 1 : 0,
            g_bedGainDb, g_fcGainDb, g_fcLevelerDb, g_dynGainDb, g_heightGainDb, g_wasapiGainDb, g_lfeExtract, g_centerToLR, g_frontToCenter, g_minObjRadius);

    HMODULE mainMod = GetModuleHandleW(nullptr);
    if (_wcsicmp(exeName, L"GoWR.exe") == 0) {
        diag::start(mainMod);
        if (g_fixHomeTheaterDyn) {
            PatchHomeTheaterDynamicObjects(mainMod);
        }
        PatchListenerPositions(mainMod);
        if (g_dialogueBusMode != DialogueBusMode::Game) {
            ResolveAkSetBusConfig(mainMod);
        }
        overlay::Start();
    }
    bool hooked = PatchIatImport(mainMod, "ole32.dll", "CoCreateInstance",
                                 reinterpret_cast<void*>(Hook_CoCreateInstance),
                                 reinterpret_cast<void**>(&oCoCreateInstance));
    if (!hooked) {
        hooked = PatchIatImport(mainMod, "api-ms-win-core-com-l1-1-0.dll", "CoCreateInstance",
                                reinterpret_cast<void*>(Hook_CoCreateInstance),
                                reinterpret_cast<void**>(&oCoCreateInstance));
    }
    LogLine("[Init] IAT CoCreateInstance hook: %s (orig=%p)", hooked ? "OK" : "FAILED", oCoCreateInstance);
}

void AudioLogger_Shutdown()
{
    if (!g_initialized) return;
    overlay::Stop();
    EnterCriticalSection(&g_statLock);
    TelemetryWindow snap = TakeTelemetrySnapshotLocked();
    LeaveCriticalSection(&g_statLock);
    LogTelemetrySnapshot(snap, "Shutdown");
    LogLine("=== GoWR Audio Logger detached ===");
    EnterCriticalSection(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_logFile);
        CloseHandle(g_logFile);
        g_logFile = INVALID_HANDLE_VALUE;
    }
    LeaveCriticalSection(&g_logLock);
    DeleteCriticalSection(&g_wasapiLock);
    DeleteCriticalSection(&g_statLock);
    DeleteCriticalSection(&g_hookLock);
    DeleteCriticalSection(&g_logLock);
    g_initialized = false;
}
