#pragma once
// Built-in F10 real-time control panel for GoWRAudioFix.
// Exposes EVERY GoWRAudioFix.ini setting (presets, modes, all 14 sliders, all 10 toggles,
// Save to INI, Reload INI) in a DPI/4K-scaled dark window with zero DX12/HDR/ReShade conflicts.
// Included inside audio_logger.cpp's anonymous namespace.

#include <commctrl.h>

namespace overlay {

constexpr int kHotkeyId = 0x4757; // 'GW'

enum ControlId {
    ID_PRESET_FAITHFUL = 1001,
    ID_PRESET_BALANCED,
    ID_PRESET_DIRECTIONAL,
    ID_PRESET_HEADPHONES,
    ID_BTN_SAVE,
    ID_BTN_RELOAD,
    ID_BTN_HIDE,

    ID_CMB_OUTPUT_MODE = 1050,
    ID_CMB_DIALOGUE_BUS,

    ID_CHK_ELEV = 1100,
    ID_CHK_CLOSE_FOCUS,
    ID_CHK_PCM_SUR,
    ID_CHK_SMOOTH,
    ID_CHK_LIMITER,
    ID_CHK_NEARFIELD,
    ID_CHK_CAM_PAN,
    ID_CHK_KRATOS_OBS,
    ID_CHK_FIX_HT_DYN,
    ID_CHK_LOGFILE,
    ID_CHK_DIAG_TSV,

    ID_SLIDER_BASE = 1200,
    ID_VAL_BASE    = 1300,
    ID_STATUS      = 1400,
};

struct SliderSpec {
    const wchar_t* label;
    const wchar_t* fmt;
    int minTick;
    int maxTick;
    float scale; // value = tick * scale
    bool restartOnly;
};

static constexpr SliderSpec kSliders[] = {
    { L"Spatial Bed Gain",        L"%+.1f dB",  -60,  120, 0.1f,  false }, // 0:  g_bedGainDb
    { L"Dynamic Objects Gain",    L"%+.1f dB",  -60,  120, 0.1f,  false }, // 1:  g_dynGainDb
    { L"Music / WASAPI Gain",     L"%+.1f dB",  -60,  120, 0.1f,  false }, // 2:  g_wasapiGainDb
    { L"Height Bed Trim",         L"%+.1f dB",  -60,   80, 0.1f,  false }, // 3:  g_heightGainDb
    { L"Dialogue Center Trim",    L"%+.1f dB",  -60,   80, 0.1f,  false }, // 4:  g_fcGainDb
    { L"Center Leveler (AGC)",    L"+%.1f dB",    0,   80, 0.1f,  false }, // 5:  g_fcLevelerDb
    { L"LFE Bass Extract",        L"%.2f",        0,   20, 0.05f, false }, // 6:  g_lfeExtract
    { L"Object Spread Blend",     L"%.2f",        0,   12, 0.05f, false }, // 7:  g_objectSpreadBlend
    { L"Center to L/R Fill",      L"%.2f",        0,   12, 0.05f, false }, // 8:  g_centerToLR
    { L"Front to Center Steer",   L"%.2f",        0,   17, 0.05f, false }, // 9:  g_frontToCenter
    { L"Min Object Radius",       L"%.2f m",      0,   20, 0.10f, false }, // 10: g_minObjRadius
    { L"NearField Pitch Comp",    L"%.2f",        0,   20, 0.05f, false }, // 11: diag::pitchMix
    { L"Atreus Near Gain*",       L"+%.1f dB",    0,   60, 0.1f,  true  }, // 12: diag::boyDb
    { L"Freya Near Gain*",        L"+%.1f dB",    0,   60, 0.1f,  true  }, // 13: diag::nearDb
    { L"Other/All NPC Gain*",     L"+%.1f dB",    0,   60, 0.1f,  true  }, // 14: diag::companionDb
};
constexpr int kNumSliders = static_cast<int>(sizeof(kSliders) / sizeof(kSliders[0]));

HWND g_hwnd = nullptr;
HWND g_gameHwnd = nullptr;
HANDLE g_thread = nullptr;
HFONT g_font = nullptr;
HFONT g_fontBold = nullptr;
HBRUSH g_bgBrush = nullptr;
HBRUSH g_ctrlBrush = nullptr;
bool g_visible = false;
bool g_syncing = false;
bool g_overlayEnabled = true;
bool g_diagTsvWanted = false;

float GetSliderValue(int idx)
{
    switch (idx) {
    case 0:  return g_bedGainDb;
    case 1:  return g_dynGainDb;
    case 2:  return g_wasapiGainDb;
    case 3:  return g_heightGainDb;
    case 4:  return g_fcGainDb;
    case 5:  return g_fcLevelerDb;
    case 6:  return g_lfeExtract;
    case 7:  return g_objectSpreadBlend;
    case 8:  return g_centerToLR;
    case 9:  return g_frontToCenter;
    case 10: return g_minObjRadius;
    case 11: return diag::pitchMix;
    case 12: return diag::boyDb;
    case 13: return diag::nearDb;
    case 14: return diag::companionDb;
    default: return 0.0f;
    }
}

void ApplySliderValue(int idx, float v)
{
    EnterCriticalSection(&g_statLock);
    switch (idx) {
    case 0:  g_bedGainDb = v;     g_bedGainLin = DbToLin(v); break;
    case 1:  g_dynGainDb = v;     g_dynGainLin = DbToLin(v); break;
    case 2:  g_wasapiGainDb = v;  g_wasapiGainLin = DbToLin(v); break;
    case 3:  g_heightGainDb = v;  g_heightGainLin = DbToLin(v); break;
    case 4:  g_fcGainDb = v;      g_fcGainLin = DbToLin(v); break;
    case 5:  g_fcLevelerDb = v;   g_fcLevelerMaxLin = DbToLin(v); break;
    case 6:  g_lfeExtract = v;        break;
    case 7:  g_objectSpreadBlend = v; break;
    case 8:  g_centerToLR = v;        break;
    case 9:  g_frontToCenter = v;     break;
    case 10: g_minObjRadius = v;      break;
    case 11: diag::pitchMix = v;      break;
    case 12: diag::boyDb = v;         break;
    case 13: diag::nearDb = v;        break;
    case 14: diag::companionDb = v;   break;
    default: break;
    }
    LeaveCriticalSection(&g_statLock);
}

void SetStatusText(const wchar_t* msg)
{
    if (g_hwnd) SetDlgItemTextW(g_hwnd, ID_STATUS, msg);
}

void UpdateSliderLabel(int idx, float v)
{
    if (!g_hwnd) return;
    wchar_t buf[64]{};
    _snwprintf_s(buf, _TRUNCATE, kSliders[idx].fmt, v);
    SetDlgItemTextW(g_hwnd, ID_VAL_BASE + idx, buf);
}

void SyncUiFromLive()
{
    if (!g_hwnd) return;
    g_syncing = true;
    int omIdx = (g_outputMode == OutputMode::HomeTheater) ? 1 : (g_outputMode == OutputMode::Headphones ? 2 : 0);
    int dbIdx = (g_dialogueBusMode == DialogueBusMode::Front3) ? 1 : (g_dialogueBusMode == DialogueBusMode::Center ? 2 : 0);
    SendDlgItemMessageW(g_hwnd, ID_CMB_OUTPUT_MODE,  CB_SETCURSEL, omIdx, 0);
    SendDlgItemMessageW(g_hwnd, ID_CMB_DIALOGUE_BUS, CB_SETCURSEL, dbIdx, 0);

    for (int i = 0; i < kNumSliders; ++i) {
        float v = GetSliderValue(i);
        int tick = static_cast<int>(std::lround(v / kSliders[i].scale));
        tick = std::clamp(tick, kSliders[i].minTick, kSliders[i].maxTick);
        SendDlgItemMessageW(g_hwnd, ID_SLIDER_BASE + i, TBM_SETPOS, TRUE, tick);
        UpdateSliderLabel(i, v);
    }
    CheckDlgButton(g_hwnd, ID_CHK_ELEV,        g_elevationLift ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_CLOSE_FOCUS, g_closeFrontFocus ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_PCM_SUR,     g_pcmSurroundBalance ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_SMOOTH,      g_smoothTurns ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_LIMITER,     g_softLimiter ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_NEARFIELD,   diag::nearField ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_CAM_PAN,     g_cameraPanningListener ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_KRATOS_OBS,  g_kratosObstructionListener ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_FIX_HT_DYN,  g_fixHomeTheaterDyn ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_LOGFILE,     g_logEnabled ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, ID_CHK_DIAG_TSV,    g_diagTsvWanted ? BST_CHECKED : BST_UNCHECKED);
    g_syncing = false;
}

void ApplyPreset(int presetId)
{
    EnterCriticalSection(&g_statLock);
    if (presetId == ID_PRESET_FAITHFUL) {
        g_elevationLift = false; g_closeFrontFocus = true; g_pcmSurroundBalance = true; g_smoothTurns = true; g_softLimiter = true;
        g_bedGainDb = 9.0f; g_dynGainDb = 0.0f; g_wasapiGainDb = 0.0f;
        g_heightGainDb = 1.0f; g_fcGainDb = 1.5f; g_fcLevelerDb = 2.0f;
        g_lfeExtract = 0.85f; g_objectSpreadBlend = 0.25f; g_centerToLR = 0.0f; g_frontToCenter = 0.0f; g_minObjRadius = 1.0f;
        diag::nearField = true; diag::pitchMix = 0.45f;
        diag::boyDb = 2.0f; diag::nearDb = 2.5f; diag::companionDb = 2.5f;
    } else if (presetId == ID_PRESET_BALANCED) {
        g_elevationLift = true; g_closeFrontFocus = true; g_pcmSurroundBalance = true; g_smoothTurns = true; g_softLimiter = true;
        g_bedGainDb = 8.0f; g_dynGainDb = 2.0f; g_wasapiGainDb = 0.0f;
        g_heightGainDb = 1.5f; g_fcGainDb = 2.0f; g_fcLevelerDb = 2.0f;
        g_lfeExtract = 0.85f; g_objectSpreadBlend = 0.20f; g_centerToLR = 0.0f; g_frontToCenter = 0.0f; g_minObjRadius = 1.0f;
        diag::nearField = true; diag::pitchMix = 0.45f;
        diag::boyDb = 2.5f; diag::nearDb = 3.0f; diag::companionDb = 3.0f;
    } else if (presetId == ID_PRESET_DIRECTIONAL) {
        g_elevationLift = true; g_closeFrontFocus = true; g_pcmSurroundBalance = false; g_smoothTurns = true; g_softLimiter = true;
        g_bedGainDb = 6.0f; g_dynGainDb = 5.0f; g_wasapiGainDb = 0.0f;
        g_heightGainDb = 2.5f; g_fcGainDb = 3.0f; g_fcLevelerDb = 2.0f;
        g_lfeExtract = 0.85f; g_objectSpreadBlend = 0.0f; g_centerToLR = 0.0f; g_frontToCenter = 0.0f; g_minObjRadius = 1.0f;
        diag::nearField = true; diag::pitchMix = 0.45f;
        diag::boyDb = 3.5f; diag::nearDb = 3.5f; diag::companionDb = 3.5f;
    } else if (presetId == ID_PRESET_HEADPHONES) {
        g_elevationLift = false; g_closeFrontFocus = false; g_pcmSurroundBalance = false; g_smoothTurns = true; g_softLimiter = true;
        g_bedGainDb = 1.5f; g_dynGainDb = 1.5f; g_wasapiGainDb = 0.0f;
        g_heightGainDb = 0.0f; g_fcGainDb = 1.5f; g_fcLevelerDb = 0.0f;
        g_lfeExtract = 0.0f; g_objectSpreadBlend = 0.0f; g_centerToLR = 0.0f; g_frontToCenter = 0.0f; g_minObjRadius = 0.40f;
        diag::nearField = true; diag::pitchMix = 0.45f;
        diag::boyDb = 2.0f; diag::nearDb = 2.5f; diag::companionDb = 2.5f;
    }
    g_bedGainLin      = DbToLin(g_bedGainDb);
    g_fcGainLin       = DbToLin(g_fcGainDb);
    g_fcLevelerMaxLin = DbToLin(g_fcLevelerDb);
    g_dynGainLin      = DbToLin(g_dynGainDb);
    g_heightGainLin   = DbToLin(g_heightGainDb);
    g_wasapiGainLin   = DbToLin(g_wasapiGainDb);
    LeaveCriticalSection(&g_statLock);

    SyncUiFromLive();
    const wchar_t* name = (presetId == ID_PRESET_FAITHFUL) ? L"Faithful" :
                          (presetId == ID_PRESET_BALANCED) ? L"Balanced" :
                          (presetId == ID_PRESET_DIRECTIONAL) ? L"Directional" : L"Headphones";
    wchar_t msg[128]{};
    _snwprintf_s(msg, _TRUNCATE, L"Applied '%s' preset live! Click Save to persist to INI.", name);
    SetStatusText(msg);
}

void WriteIniFloat(const wchar_t* sec, const wchar_t* key, float v, const wchar_t* fmt = L"%.2f")
{
    wchar_t buf[32]{};
    _snwprintf_s(buf, _TRUNCATE, fmt, v);
    WritePrivateProfileStringW(sec, key, buf, g_iniPath);
}

void SaveToIni()
{
    if (!g_iniPath[0]) return;
    const wchar_t* sec = g_activeHeadphones ? L"Headphones" : L"Audio";
    const wchar_t* omStr = (g_outputMode == OutputMode::HomeTheater) ? L"HomeTheater" :
                           (g_outputMode == OutputMode::Headphones ? L"Headphones" : L"Auto");
    const wchar_t* dbStr = (g_dialogueBusMode == DialogueBusMode::Front3) ? L"Front3" :
                           (g_dialogueBusMode == DialogueBusMode::Center ? L"Center" : L"Game");
    WritePrivateProfileStringW(L"Audio", L"OutputMode", omStr, g_iniPath);
    WritePrivateProfileStringW(L"Audio", L"DialogueBusMode", dbStr, g_iniPath);
    WritePrivateProfileStringW(L"Audio", L"CameraPanningListener", g_cameraPanningListener ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Audio", L"KratosObstructionListener", g_kratosObstructionListener ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Audio", L"FixHomeTheaterDynamicObjects", g_fixHomeTheaterDyn ? L"1" : L"0", g_iniPath);

    WritePrivateProfileStringW(sec, L"ElevationLift", g_elevationLift ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(sec, L"CloseFrontFocus", g_closeFrontFocus ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(sec, L"PcmSurroundBalance", g_pcmSurroundBalance ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(sec, L"SmoothTurns", g_smoothTurns ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(sec, L"SoftLimiter", g_softLimiter ? L"1" : L"0", g_iniPath);
    WriteIniFloat(sec, L"SpatialBedGainDb",        g_bedGainDb,     L"%.1f");
    WriteIniFloat(sec, L"DynamicObjectGainDb",     g_dynGainDb,     L"%.1f");
    WriteIniFloat(sec, L"WasapiStereoGainDb",      g_wasapiGainDb,  L"%.1f");
    WriteIniFloat(sec, L"HeightBedGainDb",         g_heightGainDb,  L"%.1f");
    WriteIniFloat(sec, L"DialogueCenterGainDb",    g_fcGainDb,      L"%.1f");
    WriteIniFloat(sec, L"CenterDialogueLevelerDb", g_fcLevelerDb,   L"%.1f");
    WriteIniFloat(sec, L"LfeBassExtract",          g_lfeExtract,        L"%.2f");
    WriteIniFloat(sec, L"ObjectSpreadBlend",       g_objectSpreadBlend, L"%.2f");
    WriteIniFloat(sec, L"CenterToLR",              g_centerToLR,        L"%.2f");
    WriteIniFloat(sec, L"FrontToCenter",           g_frontToCenter, L"%.2f");
    WriteIniFloat(sec, L"MinObjectRadius",         g_minObjRadius,  L"%.2f");

    WritePrivateProfileStringW(L"CompanionDialogue", L"NearField", diag::nearField ? L"1" : L"0", g_iniPath);
    WriteIniFloat(L"CompanionDialogue", L"PitchCompensation",         diag::pitchMix,    L"%.2f");
    WriteIniFloat(L"CompanionDialogue", L"AtreusNearGainDb",          diag::boyDb,       L"%.1f");
    WriteIniFloat(L"CompanionDialogue", L"FreyaNearGainDb",           diag::nearDb,      L"%.1f");
    WriteIniFloat(L"CompanionDialogue", L"OtherCompanionsNearGainDb", diag::companionDb, L"%.1f");

    WritePrivateProfileStringW(L"Debug", L"LogFile", g_logEnabled ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Debug", L"DialogueDiagnostics", g_diagTsvWanted ? L"1" : L"0", g_iniPath);

    SetStatusText(g_activeHeadphones
        ? L"Saved ALL settings to GoWRAudioFix.ini ([Headphones] + [Audio]/[Companion]/[Debug])."
        : L"Saved ALL settings to GoWRAudioFix.ini ([Audio] + [CompanionDialogue] + [Debug]).");
}

void ReloadFromIni()
{
    EnterCriticalSection(&g_statLock);
    g_outputMode        = ParseOutputMode(L"Audio", L"OutputMode");
    g_dialogueBusMode   = ParseDialogueBusMode(L"Audio", L"DialogueBusMode");
    g_fixHomeTheaterDyn = GetPrivateProfileIntW(L"Audio", L"FixHomeTheaterDynamicObjects", 1, g_iniPath) != 0;
    const wchar_t* sec  = g_activeHeadphones ? L"Headphones" : L"Audio";
    g_elevationLift      = GetPrivateProfileIntW(sec, L"ElevationLift", g_activeHeadphones ? 0 : 1, g_iniPath) != 0;
    g_closeFrontFocus    = GetPrivateProfileIntW(sec, L"CloseFrontFocus", g_activeHeadphones ? 0 : 1, g_iniPath) != 0;
    g_pcmSurroundBalance = GetPrivateProfileIntW(sec, L"PcmSurroundBalance", g_activeHeadphones ? 0 : 1, g_iniPath) != 0;
    g_smoothTurns        = GetPrivateProfileIntW(sec, L"SmoothTurns", 1, g_iniPath) != 0;
    g_softLimiter        = GetPrivateProfileIntW(sec, L"SoftLimiter", 1, g_iniPath) != 0;
    g_bedGainDb          = IniFloat(sec, L"SpatialBedGainDb",       g_activeHeadphones ? 1.5f : 9.0f, -12.0f, 24.0f);
    g_fcGainDb           = IniFloat(sec, L"DialogueCenterGainDb",   g_activeHeadphones ? 1.0f : 1.5f, -12.0f, 18.0f);
    g_fcLevelerDb        = IniFloat(sec, L"CenterDialogueLevelerDb", g_activeHeadphones ? 0.0f : 2.0f,  0.0f, 12.0f);
    g_dynGainDb          = IniFloat(sec, L"DynamicObjectGainDb",    g_activeHeadphones ? 1.5f : 0.0f, -12.0f, 24.0f);
    g_heightGainDb       = IniFloat(sec, L"HeightBedGainDb",        g_activeHeadphones ? 0.0f : 1.0f, -12.0f, 18.0f);
    g_wasapiGainDb       = IniFloat(sec, L"WasapiStereoGainDb",     0.0f, -24.0f, 12.0f);
    g_lfeExtract         = IniFloat(sec, L"LfeBassExtract",         g_activeHeadphones ? 0.0f : 0.85f, 0.0f, 2.0f);
    g_objectSpreadBlend  = IniFloat(sec, L"ObjectSpreadBlend",      g_activeHeadphones ? 0.0f : 0.25f, 0.0f, 0.60f);
    g_centerToLR        = IniFloat(sec, L"CenterToLR",             0.0f, 0.0f, 1.0f);
    g_frontToCenter     = IniFloat(sec, L"FrontToCenter",          0.0f, 0.0f, 0.85f);
    g_minObjRadius      = IniFloat(sec, L"MinObjectRadius",        g_activeHeadphones ? 0.40f : 1.0f, 0.0f, 5.0f);
    g_bedGainLin        = DbToLin(g_bedGainDb);
    g_fcGainLin         = DbToLin(g_fcGainDb);
    g_fcLevelerMaxLin   = DbToLin(g_fcLevelerDb);
    g_dynGainLin        = DbToLin(g_dynGainDb);
    g_heightGainLin     = DbToLin(g_heightGainDb);
    g_wasapiGainLin     = DbToLin(g_wasapiGainDb);
    diag::nearField     = GetPrivateProfileIntW(L"CompanionDialogue", L"NearField", 1, g_iniPath) != 0;
    diag::pitchMix      = IniFloat(L"CompanionDialogue", L"PitchCompensation", 0.45f, 0.0f, 1.0f);
    diag::boyDb         = IniFloat(L"CompanionDialogue", L"AtreusNearGainDb", 2.0f, 0.0f, 6.0f);
    diag::nearDb        = IniFloat(L"CompanionDialogue", L"FreyaNearGainDb", 2.5f, 0.0f, 6.0f);
    diag::companionDb   = IniFloat(L"CompanionDialogue", L"OtherCompanionsNearGainDb", 2.5f, 0.0f, 6.0f);
    g_logEnabled        = GetPrivateProfileIntW(L"Debug", L"LogFile", 0, g_iniPath) != 0;
    g_diagTsvWanted     = GetPrivateProfileIntW(L"Debug", L"DialogueDiagnostics", 0, g_iniPath) != 0;
    LeaveCriticalSection(&g_statLock);

    bool camPan = GetPrivateProfileIntW(L"Audio", L"CameraPanningListener", 1, g_iniPath) != 0;
    bool kratosObs = GetPrivateProfileIntW(L"Audio", L"KratosObstructionListener", 1, g_iniPath) != 0;
    SetListenerPatchesLive(camPan, kratosObs);
    SyncUiFromLive();
    SetStatusText(L"Reloaded GoWRAudioFix.ini live.");
}

void ToggleVisible()
{
    if (!g_hwnd) return;
    if (g_visible) {
        g_visible = false;
        ShowWindow(g_hwnd, SW_HIDE);
        if (g_gameHwnd && IsWindow(g_gameHwnd)) {
            SetForegroundWindow(g_gameHwnd);
        }
    } else {
        HWND fg = GetForegroundWindow();
        DWORD fgPid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fgPid);
        if (fg && fgPid == GetCurrentProcessId() && fg != g_hwnd) {
            g_gameHwnd = fg;
        }
        SyncUiFromLive();
        g_visible = true;
        ShowWindow(g_hwnd, SW_SHOW);
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(g_hwnd);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_HOTKEY:
        if (wp == kHotkeyId) ToggleVisible();
        return 0;

    case WM_CLOSE:
        ToggleVisible();
        return 0;

    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetTextColor(hdc, RGB(232, 236, 240));
        SetBkColor(hdc, RGB(26, 28, 34));
        return reinterpret_cast<INT_PTR>(g_bgBrush);
    }

    case WM_HSCROLL: {
        if (g_syncing) return 0;
        HWND ctrl = reinterpret_cast<HWND>(lp);
        int id = GetDlgCtrlID(ctrl);
        int idx = id - ID_SLIDER_BASE;
        if (idx >= 0 && idx < kNumSliders) {
            int tick = static_cast<int>(SendMessageW(ctrl, TBM_GETPOS, 0, 0));
            float val = tick * kSliders[idx].scale;
            ApplySliderValue(idx, val);
            UpdateSliderLabel(idx, val);
            if (kSliders[idx].restartOnly) {
                SetStatusText(L"Note: * items apply after saving to INI and restarting the game.");
            }
        }
        return 0;
    }

    case WM_COMMAND: {
        if (g_syncing) return 0;
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (id == ID_CMB_OUTPUT_MODE && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendDlgItemMessageW(hwnd, ID_CMB_OUTPUT_MODE, CB_GETCURSEL, 0, 0));
            g_outputMode = (sel == 1) ? OutputMode::HomeTheater : (sel == 2 ? OutputMode::Headphones : OutputMode::Auto);
            if (sel == 1 || sel == 2) {
                bool wantHp = (sel == 2);
                if (wantHp != g_activeHeadphones) {
                    EnterCriticalSection(&g_statLock);
                    ApplyProfile(wantHp);
                    LeaveCriticalSection(&g_statLock);
                    SyncUiFromLive();
                    SetStatusText(wantHp ? L"Switched live to [Headphones] profile." : L"Switched live to [Audio] HomeTheater profile.");
                } else {
                    SetStatusText(wantHp ? L"OutputMode locked to Headphones (kept current sliders)." : L"OutputMode locked to HomeTheater (kept current sliders).");
                }
            } else {
                SetStatusText(L"OutputMode set to Auto (save & restart to re-detect endpoint).");
            }
            return 0;
        }
        if (id == ID_CMB_DIALOGUE_BUS && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendDlgItemMessageW(hwnd, ID_CMB_DIALOGUE_BUS, CB_GETCURSEL, 0, 0));
            g_dialogueBusMode = (sel == 1) ? DialogueBusMode::Front3 : (sel == 2 ? DialogueBusMode::Center : DialogueBusMode::Game);
            if (g_akSetBusConfig) {
                uint32_t cfg = (g_dialogueBusMode == DialogueBusMode::Center) ? 0x00004101u :
                               (g_dialogueBusMode == DialogueBusMode::Front3) ? 0x00007103u : 0x00000000u;
                g_akSetBusConfig("VO", cfg);
                SetStatusText(L"Applied DialogueBusMode live to Wwise VO bus.");
            } else {
                SetStatusText(L"DialogueBusMode updated (save & restart to apply at WwiseInit).");
            }
            return 0;
        }
        if (id >= ID_PRESET_FAITHFUL && id <= ID_PRESET_HEADPHONES) {
            ApplyPreset(id);
            return 0;
        }
        if (id == ID_BTN_SAVE) { SaveToIni(); return 0; }
        if (id == ID_BTN_RELOAD) { ReloadFromIni(); return 0; }
        if (id == ID_BTN_HIDE) { ToggleVisible(); return 0; }
        bool checked = IsDlgButtonChecked(hwnd, id) == BST_CHECKED;
        if (id == ID_CHK_ELEV)        { g_elevationLift = checked; return 0; }
        if (id == ID_CHK_CLOSE_FOCUS) { g_closeFrontFocus = checked; return 0; }
        if (id == ID_CHK_PCM_SUR)     { g_pcmSurroundBalance = checked; return 0; }
        if (id == ID_CHK_SMOOTH)      { g_smoothTurns = checked; return 0; }
        if (id == ID_CHK_LIMITER)     { g_softLimiter = checked; return 0; }
        if (id == ID_CHK_NEARFIELD)   { diag::nearField = checked; return 0; }
        if (id == ID_CHK_CAM_PAN)     { SetListenerPatchesLive(checked, g_kratosObstructionListener); return 0; }
        if (id == ID_CHK_KRATOS_OBS)  { SetListenerPatchesLive(g_cameraPanningListener, checked); return 0; }
        if (id == ID_CHK_FIX_HT_DYN)  { g_fixHomeTheaterDyn = checked; SetStatusText(L"FixHomeTheaterDynamicObjects* updated (save & restart to apply)."); return 0; }
        if (id == ID_CHK_LOGFILE)     { g_logEnabled = checked; SetStatusText(checked ? L"LogFile enabled live." : L"LogFile disabled live."); return 0; }
        if (id == ID_CHK_DIAG_TSV)    { g_diagTsvWanted = checked; SetStatusText(L"DialogueDiagnostics* TSV updated (save & restart to apply)."); return 0; }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

DWORD WINAPI UiThread(LPVOID)
{
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    g_diagTsvWanted = GetPrivateProfileIntW(L"Debug", L"DialogueDiagnostics", 0, g_iniPath) != 0;

    // Compute DPI + resolution-aware UI scale so the overlay is crisp and readable on 1080p, 1440p, and 4K TVs.
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    float dpiScale = 1.0f;
    if (HDC hdc = GetDC(nullptr)) {
        int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        if (dpi > 0) dpiScale = static_cast<float>(dpi) / 96.0f;
        ReleaseDC(nullptr, hdc);
    }
    float resScale = (screenH > 0) ? (static_cast<float>(screenH) / 1080.0f) : 1.0f;
    float uiScale = std::max(dpiScale, resScale * 0.90f);
    constexpr int kBaseW = 540;
    constexpr int kBaseH = 732;
    if (screenH > 0) {
        float maxScale = (static_cast<float>(screenH) * 0.88f) / static_cast<float>(kBaseH + 40);
        if (uiScale > maxScale) uiScale = maxScale;
    }
    uiScale = std::clamp(uiScale, 1.0f, 2.5f);
    auto S = [uiScale](int px) { return static_cast<int>(std::lround(px * uiScale)); };

    g_bgBrush   = CreateSolidBrush(RGB(26, 28, 34));
    g_ctrlBrush = CreateSolidBrush(RGB(38, 42, 50));
    g_font      = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_fontBold  = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = g_bgBrush;
    wc.lpszClassName = L"GoWRAudioFixOverlayWnd";
    RegisterClassExW(&wc);

    DWORD style   = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_BORDER;
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    RECT rc{ 0, 0, S(kBaseW), S(kBaseH) };
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;
    int sx = (screenW - winW) / 2;
    int sy = (screenH - winH) / 2;

    g_hwnd = CreateWindowExW(
        exStyle,
        wc.lpszClassName,
        L"GoWRAudioFix v2.15 — Live Audio Overlay (F10 to toggle)",
        style,
        sx, sy, winW, winH, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_hwnd) return 0;

    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        using FnDwmSetAttr = HRESULT (WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        if (auto fn = reinterpret_cast<FnDwmSetAttr>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) {
            BOOL dark = TRUE;
            fn(g_hwnd, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
        }
        FreeLibrary(dwm);
    }

    auto makeCtrl = [&](const wchar_t* cls, const wchar_t* txt, DWORD cStyle, int x, int y, int w, int h, int id, bool bold = false) {
        HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | cStyle,
                                 S(x), S(y), S(w), S(h), g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), wc.hInstance, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(bold ? g_fontBold : g_font), TRUE);
        return c;
    };

    int y = 10;
    makeCtrl(L"STATIC", L"Presets (instant live apply):", 0, 14, y, 260, 18, 0, true);
    y += 22;
    makeCtrl(L"BUTTON", L"Faithful (PCM)", BS_PUSHBUTTON,  14, y, 122, 28, ID_PRESET_FAITHFUL);
    makeCtrl(L"BUTTON", L"Balanced",       BS_PUSHBUTTON, 142, y, 122, 28, ID_PRESET_BALANCED);
    makeCtrl(L"BUTTON", L"Directional",    BS_PUSHBUTTON, 270, y, 122, 28, ID_PRESET_DIRECTIONAL);
    makeCtrl(L"BUTTON", L"Headphones",     BS_PUSHBUTTON, 398, y, 128, 28, ID_PRESET_HEADPHONES);
    y += 36;

    makeCtrl(L"STATIC", L"Output Mode:", 0, 14, y + 4, 92, 18, 0);
    HWND cmbOut = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 108, y, 140, 120, ID_CMB_OUTPUT_MODE);
    SendMessageW(cmbOut, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto"));
    SendMessageW(cmbOut, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"HomeTheater"));
    SendMessageW(cmbOut, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Headphones"));

    makeCtrl(L"STATIC", L"Dialogue Bus:", 0, 264, y + 4, 92, 18, 0);
    HWND cmbBus = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 360, y, 166, 120, ID_CMB_DIALOGUE_BUS);
    SendMessageW(cmbBus, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Game (3D Natural)"));
    SendMessageW(cmbBus, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Front3 (3.0)"));
    SendMessageW(cmbBus, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Center (1.0 Mono)"));
    y += 32;

    for (int i = 0; i < kNumSliders; ++i) {
        makeCtrl(L"STATIC", kSliders[i].label, 0, 14, y + 3, 178, 18, 0);
        HWND sl = makeCtrl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS, 196, y, 250, 22, ID_SLIDER_BASE + i);
        SendMessageW(sl, TBM_SETRANGE, TRUE, MAKELPARAM(kSliders[i].minTick, kSliders[i].maxTick));
        makeCtrl(L"STATIC", L"0.0", SS_RIGHT, 450, y + 3, 76, 18, ID_VAL_BASE + i, true);
        y += 26;
    }

    y += 6;
    makeCtrl(L"BUTTON", L"Elevation Lift (Overhead >13 deg)", BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_ELEV);
    makeCtrl(L"BUTTON", L"Close Front Focus (Blades)",     BS_AUTOCHECKBOX, 274, y, 252, 20, ID_CHK_CLOSE_FOCUS);
    y += 23;
    makeCtrl(L"BUTTON", L"PCM Surround Balance (SL/BR)",   BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_PCM_SUR);
    makeCtrl(L"BUTTON", L"Smooth Camera Turns",            BS_AUTOCHECKBOX, 274, y, 252, 20, ID_CHK_SMOOTH);
    y += 23;
    makeCtrl(L"BUTTON", L"Soft Peak Limiter",              BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_LIMITER);
    makeCtrl(L"BUTTON", L"Companion NearField",            BS_AUTOCHECKBOX, 274, y, 252, 20, ID_CHK_NEARFIELD);
    y += 23;
    makeCtrl(L"BUTTON", L"Camera Panning Listener",        BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_CAM_PAN);
    makeCtrl(L"BUTTON", L"Kratos Obstruction (No Muffle)", BS_AUTOCHECKBOX, 274, y, 252, 20, ID_CHK_KRATOS_OBS);
    y += 23;
    makeCtrl(L"BUTTON", L"Fix HomeTheater Dyn Objects*",   BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_FIX_HT_DYN);
    makeCtrl(L"BUTTON", L"Write GoWRAudioLog.log",         BS_AUTOCHECKBOX, 274, y, 252, 20, ID_CHK_LOGFILE);
    y += 23;
    makeCtrl(L"BUTTON", L"Dialogue TSV Diagnostics*",      BS_AUTOCHECKBOX,  14, y, 250, 20, ID_CHK_DIAG_TSV);
    y += 28;

    makeCtrl(L"BUTTON", L"Save to GoWRAudioFix.ini", BS_PUSHBUTTON,  14, y, 210, 30, ID_BTN_SAVE, true);
    makeCtrl(L"BUTTON", L"Reload INI",               BS_PUSHBUTTON, 234, y, 138, 30, ID_BTN_RELOAD);
    makeCtrl(L"BUTTON", L"Hide (F10)",               BS_PUSHBUTTON, 382, y, 144, 30, ID_BTN_HIDE);
    y += 36;

    makeCtrl(L"STATIC", L"Press F10 anytime in-game to toggle. (* items apply on restart)", 0, 14, y, 512, 20, ID_STATUS);

    SyncUiFromLive();
    bool hkOk = RegisterHotKey(g_hwnd, kHotkeyId, 0, VK_F10) != 0;
    LogLine("[Overlay] Ready (F10 hotkey=%s scale=%.2fx screen=%dx%d)", hkOk ? "OK" : "FAILED", uiScale, screenW, screenH);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && g_visible) {
            ToggleVisible();
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnregisterHotKey(g_hwnd, kHotkeyId);
    return 0;
}

void Start()
{
    g_overlayEnabled = GetPrivateProfileIntW(L"Overlay", L"Enabled", 1, g_iniPath) != 0;
    if (!g_overlayEnabled) return;
    g_thread = CreateThread(nullptr, 0, UiThread, nullptr, 0, nullptr);
}

void Stop()
{
    if (g_hwnd) {
        PostMessageW(g_hwnd, WM_QUIT, 0, 0);
    }
    if (g_thread) {
        WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
}

} // namespace overlay
