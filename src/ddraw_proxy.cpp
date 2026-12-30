// Commandos2-ModernPatch - proxy ddraw.dll for Commandos 2: Men of Courage
// (Steam build of Comm2.exe, fixed base 0x400000)
//
// Decouples rendering from the 25 Hz game logic:
//   * the game loop still runs exactly one logic tick every 1000/25 ms,
//   * between ticks the scene is re-rendered as often as allowed (MaxFps),
//   * while rendering, cameras and moving objects are temporarily placed at
//     positions interpolated between the previous and the current tick, then
//     restored, so game logic never sees them.
// Also: smooth cursor/inventory dragging, menus, configurable HD resolution,
// full-screen pause menu, optional cnc-ddraw backend (no display mode switches).
//
// Config: Commandos2-ModernPatch.ini next to Comm2.exe, or the in-game settings
// menu (Ctrl+Shift+F10). See README.md and docs/TECHNICAL.md.

#define MOD_NAME "Commandos2-ModernPatch"   // ini/log/folder name in the game directory
#define MOD_VERSION "1.5.3"

#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <ctype.h>
#include <xmmintrin.h>
#include <intrin.h>
#include <string>

#pragma comment(lib, "winmm.lib")

// ---------------------------------------------------------------------------
// DirectDraw forwarding
// ---------------------------------------------------------------------------
static HMODULE g_realDDraw = nullptr;
typedef HRESULT(WINAPI* PFN_DirectDrawCreate)(GUID*, void**, IUnknown*);
static PFN_DirectDrawCreate g_realDirectDrawCreate = nullptr;
static bool g_useCnc = false;    // set from config before the first load
static char g_modDir[MAX_PATH];  // <game>\Commandos2-ModernPatch

static void Log(const char* fmt, ...);

// Loads the DirectDraw implementation we forward to: cnc-ddraw from
// <game>\Commandos2-ModernPatch\cnc-ddraw (borderless, scaled, no display mode switches) when
// enabled and present, otherwise the system ddraw.dll.
static void LoadRealDDraw()
{
    if (g_realDDraw) return;
    char path[MAX_PATH];
    if (g_useCnc) {
        char ini[MAX_PATH];
        sprintf_s(path, "%s\\cnc-ddraw\\ddraw.dll", g_modDir);
        sprintf_s(ini, "%s\\cnc-ddraw\\ddraw.ini", g_modDir);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
            SetEnvironmentVariableA("CNC_DDRAW_CONFIG_FILE", ini);
            g_realDDraw = LoadLibraryA(path);
            Log("cnc-ddraw %s\n", g_realDDraw ? "loaded" : "FAILED to load, using system ddraw");
        } else {
            Log("cnc-ddraw not found at %s, using system ddraw\n", path);
        }
    }
    if (!g_realDDraw) {
        GetSystemDirectoryA(path, MAX_PATH);  // SysWOW64 via redirection for 32-bit
        strcat_s(path, "\\ddraw.dll");
        g_realDDraw = LoadLibraryA(path);
    }
    if (g_realDDraw)
        g_realDirectDrawCreate = (PFN_DirectDrawCreate)GetProcAddress(g_realDDraw, "DirectDrawCreate");
}

extern "C" HRESULT WINAPI Proxy_DirectDrawCreate(GUID* guid, void** out, IUnknown* outer)
{
    LoadRealDDraw();
    if (!g_realDirectDrawCreate) return E_FAIL;
    return g_realDirectDrawCreate(guid, out, outer);
}

// ---------------------------------------------------------------------------
// Logging / config
// ---------------------------------------------------------------------------
static FILE* g_log = nullptr;
static char g_dir[MAX_PATH];

static void Log(const char* fmt, ...)
{
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}

struct Config {
    bool enabled = true;
    bool camera = true;
    bool objects = true;
    bool mouse = true;
    int hdW = 1920, hdH = 1080;   // resolution used for the game's HD video mode
    int pauseScale = 1;           // 0 = centred 640x480, 1 = stretched full screen, 2 = fit height (4:3)
    bool hdMenus = true;          // pause menu & briefing in game resolution (centred)
    bool menus = true;            // extra frames in menus (smooth cursor)
    bool cnc = true;              // use bundled cnc-ddraw (borderless, no mode switches)
    int maxFps = 0;        // 0 = monitor refresh rate
    int debug = 0;          // 1 = stats, 2 = + automatic memory diagnostics
    bool cheats = false;          // cheat keys active without typing the password
    bool enemyView = false;       // right click = the eye cursor (Tab) and a left click
    float uiScale = 0.0f;         // interface scale in the mission, 0 = auto (screen height / 720), 1 = off
} g_cfg;

// MaxFps setting -> frame rate: 0 = monitor refresh rate, clamped to 25..1000.
static int ResolveMaxFps(int v)
{
    if (v <= 0) {
        HDC dc = GetDC(nullptr);
        int hz = GetDeviceCaps(dc, VREFRESH);
        ReleaseDC(nullptr, dc);
        v = (hz > 1) ? hz : 60;
    }
    return v < 25 ? 25 : v > 1000 ? 1000 : v;
}

static void LoadConfig()
{
    char ini[MAX_PATH];
    sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
    // GetPrivateProfile* does not understand a UTF-8 byte order mark (added by some
    // editors): the section header would not match and every setting would fall
    // back to its default. Strip it.
    FILE* f = nullptr;
    if (fopen_s(&f, ini, "rb") == 0 && f) {
        std::string data;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
        fclose(f);
        if (data.size() >= 3 && (uint8_t)data[0] == 0xEF && (uint8_t)data[1] == 0xBB && (uint8_t)data[2] == 0xBF) {
            FILE* w = nullptr;
            if (fopen_s(&w, ini, "wb") == 0 && w) { fwrite(data.data() + 3, 1, data.size() - 3, w); fclose(w); }
        }
    }
    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        WritePrivateProfileStringA(MOD_NAME,"Enabled", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"Camera", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"Objects", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"Mouse", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"HDResolution", "1920x1080", ini);
        WritePrivateProfileStringA(MOD_NAME,"CncDDraw", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"Menus", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"HDMenus", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"PauseMenuScale", "1", ini);
        WritePrivateProfileStringA(MOD_NAME,"MaxFps", "0", ini);
        WritePrivateProfileStringA(MOD_NAME,"Cheats", "0", ini);
        WritePrivateProfileStringA(MOD_NAME,"Debug", "0", ini);
    }
    g_cfg.enabled = GetPrivateProfileIntA(MOD_NAME,"Enabled", 1, ini) != 0;
    g_cfg.camera = GetPrivateProfileIntA(MOD_NAME,"Camera", 1, ini) != 0;
    g_cfg.objects = GetPrivateProfileIntA(MOD_NAME,"Objects", 1, ini) != 0;
    g_cfg.mouse = GetPrivateProfileIntA(MOD_NAME,"Mouse", 1, ini) != 0;
    char res[32];
    g_cfg.cnc = GetPrivateProfileIntA(MOD_NAME,"CncDDraw", 1, ini) != 0;
    g_cfg.menus = GetPrivateProfileIntA(MOD_NAME,"Menus", 1, ini) != 0;
    g_cfg.hdMenus = GetPrivateProfileIntA(MOD_NAME,"HDMenus", 1, ini) != 0;
    g_cfg.pauseScale = GetPrivateProfileIntA(MOD_NAME,"PauseMenuScale", 1, ini);
    GetPrivateProfileStringA(MOD_NAME,"HDResolution", "1920x1080", res, sizeof(res), ini);
    if (sscanf_s(res, "%dx%d", &g_cfg.hdW, &g_cfg.hdH) != 2 || g_cfg.hdW < 640 || g_cfg.hdH < 480 ||
        g_cfg.hdW > 7680 || g_cfg.hdH > 4320) { g_cfg.hdW = 1280; g_cfg.hdH = 720; }
    g_cfg.maxFps = GetPrivateProfileIntA(MOD_NAME,"MaxFps", 0, ini);
    g_cfg.debug = GetPrivateProfileIntA(MOD_NAME,"Debug", 0, ini);
    g_cfg.cheats = GetPrivateProfileIntA(MOD_NAME,"Cheats", 0, ini) != 0;
    g_cfg.enemyView = GetPrivateProfileIntA(MOD_NAME,"RightClickEnemyView", 0, ini) != 0;
    {
        char ui[32];
        GetPrivateProfileStringA(MOD_NAME, "UIScale", "0", ui, sizeof(ui), ini);
        g_cfg.uiScale = (float)atof(ui);
    }
    g_cfg.maxFps = ResolveMaxFps(g_cfg.maxFps);
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
static double g_qpcToMs = 0.0;
static double NowMs()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * g_qpcToMs;
}

static void WaitUntil(double targetMs)
{
    for (;;) {
        double rem = targetMs - NowMs();
        if (rem <= 0) return;
        if (rem > 2.0) Sleep((DWORD)(rem - 1.5));
        else YieldProcessor();
    }
}

// ---------------------------------------------------------------------------
// Game addresses (Comm2.exe, Steam build)
// ---------------------------------------------------------------------------
namespace addr {
    // WinMain loop call sites
    static uintptr_t Site_Update    = 0x405239;  // call CJuego::Update       (0x7956f0)
    static uintptr_t Site_Frame     = 0x40529b;  // call CJuego::Frame(canvas) (0x792e10)
    static uintptr_t Site_EndIter   = 0x40535c;  // call CCanvas::Reset        (0x7cacd0)

    static uintptr_t Update         = 0x7956f0;
    static uintptr_t Frame          = 0x792e10;
    static uintptr_t CanvasInit     = 0x7caf00;  // thiscall(canvas, surfInfo*)
    static uintptr_t CanvasReset    = 0x7cacd0;  // thiscall(canvas)
    static uintptr_t VideoLock      = 0x7cde80;  // thiscall(video, lockInfo*)
    static uintptr_t VideoUnlock    = 0x7cdf00;  // thiscall(video, lockInfo*)
    static uintptr_t VideoPresent   = 0x7ce430;  // thiscall(video, vblankWaits)

    // WinMain stack frame layout (offsets from WinMain's esp inside the loop)
    static int WM_LockInfo  = 0x14;
    static int WM_NoDraw    = 0x1b;
    static int WM_Canvas    = 0x44;
    static int WM_Video     = 0x5c;
    static int WM_HaveVideo = 0x68;
    static int WM_SurfInfo  = 0xe8;

    // Globals
    static uintptr_t G_Juego        = 0xBCBAD4;  // CJuego*
    static uintptr_t G_Mision       = 0xBD57EC;  // current mission*
    static uintptr_t G_FrameAdapt   = 0xBB432C;  // byte: adaptive frame skipping active
    static uintptr_t G_DrewFrame    = 0xBB432D;  // byte: this iteration was drawn
    static uintptr_t G_SkipPresent  = 0xBD57E4;  // byte
    constexpr float     DefaultFps     = 25.0f;
    static uintptr_t PollCursorPos  = 0x402e00;  // cdecl void(): cursor sprite <- system cursor
    static uintptr_t GetScreen      = 0x790f40;  // CJuego::GetScreen, thiscall() -> current screen (CMA*)
    static uintptr_t VT_Briefing    = 0xB1333C;  // CMABriefing
    static uintptr_t VT_BriefingRed = 0xB133EC;  // CMABriefingRed
    static uintptr_t G_Video        = 0xC15BDC;  // video object*

    // CJuego fields
    constexpr int J_State        = 0x2c;   // current screen index
    constexpr int J_Transition   = 0xec;   // 1/2 = transition in progress
    constexpr int J_FpsLimited   = 0xc4;   // byte: frame limiter active
    // Mission fields
    constexpr int M_TargetFps    = 0x5b0;  // int, 25
    constexpr int M_TickCount    = 0x5a4;

    // CVentanaVisorMundo (world viewer window)
    static uintptr_t VT_VisorMundo = 0xAF37C4;
    constexpr int VT_VisorMundo_Draw  = 2;      // thiscall(canvas) ret 4
    constexpr int VM_Camera           = 0xdc;
    // Camera object
    constexpr int CAM_X    = 0x68;   // float, world origin x
    constexpr int CAM_Y    = 0x6c;   // float, world origin y
    constexpr int CAM_Zoom = 0x74;   // float, scale
}

template <class T> static inline T& At(uintptr_t base, int off) { return *(T*)(base + off); }

// thiscall function types emulated via fastcall (ecx=this, edx=dummy, rest on stack)
typedef void(__fastcall* PFN_Void0)(void* self, void* edx);
typedef int(__fastcall* PFN_Int1)(void* self, void* edx, void* arg);
typedef void(__fastcall* PFN_Void1)(void* self, void* edx, void* arg);

static PFN_Void0 Game_Update       = (PFN_Void0)addr::Update;
static PFN_Void1 Game_Frame        = (PFN_Void1)addr::Frame;
static PFN_Int1  Game_CanvasInit   = (PFN_Int1)addr::CanvasInit;
static PFN_Void0 Game_CanvasReset  = (PFN_Void0)addr::CanvasReset;
static PFN_Int1  Game_VideoLock    = (PFN_Int1)addr::VideoLock;
static PFN_Int1  Game_VideoUnlock  = (PFN_Int1)addr::VideoUnlock;
static PFN_Int1  Game_VideoPresent = (PFN_Int1)addr::VideoPresent;
static PFN_Void1 Game_VisorDraw    = nullptr;  // original vtable entry

// ---------------------------------------------------------------------------
// Patching helpers
// ---------------------------------------------------------------------------
// Redirects a call or jmp rel32 at 'site' (currently going to expectedTarget).
static bool PatchBranch(uintptr_t site, uintptr_t expectedTarget, void* newTarget)
{
    if (!site || !expectedTarget) { Log("patch: address not known for this game version\n"); return false; }
    uint8_t* p = (uint8_t*)site;
    if (p[0] != 0xE8 && p[0] != 0xE9) { Log("patch @%08X: not a call/jmp (%02X)\n", (unsigned)site, p[0]); return false; }
    uintptr_t cur = site + 5 + *(int32_t*)(p + 1);
    if (cur != expectedTarget) { Log("patch @%08X: unexpected target %08X\n", (unsigned)site, (unsigned)cur); return false; }
    DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    *(int32_t*)(p + 1) = (int32_t)((uintptr_t)newTarget - (site + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return true;
}

static void* PatchVtable(uintptr_t vtable, int index, void* newFn)
{
    void** slot = (void**)(vtable + index * 4);
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    void* prev = *slot;
    *slot = newFn;
    VirtualProtect(slot, 4, old, &old);
    return prev;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
static bool   g_gog = false;        // GOG / original 2001 build (see UseGogAddresses)
static bool   g_active = true;       // smoothing on (Enabled, settings menu)
static uint32_t g_tick = 0;          // incremented after each logic update while in game
static double g_tickTime = 0.0;      // scheduled time of the current tick
static double g_tickInterval = 40.0; // ms
static bool   g_inGame = false;
static bool   g_inMenu = false;      // menu-type screen with extra frames (cursor only)
static float  g_alpha = 1.0f;        // interpolation factor used by viewer draws
static bool   g_interpolating = false;
static uintptr_t g_lastMission = 0;

// stats
static double g_statStart = 0.0;
static int g_statFrames = 0, g_statTicks = 0;

// Camera rotation (interiors, LAlt + middle mouse button): angle at cam+0x28 as a
// fraction of a full turn (2^32 = 360 degrees); the projection matrix at cam+0x38
// (see 0x7e1c60): x = c*px + s*py + T0 (+0x5C), y = r*px + q*py + r3z*pz + T1 (+0x60)
// with c,s = +0x38/+0x3C, row 2 = (s*kA, -c*kA) at +0x44/+0x48, row 3 = (s*kB, -c*kB)
// at +0x50/+0x54, z column +0x40/+0x4C/+0x58 (tilt; changes when peeking up/down);
// screen = (proj - pos) * scale (+0x70).
struct CamRot {
    uint32_t bam;
    float m[9];         // +0x38 +0x3C +0x44 +0x48 +0x50 +0x54 +0x40 +0x4C +0x58
    float pos[2], scale, t[2];
};
static const int kRotOffs[9] = { 0x38, 0x3c, 0x44, 0x48, 0x50, 0x54, 0x40, 0x4c, 0x58 };

struct CamState {
    uintptr_t cam;
    uint32_t tick;      // g_tick when 'cur' was captured
    float prev[3];
    float cur[3];
    CamRot rprev, rcur;
};
static CamState g_cams[16];
static int g_camCount = 0;

static void ResetObjs();
static void ResetCams() { g_camCount = 0; ResetObjs(); }

static CamState* GetCamState(uintptr_t cam)
{
    for (int i = 0; i < g_camCount; i++)
        if (g_cams[i].cam == cam) return &g_cams[i];
    if (g_camCount == _countof(g_cams)) g_camCount = 0;  // overflow: start over
    CamState* s = &g_cams[g_camCount++];
    s->cam = cam;
    s->tick = 0xFFFFFFFF;
    return s;
}

// Current screen object (CMA*): CJuego::GetScreen at 0x790f40 (thiscall, no args).
static uintptr_t CurrentScreen(uintptr_t juego)
{
    typedef uintptr_t(__fastcall* PFN_GetScreen)(void* self, void* edx);
    return ((PFN_GetScreen)addr::GetScreen)((void*)juego, nullptr);
}

// Screens whose animations advance per draw call and are not handled yet:
// briefings (map fly-over camera).
static bool IsExcludedScreen(uintptr_t screen)
{
    if (!screen) return true;
    uintptr_t vt = *(uintptr_t*)screen;
    return vt == addr::VT_Briefing || vt == addr::VT_BriefingRed;
}

// Menus, pause menu etc.: any stable screen other than mission/inventory.
static bool IsMenuScreen()
{
    uintptr_t juego = *(uintptr_t*)addr::G_Juego;
    if (!juego) return false;
    int state = At<int>(juego, addr::J_State);
    if (state <= 0 || state > 19 || state == 1 || state == 7) return false;
    int tr = At<int>(juego, addr::J_Transition);
    if (tr == 1 || tr == 2) return false;
    return !IsExcludedScreen(CurrentScreen(juego));
}

static bool IsInGame()
{
    uintptr_t juego = *(uintptr_t*)addr::G_Juego;
    uintptr_t mision = *(uintptr_t*)addr::G_Mision;
    if (!juego || !mision) return false;
    int state = At<int>(juego, addr::J_State);
    if (state != 1 && state != 7) return false;   // 1 = mission, 7 = inventory (CMAInventario)
    int tr = At<int>(juego, addr::J_Transition);
    if (tr == 1 || tr == 2) return false;
    return true;
}

static float TargetFps()
{
    uintptr_t mision = *(uintptr_t*)addr::G_Mision;
    if (mision) {
        int f = At<int>(mision, addr::M_TargetFps);
        if (f > 0 && f <= 1000) return (float)f;
    }
    return addr::DefaultFps;
}

// ---------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------

static volatile uint8_t g_inExtraFrame = 0;

static void DumpBmp(const char* name, const uint16_t* src, int w, int h, int pitchPx, bool is555);
static void UiAfterViewer(void* canvas);
// World viewer draw: render with an interpolated camera, then restore it.
static void __fastcall Hook_VisorDraw(void* self, void* edx, void* canvas)
{
    uintptr_t viewer = (uintptr_t)self;
    uintptr_t cam = At<uintptr_t>(viewer, addr::VM_Camera);
    // Main view (at least half the screen wide) vs small viewers (peeking through a
    // door): the latter turn around a point that is not the view centre.
    int surfW = 0;
    if (canvas) { uintptr_t sf = *(uintptr_t*)canvas; if (sf) surfW = At<int>(sf, 0x10); }
    const bool mainView = surfW > 0 && At<int>(viewer, 0x3c) * 2 >= surfW;
    if (!g_interpolating || !g_cfg.camera || !cam) {
        Game_VisorDraw(self, edx, canvas);
        if (mainView) UiAfterViewer(canvas);
        return;
    }

    float* c = (float*)(cam + addr::CAM_X);
    float actual[3] = { At<float>(cam, addr::CAM_X), At<float>(cam, addr::CAM_Y), At<float>(cam, addr::CAM_Zoom) };

    CamRot rnow;
    rnow.bam = At<uint32_t>(cam, 0x28);
    for (int i = 0; i < 9; i++) rnow.m[i] = At<float>(cam, kRotOffs[i]);
    rnow.pos[0] = actual[0]; rnow.pos[1] = actual[1];
    rnow.scale = At<float>(cam, 0x70);
    rnow.t[0] = At<float>(cam, 0x5c); rnow.t[1] = At<float>(cam, 0x60);

    CamState* s = GetCamState(cam);
    if (s->tick != g_tick) {
        if (s->tick == 0xFFFFFFFF || s->tick + 1 != g_tick) {
            memcpy(s->prev, actual, sizeof(actual));  // first sight / missed ticks: no interpolation
            s->rprev = rnow;
        } else {
            memcpy(s->prev, s->cur, sizeof(actual));
            s->rprev = s->rcur;
        }
        memcpy(s->cur, actual, sizeof(actual));
        s->rcur = rnow;
        s->tick = g_tick;
        // Large jumps (centering on a unit, switching views): snap.
        float dx = s->cur[0] - s->prev[0], dy = s->cur[1] - s->prev[1];
        float zoomRatio = s->cur[2] / (s->prev[2] != 0 ? s->prev[2] : 1.0f);
        // A turn of 45 degrees or more in one tick is a view switch, not an animation:
        // on outdoor maps Alt + left / right mouse button turns the view by 90 degrees
        // at once and moves the camera with it. Snap the position too, otherwise the
        // already turned map slides for one tick.
        const int32_t turn = (int32_t)(s->rcur.bam - s->rprev.bam);
        const bool viewSwitch = turn <= -0x20000000 || turn >= 0x20000000;
        if (dx * dx + dy * dy > 300.0f * 300.0f || zoomRatio > 1.5f || zoomRatio < 0.66f || viewSwitch) {
            memcpy(s->prev, s->cur, sizeof(actual));
            s->rprev = s->rcur;
        }
    }

    float a = g_alpha;
    float wantZoom = s->prev[2] + (s->cur[2] - s->prev[2]) * a;
    At<float>(cam, addr::CAM_X) = s->prev[0] + (s->cur[0] - s->prev[0]) * a;
    At<float>(cam, addr::CAM_Y) = s->prev[1] + (s->cur[1] - s->prev[1]) * a;
    // Zoom: +0x74 is world units per screen pixel, screen = (world - pos) / zoom. A
    // change of zoom and position between two ticks is a scaling around one fixed
    // screen point S (per axis: S = (pos1 - pos0) / (zoom0 - zoom1)) showing world
    // point A = pos0 + S * zoom0. Interpolate the zoom geometrically (constant zoom
    // speed) and place the camera so that A stays at S, instead of interpolating
    // position and zoom independently (which makes the picture wobble).
    {
        const float z0 = s->prev[2], z1 = s->cur[2];
        if (z0 > 0 && z1 > 0 && fabsf(z1 - z0) > 1e-4f * z0) {
            const double z = z0 * pow((double)z1 / z0, (double)a);
            for (int i = 0; i < 2; i++) {
                const double S = ((double)s->cur[i] - s->prev[i]) / ((double)z0 - z1);
                const double A = s->prev[i] + S * z0;
                At<float>(cam, i ? addr::CAM_Y : addr::CAM_X) = (float)(A - S * z);
            }
            wantZoom = (float)z;
        }
    }
    At<float>(cam, addr::CAM_Zoom) = wantZoom;
    // The draw does not use the zoom itself but values derived from it once per tick
    // (see the camera setup at 0x7ebfff): +0x70 = 1 / zoom (screen pixels per world
    // unit) and the view size +0x94/+0x98 = window size (+0x80/+0x84, ints) * zoom.
    // Set them for the interpolated zoom too, otherwise the scale only changes per tick.
    const float saved70 = At<float>(cam, 0x70), saved94 = At<float>(cam, 0x94), saved98 = At<float>(cam, 0x98);
    float want70 = saved70, want94 = saved94, want98 = saved98;
    bool zoomDerived = false;
    uintptr_t bgObj = 0;
    float bgSaved[3] = {}, bgWant[3] = {};
    if (wantZoom > 0 && wantZoom != actual[2]) {
        want70 = 1.0f / wantZoom;
        want94 = (float)At<int>(cam, 0x80) * wantZoom;
        want98 = (float)At<int>(cam, 0x84) * wantZoom;
        At<float>(cam, 0x70) = want70; At<float>(cam, 0x94) = want94; At<float>(cam, 0x98) = want98;
        zoomDerived = true;
        // The map background (cam+0x10C, drawn if byte cam+0x108) keeps its own copy
        // of the scale, set per tick by the camera's background update 0x7e74c0 /
        // 0x857d20: +0x24 = 1 / bitmap level scale, +0x28 = camera scale, +0x2C =
        // +0x28 * +0x24 (drawing scale), +0x30 = 1 / +0x2C. Set the drawing scale for
        // the interpolated view and restore it after the draw (calling the game's
        // update every frame would also reload map tiles).
        bgObj = At<uint8_t>(cam, 0x108) ? At<uintptr_t>(cam, 0x10c) : 0;
        if (bgObj && At<uint8_t>(bgObj, 0) && At<float>(bgObj, 0x24) > 0) {
            bgSaved[0] = At<float>(bgObj, 0x28); bgSaved[1] = At<float>(bgObj, 0x2c); bgSaved[2] = At<float>(bgObj, 0x30);
            const float f2c = want70 * At<float>(bgObj, 0x24);
            bgWant[0] = want70; bgWant[1] = f2c; bgWant[2] = f2c > 0 ? 1.0f / f2c : 0.0f;
            At<float>(bgObj, 0x28) = bgWant[0]; At<float>(bgObj, 0x2c) = bgWant[1]; At<float>(bgObj, 0x30) = bgWant[2];
        } else {
            bgObj = 0;
        }
    }

    // Rotation / tilt between the two ticks: interpolate the angle and the tilt; in
    // the main view keep the ground point in the middle of the view in place (the
    // game rotates around it), elsewhere interpolate the position linearly.
    float wantX = At<float>(cam, addr::CAM_X), wantY = At<float>(cam, addr::CAM_Y);
    bool rotated = false;
    float wroteM0 = 0, wroteM2 = 0;
    const int32_t dBam = (int32_t)(s->rcur.bam - s->rprev.bam);
    const bool matrixChanged = dBam != 0 || memcmp(s->rprev.m, s->rcur.m, sizeof(s->rcur.m)) != 0;
    if (matrixChanged && dBam > -0x20000000 && dBam < 0x20000000 && s->rprev.scale == s->rcur.scale &&
        s->rcur.scale > 0 && s->prev[2] == s->cur[2]) {
        const CamRot& p0 = s->rprev; const CamRot& p1 = s->rcur;
        auto kOf = [](const CamRot& r, int i) { return r.m[i] * r.m[1] - r.m[i + 1] * r.m[0]; };  // s*k*s + c*k*c
        const float kA0 = kOf(p0, 2), kB0 = kOf(p0, 4), kA1 = kOf(p1, 2), kB1 = kOf(p1, 4);
        uint32_t bam = p0.bam + (uint32_t)(int32_t)((double)dBam * a);
        double th = bam * (6.283185307179586 / 4294967296.0);
        float c = (float)cos(th), sn = (float)sin(th);
        if (dBam == 0) { c = p1.m[0]; sn = p1.m[1]; }   // tilt only: keep the exact game values
        const float kA = kA0 + (kA1 - kA0) * a, kB = kB0 + (kB1 - kB0) * a;
        float m[9] = { c, sn, sn * kA, -c * kA, sn * kB, -c * kB,
                       p0.m[6] + (p1.m[6] - p0.m[6]) * a, p0.m[7] + (p1.m[7] - p0.m[7]) * a,
                       p0.m[8] + (p1.m[8] - p0.m[8]) * a };
        At<uint32_t>(cam, 0x28) = bam;
        for (int i = 0; i < 9; i++) At<float>(cam, kRotOffs[i]) = m[i];
        wroteM0 = m[0]; wroteM2 = m[2];
        // Keep in place the ground point W that the game's own change from tick to
        // tick leaves in place: with ground rows R = [[c, s], [r, q]] (+0x38/+0x3C,
        // +0x50/+0x54) and screen = (R W + T - pos) * scale, W solves
        // (R0 - R1) W = pos0 - pos1 + T1 - T0. The game may turn around the view
        // centre or another point (Alt + mouse buttons); this finds it either way.
        // Without a usable solution (no real turn, near-horizontal view) the position
        // is interpolated linearly.
        const double d00 = (double)p0.m[0] - p1.m[0], d01 = (double)p0.m[1] - p1.m[1];
        const double d10 = (double)p0.m[4] - p1.m[4], d11 = (double)p0.m[5] - p1.m[5];
        const double det = d00 * d11 - d01 * d10;
        const double bx = (double)p0.pos[0] - p1.pos[0] + p1.t[0] - p0.t[0];
        const double by = (double)p0.pos[1] - p1.pos[1] + p1.t[1] - p0.t[1];
        if (fabs(det) > 1e-7) {
            const double wx = (bx * d11 - d01 * by) / det, wy = (d00 * by - d10 * bx) / det;
            if (fabs(wx) < 1e7 && fabs(wy) < 1e7) {
                // W's place on screen (in projection units) in the previous tick
                const double sx = p0.m[0] * wx + p0.m[1] * wy + p0.t[0] - p0.pos[0];
                const double sy = p0.m[4] * wx + p0.m[5] * wy + p0.t[1] - p0.pos[1];
                const double tx = p0.t[0] + (p1.t[0] - p0.t[0]) * a, ty = p0.t[1] + (p1.t[1] - p0.t[1]) * a;
                wantX = (float)(m[0] * wx + m[1] * wy + tx - sx);
                wantY = (float)(m[4] * wx + m[5] * wy + ty - sy);
                At<float>(cam, addr::CAM_X) = wantX;
                At<float>(cam, addr::CAM_Y) = wantY;
            }
        }
        rotated = true;
        // Interiors are rendered in 3D into an image (cam+0xA0) only when the camera's
        // "changed" flag (cam+0x124) is set (world draw 0x7ea8a7), i.e. once per tick;
        // other frames reuse the image. Re-render it with the interpolated view.
        At<uint8_t>(cam, 0x124) = 1;
    }

    Game_VisorDraw(self, edx, canvas);
    if (mainView) UiAfterViewer(canvas);

    if (rotated && At<float>(cam, 0x38) == wroteM0 && At<float>(cam, 0x44) == wroteM2) {   // unless the draw changed the camera
        At<uint8_t>(cam, 0x124) = 1;   // next draw (the tick frame) re-renders with the real view
        At<uint32_t>(cam, 0x28) = rnow.bam;
        for (int i = 0; i < 9; i++) At<float>(cam, kRotOffs[i]) = rnow.m[i];
    }
    // Restore unless the draw itself changed the camera (then keep the game's value).
    if (At<float>(cam, addr::CAM_X) == wantX) At<float>(cam, addr::CAM_X) = actual[0];
    if (At<float>(cam, addr::CAM_Y) == wantY) At<float>(cam, addr::CAM_Y) = actual[1];
    if (At<float>(cam, addr::CAM_Zoom) == wantZoom) At<float>(cam, addr::CAM_Zoom) = actual[2];
    if (zoomDerived) {
        if (At<float>(cam, 0x70) == want70) At<float>(cam, 0x70) = saved70;
        if (At<float>(cam, 0x94) == want94) At<float>(cam, 0x94) = saved94;
        if (At<float>(cam, 0x98) == want98) At<float>(cam, 0x98) = saved98;
    }
    if (bgObj) {
        for (int i = 0; i < 3; i++)
            if (At<float>(bgObj, 0x28 + 4 * i) == bgWant[i]) At<float>(bgObj, 0x28 + 4 * i) = bgSaved[i];
    }
    (void)c;
}

static void DiagPoll(bool inGame);
static void DiagWindowTrees();

// Deliver pending mouse-move messages to the game between ticks, so the cursor,
// dragged inventory items and selection boxes follow the mouse at full frame
// rate. Only moves that are at the head of the mouse queue are taken, so the
// order relative to clicks is preserved.
// ---------------------------------------------------------------------------
// Mouse-following UI. The game reads the mouse through DirectInput once per
// loop iteration; the arrow sprite ([Juego+0xD0], pos at +0xC/+0x10 in game
// pixels) is positioned from GetCursorPos by 0x402e00.
// ---------------------------------------------------------------------------
// Inventory drag: the inventory manager [[0xBD57F0]] owns the grid window
// (CVentanaCuadriculaInv) at +0x4C. While an item is dragged the grid holds it
// at +0xA0 and draws it at +0xA4/+0xA8 (= mouse - grab offset, set per tick by
// the grid's mouse-move handler at 0x93081b).
namespace addr {
    static uintptr_t G_InventarioMgr = 0xBD57F0;
    constexpr int INV_Grid = 0x4c;
    static uintptr_t VT_GridInv = 0xB360B4;       // CVentanaCuadriculaInv
    constexpr int GRID_DragItem = 0xa0;
    constexpr int GRID_DragX = 0xa4;
    constexpr int GRID_DragY = 0xa8;
}
static int g_tickMouseX = 0, g_tickMouseY = 0;
static bool UiMapPoint(int& x, int& y);

static bool CursorPos(int* x, int* y)
{
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    uintptr_t cur = j ? At<uintptr_t>(j, 0xd0) : 0;
    if (!cur) return false;
    *x = At<int>(cur, 0xc);
    *y = At<int>(cur, 0x10);
    return true;
}

// debug counters for the inventory drag path
static int g_dbgInvFrames = 0, g_dbgInvMgr = 0, g_dbgInvWin = 0, g_dbgInvMoved = 0;
static uintptr_t g_dbgMgr = 0, g_dbgWin = 0, g_dbgWinVt = 0;
static int g_dbgDX = 0, g_dbgDY = 0, g_dbgMX = 0, g_dbgMY = 0;

// Drag position fields shifted during extra frames (even index = x, odd = y):
// grid+0xA4/+0xA8, mgr+0x50/+0x54 (mouse - grab offset), mgr+0x58/+0x5C (drawn).
static int* DragField(uintptr_t grid, int k)
{
    if (k < 2) return (int*)(grid + addr::GRID_DragX + 4 * k);
    uintptr_t mgr = At<uintptr_t>(*(uintptr_t*)addr::G_InventarioMgr, 0);
    return (int*)(mgr + 0x50 + 4 * (k - 2));
}

// Returns the inventory grid window if an item is being dragged.
static uintptr_t InventoryDragGrid()
{
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    if (!j || At<int>(j, addr::J_State) != 7) return 0;
    g_dbgInvFrames++;
    uintptr_t w = *(uintptr_t*)addr::G_InventarioMgr;
    uintptr_t mgr = w ? At<uintptr_t>(w, 0) : 0;
    g_dbgMgr = mgr;
    if (!mgr) return 0;
    g_dbgInvMgr++;
    uintptr_t grid = At<uintptr_t>(mgr, addr::INV_Grid);
    g_dbgWin = grid;
    g_dbgWinVt = grid ? *(uintptr_t*)grid : 0;
    if (!grid || *(uintptr_t*)grid != addr::VT_GridInv) return 0;
    g_dbgDX = At<int>(grid, addr::GRID_DragX);
    g_dbgDY = At<int>(grid, addr::GRID_DragY);
    if (!At<uintptr_t>(grid, addr::GRID_DragItem)) return 0;
    g_dbgInvWin++;
    return grid;
}

static void PauseUpdate();
static void MigrateHDMode();
static void PatchRootWindowDrawFromMission();
static void MenuPoll();
static bool MenuBlocksGame();
static void MenuDraw(void* canvas);
static void PauseComposite(void* canvas);
static bool g_menuHdActive;            // redesigned menu screens, see menu_hd.h
static uintptr_t g_introPanel;         // the introduction's, once it has shown an HD video, see video_hd.h
static void MenuHdUpdate();
static void SceneVideoUpdate();
static void MenuHdComposite(void* canvas);
static bool MenuHdMapPoint(int& x, int& y);
static bool MenuHdHandleMessage(UINT msg, WPARAM wp, LPARAM lp);

// After the logic update of every loop iteration.
// debug: frame interval statistics (ms buckets)
static double g_lastFrameTime = 0;
static int g_intervalHist[12];
static void StatFrameInterval()
{
    double now = NowMs();
    if (g_lastFrameTime > 0) {
        int b = (int)((now - g_lastFrameTime) / 4.0);   // 4 ms buckets
        if (b > 11) b = 11;
        g_intervalHist[b]++;
    }
    g_lastFrameTime = now;
}
static void LoadScreenRestoreMode();
static double g_nextFrameSlot = 0.0;   // time of the next frame on the steady frame clock
static float g_tickFrameAlpha = 0.0f;  // interpolation factor of the tick's own frame
static void __fastcall Hook_Update(void* self, void* edx)
{
    // Settings menu open: the game's logic is paused (frames keep being drawn).
    static bool migrated = false;
    if (!migrated) { migrated = true; MigrateHDMode(); }
    MenuPoll();
    if (!MenuBlocksGame()) Game_Update(self, edx);
    LoadScreenRestoreMode();
    PauseUpdate();
    MenuHdUpdate();
    SceneVideoUpdate();

    uintptr_t mision = *(uintptr_t*)addr::G_Mision;
    if (mision != g_lastMission) { ResetCams(); g_lastMission = mision; }

    bool inGame = g_active && IsInGame();
    if (inGame != g_inGame) {
        ResetCams(); g_inGame = inGame;
        uintptr_t j = *(uintptr_t*)addr::G_Juego;
        Log("in game: %d (state %d, transition %d)\n", (int)inGame,
            j ? At<int>(j, addr::J_State) : -1, j ? At<int>(j, addr::J_Transition) : -1);
    }
    if (g_cfg.debug >= 2) DiagPoll(inGame);
    if (!g_gog) DiagWindowTrees();
    else PatchRootWindowDrawFromMission();

    bool inMenu = !inGame && g_active && g_cfg.menus && IsMenuScreen();
    if (inMenu != g_inMenu) {
        g_inMenu = inMenu;
        uintptr_t j = *(uintptr_t*)addr::G_Juego;
        Log("in menu: %d (state %d)\n", (int)inMenu, j ? At<int>(j, addr::J_State) : -1);
    }
    if (!inGame && !inMenu) return;

    // The game turns adaptive frame skipping on every update; it fights with our pacing.
    *(uint8_t*)addr::G_FrameAdapt = 0;

    g_tickInterval = 1000.0 / TargetFps();
    double now = NowMs();
    // Keep a fixed schedule; resync if we fell behind by more than one tick.
    double next = g_tickTime + g_tickInterval;
    g_tickTime = (now - next > g_tickInterval || next > now + g_tickInterval) ? now : next;
    g_tick++;
    g_statTicks++;
    CursorPos(&g_tickMouseX, &g_tickMouseY);   // where the cursor was when logic ran
    UiMapPoint(g_tickMouseX, g_tickMouseY);      // (enlarged interface: as the game sees it)

    // Frame pacing: all frames (this tick's frame and the extra frames) follow one
    // steady clock of 1000/MaxFps ms. The tick's frame waits for its slot (before the
    // surface is locked) and is drawn with the matching interpolation factor.
    const double frameMs = 1000.0 / g_cfg.maxFps;
    now = NowMs();
    if (g_nextFrameSlot < now - frameMs || g_nextFrameSlot > now + frameMs) g_nextFrameSlot = now;
    if (g_nextFrameSlot > now) { WaitUntil(g_nextFrameSlot); now = g_nextFrameSlot; }
    double a = (now - g_tickTime) / g_tickInterval;
    g_tickFrameAlpha = (float)(a < 0 ? 0 : a > 1 ? 1 : a);
    g_nextFrameSlot = now + frameMs;
}

static void DrawFrameExtra(uintptr_t juego, uintptr_t wm, float alpha);

// The game's frame (draw + built-in frame limiter).
static void NoteFrameSurface(void* canvas);
static void DumpBmp(const char* name, const uint16_t* src, int w, int h, int pitchPx, bool is555);
static void __fastcall Hook_Frame(void* self, void* edx, void* canvas)
{
    NoteFrameSurface(canvas);
    if (!g_inGame && !g_inMenu) { Game_Frame(self, edx, canvas); PauseComposite(canvas); MenuHdComposite(canvas); MenuDraw(canvas); return; }
    uintptr_t juego = (uintptr_t)self;
    uint8_t limited = At<uint8_t>(juego, addr::J_FpsLimited);
    At<uint8_t>(juego, addr::J_FpsLimited) = 0;   // we do the pacing
    g_alpha = g_tickFrameAlpha;
    g_interpolating = true;
    Game_Frame(self, edx, canvas);
    PauseComposite(canvas);
    MenuHdComposite(canvas);
    MenuDraw(canvas);
    g_interpolating = false;
    At<uint8_t>(juego, addr::J_FpsLimited) = limited;
    g_statFrames++; StatFrameInterval();
}

// ---------------------------------------------------------------------------
// Diagnostics (Debug=1, F9 in game): find object fields modified by extra frames
// ---------------------------------------------------------------------------
#include "rtti_vtables.h"
#include <vector>
#include <map>
#include <set>
#include <algorithm>


namespace diag {
    // ---- hardware watchpoints -------------------------------------------
    static DWORD mainTid = 0;
    static uintptr_t wpAddr[4];
    static int wpCount = 0;
    static volatile LONG wpHits[4];
    static int wpRW[4];   // 0 = write, 1 = read/write

    static bool IsCallReturn(uint32_t v)
    {
        if (v < 0x401006 || v >= 0xAE8000) return false;
        const uint8_t* p = (const uint8_t*)v;
        if (p[-5] == 0xE8) return true;                       // call rel32
        if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) return true;  // call [mem]
        if (p[-2] == 0xFF && (p[-1] & 0xF8) == 0xD0) return true;  // call reg
        if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10) return true;  // call [reg+d8]
        return false;
    }

    static void LogStack(uint32_t esp, char* out, size_t outSize)
    {
        int found = 0;
        size_t len = strlen(out);
        __try {
            for (int i = 0; i < 400 && found < 10; i++) {
                uint32_t v = ((uint32_t*)esp)[i];
                if (IsCallReturn(v)) {
                    len += sprintf_s(out + len, outSize - len, " %08X", v);
                    found++;
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static LONG CALLBACK Veh(EXCEPTION_POINTERS* e)
    {
        if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
        CONTEXT* c = e->ContextRecord;
        DWORD dr6 = (DWORD)c->Dr6;
        if (!(dr6 & 0xF)) return EXCEPTION_CONTINUE_SEARCH;
        for (int i = 0; i < 4; i++) {
            if (!(dr6 & (1u << i))) continue;
            LONG n = InterlockedIncrement(&wpHits[i]);
            if (n <= 25) {
                char buf[512];
                sprintf_s(buf, "WP%d eip=%08X extra=%d val=%08X stack:", i, (unsigned)c->Eip, (int)g_inExtraFrame,
                          *(uint32_t*)wpAddr[i]);
                LogStack((uint32_t)c->Esp, buf, sizeof(buf));
                Log("%s\n", buf);
            }
            if (n >= 25) c->Dr7 &= ~(3u << (i * 2));
        }
        c->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }

    static DWORD WINAPI ArmThread(LPVOID)
    {
        HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, mainTid);
        if (!h) return 1;
        SuspendThread(h);
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        GetThreadContext(h, &c);
        c.Dr0 = wpAddr[0]; c.Dr1 = wpAddr[1]; c.Dr2 = wpAddr[2]; c.Dr3 = wpAddr[3];
        DWORD dr7 = 0;
        for (int i = 0; i < wpCount; i++)
            dr7 |= (1u << (i * 2)) | ((wpRW[i] ? 3u : 1u) << (16 + i * 4)) | (3u << (18 + i * 4));  // enable, W or RW, 4 bytes
        c.Dr7 = dr7;
        c.Dr6 = 0;
        SetThreadContext(h, &c);
        ResumeThread(h);
        CloseHandle(h);
        return 0;
    }

    static void ArmWatchpoints(const uintptr_t* a, int n)
    {
        static bool vehAdded = false;
        if (!vehAdded) { AddVectoredExceptionHandler(1, Veh); vehAdded = true; }
        for (int i = 0; i < 4; i++) { wpAddr[i] = i < n ? (a[i] & ~3u) : 0; wpHits[i] = 0; }
        wpCount = n;
        mainTid = GetCurrentThreadId();
        HANDLE t = CreateThread(nullptr, 0, ArmThread, nullptr, 0, nullptr);
        if (t) { WaitForSingleObject(t, 2000); CloseHandle(t); }
    }

    constexpr uint32_t ObjSize = 0x400;
    struct Obj { uintptr_t p; int cls; std::vector<uint8_t> snap; };
    static std::vector<Obj> objs;
    static std::vector<uint8_t> dataSnap;
    static std::map<std::pair<int, uint32_t>, int> hits;   // (class, offset) -> count
    static std::map<uint32_t, int> dataHits;               // .data offset -> count
    static int framesLeft = 0, framesDone = 0;
    static bool keyPrev = false;

    static int FindClass(uint32_t vt)
    {
        int lo = 0, hi = _countof(g_vtNames) - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (g_vtNames[mid].vt == vt) return mid;
            if (g_vtNames[mid].vt < vt) lo = mid + 1; else hi = mid - 1;
        }
        return -1;
    }

    static bool SafeCopy(void* dst, uintptr_t src, uint32_t n)
    {
        __try { memcpy(dst, (void*)src, n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    static __declspec(noinline) void AddObj(uintptr_t q, int c) { objs.push_back({ q, c, std::vector<uint8_t>() }); }

    static void ScanRegion(uintptr_t base, uintptr_t end)
    {
        __try {
            for (uintptr_t q = base; q + ObjSize <= end; q += 4) {
                uint32_t v = *(uint32_t*)q;
                if (v < 0xAE8000 || v > 0xB91000) continue;
                int c = FindClass(v);
                if (c >= 0) AddObj(q, c);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static void Start()
    {
        Log("diag: F9 pressed, scanning heap\n");
        objs.clear(); hits.clear(); dataHits.clear();
        uintptr_t p = 0x10000;
        MEMORY_BASIC_INFORMATION mbi;
        while (p < 0x7FFF0000 && VirtualQuery((void*)p, &mbi, sizeof(mbi))) {
            uintptr_t base = (uintptr_t)mbi.BaseAddress, end = base + mbi.RegionSize;
            uintptr_t stackProbe = (uintptr_t)&mbi;   // skip this thread's stack
            bool isStack = stackProbe >= base - 0x100000 && stackProbe < end + 0x100000;
            if (!isStack && mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && (mbi.Protect & PAGE_READWRITE) &&
                !(mbi.Protect & PAGE_GUARD))
                ScanRegion(base, end);
            p = end;
        }
        // Limit each object's window to the start of the next object (owner attribution).
        std::sort(objs.begin(), objs.end(), [](const Obj& a, const Obj& b) { return a.p < b.p; });
        for (size_t i = 0; i < objs.size(); i++) {
            uint32_t sz = ObjSize;
            if (i + 1 < objs.size() && objs[i + 1].p - objs[i].p < sz) sz = (uint32_t)(objs[i + 1].p - objs[i].p);
            objs[i].snap.resize(sz);
        }
        // Explicit non-polymorphic objects of interest (class index -1/-2/-3/-4).
        uintptr_t j = *(uintptr_t*)addr::G_Juego;
        if (j) {
            objs.push_back({ j, -1, std::vector<uint8_t>(0x200) });
            uintptr_t cur = At<uintptr_t>(j, 0xd0);
            if (cur) {
                objs.push_back({ cur, -2, std::vector<uint8_t>(0x40) });
                uintptr_t img = At<uintptr_t>(cur, 8);
                if (img) objs.push_back({ img, -3, std::vector<uint8_t>(0x40) });
            }
        }
        uintptr_t m = *(uintptr_t*)addr::G_Mision;
        if (m) objs.push_back({ m, -4, std::vector<uint8_t>(0x700) });
        uintptr_t inv = *(uintptr_t*)0xBD57F0;
        if (inv && At<uintptr_t>(inv, 0)) objs.push_back({ At<uintptr_t>(inv, 0), -5, std::vector<uint8_t>(0x1000) });
        dataSnap.resize(0x87410);
        framesLeft = 60; framesDone = 0;
        Log("diag: %u objects found, capturing\n", (unsigned)objs.size());
    }

    static std::map<std::pair<int, uint32_t>, uintptr_t> example;

    static const char* ClassName(int c)
    {
        switch (c) {
        case -1: return "[Juego]";
        case -2: return "[Juego+D0 cursor]";
        case -3: return "[cursor image]";
        case -4: return "[Mision]";
        case -5: return "[inventory manager]";
        default: return g_vtNames[c].name;
        }
    }

    static void Before()
    {
        for (auto& o : objs) SafeCopy(o.snap.data(), o.p, (uint32_t)o.snap.size());
        SafeCopy(dataSnap.data(), 0xB91000, (uint32_t)dataSnap.size());
    }

    static void After()
    {
        static uint8_t buf[0x800];
        static std::vector<uint8_t> dnow(0x87410);
        for (auto& o : objs) {
            uint32_t sz = (uint32_t)o.snap.size();
            if (!SafeCopy(buf, o.p, sz)) continue;
            for (uint32_t i = (o.cls >= 0 ? 4 : 0); i + 4 <= sz; i += 4)
                if (*(uint32_t*)(buf + i) != *(uint32_t*)(o.snap.data() + i)) {
                    hits[{o.cls, i}]++;
                    example[{o.cls, i}] = o.p;
                }
        }
        if (SafeCopy(dnow.data(), 0xB91000, (uint32_t)dnow.size()))
            for (uint32_t i = 0; i < dnow.size(); i += 4)
                if (*(uint32_t*)(dnow.data() + i) != *(uint32_t*)(dataSnap.data() + i)) dataHits[i]++;
        framesDone++;
        if (--framesLeft == 0) {
            Log("diag: results over %d extra frames (class +offset : frames changed)\n", framesDone);
            std::vector<std::pair<int, std::pair<int, uint32_t>>> v;
            for (auto& h : hits) v.push_back({ h.second, h.first });
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (size_t i = 0; i < v.size() && i < 300; i++)
                if (v[i].second.first < 0 || strncmp(g_vtNames[v[i].second.first].name, ".?AVCMsb", 8) != 0)
                Log("  %-50s +%03X : %d  (obj %08X)\n", ClassName(v[i].second.first), v[i].second.second, v[i].first,
                    (unsigned)example[v[i].second]);
            int n = 0;
            for (auto& h : dataHits)
                if (h.second >= (g_inMenu ? 2 : 20) && n++ < 100) Log("  .data %08X : %d\n", 0xB91000 + h.first, h.second);

            // Arm hardware write-watchpoints on the most suspicious polymorphic fields.
            int slot = 0;
            uintptr_t addrs[4] = {};
            for (size_t i = 0; i < v.size() && slot < 4; i++) {
                int cls = v[i].second.first;
                if ((cls < 0 && cls != -5) || v[i].first < (g_inMenu ? 2 : 20)) continue;   // menus: also rarely toggling state
                const char* nm = ClassName(cls);
                // Skip known per-draw bookkeeping (config tree, render caches, draw ids).
                if (strncmp(nm, ".?AVCMsb", 8) == 0 || strstr(nm, "CManual") || strstr(nm, "Bitmap") ||
                    strstr(nm, "ListaMascaras") || strstr(nm, "MascaraGrafica") || strstr(nm, "MascarasGraficas") || strstr(nm, "AnimCache"))
                    continue;
                addrs[slot] = example[v[i].second] + v[i].second.second;
                Log("diag: watchpoint %d on %s +%03X (%08X)\n", slot, nm, v[i].second.second, (unsigned)addrs[slot]);
                slot++;
            }
            // Globals that change in extra frames (excluding known frame statistics).
            static const uint32_t knownGlobals[] = { 0xBD57C8, 0xBD57DC, 0xBD57E0, 0xBEDFF8, 0xBEE004, 0xC08B8C };
            for (auto& h : dataHits) {
                if (slot >= 4) break;
                uint32_t a = 0xB91000 + h.first;
                if (h.second < 2 || std::find(std::begin(knownGlobals), std::end(knownGlobals), a) != std::end(knownGlobals))
                    continue;
                addrs[slot] = a;
                Log("diag: watchpoint %d on global %08X (%d frames)\n", slot, a, h.second);
                slot++;
            }
            if (slot) ArmWatchpoints(addrs, slot);
            objs.clear();
            MessageBeep(MB_ICONASTERISK);
        }
    }

    // ---- inventory: find fields that follow the mouse (dragged item) -------
    struct Track { int lastDx, lastDy, consX, consY, changes; };
    static std::map<uint64_t, Track> track;   // key: objIndex<<20 | off<<1 | isFloat
    static int invTicks = 0, recTicks = 0;
    static bool invDone = true;    // mouse-following recording (inventory drag research) disabled

    static void InvRecordTick()
    {
        uintptr_t j = *(uintptr_t*)addr::G_Juego;
        uintptr_t cur = j ? At<uintptr_t>(j, 0xd0) : 0;
        if (!cur) return;
        int mx = At<int>(cur, 0xc), my = At<int>(cur, 0x10);
        static uint8_t buf[0x2000];
        for (size_t oi = 0; oi < objs.size(); oi++) {
            Obj& o = objs[oi];
            if (o.cls == -1 || o.cls == -2 || o.cls == -3) continue;
            uint32_t sz = (uint32_t)o.snap.size();
            if (!SafeCopy(buf, o.p, sz)) continue;
            for (uint32_t i = 0; i + 4 <= sz; i += 4) {
                uint32_t nv = *(uint32_t*)(buf + i);
                if (nv == *(uint32_t*)(o.snap.data() + i)) continue;
                for (int isF = 0; isF < 2; isF++) {
                    int v;
                    if (isF) {
                        float f = *(float*)&nv;
                        if (!(f > -5000.f && f < 5000.f) || f == 0.f) continue;
                        v = (int)f;
                    } else {
                        v = (int)nv;
                        if (v < -5000 || v > 5000) continue;
                    }
                    Track& t = track[((uint64_t)oi << 20) | (i << 1) | isF];
                    int dx = v - mx, dy = v - my;
                    if (t.changes > 0) {
                        if (abs(dx - t.lastDx) <= 1) t.consX++;
                        if (abs(dy - t.lastDy) <= 1) t.consY++;
                    }
                    t.lastDx = dx; t.lastDy = dy; t.changes++;
                }
            }
            memcpy(o.snap.data(), buf, sz);
        }
    }

    static void InvFinish()
    {
        std::vector<std::pair<int, uint64_t>> v;
        for (auto& t : track) {
            int c = (std::max)(t.second.consX, t.second.consY);
            if (t.second.changes >= 8 && c >= t.second.changes * 3 / 4) v.push_back({ c, t.first });
        }
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
        Log("diag: inventory mouse-following fields (%u candidates)\n", (unsigned)v.size());
        uintptr_t wps[4] = {};
        int nwp = 0;
        for (size_t k = 0; k < v.size() && k < 40; k++) {
            uint64_t key = v[k].second;
            size_t oi = (size_t)(key >> 20);
            uint32_t off = (uint32_t)((key >> 1) & 0x7FFFF);
            int isF = (int)(key & 1);
            Track& t = track[key];
            const char* nm = objs[oi].cls >= 0 ? g_vtNames[objs[oi].cls].name : "[Mision/other]";
            Log("  %-45s obj %08X +%03X %s changes=%d consX=%d consY=%d dx=%d dy=%d\n", nm, (unsigned)objs[oi].p, off,
                isF ? "float" : "int", t.changes, t.consX, t.consY, t.lastDx, t.lastDy);
            if (nwp < 4 && t.consX >= t.consY) {   // watch X coordinates (write, then read/write)
                wps[nwp] = objs[oi].p + off; wpRW[nwp] = 0; nwp++;
                wps[nwp] = objs[oi].p + off; wpRW[nwp] = 1; nwp++;
            }
        }
        if (nwp) {
            for (int i = 0; i < nwp; i++) Log("diag: watchpoint %d %s on %08X\n", i, wpRW[i] ? "RW" : "W", (unsigned)wps[i]);
            ArmWatchpoints(wps, nwp);
        }
        track.clear();
        objs.clear();
        MessageBeep(MB_ICONASTERISK);
    }

    static void Poll(bool inGame)
    {
        uintptr_t j = *(uintptr_t*)addr::G_Juego;
        int state = j ? At<int>(j, addr::J_State) : -1;
        invTicks = (inGame && state == 7) ? invTicks + 1 : 0;
        if (invTicks == 25 * 3 && !invDone && recTicks == 0 && framesLeft == 0) {
            MessageBeep(MB_OK);
            Start();
            framesLeft = 0;   // no extra-frame capture, tick recording instead
            uintptr_t inv = *(uintptr_t*)0xBD57F0;
            if (inv && At<uintptr_t>(inv, 0)) objs.push_back({ At<uintptr_t>(inv, 0), -5, std::vector<uint8_t>(0x1000) });
            for (auto& o : objs) SafeCopy(o.snap.data(), o.p, (uint32_t)o.snap.size());
            recTicks = 25 * 15;
            Log("diag: inventory recording started\n");
        } else if (recTicks > 0) {
            if (state != 7) { recTicks = 0; InvFinish(); invDone = true; return; }
            InvRecordTick();
            if (--recTicks == 0) { InvFinish(); invDone = true; }
        }
        // Menus: capture once per screen after it has been shown for 6 seconds.
        static uintptr_t lastScreen = 0, lastVt = 0;
        static int screenTicks = 0;
        static std::vector<uintptr_t> capturedVt;
        if (g_inMenu && j) {
            uintptr_t scr = CurrentScreen(j);
            uintptr_t vt = scr ? *(uintptr_t*)scr : 0;
            if (scr != lastScreen || vt != lastVt) { lastScreen = scr; lastVt = vt; screenTicks = 0; }
            if (++screenTicks % (25 * 10) == 25 * 6 && framesLeft == 0) {
                int c = FindClass((uint32_t)vt);
                Log("diag: menu screen %s, capturing\n", c >= 0 ? g_vtNames[c].name : "?");
                MessageBeep(MB_OK);
                Start();
            }
        } else {
            screenTicks = 0;
        }
        // Inventory: capture from a left click (one-shot effects, e.g. picking up an item).
        static bool lbPrev = false;
        bool lb = (GetAsyncKeyState(VK_LBUTTON) & 0x8001) != 0;
        if (lb && !lbPrev && framesLeft == 0 && inGame && state == 7) {
            Log("diag: inventory click, capturing\n");
            Start();
            framesLeft = 750;
        }
        lbPrev = lb;
        bool k = (GetAsyncKeyState(VK_F9) & 0x8001) != 0;
        if (k && !keyPrev && framesLeft == 0 && inGame) {
            recTicks = 0; invDone = true;      // F9 takes precedence over the inventory recording
            MessageBeep(MB_OK); Start();
            framesLeft = 750;                  // about 3 seconds of extra frames
        }
        keyPrev = k;
    }
}

static void DiagPoll(bool inGame) { diag::Poll(inGame); }

// ---- diagnostics (Debug=1): dump the window tree of the mission ----
// CVentana: +0x34 x, +0x38 y, +0x3C w, +0x40 h (relative to the parent); children
// list at +0x4C (sentinel node; first node at +0x50; node +4 next, +8 window).
static int g_winDumpCount = 0;
static void DumpWindowTree(uintptr_t w, int depth)
{
    if (!w || depth > 10 || g_winDumpCount > 400) return;
    g_winDumpCount++;
    char line[256];
    __try {
        uint32_t vt = *(uint32_t*)w;
        int c = diag::FindClass(vt);
        sprintf_s(line, "%*s%s %08X vt %08X rect %d,%d %dx%d", depth * 2, "", c >= 0 ? g_vtNames[c].name + 4 : "?",
                  (unsigned)w, vt, At<int>(w, 0x34), At<int>(w, 0x38), At<int>(w, 0x3c), At<int>(w, 0x40));
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    Log("%s\n", line);
    uintptr_t sentinel = w + 0x4c, node = 0;
    __try { node = At<uintptr_t>(w, 0x50); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    for (int i = 0; node && node != sentinel && i < 100; i++) {
        uintptr_t child = 0, next = 0;
        __try { child = At<uintptr_t>(node, 8); next = At<uintptr_t>(node, 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        DumpWindowTree(child, depth + 1);
        node = next;
    }
}
static void DiagWindowTrees()
{
    static int lastState = -1, ticksInState = 0;
    static bool dumped[32] = {};
    uintptr_t j = *(uintptr_t*)addr::G_Juego, m = *(uintptr_t*)addr::G_Mision;
    if (!g_cfg.debug || !j || !m) return;
    int st = At<int>(j, addr::J_State);
    if (st != lastState) { lastState = st; ticksInState = 0; }
    if (++ticksInState != 75 || st < 0 || st >= 32 || dumped[st]) return;
    dumped[st] = true;
    uintptr_t mgr = At<uintptr_t>(m, 0x59c);
    Log("window tree (state %d), mission window manager %08X:\n", st, (unsigned)mgr);
    g_winDumpCount = 0;
    if (mgr) DumpWindowTree(At<uintptr_t>(mgr, 4), 1);
}

// ---------------------------------------------------------------------------
// 3D face sequences (CVisorSecuencias3D::Draw at 0x92a5f0) advance one keyframe
// per draw call. In extra frames, skip the advance part and only draw the
// current keyframe (jump straight to the drawing tail at 0x92a673).
// ---------------------------------------------------------------------------

namespace addr {
    static uintptr_t SeqDraw          = 0x92a5f0;
    static uintptr_t SeqDraw_Continue = 0x92a5fd;  // after the prologue + 'je exit'
    static uintptr_t SeqDraw_DrawOnly = 0x92a673;  // expects esi=this, [esp]=edi, [esp+4]=esi
    static uintptr_t SeqDraw_Exit     = 0x92a6cb;  // pop esi; ret 4
}

static uintptr_t g_seqAddr[3];   // continue, draw-only tail, exit (set in Init)
__declspec(naked) static void Stub_SeqDraw()
{
    __asm {
        push esi
        mov esi, ecx
        cmp byte ptr [esi + 0x44], 0
        je exit_
        cmp byte ptr [g_inExtraFrame], 0
        jne extra_
        jmp dword ptr [g_seqAddr]
    extra_:
        push edi
        jmp dword ptr [g_seqAddr + 4]
    exit_:
        jmp dword ptr [g_seqAddr + 8]
    }
}

// GOG build: push esi; mov esi, ecx; push edi; mov al, [esi+0x44]; test al, al; je exit
// (exit pops edi and esi); the draw-only tail expects both pushed.
__declspec(naked) static void Stub_SeqDrawGog()
{
    __asm {
        push esi
        mov esi, ecx
        push edi
        cmp byte ptr [esi + 0x44], 0
        je exit_
        cmp byte ptr [g_inExtraFrame], 0
        jne extra_
        jmp dword ptr [g_seqAddr]
    extra_:
        jmp dword ptr [g_seqAddr + 4]
    exit_:
        jmp dword ptr [g_seqAddr + 8]
    }
}

// ---------------------------------------------------------------------------
// Animated arrow cursor: the mission draw (0x44bcf0) ticks a 15-frame sprite
// animation through [mission+0x1c]->0x437d30 on every draw call. Skip that tick
// in extra frames so the cursor animates at the original rate.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t Site_CursorAnimTick = 0x44bd10;
    static uintptr_t CursorAnimTick      = 0x437d30;
}
static PFN_Void0 Game_CursorAnimTick = (PFN_Void0)addr::CursorAnimTick;

static void __fastcall Hook_CursorAnimTick(void* self, void* edx)
{
    if (!g_inExtraFrame) Game_CursorAnimTick(self, edx);
}

// Inventory pick-up shine (bonus books): the inventory manager's draw (0x8a00b0)
// advances the effect (0x92fd70: next frame of the sweep, then fade-out) and draws
// it (0x92fe20) on every draw. Advance it only in tick frames.
namespace addr {
    static uintptr_t Site_InvEffectStep = 0x8a01b9;
    static uintptr_t InvEffectStep      = 0x92fd70;
}
static void* g_invEffectArg = nullptr;
static bool g_invSecondPass = false;   // interface scaling draws the inventory item twice
static void __fastcall Hook_InvEffectStep(void* self, void* edx, void* arg)
{
    if (g_inExtraFrame || g_invSecondPass) return;
    g_invEffectArg = arg;
    ((PFN_Void1)addr::InvEffectStep)(self, edx, arg);
}

// In extra frames, draw an in-between frame of the effect instead of repeating the
// tick's frame. Effect: +4 phase (0 sweep, 1 fade, 2 done), +8 sweep offset (+6 per
// step), +0xC fade level (0x20, -4 per step), +0x10 current frame image. Frames are
// made by 0x92fbc0 (thiscall(item image, offset, colour, level) -> new image, no
// other side effects); phase 0: (offset, [0xBC19C4], -1), phase 1: (0, 0, level).
namespace addr {
    static uintptr_t Site_InvEffectDraw = 0x8a01d3;
    static uintptr_t InvEffectDraw      = 0x92fe20;
    static uintptr_t InvEffectFrame     = 0x92fbc0;
    static uintptr_t G_ShineColour      = 0xBC19C4;   // uint16 sweep colour
}
typedef void(__fastcall* PFN_InvEffectDraw)(void* self, void* edx, void* canvas, int x, int y);
typedef void*(__fastcall* PFN_InvEffectFrame)(void* self, void* edx, void* item, int offset, int colour, int level);
static void __fastcall Hook_InvEffectDraw(void* self, void* edx, void* canvas, int x, int y)
{
    uintptr_t e = (uintptr_t)self;
    if (!g_inExtraFrame || !g_invEffectArg || !e) {
        ((PFN_InvEffectDraw)addr::InvEffectDraw)(self, edx, canvas, x, y);
        return;
    }
    const int phase = At<int>(e, 4);
    const float a = g_alpha;
    void* frame = nullptr;
    const int savedOffset = At<int>(e, 8);
    if (phase == 0 && savedOffset >= 6) {
        int offset = savedOffset - 6 + (int)(6.0f * a + 0.5f);
        frame = ((PFN_InvEffectFrame)addr::InvEffectFrame)(self, nullptr, g_invEffectArg, offset,
                                                           *(uint16_t*)addr::G_ShineColour, -1);
        if (frame) At<int>(e, 8) = offset + 6;
    } else if (phase == 1 && At<int>(e, 0xc) < 0x20) {
        int level = At<int>(e, 0xc) + 4 - (int)(4.0f * a + 0.5f);
        if (level < 0) level = 0;
        frame = ((PFN_InvEffectFrame)addr::InvEffectFrame)(self, nullptr, g_invEffectArg, 0, 0, level);
    }
    if (!frame) {
        ((PFN_InvEffectDraw)addr::InvEffectDraw)(self, edx, canvas, x, y);
        return;
    }
    void* saved = At<void*>(e, 0x10);
    At<void*>(e, 0x10) = frame;
    ((PFN_InvEffectDraw)addr::InvEffectDraw)(self, edx, canvas, x, y);
    At<void*>(e, 0x10) = saved;
    At<int>(e, 8) = savedOffset;
    typedef void(__fastcall* PFN_Delete)(void* self, void* edx, int flags);
    ((PFN_Delete)(**(uintptr_t**)frame))(frame, nullptr, 1);   // scalar deleting destructor
}

// ---------------------------------------------------------------------------
// Moving objects: every renderable object (container of sprites/models) is
// projected to screen space by 0x7f7240 (thiscall, 4 args), which reads the
// object's world position at this+0x14 (x, y, z floats). During our draws the
// position is replaced by one interpolated between the last two ticks.
// ---------------------------------------------------------------------------
#include <unordered_map>

namespace addr {
    static uintptr_t ObjProject = 0x7f7240;
    static uintptr_t Site_ObjProject[] = { 0x7e6960, 0x7e8d80, 0x80382f };
    constexpr int OBJ_Pos = 0x14;
}

typedef void(__fastcall* PFN_Project)(void* self, void* edx, uint32_t a1, uint32_t a2, void* a3, uint32_t a4);
static PFN_Project Game_ObjProject = (PFN_Project)addr::ObjProject;

struct ObjHist {
    uint32_t tick;
    float prev[3];
    float cur[3];
    bool shared;       // drawn at several positions within one tick: never interpolate
    int8_t polygon;    // -1 unknown, 0 no, 1 contains polygon visuals (vision cones)
};
static std::unordered_map<uintptr_t, ObjHist> g_objs;
static float g_snapDist = 150.0f;
static int g_statShared = 0, g_statPolygon = 0;

static void ResetObjs() { g_objs.clear(); }

namespace addr {
    static uintptr_t VT_VisualPolygon = 0xAF7024;  // CVisualGraficoPolygon
    constexpr int OBJ_Visuals = 0x8c;                 // CVisual** array
    constexpr int OBJ_VisualCount = 0x90;
}

static std::map<uintptr_t, int> g_movingTrace;   // debug: interpolated objects that moved

static void DescribeVisuals(uintptr_t obj, char* out, size_t n)
{
    out[0] = 0;
    __try {
        uintptr_t arr = At<uintptr_t>(obj, addr::OBJ_Visuals);
        uint32_t cnt = At<uint32_t>(obj, addr::OBJ_VisualCount);
        size_t len = 0;
        for (uint32_t i = 0; arr && i < cnt && i < 6; i++) {
            uintptr_t v = ((uintptr_t*)arr)[i];
            int c = v ? diag::FindClass(*(uint32_t*)v) : -1;
            const char* nm = c >= 0 ? g_vtNames[c].name + 4 : (v ? "?" : "null");
            len += sprintf_s(out + len, n - len, "%s ", nm);
            if (len > n - 64) break;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void DumpMovingTrace()
{
    int k = 0;
    for (auto& m : g_movingTrace) {
        if (k++ >= 40) break;
        char vis[400];
        DescribeVisuals(m.first, vis, sizeof(vis));
        auto it = g_objs.find(m.first);
        float* c = it != g_objs.end() ? it->second.cur : nullptr;
        Log("  moving obj %08X draws=%d pos=(%.1f %.1f %.1f) step=(%.2f %.2f %.2f) visuals: %s\n", (unsigned)m.first, m.second,
            c ? c[0] : 0, c ? c[1] : 0, c ? c[2] : 0,
            c ? c[0] - it->second.prev[0] : 0, c ? c[1] - it->second.prev[1] : 0, c ? c[2] - it->second.prev[2] : 0, vis);
    }
    g_movingTrace.clear();
}

static bool HasPolygonVisual(uintptr_t obj)
{
    __try {
        uintptr_t arr = At<uintptr_t>(obj, addr::OBJ_Visuals);
        uint32_t n = At<uint32_t>(obj, addr::OBJ_VisualCount);
        if (!arr || n > 64) return false;
        for (uint32_t i = 0; i < n; i++) {
            uintptr_t v = ((uintptr_t*)arr)[i];
            if (v && *(uintptr_t*)v == addr::VT_VisualPolygon) return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void __fastcall Hook_ObjProject(void* self, void* edx, uint32_t a1, uint32_t a2, void* a3, uint32_t a4)
{
    if (!g_interpolating || !g_cfg.objects) { Game_ObjProject(self, edx, a1, a2, a3, a4); return; }

    float* pos = (float*)((uintptr_t)self + addr::OBJ_Pos);
    float actual[3] = { pos[0], pos[1], pos[2] };

    if (g_objs.size() > 50000) g_objs.clear();
    auto ins = g_objs.try_emplace((uintptr_t)self);
    ObjHist& h = ins.first->second;
    if (ins.second) { h.tick = 0; h.shared = false; h.polygon = -1; }

    // Containers get their visuals assigned after creation and are reused, so
    // re-check for polygons (vision cones) once per tick.
    if (h.polygon < 0 || h.tick != g_tick) {
        int8_t p = HasPolygonVisual((uintptr_t)self) ? 1 : 0;
        if (p && h.polygon != 1) g_statPolygon++;
        h.polygon = p;
    }
    if (h.polygon == 1 || h.shared) {
        h.tick = g_tick;
        memcpy(h.prev, actual, sizeof(actual));
        memcpy(h.cur, actual, sizeof(actual));
        Game_ObjProject(self, edx, a1, a2, a3, a4);
        return;
    }

    if (h.tick != g_tick) {
        bool contiguous = (h.tick != 0 && h.tick + 1 == g_tick);
        memcpy(h.prev, contiguous ? h.cur : actual, sizeof(actual));
        memcpy(h.cur, actual, sizeof(actual));
        h.tick = g_tick;
        float dx = h.cur[0] - h.prev[0], dy = h.cur[1] - h.prev[1], dz = h.cur[2] - h.prev[2];
        if (dx * dx + dy * dy + dz * dz > g_snapDist * g_snapDist) memcpy(h.prev, h.cur, sizeof(actual));
    } else if (memcmp(h.cur, actual, sizeof(actual)) != 0) {
        // Positioned differently again within the same tick: the game reuses this
        // object to draw several things. Interpolating it would mix them up.
        h.shared = true;
        g_statShared++;
        Game_ObjProject(self, edx, a1, a2, a3, a4);
        return;
    }

    float a = g_alpha;
    float lerp[3];
    for (int i = 0; i < 3; i++) lerp[i] = h.prev[i] + (h.cur[i] - h.prev[i]) * a;
    pos[0] = lerp[0]; pos[1] = lerp[1]; pos[2] = lerp[2];

    if (g_cfg.debug && memcmp(h.prev, h.cur, sizeof(h.cur)) != 0) g_movingTrace[(uintptr_t)self]++;

    Game_ObjProject(self, edx, a1, a2, a3, a4);

    for (int i = 0; i < 3; i++) if (pos[i] == lerp[i]) pos[i] = actual[i];
}

// ---------------------------------------------------------------------------
// Text input caret (save game name, "keyed mission", ...): the text field draw
// at 0x87f090 does 'inc [this+0x1c]' on every call and toggles the caret
// ([this+0x20]) every 4 calls. In extra frames the counter is pre-decremented
// so the game's increment leaves it unchanged and the caret blinks at the
// original rate.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t TextFieldDraw = 0x87f090;   // thiscall(field, canvas) ret 4
    static uintptr_t Sites_TextFieldDraw[] = { 0x79c057, 0x7b7ecf, 0x7ba3de, 0x7bb1f8, 0x87f19a, 0 };
}
static void __fastcall Hook_TextFieldDraw(void* self, void* edx, void* canvas)
{
    if (g_inExtraFrame) At<int>((uintptr_t)self, 0x1c) -= 1;
    ((PFN_Void1)addr::TextFieldDraw)(self, edx, canvas);
}

static bool PatchJmp(uintptr_t at, const uint8_t* expect, size_t n, void* target)
{
    if (!at) return false;
    if (memcmp((void*)at, expect, n) != 0) { Log("patch @%08X: unexpected bytes\n", (unsigned)at); return false; }
    DWORD old;
    VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old);
    *(uint8_t*)at = 0xE9;
    *(int32_t*)(at + 1) = (int32_t)((uintptr_t)target - (at + 5));
    VirtualProtect((void*)at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, 5);
    return true;
}

// ---------------------------------------------------------------------------
// Zoom memory. Entering or leaving a building, or looking into one, shows another
// scene in a world viewer through ShowScene (thiscall: scene index, ?, ?, x, y,
// scale, ?, ?; ret 0x20). Most callers ask for the scale -1, which the game
// replaces with the scene's default, so every switch reset the zoom. The main
// viewer now keeps the zoom relative to each scene's default, separately for
// outdoor maps and interiors (their defaults differ).
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t ShowScene        = 0x483a10;
    static uintptr_t ShowScene_Resume = 0x483a18;   // after the instructions copied into the stub
    static uintptr_t G_SceneOwner     = 0xBCEE6C;   // object holding the mission's scene list
    static int       SceneListOffset  = 0x7a0;      // list: data +4, count +8
    constexpr int SCN_Size         = 0x288;
    constexpr int SCN_Kind         = 0xec;          // 0 = outdoor map
    constexpr int SCN_DefaultScale = 0x118;
    constexpr int VM_Scene         = 0x124;
    constexpr int CAM_Scale        = 0x70;          // screen pixels per world unit (1 / CAM_Zoom)
    constexpr int M_Interface      = 0x1c;
    constexpr int IF_MainViewer    = 0x24;
}
constexpr float SceneDefaultScaleRequest = -1.0f;
enum SceneKind { SceneOutdoors, SceneInterior, SceneKindCount };

typedef int(__fastcall* PFN_ShowScene)(void* viewer, void* edx, int scene, void* a2, int a3, float x, float y,
                                        float scale, int a7, int a8);
static uintptr_t g_showSceneResume = 0;

__declspec(naked) static void Orig_ShowScene()
{
    __asm {
        sub esp, 0x2c
        push ebx
        mov ebx, dword ptr [esp + 0x34]
        jmp dword ptr [g_showSceneResume]
    }
}

__declspec(naked) static void Orig_ShowSceneGog()
{
    __asm {
        sub esp, 0x30
        push ebx
        push ebp
        jmp dword ptr [g_showSceneResume]
    }
}

static PFN_ShowScene Game_ShowScene = (PFN_ShowScene)&Orig_ShowScene;

struct ZoomMemory {
    uintptr_t mission;
    float relativeScale[SceneKindCount];   // 0 = nothing remembered yet
};
static ZoomMemory g_zoomMemory = {};

static uintptr_t SceneAt(int index)
{
    uintptr_t owner = *(uintptr_t*)addr::G_SceneOwner;
    uintptr_t list = owner ? At<uintptr_t>(owner, addr::SceneListOffset) : 0;
    if (!list || index < 0 || index >= At<int>(list, 8)) return 0;
    uintptr_t data = At<uintptr_t>(list, 4);
    return data ? data + (uintptr_t)index * addr::SCN_Size : 0;
}

static SceneKind KindOf(uintptr_t scene)
{
    return At<int>(scene, addr::SCN_Kind) == 0 ? SceneOutdoors : SceneInterior;
}

static uintptr_t MainViewer()
{
    uintptr_t mission = *(uintptr_t*)addr::G_Mision;
    uintptr_t ui = mission ? At<uintptr_t>(mission, addr::M_Interface) : 0;
    return ui ? At<uintptr_t>(ui, addr::IF_MainViewer) : 0;
}

static void RememberZoom(uintptr_t viewer)
{
    uintptr_t mission = *(uintptr_t*)addr::G_Mision;
    if (g_zoomMemory.mission != mission) g_zoomMemory = { mission, {} };
    uintptr_t scene = At<uintptr_t>(viewer, addr::VM_Scene), cam = At<uintptr_t>(viewer, addr::VM_Camera);
    if (!scene || !cam) return;
    const float defaultScale = At<float>(scene, addr::SCN_DefaultScale), scale = At<float>(cam, addr::CAM_Scale);
    if (defaultScale > 0 && scale > 0) g_zoomMemory.relativeScale[KindOf(scene)] = scale / defaultScale;
}

static float RememberedScale(uintptr_t scene, float requested)
{
    const float defaultScale = At<float>(scene, addr::SCN_DefaultScale);
    const bool asksForDefault = requested == SceneDefaultScaleRequest || requested == defaultScale;
    const float relative = g_zoomMemory.relativeScale[KindOf(scene)];
    return asksForDefault && defaultScale > 0 && relative > 0 ? defaultScale * relative : requested;
}

static int __fastcall Hook_ShowScene(void* viewer, void* edx, int scene, void* a2, int a3, float x, float y,
                                     float scale, int a7, int a8)
{
    const uintptr_t v = (uintptr_t)viewer;
    const uintptr_t target = SceneAt(scene);
    if (v == MainViewer() && target && target != At<uintptr_t>(v, addr::VM_Scene)) {
        RememberZoom(v);
        const float applied = RememberedScale(target, scale);
        if (g_cfg.debug)
            Log("scene switch to %d (%s) from %08X: scale %.3f requested, %.3f used\n", scene,
                KindOf(target) == SceneOutdoors ? "outdoors" : "interior", (unsigned)(uintptr_t)_ReturnAddress(),
                scale, applied);
        scale = applied;
    }
    return Game_ShowScene(viewer, edx, scene, a2, a3, x, y, scale, a7, a8);
}

static void PatchZoomMemory()
{
    static const uint8_t prolog[] = { 0x83, 0xEC, 0x2C, 0x53, 0x8B, 0x5C, 0x24, 0x34 };
    static const uint8_t prologGog[] = { 0x83, 0xEC, 0x30, 0x53, 0x55 };
    g_showSceneResume = addr::ShowScene_Resume;
    const bool ok = g_gog ? PatchJmp(addr::ShowScene, prologGog, sizeof(prologGog), (void*)&Hook_ShowScene)
                          : PatchJmp(addr::ShowScene, prolog, sizeof(prolog), (void*)&Hook_ShowScene);
    Log("zoom memory hook: %s\n", ok ? "ok" : "failed");
}

// One extra rendered frame between logic ticks, replicating WinMain's sequence.
static void DrawFrameExtra(uintptr_t juego, uintptr_t wm, float alpha)
{
    bool diagNow = g_cfg.debug >= 2 && diag::framesLeft > 0;
    if (diagNow) diag::Before();
    void* canvas = (void*)(wm + addr::WM_Canvas);
    void* video = (void*)(wm + addr::WM_Video);
    void* lockInfo = (void*)(wm + addr::WM_LockInfo);

    At<uint32_t>(wm, addr::WM_Canvas) = 0;
    if (Game_CanvasInit(canvas, nullptr, (void*)(wm + addr::WM_SurfInfo)) != 0) return;
    Game_VideoLock(video, nullptr, lockInfo);
    NoteFrameSurface(canvas);

    uint8_t limited = At<uint8_t>(juego, addr::J_FpsLimited);
    At<uint8_t>(juego, addr::J_FpsLimited) = 0;
    g_alpha = alpha;
    g_interpolating = true;
    g_inExtraFrame = 1;
    Game_Frame((void*)juego, nullptr, canvas);
    PauseComposite(canvas);
    MenuHdComposite(canvas);
    MenuDraw(canvas);
    g_inExtraFrame = 0;
    g_interpolating = false;
    At<uint8_t>(juego, addr::J_FpsLimited) = limited;

    Game_VideoUnlock(video, nullptr, lockInfo);
    if (*(uint8_t*)addr::G_SkipPresent == 0 && *(uint8_t*)addr::G_DrewFrame != 0)
        Game_VideoPresent(video, nullptr, (void*)0);
    Game_CanvasReset(canvas, nullptr);
    g_statFrames++; StatFrameInterval();
    if (diagNow) diag::After();
}

// End of a WinMain loop iteration: render extra frames until the next tick is due.
static void __fastcall Hook_EndIter(void* canvas, void* edx)
{
    Game_CanvasReset(canvas, edx);
    if (!(g_inGame && IsInGame()) && !(g_inMenu && IsMenuScreen())) return;

    uintptr_t wm = (uintptr_t)canvas - addr::WM_Canvas;
    uintptr_t juego = *(uintptr_t*)addr::G_Juego;
    double deadline = g_tickTime + g_tickInterval;
    double frameMs = 1000.0 / g_cfg.maxFps;
    bool canDraw = At<uint32_t>(wm, addr::WM_HaveVideo) != 0 && At<uint8_t>(wm, addr::WM_NoDraw) == 0;

    for (;;) {
        // Next slot on the steady frame clock; the slot after the deadline belongs to
        // the next tick's frame.
        double nextFrame = g_nextFrameSlot;
        if (!canDraw || nextFrame + 0.5 > deadline) break;
        WaitUntil(nextFrame);
        double now = NowMs();
        g_nextFrameSlot = nextFrame + frameMs;
        if (g_nextFrameSlot < now) g_nextFrameSlot = now;   // fell behind: do not try to catch up
        float alpha = (float)((now - g_tickTime) / g_tickInterval);
        if (alpha < 0.f) alpha = 0.f;
        if (alpha > 1.f) alpha = 1.f;
        uintptr_t grid = 0;
        int dragSaved[6];
        if (g_cfg.mouse) {
            // The arrow's screen position is normally polled once per tick
            // (CJuego::Update -> 0x402e00: GetCursorPos -> cursor sprite). Poll it
            // for every frame; it only moves the cursor sprite, not logic state.
            // Not while the middle button is held: rotating the view (Alt + middle
            // button in interiors) uses the mouse movement since the cursor's last
            // position, which these polls would consume.
            if (!(GetAsyncKeyState(VK_MBUTTON) & 0x8000) && !MenuBlocksGame())
                ((void(*)())addr::PollCursorPos)();

            // Inventory: draw the dragged item where the cursor is now. The item
            // itself is drawn by the manager's draw (0x8a00b0) at mgr+0x58/+0x5C,
            // its footprint outline by the grid at grid+0xA4/+0xA8.
            grid = InventoryDragGrid();
            if (grid) {
                int mx, my;
                bool ok = CursorPos(&mx, &my);
                if (ok) UiMapPoint(mx, my);
                g_dbgMX = mx; g_dbgMY = my;
                if (ok && (mx != g_tickMouseX || my != g_tickMouseY)) {
                    int dx = mx - g_tickMouseX, dy = my - g_tickMouseY;
                    for (int k = 0; k < 6; k++) {
                        int* f = DragField(grid, k);
                        dragSaved[k] = *f;
                        *f += (k & 1) ? dy : dx;
                    }
                    g_dbgInvMoved++;
                } else
                    grid = 0;
            }
        }
        DrawFrameExtra(juego, wm, alpha);
        if (grid)
            for (int k = 0; k < 6; k++) *DragField(grid, k) = dragSaved[k];
    }
    WaitUntil(deadline);

    if (g_cfg.debug) {
        double now = NowMs();
        if (g_statStart == 0) g_statStart = now;
        if (now - g_statStart >= 5000.0) {
            double s = (now - g_statStart) / 1000.0;
            Log("frame intervals (4 ms buckets): %d %d %d %d %d %d %d %d %d %d %d %d+\n", g_intervalHist[0], g_intervalHist[1], g_intervalHist[2], g_intervalHist[3], g_intervalHist[4], g_intervalHist[5], g_intervalHist[6], g_intervalHist[7], g_intervalHist[8], g_intervalHist[9], g_intervalHist[10], g_intervalHist[11]);
            memset(g_intervalHist, 0, sizeof(g_intervalHist));
            Log("ticks/s %.2f  frames/s %.1f  objects tracked %u, polygon %d, shared %d\n", g_statTicks / s,
                g_statFrames / s, (unsigned)g_objs.size(), g_statPolygon, g_statShared);
            DumpMovingTrace();
            if (g_dbgInvFrames) {
                int ws = 0, wy = 0;
                if (g_dbgWin) { __try { ws = At<int>(g_dbgWin, 0xa4); wy = At<int>(g_dbgWin, 0xa8); } __except (1) {} }
                Log("  inventory: frames %d, mgr %d (%08X), dragwin %d (%08X vt %08X), moved %d; drag pos %d,%d  "
                    "mouse now %d,%d tick %d,%d  win screen %d,%d\n",
                    g_dbgInvFrames, g_dbgInvMgr, (unsigned)g_dbgMgr, g_dbgInvWin, (unsigned)g_dbgWin, (unsigned)g_dbgWinVt,
                    g_dbgInvMoved, g_dbgDX, g_dbgDY, g_dbgMX, g_dbgMY, g_tickMouseX, g_tickMouseY, ws, wy);
                g_dbgInvFrames = g_dbgInvMgr = g_dbgInvWin = g_dbgInvMoved = 0;
            }
            g_statStart = now; g_statTicks = g_statFrames = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Resolution: see PatchHDMode (an extra video mode with the HDResolution size).
// ---------------------------------------------------------------------------
static void PatchImm32(uintptr_t at, uint8_t opcode, uint32_t expect, uint32_t value)
{
    uint8_t* p = (uint8_t*)at;
    if (p[0] != opcode || *(uint32_t*)(p + 1) != expect) {
        Log("resolution patch @%08X: unexpected bytes\n", (unsigned)at);
        return;
    }
    DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    *(uint32_t*)(p + 1) = value;
    VirtualProtect(p, 5, old, &old);
}

// Pause menu (CMAMenuInGame) and briefing (CMABriefing) switch the display to
// the fixed menu size 640x480 on activation (vtbl[7]). Their draw code already
// renders the world at the current size and centres the 640x480 menu/windows
// when the screen is larger, so keep the game resolution instead.
// ---------------------------------------------------------------------------
// Full-screen pause menu. In HD the pause menu (CMAMenuInGame, 640x480 layout)
// is made to lay itself out in the top-left 640x480 corner (as on a 640x480
// screen). After the world is drawn the corner is saved; after the whole frame
// is drawn (menu, message boxes, arrow) the pixels that differ from the saved
// world are the menu layer. The world is restored and the menu layer is drawn
// scaled over the whole screen. GetCursorPos is mapped back to menu space.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t VT_MenuInGame       = 0xB176AC;
    static uintptr_t Site_PauseWorld     = 0x7aaed8;  // call MisionDraw (0x44bcf0) in CMAMenuInGame::Draw
    static uintptr_t MisionDraw          = 0x44bcf0;
    static uintptr_t Site_PauseScreenSz  = 0x7aaee8;  // call GetScreenSize (0x8ed510) in CMAMenuInGame::Draw
    static uintptr_t Site_MenuLayoutSz   = 0x7ae026;  // call GetScreenSize in menu layout (0x7ae010)
    static uintptr_t Site_PauseLayout    = 0x7ab077;  // call 0x7ae010 from CMAMenuInGame
    static uintptr_t MenuLayout          = 0x7ae010;
    static uintptr_t GetScreenSize       = 0x8ed510;  // thiscall(video, int out[2+])
    static uintptr_t SurfLock            = 0x81d390;  // thiscall(surface, info**) -> 0 ok
    static uintptr_t SurfUnlock          = 0x81d3c0;  // thiscall(surface, info**)
    static uintptr_t IAT_GetCursorPos    = 0xC19DF8;
    // call [IAT] sites that feed menu/game logic. 0x402e41 (arrow sprite poll) is
    // deliberately left alone: the arrow must stay at the real mouse position,
    // also when the game draws it immediately on mouse moves (0x81e830).
    static uintptr_t Sites_GetCursorPos[] = { 0x8e1567, 0x8ed9f5 };
    static uintptr_t Thunk_GetCursorPos  = 0x4067dc;                             // jmp [IAT]
}

static const uint16_t kPauseKey = 0xF81F; // magenta: "no menu pixel here"
static bool g_pauseScaleActive = false;   // pause menu shown in HD with scaling
static bool g_forceMenuSize = false;      // menu layout should assume a 640x480 screen
static bool g_pauseCaptured = false;      // this frame's world corner was saved
static uintptr_t g_pauseSurface = 0;
static int g_pauseW = 0, g_pauseH = 0;
static std::vector<uint16_t> g_pauseUnder, g_pauseLayer, g_pauseBg;
static float g_pauseSX = 1, g_pauseSY = 1;
static int g_pauseDX = 0, g_pauseDY = 0, g_pauseDW = 0, g_pauseDH = 0;

typedef int(__fastcall* PFN_SurfLock)(void* surf, void* edx, void* out);
typedef void(__fastcall* PFN_GetScreenSize)(void* self, void* edx, int* out);
struct VideoMode { int w, h, bpp; uint8_t flag; uint8_t pad[3]; };
typedef int(__fastcall* PFN_VideoMode)(void* self, void* edx, void* mode);

static uint16_t* LockSurface(uintptr_t surf, int* pitchPx)
{
    void* info = nullptr;
    if (((PFN_SurfLock)addr::SurfLock)((void*)surf, nullptr, &info) != 0 || !info) return nullptr;
    *pitchPx = ((int*)info)[1] / 2;
    return *(uint16_t**)info;
}
static void UnlockSurface(uintptr_t surf)
{
    void* info = (void*)(surf + 4);
    ((PFN_SurfLock)addr::SurfUnlock)((void*)surf, nullptr, &info);
}

// Mouse messages to the game window carry client coordinates in lParam; map
// them to menu space too while the scaled pause menu is shown.
static WNDPROC g_origWndProc = nullptr;
static HWND g_gameWnd = nullptr;

static bool UiMapPoint(int& x, int& y);
static bool MenuHandleMessage(UINT msg, WPARAM wp, LPARAM lp);
static void EnemyViewMouse(UINT msg, WPARAM wp, LPARAM lp);
static LRESULT CALLBACK PauseWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (MenuHandleMessage(msg, wp, lp)) return 0;   // settings menu
    if (MenuHdHandleMessage(msg, wp, lp)) return 0;     // redesigned menu screens
    EnemyViewMouse(msg, wp, lp);
    if (g_pauseScaleActive && !g_menuHdActive && g_pauseDW > 0 && msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && msg != WM_MOUSEWHEEL) {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        x = (int)((x - g_pauseDX) / g_pauseSX);
        y = (int)((y - g_pauseDY) / g_pauseSY);
        x = x < 0 ? 0 : (x > 639 ? 639 : x);
        y = y < 0 ? 0 : (y > 479 ? 479 : y);
        lp = MAKELPARAM(x, y);
    } else if (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && msg != WM_MOUSEWHEEL) {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (MenuHdMapPoint(x, y) || UiMapPoint(x, y)) lp = MAKELPARAM(x, y);   // redesigned menu / enlarged interface
    }
    return CallWindowProcA(g_origWndProc, h, msg, wp, lp);
}

static BOOL CALLBACK FindGameWnd(HWND h, LPARAM)
{
    if (IsWindowVisible(h) && GetParent(h) == nullptr) { g_gameWnd = h; return FALSE; }
    return TRUE;
}

static bool PauseMenuIsCurrent()
{
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    uintptr_t scr = j ? CurrentScreen(j) : 0;
    return scr && addr::VT_MenuInGame && *(uintptr_t*)scr == addr::VT_MenuInGame;
}

static void PauseUpdate()
{
    if (!g_origWndProc) {
        EnumThreadWindows(GetCurrentThreadId(), FindGameWnd, 0);
        if (g_gameWnd) {
            g_origWndProc = (WNDPROC)SetWindowLongA(g_gameWnd, GWL_WNDPROC, (LONG)(LONG_PTR)PauseWndProc);
            Log("game window %08X subclassed\n", (unsigned)(uintptr_t)g_gameWnd);
        }
    }
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    const bool active = g_cfg.hdMenus && g_cfg.pauseScale && PauseMenuIsCurrent();
    if (active != g_pauseScaleActive) Log("scaled pause menu: %d\n", (int)active);
    if (g_cfg.debug && j) {
        static uintptr_t lastVt = 0;
        uintptr_t scr = CurrentScreen(j);
        uintptr_t vt = scr ? *(uintptr_t*)scr : 0;
        if (vt != lastVt) { lastVt = vt; Log("screen vt %08X (state %d)\n", (unsigned)vt, At<int>(j, addr::J_State)); }
    }
    g_pauseScaleActive = active;
}

// Screen-size queries made by the pause menu: pretend the screen is 640x480.
static void __fastcall Hook_PauseScreenSize(void* self, void* edx, int* out)
{
    ((PFN_GetScreenSize)addr::GetScreenSize)(self, edx, out);
    if (g_cfg.pauseScale && (g_pauseScaleActive || g_forceMenuSize)) { out[0] = 640; out[1] = 480; }
}
static bool PauseMenuIsCurrent();
// The GOG build inlines the in-game menu's "show window + layout" (Steam 0x7ab030)
// at many places: there the layout of any window while the pause menu is the
// current screen is forced.
static void __fastcall Hook_MenuLayoutScreenSize(void* self, void* edx, int* out)
{
    ((PFN_GetScreenSize)addr::GetScreenSize)(self, edx, out);
    const bool force = g_forceMenuSize || (g_gog && PauseMenuIsCurrent());
    // The main menu is laid out right after the introduction, still in its display mode.
    if ((g_cfg.pauseScale && force) || g_menuHdActive || g_introPanel) { out[0] = 640; out[1] = 480; }
}
static void __fastcall Hook_PauseLayout(void* self, void* edx)
{
    g_forceMenuSize = true;
    ((PFN_Void0)addr::MenuLayout)(self, edx);
    g_forceMenuSize = false;
}

// World drawn under the pause menu: save the top-left 640x480 corner.
static void __fastcall Hook_PauseWorld(void* self, void* edx, void* canvas)
{
    ((PFN_Void1)addr::MisionDraw)(self, edx, canvas);
    g_pauseCaptured = false;
    if (!g_pauseScaleActive || !canvas) return;
    uintptr_t surf = *(uintptr_t*)canvas;
    if (!surf) return;
    int w = At<int>(surf, 0x10), h = At<int>(surf, 0x14), pitch;
    if (w < 640 || h < 480 || (w == 640 && h == 480)) return;
    uint16_t* px = LockSurface(surf, &pitch);
    if (!px) return;
    g_pauseUnder.resize(640 * 480);
    for (int y = 0; y < 480; y++) {
        memcpy(&g_pauseUnder[y * 640], px + y * pitch, 640 * 2);
    }
    g_pauseBg = g_pauseUnder;   // background the menu windows are drawn on (+ backdrop, see below)
    UnlockSurface(surf);
    g_pauseSurface = surf; g_pauseW = w; g_pauseH = h;
    if (g_cfg.pauseScale == 2) {           // fit: keep 4:3
        g_pauseSY = g_pauseSX = h / 480.0f;
        g_pauseDW = (int)(640 * g_pauseSX + 0.5f); g_pauseDH = h;
        g_pauseDX = (w - g_pauseDW) / 2; g_pauseDY = 0;
    } else {                               // stretch to the whole screen
        g_pauseSX = w / 640.0f; g_pauseSY = h / 480.0f;
        g_pauseDX = g_pauseDY = 0; g_pauseDW = w; g_pauseDH = h;
    }
    g_pauseCaptured = true;
}

static inline void Unpack565(uint16_t c, int& r, int& g, int& b) { r = c >> 11; g = (c >> 5) & 63; b = c & 31; }

// Debug: write a 16-bit buffer as a 24-bit BMP (565 or 555 interpretation).
static void DumpBmp(const char* name, const uint16_t* src, int w, int h, int pitchPx, bool is555)
{
    char path[MAX_PATH];
    sprintf_s(path, "%s\\%s", g_modDir, name);
    FILE* f = nullptr;
    fopen_s(&f, path, "wb");
    if (!f) return;
    int rowBytes = (w * 3 + 3) & ~3;
    uint32_t size = 54 + rowBytes * h;
    uint8_t hdr[54] = { 'B', 'M' };
    *(uint32_t*)(hdr + 2) = size; *(uint32_t*)(hdr + 10) = 54; *(uint32_t*)(hdr + 14) = 40;
    *(int32_t*)(hdr + 18) = w; *(int32_t*)(hdr + 22) = -h; *(uint16_t*)(hdr + 26) = 1; *(uint16_t*)(hdr + 28) = 24;
    fwrite(hdr, 1, 54, f);
    std::vector<uint8_t> row(rowBytes);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint16_t c = src[y * pitchPx + x];
            int r, g, b;
            if (is555) { r = (c >> 10) & 31; g = (c >> 5) & 31; b = c & 31; r <<= 3; g <<= 3; b <<= 3; }
            else { r = (c >> 11) << 3; g = ((c >> 5) & 63) << 2; b = (c & 31) << 3; }
            row[x * 3] = (uint8_t)b; row[x * 3 + 1] = (uint8_t)g; row[x * 3 + 2] = (uint8_t)r;
        }
        fwrite(row.data(), 1, rowBytes, f);
    }
    fclose(f);
}

// ---- translucent backdrop of the pause menu ---------------------------------
// The backdrop bitmap is blended by the game (mode 3). We render it once onto
// black and once onto white to recover per-pixel premultiplied colour and
// alpha, then keep a version pre-scaled to the destination rectangle.
struct Backdrop {
    uintptr_t bmp = 0;
    int dw = 0, dh = 0;
    std::vector<uint16_t> color;   // premultiplied colour, 565, scaled to dw x dh
    std::vector<uint8_t> inv;      // (1 - alpha) * 32, scaled to dw x dh
};
static Backdrop g_backdrop;
static bool g_backdropThisFrame = false;

typedef void(__fastcall* PFN_Blit)(void* canvas, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4,
    uint32_t a5, uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10);
namespace addr {
    static uintptr_t Site_PauseBackdrop = 0x7aaf61;  // call Blit (0x7d3fe0) in CMAMenuInGame::Draw
    static uintptr_t Blit = 0x7d3fe0;
}

static void FillCorner(uintptr_t surf, uint16_t c)
{
    int pitch;
    uint16_t* px = LockSurface(surf, &pitch);
    if (!px) return;
    for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) px[y * pitch + x] = c;
    UnlockSurface(surf);
}
static void ReadCorner(uintptr_t surf, std::vector<uint16_t>& out)
{
    int pitch;
    out.resize(640 * 480);
    uint16_t* px = LockSurface(surf, &pitch);
    if (!px) return;
    for (int y = 0; y < 480; y++) memcpy(&out[y * 640], px + y * pitch, 640 * 2);
    UnlockSurface(surf);
}

static void BuildBackdrop(void* canvas, uintptr_t bmp, const uint32_t* args)
{
    uintptr_t surf = *(uintptr_t*)canvas;
    std::vector<uint16_t> r0, r1;
    FillCorner(surf, 0x0000);
    ((PFN_Blit)addr::Blit)(canvas, nullptr, args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8], args[9]);
    ReadCorner(surf, r0);
    FillCorner(surf, 0xFFFF);
    ((PFN_Blit)addr::Blit)(canvas, nullptr, args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8], args[9]);
    ReadCorner(surf, r1);
    FillCorner(surf, kPauseKey);

    // Source alpha (0..1) and premultiplied colour (0..1 per channel).
    std::vector<float> A(640 * 480), CR(640 * 480), CG(640 * 480), CB(640 * 480);
    for (int i = 0; i < 640 * 480; i++) {
        int ar, ag, ab, br, bg, bb;
        Unpack565(r0[i], ar, ag, ab);
        Unpack565(r1[i], br, bg, bb);
        float inv = ((br - ar) / 31.0f + (bg - ag) / 63.0f + (bb - ab) / 31.0f) / 3.0f;   // = 1 - alpha
        if (inv < 0) inv = 0; if (inv > 1) inv = 1;
        A[i] = 1 - inv;
        CR[i] = ar / 31.0f; CG[i] = ag / 63.0f; CB[i] = ab / 31.0f;
    }
    // Pre-scale to the destination rectangle (bilinear).
    int dw = g_pauseDW, dh = g_pauseDH;
    g_backdrop.color.resize((size_t)dw * dh);
    g_backdrop.inv.resize((size_t)dw * dh);
    for (int dy = 0; dy < dh; dy++) {
        float fy = (dy + 0.5f) / g_pauseSY - 0.5f; if (fy < 0) fy = 0;
        int y0 = (int)fy; if (y0 > 478) y0 = 478;
        float ty = fy - y0; if (ty > 1) ty = 1;
        for (int dx = 0; dx < dw; dx++) {
            float fx = (dx + 0.5f) / g_pauseSX - 0.5f; if (fx < 0) fx = 0;
            int x0 = (int)fx; if (x0 > 638) x0 = 638;
            float tx = fx - x0; if (tx > 1) tx = 1;
            int i = y0 * 640 + x0;
            float w00 = (1 - tx) * (1 - ty), w01 = tx * (1 - ty), w10 = (1 - tx) * ty, w11 = tx * ty;
            auto lerp = [&](const std::vector<float>& v) { return v[i] * w00 + v[i + 1] * w01 + v[i + 640] * w10 + v[i + 641] * w11; };
            float a = lerp(A), r = lerp(CR), g = lerp(CG), b = lerp(CB);
            int R = (int)(r * 31 + 0.5f), G = (int)(g * 63 + 0.5f), B = (int)(b * 31 + 0.5f);
            g_backdrop.color[(size_t)dy * dw + dx] = (uint16_t)((R << 11) | (G << 5) | B);
            g_backdrop.inv[(size_t)dy * dw + dx] = (uint8_t)((1 - a) * 32 + 0.5f);
        }
    }
    g_backdrop.bmp = bmp; g_backdrop.dw = dw; g_backdrop.dh = dh;
    Log("pause backdrop %08X captured (%dx%d)\n", (unsigned)bmp, dw, dh);
}

// CMAMenuInGame's backdrop blit: in scaled mode it is composited by us instead.
static void __fastcall Hook_PauseBackdrop(void* canvas, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4,
    uint32_t a5, uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10)
{
    if (!g_pauseScaleActive || !g_pauseCaptured || a1 != 0 || a2 != 0) {
        ((PFN_Blit)addr::Blit)(canvas, edx, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
        return;
    }
    uint32_t args[10] = { a1, a2, a3, a4, a5, a6, a7, a8, a9, a10 };
    uintptr_t surf = *(uintptr_t*)canvas;
    if (g_backdrop.bmp != a3 || g_backdrop.dw != g_pauseDW || g_backdrop.dh != g_pauseDH) {
        BuildBackdrop(canvas, a3, args);
        int pitch;   // put the world back into the corner
        uint16_t* px = LockSurface(surf, &pitch);
        if (px) {
            for (int y = 0; y < 480; y++) memcpy(px + y * pitch, &g_pauseUnder[y * 640], 640 * 2);
            UnlockSurface(surf);
        }
    }
    // Draw the backdrop normally (so menu text is anti-aliased against it) and
    // remember the result: menu windows are what differs from it afterwards.
    ((PFN_Blit)addr::Blit)(canvas, edx, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    ReadCorner(surf, g_pauseBg);
    g_backdropThisFrame = true;
}

// out = premultiplied backdrop + world * (1 - alpha), on packed 565 pixels.
static inline uint16_t BlendBackdrop(uint16_t world, uint16_t color, uint32_t inv32)
{
    uint32_t w = world;
    w = (w | (w << 16)) & 0x07E0F81F;
    w = ((w * inv32) >> 5) & 0x07E0F81F;
    w = (w | (w >> 16)) & 0xFFFF;
    uint32_t r = (w & 0xF800) + (color & 0xF800); if (r > 0xF800) r = 0xF800;
    uint32_t g = (w & 0x07E0) + (color & 0x07E0); if (g > 0x07E0) g = 0x07E0;
    uint32_t b = (w & 0x001F) + (color & 0x001F); if (b > 0x001F) b = 0x001F;
    return (uint16_t)(r | g | b);
}

// The arrow is not drawn into the menu layer (its soft edges would mix with
// the key colour); it is drawn after compositing at the real mouse position.
namespace addr {
    static uintptr_t DrawCursor = 0x81e990;        // thiscall(cursor, canvas) ret 4
    static uintptr_t Site_DrawCursorFrame = 0x793199;  // call in CJuego::Frame
    static uintptr_t Site_DrawCursorJmp = 0x791138;    // jmp in CJuego::DrawCursor
}
static void DrawRealCursor(void* canvas);
static int g_uiLastCount = 0;   // enlarged interface areas shown in the last frame
static bool UiCursorMapped();
static bool MenuBlocksGame();
static void __fastcall Hook_DrawCursor(void* cur, void* edx, void* canvas)
{
    if (MenuBlocksGame()) return;   // settings menu: it draws its own arrow
    if (g_menuHdActive) return;     // drawn over the finished screen by MenuHdComposite
    if (!g_pauseScaleActive && UiCursorMapped()) {
        // Enlarged interface: the game's cursor position is mapped into the original
        // interface area; draw the arrow at the real position.
        DrawRealCursor(canvas);
        return;
    }
    if (g_pauseScaleActive) {
        // Never draw the arrow at the menu-space position; with compositing it is
        // drawn by PauseComposite, otherwise draw it at the real position now.
        if (!g_pauseCaptured) DrawRealCursor(canvas);
        return;
    }
    ((PFN_Void1)addr::DrawCursor)(cur, edx, canvas);
}

static void DrawRealCursor(void* canvas)
{
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    uintptr_t cur = j ? At<uintptr_t>(j, 0xd0) : 0;
    if (!cur || !canvas) return;
    POINT p;
    if (!(*(BOOL(WINAPI**)(POINT*))addr::IAT_GetCursorPos)(&p)) return;
    if (g_gameWnd) ScreenToClient(g_gameWnd, &p);
    int sx = At<int>(cur, 0xc), sy = At<int>(cur, 0x10);
    At<int>(cur, 0xc) = p.x; At<int>(cur, 0x10) = p.y;
    ((PFN_Void1)addr::DrawCursor)((void*)cur, nullptr, canvas);
    At<int>(cur, 0xc) = sx; At<int>(cur, 0x10) = sy;
}

// After the whole frame is drawn: extract the menu layer and draw it scaled.
static void PauseComposite(void* canvas)
{
    if (!g_pauseCaptured) return;
    g_pauseCaptured = false;
    bool backdrop = g_backdropThisFrame;
    g_backdropThisFrame = false;
    int pitch;
    uint16_t* px = LockSurface(g_pauseSurface, &pitch);
    if (!px) return;

    static int dumpCountdown = 50;   // ~ a moment after the pause menu appeared
    bool dumpNow = g_cfg.debug && dumpCountdown > 0 && --dumpCountdown == 0;
    if (dumpNow) {
        DumpBmp("pause_world.bmp", g_pauseUnder.data(), 640, 480, 640, false);
        DumpBmp("pause_menu.bmp", px, 640, 480, pitch, false);
    }
    g_pauseLayer.resize(640 * 480);
    static std::vector<uint8_t> mask;
    mask.resize(640 * 480);
    for (int y = 0; y < 480; y++) {
        uint16_t* row = px + y * pitch;
        for (int x = 0; x < 640; x++) {
            uint16_t c = row[x];
            g_pauseLayer[y * 640 + x] = c;
            mask[y * 640 + x] = c != g_pauseBg[y * 640 + x];
        }
        memcpy(row, &g_pauseUnder[y * 640], 640 * 2);   // clean world back
    }
    // Translucent backdrop over the sharp world.
    if (backdrop && g_backdrop.dw == g_pauseDW && g_backdrop.dh == g_pauseDH) {
        for (int dy = 0; dy < g_pauseDH; dy++) {
            uint16_t* out = px + (g_pauseDY + dy) * pitch + g_pauseDX;
            const uint16_t* col = &g_backdrop.color[(size_t)dy * g_pauseDW];
            const uint8_t* inv = &g_backdrop.inv[(size_t)dy * g_pauseDW];
            for (int dx = 0; dx < g_pauseDW; dx++) out[dx] = BlendBackdrop(out[dx], col[dx], inv[dx]);
        }
    }
    // Scaled draw with bilinear filtering inside the menu, nearest at its edges.
    for (int dy = 0; dy < g_pauseDH; dy++) {
        float fy = (dy + 0.5f) / g_pauseSY - 0.5f;
        if (fy < 0) fy = 0;
        int y0 = (int)fy; if (y0 > 478) y0 = 478;
        float ty = fy - y0; if (ty > 1) ty = 1;
        int yn = (int)((dy + 0.5f) / g_pauseSY); if (yn > 479) yn = 479;
        uint16_t* out = px + (g_pauseDY + dy) * pitch + g_pauseDX;
        for (int dx = 0; dx < g_pauseDW; dx++) {
            float fx = (dx + 0.5f) / g_pauseSX - 0.5f;
            if (fx < 0) fx = 0;
            int x0 = (int)fx; if (x0 > 638) x0 = 638;
            float tx = fx - x0; if (tx > 1) tx = 1;
            int xn = (int)((dx + 0.5f) / g_pauseSX); if (xn > 639) xn = 639;
            int i00 = y0 * 640 + x0;
            if (!mask[yn * 640 + xn]) continue;
            if (mask[i00] && mask[i00 + 1] && mask[i00 + 640] && mask[i00 + 641]) {
                int r[4], g[4], b[4];
                Unpack565(g_pauseLayer[i00], r[0], g[0], b[0]);
                Unpack565(g_pauseLayer[i00 + 1], r[1], g[1], b[1]);
                Unpack565(g_pauseLayer[i00 + 640], r[2], g[2], b[2]);
                Unpack565(g_pauseLayer[i00 + 641], r[3], g[3], b[3]);
                float w00 = (1 - tx) * (1 - ty), w01 = tx * (1 - ty), w10 = (1 - tx) * ty, w11 = tx * ty;
                int R = (int)(r[0] * w00 + r[1] * w01 + r[2] * w10 + r[3] * w11 + 0.5f);
                int G = (int)(g[0] * w00 + g[1] * w01 + g[2] * w10 + g[3] * w11 + 0.5f);
                int B = (int)(b[0] * w00 + b[1] * w01 + b[2] * w10 + b[3] * w11 + 0.5f);
                out[dx] = (uint16_t)((R << 11) | (G << 5) | B);
            } else {
                out[dx] = g_pauseLayer[yn * 640 + xn];
            }
        }
    }
    UnlockSurface(g_pauseSurface);
    DrawRealCursor(canvas);
    static int finalDumps = 0, finalCountdown = 120;
    if (g_cfg.debug && finalDumps < 4 && --finalCountdown <= 0) {
        finalCountdown = 120;
        char name[32];
        sprintf_s(name, "pause_final_%d.bmp", ++finalDumps);
        px = LockSurface(g_pauseSurface, &pitch);
        if (px) { DumpBmp(name, px, g_pauseW, g_pauseH, pitch, false); UnlockSurface(g_pauseSurface); }
    }
}

static bool UiMapPoint(int& x, int& y);
// All of the game's cursor reads go through here: in the scaled pause menu,
// map the screen position back into the 640x480 menu space.
static BOOL WINAPI Hook_GetCursorPos(POINT* p)
{
    BOOL r = (*(BOOL(WINAPI**)(POINT*))addr::IAT_GetCursorPos)(p);
    if (r && p && (!g_pauseScaleActive || g_menuHdActive)) {
        int x = p->x, y = p->y;
        if (MenuHdMapPoint(x, y) || UiMapPoint(x, y)) { p->x = x; p->y = y; }
    }
    if (r && p && g_pauseScaleActive && !g_menuHdActive && g_pauseDW > 0) {
        int x = (int)((p->x - g_pauseDX) / g_pauseSX);
        int y = (int)((p->y - g_pauseDY) / g_pauseSY);
        p->x = x < 0 ? 0 : (x > 639 ? 639 : x);
        p->y = y < 0 ? 0 : (y > 479 ? 479 : y);
    }
    return r;
}

static bool PatchIndirectToDirect(uintptr_t at, uint8_t modrm, uint8_t newOp, void* target,
                                  uintptr_t iat = addr::IAT_GetCursorPos)
{
    if (!at) return false;
    uint8_t* p = (uint8_t*)at;
    if (p[0] != 0xFF || p[1] != modrm || *(uint32_t*)(p + 2) != iat) {
        Log("indirect call patch @%08X: unexpected bytes\n", (unsigned)at);
        return false;
    }
    DWORD old;
    VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old);
    p[0] = newOp;
    *(int32_t*)(p + 1) = (int32_t)((uintptr_t)target - (at + 5));
    p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 6);
    return true;
}

// The game only takes the mouse position while WindowFromPoint(cursor) is its
// window (Steam 0x402e51 arrow poll, 0x8eda0b mouse input). cnc-ddraw reports the
// cursor in game pixels, so with a game resolution above the desktop's (scaled
// down) the point leaves the real screen before the game's right / bottom edge
// and the cursor stops there. Points inside the game resolution belong to the
// game window while it is in the foreground.
namespace addr {
    static uintptr_t IAT_WindowFromPoint = 0xC19DFC;
    static uintptr_t Sites_WindowFromPoint[] = { 0x402e51, 0x8eda0b };
}
constexpr uint8_t kModrmCallIndirect = 0x15, kOpCallRel32 = 0xE8;

static bool PointInGameResolution(POINT pt)
{
    void* video = *(void**)addr::G_Video;
    if (!video) return false;
    VideoMode mode = {};
    ((PFN_VideoMode)addr::GetScreenSize)(video, nullptr, &mode);
    return pt.x >= 0 && pt.y >= 0 && pt.x < mode.w && pt.y < mode.h;
}

static HWND WINAPI Hook_WindowFromPoint(POINT pt)
{
    HWND hit = (*(HWND(WINAPI**)(POINT))addr::IAT_WindowFromPoint)(pt);
    if (hit == g_gameWnd || !g_gameWnd || GetForegroundWindow() != g_gameWnd) return hit;
    return PointInGameResolution(pt) ? g_gameWnd : hit;
}

static void PatchCursorBeyondDesktop()
{
    bool ok = true;
    for (uintptr_t site : addr::Sites_WindowFromPoint)
        ok &= PatchIndirectToDirect(site, kModrmCallIndirect, kOpCallRel32, (void*)&Hook_WindowFromPoint,
                                    addr::IAT_WindowFromPoint);
    Log("cursor beyond the desktop size: %s\n", ok ? "ok" : "FAILED");
}

static bool InstallCursorHooks();
static void PatchScaledPause()
{
    bool ok = PatchBranch(addr::Site_PauseWorld, addr::MisionDraw, (void*)&Hook_PauseWorld);
    ok &= PatchBranch(addr::Site_PauseScreenSz, addr::GetScreenSize, (void*)&Hook_PauseScreenSize);
    ok &= PatchBranch(addr::Site_MenuLayoutSz, addr::GetScreenSize, (void*)&Hook_MenuLayoutScreenSize);
    ok &= PatchBranch(addr::Site_PauseLayout, addr::MenuLayout, (void*)&Hook_PauseLayout);
    ok &= PatchBranch(addr::Site_PauseBackdrop, addr::Blit, (void*)&Hook_PauseBackdrop);
    ok &= InstallCursorHooks();
    Log("scaled pause menu hooks: %s\n", ok ? "ok" : "FAILED");
}

static bool PatchScaledPauseOnce()
{
    static bool done = false;
    if (!done) { done = true; PatchScaledPause(); }
    return true;
}

// The cursor's set-position (0x81ea20) draws the arrow straight to the window
// when the position changes (0x81e910, call at 0x81ea45); not while the settings
// menu is open.
namespace addr {
    static uintptr_t Site_CursorDrawNow = 0x81ea45;
    static uintptr_t CursorDrawNow = 0x81e910;   // thiscall(cursor)
}
static void __fastcall Hook_CursorDrawNow(void* cur, void* edx)
{
    if (MenuBlocksGame()) return;
    ((PFN_Void0)addr::CursorDrawNow)(cur, edx);
}
// GOG build: the position-change paths call the inner draw (0x90ad70, thiscall
// with 3 arguments) directly.
namespace addr {
    static uintptr_t Sites_CursorDrawInner[2] = { 0, 0 };
    static uintptr_t CursorDrawInner = 0;
}
typedef void(__fastcall* PFN_Void3)(void* self, void* edx, void* a1, void* a2, void* a3);
static void __fastcall Hook_CursorDrawInner(void* cur, void* edx, void* a1, void* a2, void* a3)
{
    if (MenuBlocksGame()) return;
    ((PFN_Void3)addr::CursorDrawInner)(cur, edx, a1, a2, a3);
}

static bool g_cursorReadHooks = false;
static bool InstallCursorHooks()
{
    if (g_cursorReadHooks) return true;
    g_cursorReadHooks = true;
    bool ok = PatchBranch(addr::Site_DrawCursorFrame, addr::DrawCursor, (void*)&Hook_DrawCursor);
    if (addr::Site_CursorDrawNow)
        ok &= PatchBranch(addr::Site_CursorDrawNow, addr::CursorDrawNow, (void*)&Hook_CursorDrawNow);
    for (uintptr_t site : addr::Sites_CursorDrawInner)
        if (site) ok &= PatchBranch(site, addr::CursorDrawInner, (void*)&Hook_CursorDrawInner);
    ok &= PatchBranch(addr::Site_DrawCursorJmp, addr::DrawCursor, (void*)&Hook_DrawCursor);
    for (uintptr_t s : addr::Sites_GetCursorPos) PatchIndirectToDirect(s, 0x15, 0xE8, (void*)&Hook_GetCursorPos);
    PatchIndirectToDirect(addr::Thunk_GetCursorPos, 0x25, 0xE9, (void*)&Hook_GetCursorPos);
    return ok;
}

// ---------------------------------------------------------------------------
// Game bug at high resolutions: the map-background blitters split the source
// area into 64x64 tiles and keep per-tile bookkeeping in fixed-size arrays (the
// scaled ones 0x856880 / 0x856ea0: 24 columns at esp+0x64, 22 rows at esp+0x188;
// all of them: a row of tile pointers at 0xC10248). A large screen needs more
// tiles than that (zoomed in at 1920x1080, or already at zoom 1 from 2560 pixels
// wide / 1440 high), the arrays overflow and the game crashes. Large blits are
// split into rectangles that each fit.
//
// The camera's map draw picks a dispatcher by zoom (Steam 0x857b36: 0x857570
// scaled, 0x8578c0 at zoom 1; GOG 0x953ea0: 0x953890 / 0x953c50), and each
// dispatcher one blitter per lighting variant. Signature of all of them
// (thiscall, ret 0x1c):
//   bool Blit(uint16_t* dst, int pitchPx, float srcX, float srcY, int w, int h, uint32_t extra)
// this+0x30 = source pixels per screen pixel (scaled blitters; 1 for the others),
// this+0x20 = source pixels per world unit (srcX/srcY are world units). 'extra'
// is passed through unchanged.
// ---------------------------------------------------------------------------
struct TileBlitter {
    uintptr_t fn, site;
    bool scaled;
};
namespace addr {
    static TileBlitter TileBlitters[] = {
        { 0x856880, 0x857851, true },  { 0x856ea0, 0x85788f, true },  { 0x854440, 0x8577ea, true },
        { 0x851420, 0x857a26, false }, { 0x8553f0, 0x857a88, false }, { 0x855c40, 0x857ac8, false },
    };
    static uintptr_t TileCacheColCap = 0x8587ce;
}
typedef uint32_t(__fastcall* PFN_TileBlit)(void* self, void* edx, uint16_t* dst, int pitch,
    float srcX, float srcY, int w, int h, uint32_t extra);

static uint32_t SplitTileBlit(const TileBlitter& blitter, void* self, uint16_t* dst, int pitch,
    float srcX, float srcY, int w, int h, uint32_t extra)
{
    const PFN_TileBlit orig = (PFN_TileBlit)blitter.fn;
    const float step = blitter.scaled ? *(float*)((uintptr_t)self + 0x30) : 1.0f;   // source px per screen px
    const float pxPerUnit = *(float*)((uintptr_t)self + 0x20);
    const float maxSrc = 64.0f * 16;                         // keep each call well within the arrays
    int chunk = (step > 0) ? (int)(maxSrc / step) : w;
    if (chunk < 16) chunk = 16;
    // Anything that does not look like a sane screen rectangle goes to the game unchanged.
    if ((w <= chunk && h <= chunk) || pxPerUnit <= 0 || w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return orig(self, nullptr, dst, pitch, srcX, srcY, w, h, extra);

    const float unitsPerScreenPx = step / pxPerUnit;
    uint32_t result = 0;
    for (int y = 0; y < h; y += chunk) {
        int ch = (h - y < chunk) ? h - y : chunk;
        for (int x = 0; x < w; x += chunk) {
            int cw = (w - x < chunk) ? w - x : chunk;
            result |= orig(self, nullptr, dst + (size_t)y * pitch + x, pitch,
                           srcX + x * unitsPerScreenPx, srcY + y * unitsPerScreenPx, cw, ch, extra) & 0xFF;
        }
    }
    return result;
}

// ---- crash forensics: ring buffer of recent blits + access-violation logger ----
struct BlitRec {
    uint32_t fn, self, dst, pitch, flags; float srcX, srcY; int w, h;
    float step, ppu, f2c; int f48, f4c, f50, f54, f64, f68, f6c;
    uint32_t surfBase; int surfPitch, surfW, surfH; uint32_t tick;
};
static BlitRec g_blitRing[64];
static volatile LONG g_blitRingPos = 0;
static uint32_t g_surfBase = 0;
static int g_surfPitch = 0, g_surfW = 0, g_surfH = 0;

static void RecordBlit(uint32_t fn, void* self, uint16_t* dst, int pitch, float srcX, float srcY, int w, int h, uint32_t flags)
{
    BlitRec& r = g_blitRing[InterlockedIncrement(&g_blitRingPos) & 63];
    uintptr_t s = (uintptr_t)self;
    r = { fn, (uint32_t)s, (uint32_t)(uintptr_t)dst, (uint32_t)pitch, (uint32_t)flags, srcX, srcY, w, h,
          At<float>(s, 0x30), At<float>(s, 0x20), At<float>(s, 0x2c),
          At<int>(s, 0x48), At<int>(s, 0x4c), At<int>(s, 0x50), At<int>(s, 0x54),
          At<int>(s, 0x64), At<int>(s, 0x68), At<int>(s, 0x6c),
          g_surfBase, g_surfPitch, g_surfW, g_surfH, g_tick };
}

constexpr LONG kMaxLoggedCrashes = 3;
constexpr uint32_t kGameCodeBegin = 0x401000, kGameCodeEnd = 0xAE8000;
constexpr int kStackScanDwords = 2048, kMaxLoggedReturnAddresses = 24;

static bool IsGameCode(uint32_t a) { return a >= kGameCodeBegin && a < kGameCodeEnd; }

static HMODULE ModuleOf(uint32_t a)
{
    HMODULE m = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)(uintptr_t)a, &m);
    return m;
}

static bool IsOwnModule(uint32_t a) { return ModuleOf(a) == ModuleOf((uint32_t)(uintptr_t)&IsOwnModule); }

static const char* ModuleNameOf(uint32_t a)
{
    static char name[MAX_PATH];
    HMODULE m = ModuleOf(a);
    if (!m || !GetModuleFileNameA(m, name, sizeof(name))) return "?";
    const char* slash = strrchr(name, '\\');
    return slash ? slash + 1 : name;
}

// No frame pointers in the game, so list stack values that point into its code
// right after a call instruction (likely return addresses, newest first).
static bool FollowsCall(uint32_t a)
{
    const uint8_t* p = (const uint8_t*)(uintptr_t)a;
    return p[-5] == 0xE8 || (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) || (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10) ||
           (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10);
}

static void LogGameReturnAddresses(const uint32_t* esp)
{
    char line[1024];
    int len = sprintf_s(line, "stack:"), found = 0;
    __try {
        for (int i = 0; i < kStackScanDwords && found < kMaxLoggedReturnAddresses; i++) {
            uint32_t v = esp[i];
            if (!IsGameCode(v) || !FollowsCall(v)) continue;
            len += sprintf_s(line + len, sizeof(line) - len, " %06X(+%X)", v, i * 4);
            found++;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("%s\n", line);
}

static LONG CALLBACK CrashVeh(EXCEPTION_POINTERS* e)
{
    static LONG done = 0;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    static LONG foreignLogged = 0;
    uint32_t eip = (uint32_t)e->ContextRecord->Eip;
    // Faults in other modules are logged too (some, like probes under __try, are
    // handled later and harmless), but never in this DLL, which probes memory itself.
    if (!IsGameCode(eip)) {
        if (IsOwnModule(eip) || InterlockedIncrement(&foreignLogged) > kMaxLoggedCrashes)
            return EXCEPTION_CONTINUE_SEARCH;
    } else if (InterlockedIncrement(&done) > kMaxLoggedCrashes) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    Log("\n*** CRASH: access violation at %08X in %s (%s %08X) ***\n", eip, ModuleNameOf(eip),
        e->ExceptionRecord->ExceptionInformation[0] ? "write" : "read",
        (unsigned)e->ExceptionRecord->ExceptionInformation[1]);
    Log("eax=%08X ebx=%08X ecx=%08X edx=%08X esi=%08X edi=%08X ebp=%08X esp=%08X\n",
        (unsigned)c->Eax, (unsigned)c->Ebx, (unsigned)c->Ecx, (unsigned)c->Edx, (unsigned)c->Esi,
        (unsigned)c->Edi, (unsigned)c->Ebp, (unsigned)c->Esp);
    LogGameReturnAddresses((const uint32_t*)c->Esp);
    LONG pos = g_blitRingPos;
    for (int i = 15; i >= 0; i--) {
        const BlitRec& r = g_blitRing[(pos - i) & 63];
        if (!r.fn) continue;
        long long off = (long long)r.dst - r.surfBase;
        int row = r.surfPitch ? (int)(off / 2 / r.surfPitch) : 0, col = r.surfPitch ? (int)(off / 2 % r.surfPitch) : 0;
        Log("  blit[-%d] fn=%06X tick=%u self=%08X dst=%08X (row %d col %d of %dx%d pitch %d) pitch=%d extra=%08X "
            "src=(%.2f %.2f) wh=%dx%d step=%.4f ppu=%.4f f2c=%.4f b=(%d %d %d %d) map=(%d %d %d)\n",
            i, r.fn, r.tick, r.self, r.dst, row, col, r.surfW, r.surfH, r.surfPitch, (int)r.pitch, r.flags,
            r.srcX, r.srcY, r.w, r.h, r.step, r.ppu, r.f2c, r.f48, r.f4c, r.f50, r.f54, r.f64, r.f68, r.f6c);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// Called with the frame canvas before the game draws: remember the screen surface.
static void NoteFrameSurface(void* canvas)
{
    if (!canvas) return;
    uintptr_t surf = *(uintptr_t*)canvas;
    if (!surf) return;
    __try {
        g_surfBase = At<uint32_t>(surf, 4);
        g_surfPitch = At<int>(surf, 8) / 2;
        g_surfW = At<int>(surf, 0x10);
        g_surfH = At<int>(surf, 0x14);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

template <size_t Index>
static uint32_t __fastcall Hook_TileBlit(void* self, void* edx, uint16_t* dst, int pitch,
    float srcX, float srcY, int w, int h, uint32_t extra)
{
    const TileBlitter& blitter = addr::TileBlitters[Index];
    RecordBlit((uint32_t)blitter.fn, self, dst, pitch, srcX, srcY, w, h, extra);
    return SplitTileBlit(blitter, self, dst, pitch, srcX, srcY, w, h, extra);
}

static void* const kTileBlitHooks[] = {
    (void*)&Hook_TileBlit<0>, (void*)&Hook_TileBlit<1>, (void*)&Hook_TileBlit<2>,
    (void*)&Hook_TileBlit<3>, (void*)&Hook_TileBlit<4>, (void*)&Hook_TileBlit<5>,
};
static_assert(sizeof(kTileBlitHooks) / sizeof(kTileBlitHooks[0]) ==
              sizeof(addr::TileBlitters) / sizeof(addr::TileBlitters[0]), "one hook per tile blitter");

static bool PatchTileBlitters()
{
    bool ok = true;
    for (size_t i = 0; i < sizeof(kTileBlitHooks) / sizeof(kTileBlitHooks[0]); i++)
        ok &= PatchBranch(addr::TileBlitters[i].site, addr::TileBlitters[i].fn, kTileBlitHooks[i]);
    return ok;
}

// ---------------------------------------------------------------------------
// Cheats. The mission input handler 0x4a87b0 (called at 0x4477ae) feeds typed
// characters (WM_CHAR) to a password matcher (0x5ca430 on 0xBCF134, at 0x4a8826);
// on a match it sets CJuego+0xEA, which enables the cheat keys (table 0xB933A0).
// The Steam build changed the password from GONZOANDJON (original and Legacy) to
// PYROFOREVER. Both are accepted here, in any letter case. Cheats=1 sets the
// flag before every input event, so no password is needed.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t Site_CheatInput = 0x4477ae;
    static uintptr_t CheatInput      = 0x4a87b0;
    static uintptr_t Site_CheatMatch = 0x4a8826;
    static uintptr_t CheatMatch      = 0x5ca430;
    constexpr int J_CheatsOn            = 0xea;
}
static const char* const kCheatWords[] = { "PYROFOREVER", "GONZOANDJON" };
static int g_cheatPos[_countof(kCheatWords)];

static bool __fastcall Hook_CheatMatch(void* self, void* edx, int ch)
{
    char c = (char)toupper(ch & 0xFF);
    bool hit = false;
    for (int i = 0; i < (int)_countof(kCheatWords); i++) {
        const char* w = kCheatWords[i];
        int& pos = g_cheatPos[i];
        if (w[pos] == c) pos++;
        else pos = (w[0] == c) ? 1 : 0;
        if (!w[pos]) { pos = 0; hit = true; }
    }
    if (hit) Log("cheats enabled by password\n");
    return hit;
}

typedef bool(__fastcall* PFN_CheatInput)(void* self, void* edx, void* msg);
static bool __fastcall Hook_CheatInput(void* self, void* edx, void* msg)
{
    if (g_cfg.cheats) {
        uintptr_t juego = *(uintptr_t*)addr::G_Juego;
        if (juego) At<uint8_t>(juego, addr::J_CheatsOn) = 1;
    }
    return ((PFN_CheatInput)addr::CheatInput)(self, edx, msg);
}

// ---------------------------------------------------------------------------
// Performance: textured polygon rasterizer (water). For every polygon edge on
// every scanline, 0x839840 evaluates the texture coordinates at the edge from
// scratch with x87 code and a slow manual float->int truncation. Equivalent
// SSE version (thiscall, 3 args, ret 0xC):
//   void EdgeUV(uint32_t y, int32_t* u, int32_t* v)
//   word [this+0x46] = y
//   edge = (byte [this+0x48] && [this+8]->y <= y) ? second edge : first edge
//   [this+0x24] = (y - edge.y) * slopeU + edge.u     (slopes +0x14/+0x18 or +0x1C/+0x20)
//   [this+0x28] = (y - edge.y) * slopeV + edge.v
//   *u = trunc(float([this+0x24] * 65536)), *v = trunc(float([this+0x28] * 65536))
// Edge record: +4 y, +8 u, +0xC v (floats).
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t RastEdgeUV = 0x839840;
}
static inline int32_t TruncLow32(float f)
{
    // x87 fistp to a 64-bit integer, low 32 bits kept
    if (f > -2147483648.0f && f < 2147483648.0f) return _mm_cvtt_ss2si(_mm_set_ss(f));
    return (int32_t)(int64_t)f;
}
static void __fastcall Fast_RastEdgeUV(uint8_t* self, void*, uint32_t y, int32_t* outU, int32_t* outV)
{
    *(uint16_t*)(self + 0x46) = (uint16_t)y;
    const float fy = (float)(double)y;
    const float* e = *(const float**)(self + 8);
    float su, sv;
    if (self[0x48] && e[1] <= fy) {
        su = *(float*)(self + 0x1c); sv = *(float*)(self + 0x20);
    } else {
        e = *(const float**)(self + 0);
        su = *(float*)(self + 0x14); sv = *(float*)(self + 0x18);
    }
    const double d = (double)fy - e[1];
    const float u = (float)(d * su + e[2]);
    const float v = (float)(d * sv + e[3]);
    *(float*)(self + 0x24) = u;
    *(float*)(self + 0x28) = v;
    *outU = TruncLow32((float)((double)u * 65536.0));
    *outV = TruncLow32((float)((double)v * 65536.0));
}

// Water span renderer 0x83a2d0 (thiscall, 7 args, ret 0x1C): draws the part of
// one screen row that lies inside a run of the water mask, textured from a 256x256
// 8-bit texture through a 16-bit palette. Layer (this): +0x18 texture, +0x1C
// palette, +0x44 polygons (0x4C each: +0xC du/dx, +0x10 dv/dx, 16.16), +0x50 row
// table (span list pointer, span count), +0x54 rows, +0x58 first row, +0x5C/+0x60/
// +0x64 cached row/count/span. Span: word poly, short x0, short x1.
// Literal C translation of the original (same results, including its quirks),
// with the pixel loop kept in registers instead of global variables.
namespace addr {
    static uintptr_t WaterSpanRow = 0x83a2d0;
}
#pragma pack(push, 1)
struct WaterSpan { uint16_t poly; int16_t x0, x1; };
#pragma pack(pop)

static void __fastcall Fast_WaterSpanRow(uint8_t* L, void*, uint32_t y, uint32_t step, uint32_t runLen,
    uint32_t xBase, uint32_t* count, uint32_t* xpos, uint16_t** pdst)
{
    const uint32_t y0 = *(uint32_t*)(L + 0x58);
    if (y < y0 || y >= *(uint32_t*)(L + 0x54) + y0) return;
    const uint32_t X = *xpos;
    const uint32_t runLen16 = runLen << 16;
    const int32_t xs = (int32_t)((X + xBase) >> 16);
    const int32_t xe = (int32_t)((runLen16 + X + xBase) >> 16);

    const WaterSpan* p;
    int32_t n;
    const WaterSpan* cp = *(const WaterSpan**)(L + 0x64);
    if (*(uint32_t*)(L + 0x5c) == y && *(int32_t*)(L + 0x60) > 0 && cp && cp->x0 < xs) {
        p = cp; n = *(int32_t*)(L + 0x60);
    } else {
        const uint32_t* rec = (const uint32_t*)(*(uintptr_t*)(L + 0x50) + (y - y0) * 8);
        p = (const WaterSpan*)(uintptr_t)rec[0]; n = (int32_t)rec[1];
    }
    if (p->x0 >= xe) return;
    if (n > 0) {
        while (xs >= p->x1) { n--; p++; if (n <= 0) break; }
    }
    if (n == 0) return;
    if (p->x0 >= xe) return;
    *(int32_t*)(L + 0x60) = n;
    *(const WaterSpan**)(L + 0x64) = p;
    *(uint32_t*)(L + 0x5c) = y;

    uint8_t* const polys = *(uint8_t**)(L + 0x44);
    const uint8_t* const tex = *(const uint8_t**)(L + 0x18);
    const uint16_t* const pal = *(const uint16_t**)(L + 0x1c);
    uint8_t* poly = polys + p->poly * 0x4c;
    int32_t U, V;
    Fast_RastEdgeUV(poly, nullptr, y, &U, &V);
    {
        const int32_t du = *(int32_t*)(poly + 0xc), dv = *(int32_t*)(poly + 0x10);
        U += (xs - p->x0) * du;
        V += (xs - p->x0) * dv;
    }
    int32_t duStep = (int32_t)(((int64_t)*(int32_t*)(poly + 0xc) * (int32_t)step) >> 16);
    int32_t dvStep = (int32_t)(((int64_t)*(int32_t*)(poly + 0x10) * (int32_t)step) >> 16);
    uint16_t* dst = *pdst;
    uint32_t pixLeft = (runLen16 - X) / step;
    if (pixLeft > *count) pixLeft = *count;

#define WATER_PIXEL(u, v) pal[tex[(((uint32_t)(u) >> 16) & 0xff) | ((((uint32_t)(v) >> 16) & 0xff) << 8)]]
    if (pixLeft > 2) {
        int32_t x1 = p->x1;
        uint32_t xb = xBase + X;
        *xpos = X + pixLeft * step;
        for (;;) {
            if ((xb >> 16) >= (uint32_t)x1) break;
            uint32_t m = (((uint32_t)x1 << 16) - xb) / step;
            if (m > pixLeft) { m = pixLeft; pixLeft = 0; }
            else pixLeft -= m;
            if (m != 0) {
                *count -= m;
                xb += m * step;
                for (uint32_t i = 0; i < m; i++) {
                    dst[i] = WATER_PIXEL(U, V);
                    U += duStep; V += dvStep;
                }
                dst += m;
            }
            // next span of this row
            if (--n <= 0) break;
            p++;
            *(int32_t*)(L + 0x60) = n;
            *(const WaterSpan**)(L + 0x64) = p;
            poly = polys + p->poly * 0x4c;
            duStep = (int32_t)(((int64_t)*(int32_t*)(poly + 0xc) * (int32_t)step) >> 16);
            dvStep = (int32_t)(((int64_t)*(int32_t*)(poly + 0x10) * (int32_t)step) >> 16);
            x1 = p->x1;
            Fast_RastEdgeUV(poly, nullptr, y, &U, &V);
            if (pixLeft == 0) break;
        }
    }
    // remaining pixels of the run with the current span's texture coordinates
    while (*count != 0 && (*xpos >> 16) < runLen) {
        *dst++ = WATER_PIXEL(U, V);
        U += duStep; V += dvStep;
        (*count)--;
        *xpos += step;
    }
#undef WATER_PIXEL
    *pdst = dst;
}

// Compares the replacement with the original on random inputs (before patching).
static int SelfTestWaterSpanRow()
{
    typedef void(__fastcall* PFN)(uint8_t*, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t*, uint32_t*, uint16_t**);
    PFN orig = (PFN)addr::WaterSpanRow;
    uint32_t seed = 777;
    auto r32 = [&]() { seed = seed * 1664525u + 1013904223u; return seed; };
    auto rf = [&]() { return (r32() >> 8) / 16777216.0f; };
    std::vector<uint8_t> tex(65536);
    std::vector<uint16_t> pal(256);
    for (auto& t : tex) t = (uint8_t)r32();
    for (auto& c : pal) c = (uint16_t)r32();
    int bad = 0;
    for (int it = 0; it < 4000; it++) {
        // polygons with edges
        const int NP = 8;
        float edges[NP][2][4];
        uint8_t polysA[NP * 0x4c], polysB[NP * 0x4c];
        memset(polysA, 0, sizeof(polysA));
        for (int i = 0; i < NP; i++) {
            uint8_t* q = polysA + i * 0x4c;
            for (int e = 0; e < 2; e++) {
                edges[i][e][0] = 0; edges[i][e][1] = rf() * 600;
                edges[i][e][2] = rf() * 400 - 50; edges[i][e][3] = rf() * 400 - 50;
            }
            *(float**)(q + 0) = edges[i][0]; *(float**)(q + 8) = edges[i][1];
            for (int k = 0x14; k <= 0x20; k += 4) *(float*)(q + k) = rf() * 4 - 2;
            q[0x48] = (uint8_t)(r32() & 1);
            *(int32_t*)(q + 0xc) = (int32_t)(r32() % 0x40000) - 0x20000;
            *(int32_t*)(q + 0x10) = (int32_t)(r32() % 0x40000) - 0x20000;
        }
        memcpy(polysB, polysA, sizeof(polysA));
        // spans for 4 rows
        WaterSpan spans[4][10];
        uint32_t rowsA[4][2], rowsB[4][2];
        for (int rr = 0; rr < 4; rr++) {
            int ns = 1 + (int)(r32() % 10), x = (int)(r32() % 200);
            for (int s = 0; s < ns; s++) {
                int w = 1 + (int)(r32() % 80);
                spans[rr][s] = { (uint16_t)(r32() % NP), (int16_t)x, (int16_t)(x + w) };
                x += w + (int)(r32() % 3 == 0 ? r32() % 20 : 0);
            }
            rowsA[rr][0] = (uint32_t)(uintptr_t)spans[rr]; rowsA[rr][1] = (uint32_t)ns;
        }
        memcpy(rowsB, rowsA, sizeof(rowsA));
        alignas(16) uint8_t LA[0x6c] = {}, LB[0x6c] = {};
        *(const uint8_t**)(LA + 0x18) = tex.data(); *(const uint16_t**)(LA + 0x1c) = pal.data();
        *(uint32_t*)(LA + 0x54) = 4; *(uint32_t*)(LA + 0x58) = 100;
        *(uint32_t*)(LA + 0x5c) = 0xFFFFFFFF;
        memcpy(LB, LA, sizeof(LA));
        *(uint8_t**)(LA + 0x44) = polysA; *(uint8_t**)(LB + 0x44) = polysB;
        *(uint32_t**)(LA + 0x50) = &rowsA[0][0]; *(uint32_t**)(LB + 0x50) = &rowsB[0][0];
        // several runs on the same layer (exercises the span cache)
        for (int run = 0; run < 4; run++) {
            uint32_t y = 99 + r32() % 6;
            uint32_t step = 0x4000 + r32() % 0x30000;
            uint32_t runLen = 1 + r32() % 300;
            uint32_t xBase = (r32() % 300) << 16;
            uint32_t X = r32() % (runLen << 16);
            uint32_t cnt = 1 + r32() % 400;
            uint16_t bufA[1024], bufB[1024];
            memset(bufA, 0xCD, sizeof(bufA)); memset(bufB, 0xCD, sizeof(bufB));
            uint32_t cA = cnt, cB = cnt, xA = X, xB = X;
            uint16_t* dA = bufA + 8; uint16_t* dB = bufB + 8;
            orig(LA, nullptr, y, step, runLen, xBase, &cA, &xA, &dA);
            Fast_WaterSpanRow(LB, nullptr, y, step, runLen, xBase, &cB, &xB, &dB);
            bool same = cA == cB && xA == xB && (dA - bufA) == (dB - bufB) &&
                        memcmp(bufA, bufB, sizeof(bufA)) == 0 && memcmp(polysA, polysB, sizeof(polysA)) == 0 &&
                        memcmp(LA + 0x5c, LB + 0x5c, 4) == 0 && *(int32_t*)(LA + 0x60) == *(int32_t*)(LB + 0x60) &&
                        (uint8_t*)*(WaterSpan**)(LA + 0x64) - (uint8_t*)spans == (uint8_t*)*(WaterSpan**)(LB + 0x64) - (uint8_t*)spans;
            if (!same) {
                if (bad < 5) Log("  water span mismatch it=%d run=%d: count %u/%u xpos %08X/%08X dst %d/%d\n", it, run,
                                 cA, cB, xA, xB, (int)(dA - bufA), (int)(dB - bufB));
                bad++;
            }
        }
    }
    return bad;
}

// Compares the replacement with the original on random inputs (before patching).
static int SelfTestRastEdgeUV()
{
    typedef void(__fastcall* PFN)(uint8_t*, void*, uint32_t, int32_t*, int32_t*);
    PFN orig = (PFN)addr::RastEdgeUV;
    uint32_t seed = 12345;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
    int bad = 0;
    for (int i = 0; i < 20000; i++) {
        alignas(16) uint8_t a[0x50] = {}, b[0x50] = {};
        float e1[4] = { 0, rnd() * 1200, rnd() * 600 - 100, rnd() * 600 - 100 };
        float e2[4] = { 0, rnd() * 1200, rnd() * 600 - 100, rnd() * 600 - 100 };
        *(float**)(a + 0) = e1; *(float**)(a + 8) = e2;
        for (int k = 0x14; k <= 0x20; k += 4) *(float*)(a + k) = rnd() * 8 - 4;
        a[0x48] = (i & 1) ? 1 : 0;
        memcpy(b, a, sizeof(a));
        uint32_t y = (uint32_t)(rnd() * 1300);
        int32_t u1, v1, u2, v2;
        orig(a, nullptr, y, &u1, &v1);
        Fast_RastEdgeUV(b, nullptr, y, &u2, &v2);
        if (u1 != u2 || v1 != v2 || memcmp(a, b, sizeof(a)) != 0) {
            if (bad < 5) Log("  edge uv mismatch y=%u: %d,%d vs %d,%d\n", y, u1, v1, u2, v2);
            bad++;
        }
    }
    return bad;
}

static void PatchPerformance()
{
    int bad = SelfTestRastEdgeUV();
    Log("rasterizer self-test: %d/20000 mismatches\n", bad);
    if (bad > 20) { Log("rasterizer optimizations NOT applied\n"); return; }
    int badSpan = SelfTestWaterSpanRow();
    Log("water span self-test: %d/16000 mismatches\n", badSpan);
    static const uint8_t prolog[] = { 0x83, 0xEC, 0x08, 0x8B, 0x44, 0x24, 0x0C, 0x8B, 0xD0 };
    static const uint8_t prologSpan[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x28, 0x8B, 0x45, 0x08 };
    bool ok = PatchJmp(addr::RastEdgeUV, prolog, sizeof(prolog), (void*)&Fast_RastEdgeUV);
    if (badSpan == 0)
        ok &= PatchJmp(addr::WaterSpanRow, prologSpan, sizeof(prologSpan), (void*)&Fast_WaterSpanRow);
    Log("rasterizer optimizations: %s%s\n", ok ? "ok" : "FAILED", badSpan ? " (water spans NOT replaced)" : "");
}

// ---------------------------------------------------------------------------
// Map background cache. The camera's map draw 0x7e7de0 (thiscall(canvas, ctx),
// ret 8; called from the world draw at 0x7eaeab, before the objects) draws the
// map background tiles and the animated water. Between two logic ticks it only
// depends on the camera, so when an extra frame has exactly the same camera as
// the tick frame, the background drawn in the tick frame is copied back instead
// of being drawn again. Canvas: +0 surface, +4 x, +8 y, +0xC w, +0x10 h (clip
// rectangle in surface pixels); surface: +4 pixels, +8 pitch (bytes), +0x10 w,
// +0x14 h.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t Site_MapDraw = 0x7eaeab;
    static uintptr_t MapDraw      = 0x7e7de0;
}
struct BgCache {
    uintptr_t cam = 0;
    uint32_t tick = 0xFFFFFFFF;
    bool valid = false;
    uint32_t key[20] = {};
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint16_t> px;
};
static BgCache g_bg[4];
static uint32_t g_bgHits = 0, g_bgMisses = 0;

static int BgKey(uintptr_t cam, const int32_t* cv, uintptr_t surf, uint32_t drawState, uint32_t* k)
{
    int n = 0;
    for (int off = 0x68; off < 0x78; off += 4) k[n++] = At<uint32_t>(cam, off);   // position, 1/zoom, zoom
    k[n++] = At<uint32_t>(cam, 0x30); k[n++] = At<uint32_t>(cam, 0x34);
    k[n++] = At<uint32_t>(cam, 0x94); k[n++] = At<uint32_t>(cam, 0x98);
    k[n++] = At<uint32_t>(cam, 0x90);
    k[n++] = At<uint32_t>(cam, 0x28);   // rotation angle
    for (int i = 1; i < 5; i++) k[n++] = (uint32_t)cv[i];
    k[n++] = At<uint32_t>(surf, 8);
    k[n++] = drawState;
    return n;
}

// Draws the map background through draw(), or copies it from the tick frame.
template <class DrawFn>
static void MapDrawCached(uintptr_t cam, const int32_t* cv, uint32_t drawState, DrawFn draw)
{
    uintptr_t surf = cv ? (uintptr_t)cv[0] : 0;
    uint8_t* base = surf ? At<uint8_t*>(surf, 4) : nullptr;
    if (!g_active || !base || !g_inGame && !g_inMenu) {
        draw();
        return;
    }
    const int pitch = At<int>(surf, 8), sw = At<int>(surf, 0x10), sh = At<int>(surf, 0x14);
    int x0 = cv[1], y0 = cv[2], x1 = cv[1] + cv[3], y1 = cv[2] + cv[4];
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > sw) x1 = sw;
    if (y1 > sh) y1 = sh;
    if (x1 <= x0 || y1 <= y0) { draw(); return; }

    BgCache* c = nullptr;
    for (auto& e : g_bg) if (e.cam == cam) { c = &e; break; }
    if (!c) { static int rr = 0; c = &g_bg[rr++ & 3]; c->cam = cam; c->valid = false; }

    uint32_t key[20];
    int nk = BgKey(cam, cv, surf, drawState, key);
    const int w = x1 - x0, h = y1 - y0;
    if (g_inExtraFrame && c->valid && c->tick == g_tick && memcmp(key, c->key, nk * 4) == 0 &&
        c->x == x0 && c->y == y0 && c->w == w && c->h == h) {
        for (int y = 0; y < h; y++)
            memcpy(base + (size_t)(y0 + y) * pitch + x0 * 2, &c->px[(size_t)y * w], (size_t)w * 2);
        g_bgHits++;
        return;
    }
    draw();
    g_bgMisses++;
    if (g_cfg.debug && g_bgMisses % 500 == 0)
        Log("map background cache: %u copied, %u drawn\n", g_bgHits, g_bgMisses);
    if (!g_inExtraFrame) {
        // tick frame: remember the background for this tick's extra frames
        c->px.resize((size_t)w * h);
        for (int y = 0; y < h; y++)
            memcpy(&c->px[(size_t)y * w], base + (size_t)(y0 + y) * pitch + x0 * 2, (size_t)w * 2);
        memcpy(c->key, key, nk * 4);
        c->x = x0; c->y = y0; c->w = w; c->h = h;
        c->tick = g_tick;
        c->valid = true;
    }
}

// Steam: the camera's map draw wrapper, thiscall(canvas, ctx); ctx +0x18 = draw flags.
typedef void(__fastcall* PFN_MapDraw)(void* cam, void* edx, void* canvas, void* ctx);
static void __fastcall Hook_MapDraw(void* self, void* edx, void* canvas, void* ctx)
{
    const uint32_t drawFlags = ctx ? At<uint32_t>((uintptr_t)ctx, 0x18) : 0;
    MapDrawCached((uintptr_t)self, (const int32_t*)canvas, drawFlags,
                  [&] { ((PFN_MapDraw)addr::MapDraw)(self, edx, canvas, ctx); });
}

// GOG: the wrapper is inlined into the world draw (0x90fbf0), which calls the inner
// map draw 0x90e030 (= Steam 0x7e75b0) at 0x90fd50: thiscall(canvas, background, origin).
typedef void(__fastcall* PFN_MapDrawInner)(void* cam, void* edx, void* canvas, void* background, void* origin);
static void __fastcall Hook_MapDrawInner(void* self, void* edx, void* canvas, void* background, void* origin)
{
    MapDrawCached((uintptr_t)self, (const int32_t*)canvas, (uint32_t)(uintptr_t)background,
                  [&] { ((PFN_MapDrawInner)addr::MapDraw)(self, edx, canvas, background, origin); });
}

static void PatchMapCache()
{
    void* hook = g_gog ? (void*)&Hook_MapDrawInner : (void*)&Hook_MapDraw;
    bool ok = PatchBranch(addr::Site_MapDraw, addr::MapDraw, hook);
    Log("map background cache: %s\n", ok ? "ok" : "FAILED");
}

// ---------------------------------------------------------------------------
// Game bug: quick clicks in the inventory are ignored. The game turns a left click
// that follows the previous one within the double-click time and 5 pixels into a
// double-click event (0x208 instead of 0x202, see 0x7967b0). The inventory grid
// (CVentanaCuadriculaInv, event handler 0x930790) only reacts to 0x202, so picking
// up and dropping an item quickly in the same place does nothing. Its switch maps
// event - 0x201 through the byte table at 0x93092C; send 0x208 to the 0x202 case
// (as the game already does for 0x20A / 0x204).
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t InvGridEventCases = 0x93092c;   // byte per game event, from kGameEventFirst
}
constexpr int kGameEventFirst = 0x201, kGameEventClick = 0x202, kGameEventDoubleClick = 0x208;
static void PatchInventoryDoubleClick()
{
    uint8_t* p = (uint8_t*)(addr::InvGridEventCases + (kGameEventDoubleClick - kGameEventFirst));
    const uint8_t* click = (const uint8_t*)(addr::InvGridEventCases + (kGameEventClick - kGameEventFirst));
    if (*p != 3 || *click != 1) { Log("inventory double-click fix: unexpected bytes\n"); return; }
    DWORD old;
    VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old);
    *p = 1;
    VirtualProtect(p, 1, old, &old);
    Log("inventory double-click fix: ok\n");
}

// ---------------------------------------------------------------------------
// Right click as the eye cursor (Tab) and a left click: on an enemy it shows what they
// see, and again on the same enemy hides it; on the ground it puts the eye there.
// Acts when the button is released without moving the mouse, since dragging draws a
// selection box, and only if the press itself did nothing in the game (cancel a
// cursor, select somebody). The hooked call asks whether the thing under the mouse is
// one of the player's; the game makes it for the press and for the release, and not
// when there is a cursor to cancel.
// ---------------------------------------------------------------------------
typedef bool (__fastcall* PFN_IsOwn)(void* ui, void* edx, void* thing);
typedef int  (__fastcall* PFN_PickMouse)(void* ui, void* edx, void* pick);     // 0 = something there
typedef void (__fastcall* PFN_PickAt)(void* camera, void* edx, void* pick, int x, int y);
typedef void* (__fastcall* PFN_Get)(void* self, void* edx);
typedef void (__fastcall* PFN_ShowView)(void* mission, void* edx, void* enemy);
typedef void (__fastcall* PFN_PutEye)(void* mission, void* edx, void* position, int area);
static uintptr_t kSiteIsOwn = 0x897994, kIsOwn = 0x88e3a0, kPickMouse = 0x88ddb0, kPickAt = 0x4847a0, kCamera = 0x438d00, kViewOf = 0x4ee1e0, kDriver = 0x58cc00;
static uintptr_t kEnemyViewMission = 0xbcee6c, kEnemyViewRoot = 0xbd57ec;
static uintptr_t kShowView = 0x451540, kHideView = 0x4515a0, kPutEye = 0x4514e0, kRemoveEye = 0x4515b0;

static enum { ClickIdle, ClickPressed, ClickPressFree, ClickReleased } g_enemyViewClick;
static POINT g_enemyViewPress;

static void EnemyViewMouse(UINT msg, WPARAM wp, LPARAM lp)
{
    const POINT at = { (short)LOWORD(lp), (short)HIWORD(lp) };
    if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK) {
        g_enemyViewClick = wp & MK_LBUTTON ? ClickIdle : ClickPressed;
        g_enemyViewPress = at;
    } else if (msg == WM_MOUSEMOVE || msg == WM_RBUTTONUP) {
        const bool moved = abs(at.x - g_enemyViewPress.x) > 4 || abs(at.y - g_enemyViewPress.y) > 4;
        if (msg == WM_RBUTTONUP) g_enemyViewClick = g_enemyViewClick == ClickPressFree && !moved ? ClickReleased : ClickIdle;
        else if (moved && g_enemyViewClick != ClickReleased) g_enemyViewClick = ClickIdle;
    }
}

static void EnemyViewClick(void* ui)
{
    void* mission = *(void**)kEnemyViewMission;
    void* views = At<void*>(*(uintptr_t*)kEnemyViewRoot, 0x1c);
    void* camera = views ? ((PFN_Get)kCamera)(views, nullptr) : nullptr;
    uint8_t pick[64] = {};
    if (!mission || !camera || ((PFN_PickMouse)kPickMouse)(ui, nullptr, pick)) return;
    // What is under the mouse depends on the cursor, and the normal one passes through
    // enemies. Look again as the eye cursor. The camera keeps its last answer for a
    // position, so make it forget that before and after.
    constexpr int CursorNormal = 0, CursorEye = 3;
    int& cursor = *(int*)((uintptr_t)ui + 0x30);
    int& lastX = *(int*)((uintptr_t)camera + 0x1e4);
    if (cursor != CursorNormal) return;
    cursor = CursorEye;
    lastX = -1;
    ((PFN_PickAt)kPickAt)(camera, nullptr, pick, At<int>((uintptr_t)camera, 0x130), At<int>((uintptr_t)camera, 0x134));
    lastX = -1;
    cursor = CursorNormal;

    uintptr_t enemy = *(uintptr_t*)(pick + 0x1c);
    const uintptr_t object = *(uintptr_t*)(pick + 0x24);
    if (!enemy && object) enemy = At<uintptr_t>(object, 0xc);
    if (void* vehicle = enemy ? At<void*>(enemy, 0xa8) : nullptr)
        if (void* driver = ((PFN_Get)kDriver)(vehicle, nullptr)) enemy = At<uintptr_t>((uintptr_t)driver, 0x10);
    if (!enemy || !((PFN_Get)kViewOf)((void*)enemy, nullptr)) {
        ((PFN_PutEye)kPutEye)(mission, nullptr, pick + 8, *(int*)(pick + 0x18));
        return;
    }
    const uintptr_t view = At<uintptr_t>((uintptr_t)mission, 0x17c);
    const bool shown = view && At<bool>(view, 1) && !At<bool>(view, 8) && At<uintptr_t>(view, 0xc) == enemy;
    if (shown) ((PFN_Get)kHideView)(mission, nullptr);
    else ((PFN_ShowView)kShowView)(mission, nullptr, (void*)enemy);
    ((PFN_Get)kRemoveEye)(mission, nullptr);
}

static bool __fastcall Hook_RightClick(void* ui, void* edx, void* thing)
{
    if (((PFN_IsOwn)kIsOwn)(ui, edx, thing)) return true;
    if (g_enemyViewClick == ClickPressed) g_enemyViewClick = ClickPressFree;
    else if (g_enemyViewClick == ClickReleased) {
        g_enemyViewClick = ClickIdle;
        if (g_cfg.enemyView) EnemyViewClick(ui);
    }
    return false;
}

static void PatchEnemyView()
{
    Log("right click enemy view: %s\n", PatchBranch(kSiteIsOwn, kIsOwn, (void*)&Hook_RightClick) ? "ok" : "failed");
}

// ---------------------------------------------------------------------------
// Game bug: crash while drawing a polygon outline. The outline
// routine (0x81b340) allocates three row buffers of width + 2 bytes, but its
// neighbour scan (at 0x81b5dd) reads index width + 2. The byte past the end is
// usually other heap data; when a buffer ends at the end of a memory page it is
// an access violation. The buffers are allocated with spare zero bytes.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t GameAlloc = 0x8dced0;   // operator new, cdecl(size)
    static uintptr_t Sites_PolygonRowAlloc[3] = { 0x81b3b9, 0x81b3c3, 0x81b3cb };
}
constexpr size_t PolygonRowSlack = 4;
typedef void*(__cdecl* PFN_Alloc)(size_t size);

static void* __cdecl Alloc_PolygonRow(size_t size)
{
    uint8_t* p = (uint8_t*)((PFN_Alloc)addr::GameAlloc)(size + PolygonRowSlack);
    if (p) memset(p + size, 0, PolygonRowSlack);
    return p;
}

static void PatchPolygonRowOverread()
{
    int ok = 0;
    for (uintptr_t site : addr::Sites_PolygonRowAlloc)
        ok += PatchBranch(site, addr::GameAlloc, (void*)&Alloc_PolygonRow) ? 1 : 0;
    Log("polygon outline overread fix: %d/3\n", ok);
}

// ---------------------------------------------------------------------------
// Game bug: after an incorrect key on the Missions screen no mission can be started.
// The game remembers the last key entered in KEYED MISSION and tries it on every start
// (0x7c36a0), but an emptied field does not replace it (0x885d40). An incorrect key is
// now cleared, both the one remembered and the text in the field. That happens once the
// message is answered: the game then repeats the click on Start Game, which gets here
// again, and without a key would start the selected mission.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t Site_IncorrectKey = 0x7c37e6;   // opens the "INCORRECT KEY" message
    static uintptr_t OpenMessage       = 0x8701c0;   // thiscall(panel, kind, text id, window, 1, 0)
    static uintptr_t ListItemAt        = 0x8868d0;   // thiscall(list, index)
    // Of the panel: the list with the key as its only item. Of the item: the text editor
    // (null while not editing) and the key. Of the editor: its text and the cursor.
    constexpr int PanelAnswer = 0x8c;                // of the message, 0 until there is one
    constexpr int MissionsKeyList = 0xd4, KeyItemEditor = 8, KeyItemKey = 0xc, EditorText = 4, EditorCursor = 0x18;
}

static int __fastcall Hook_IncorrectKey(uint8_t* panel, void*, int kind, int text, void* window, int a4, int a5)
{
    const bool answered = *(int*)(panel + addr::PanelAnswer) != 0;
    void* list = answered ? *(void**)(panel + addr::MissionsKeyList) : nullptr;
    uint8_t* item = list ? ((uint8_t*(__thiscall*)(void*, int))addr::ListItemAt)(list, 0) : nullptr;
    if (item) {
        if (char* key = *(char**)(item + addr::KeyItemKey)) *key = 0;
        if (uint8_t* editor = *(uint8_t**)(item + addr::KeyItemEditor)) {
            if (char* typed = *(char**)(editor + addr::EditorText)) *typed = 0;
            *(int*)(editor + addr::EditorCursor) = 0;
        }
    }
    return ((int(__thiscall*)(void*, int, int, void*, int, int))addr::OpenMessage)(panel, kind, text, window, a4, a5);
}

static void PatchIncorrectKey()
{
    bool ok = PatchBranch(addr::Site_IncorrectKey, addr::OpenMessage, (void*)&Hook_IncorrectKey);
    Log("incorrect mission key fix: %s\n", ok ? "ok" : "FAILED");
}

// ---------------------------------------------------------------------------
// Game bug: crash during an alarm (many noise rings). The routine that turns an
// effect image into a sprite (Steam around 0x80a790, GOG 0x90c3d0) reads, for
// every non-empty pixel, the pixel above it at row pointer - row size. For row 0
// that is memory before the image; the value read is used as a table index and
// can point far outside the table. Row 0 is given a copy of itself preceded by a
// row of zeros (nothing above the image).
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t Site_EffectRowFetch   = 0x80a79a;   // mov edi, [ecx+edx*4]; add edi, [eax+0x24]
    static uintptr_t EffectRowFetch_Resume = 0x80a7a0;
}
constexpr int MaxEffectRowBytes = 8192;
static uint8_t g_effectRowPad[2 * MaxEffectRowBytes];
static const uint8_t* g_effectRow = nullptr;
static uintptr_t g_effectRowResume = 0;

static const uint8_t* __cdecl EffectRowWithZerosAbove(const uint8_t* row, int rowBytes)
{
    if (rowBytes <= 0 || rowBytes > MaxEffectRowBytes) return row;
    memset(g_effectRowPad, 0, rowBytes);
    memcpy(g_effectRowPad + rowBytes, row, rowBytes);
    return g_effectRowPad + rowBytes;
}

// Steam: row index in edx, row pointer to edi, width in pixels in ebp.
__declspec(naked) static void Stub_EffectRowFetch()
{
    __asm {
        mov edi, dword ptr [ecx + edx * 4]
        add edi, dword ptr [eax + 0x24]
        test edx, edx
        jnz done_
        pushad
        lea eax, [ebp + ebp]
        push eax
        push edi
        call EffectRowWithZerosAbove
        add esp, 8
        mov dword ptr [g_effectRow], eax
        popad
        mov edi, dword ptr [g_effectRow]
    done_:
        jmp dword ptr [g_effectRowResume]
    }
}

// GOG: row index at [esp+0x14], row pointer to ebp, row size in bytes in ebx.
__declspec(naked) static void Stub_EffectRowFetchGog()
{
    __asm {
        mov ebp, dword ptr [edx + ecx * 4]
        mov ecx, dword ptr [eax + 0x24]
        xor eax, eax
        add ebp, ecx
        cmp dword ptr [esp + 0x14], 0
        jne done_
        pushad
        push ebx
        push ebp
        call EffectRowWithZerosAbove
        add esp, 8
        mov dword ptr [g_effectRow], eax
        popad
        mov ebp, dword ptr [g_effectRow]
    done_:
        jmp dword ptr [g_effectRowResume]
    }
}

static void PatchEffectRowOverread()
{
    static const uint8_t code[] = { 0x8B, 0x3C, 0x91, 0x03, 0x78, 0x24 };
    static const uint8_t codeGog[] = { 0x8B, 0x2C, 0x8A, 0x8B, 0x48, 0x24, 0x33, 0xC0, 0x03, 0xE9 };
    g_effectRowResume = addr::EffectRowFetch_Resume;
    const bool ok = g_gog ? PatchJmp(addr::Site_EffectRowFetch, codeGog, sizeof(codeGog), (void*)&Stub_EffectRowFetchGog)
                          : PatchJmp(addr::Site_EffectRowFetch, code, sizeof(code), (void*)&Stub_EffectRowFetch);
    Log("effect sprite overread fix: %s\n", ok ? "ok" : "failed");
}

// ---------------------------------------------------------------------------
// Key mapping (MAPEADOINPUT.MSB): each key keeps a fixed list of the 20 actions
// that use it, and loading (Steam 0x7a5f10, GOG 0x4668e4) does not check the limit. ALT is
// already in 19, so a few more ALT combinations overwrite the next keys and crash
// the game. The list is only searched for actions whose last key was pressed, so
// the other keys of a combination do not need to be listed.
// ---------------------------------------------------------------------------
static uintptr_t g_keyListAdd = 0x7a5f17, g_keyListSkip = 0x7a5f4c;
// eax = key, [esp+0x24] = its position in the combination, [esp+0x2c] = number of keys
__declspec(naked) static void Stub_KeyListAdd()
{
    __asm {
        mov ecx, dword ptr [esp + 0x24]
        inc ecx
        cmp ecx, dword ptr [esp + 0x2c]
        jne skip_
        mov ecx, dword ptr [esp + 0x14]
        imul eax, eax, 0x68
        jmp dword ptr [g_keyListAdd]
    skip_:
        jmp dword ptr [g_keyListSkip]
    }
}

// The same for the GOG version.
__declspec(naked) static void Stub_KeyListAddGog()
{
    __asm {
        mov ecx, dword ptr [esp + 0x24]
        inc ecx
        cmp ecx, dword ptr [esp + 0x2c]
        jne skip_
        lea ecx, [eax + eax * 2]
        xor esi, esi
        lea edx, [eax + ecx * 4]
        jmp dword ptr [g_keyListAdd]
    skip_:
        jmp dword ptr [g_keyListSkip]
    }
}

static void PatchKeyListOverflow()
{
    static const uint8_t code[] = { 0x8B, 0x4C, 0x24, 0x14, 0x6B, 0xC0, 0x68, 0x8B, 0x7C, 0x08, 0x18 };
    static const uint8_t codeGog[] = { 0x8D, 0x0C, 0x40, 0x33, 0xF6, 0x8D, 0x14, 0x88 };
    const bool ok = g_gog ? PatchJmp(0x4668e4, codeGog, sizeof(codeGog), (void*)&Stub_KeyListAddGog)
                          : PatchJmp(0x7a5f10, code, sizeof(code), (void*)&Stub_KeyListAdd);
    Log("key combination limit fix: %s\n", ok ? "ok" : "failed");
}

// ---------------------------------------------------------------------------
// Scrolling with letter keys (WASD, ESDF). The game reads SCROLL_x (KEY_D) from the
// key mapping, but it only tracks 32 keys as "held down" and no letter is among
// them, so a letter never scrolls. Answer for the letters, alone or with ALT, at the
// places where the mission asks whether a key that scrolls, turns the camera or drives
// a vehicle is held.
// ---------------------------------------------------------------------------
struct GameKeyCombo { int count; int keys[3]; int blockerCount; int* blockers; };
struct GameKey      { int code; const char* name; bool shared, untracked; int device; int index; int actionCount; int actions[20]; };
static_assert(sizeof(GameKeyCombo) == 0x18 && sizeof(GameKey) == 0x68, "game structures");

typedef bool (__fastcall* PFN_ActionHeld)(void* map, void* edx, int action);
static uintptr_t kActionHeld = 0x79b340;
static uintptr_t kSitesScrollHeld[14] = { 0x439c2c, 0x439c55, 0x439c7e, 0x439ca6,     // left, right, up, down
                                          0x439cdb, 0x439d1f,                         // CAMARA_LEFT, CAMARA_RIGHT: turn
                                          0x89bacc, 0x89bae6, 0x89baff, 0x89bb19,     // VEHICULO_x, the same four directions
                                          0x8cb2c6, 0x8cb2e0, 0x8cb2f9, 0x8cb313 };

static bool __fastcall Hook_ScrollHeld(void* map, void* edx, int action)
{
    if (((PFN_ActionHeld)kActionHeld)(map, edx, action)) return true;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) return false;   // Ctrl+S saves
    const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    const uintptr_t m = (uintptr_t)map;
    const int n = At<int>(m, 0x3898 + action * 12);
    const GameKeyCombo* combos = At<GameKeyCombo*>(m, 0x389c + action * 12);
    for (int i = 0; i < n; i++) {
        const GameKey* keys = (const GameKey*)(m + 4);
        if (combos[i].count != (alt ? 2 : 1) || (alt && strcmp(keys[combos[i].keys[0]].name, "KEY_ALT"))) continue;
        const GameKey& key = keys[combos[i].keys[alt ? 1 : 0]];
        if (key.device != 0 || key.code < 'A' || key.code > 'Z') continue;
        if (!(GetAsyncKeyState(key.code) & 0x8000) || MenuBlocksGame()) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid == GetCurrentProcessId();
    }
    return false;
}

static void PatchLetterScroll()
{
    bool ok = true;
    for (uintptr_t site : kSitesScrollHeld)
        ok &= PatchBranch(site, kActionHeld, (void*)&Hook_ScrollHeld);
    Log("scrolling with letter keys: %s\n", ok ? "ok" : "failed");
}

// ---------------------------------------------------------------------------
// Key shown on the action buttons. The game cuts the name of the key to one letter,
// so ALT+Y would be shown as "A". Show the whole combination and widen the black
// box behind it, which is part of the button's picture (one letter wide).
// ---------------------------------------------------------------------------
typedef void (__fastcall* PFN_KeyText)(void* map, void* edx, int action, char* out, int size, int brackets);
typedef void (__fastcall* PFN_DrawText)(void* canvas, void* edx, void* font, int x, int y, uint32_t color, const char* text, int a6);
typedef uint16_t (__fastcall* PFN_FontGlyph)(void* font, void* edx, uint32_t ch);
typedef int (__fastcall* PFN_FontAdvance)(void* font, void* edx, uint32_t glyph);
static uintptr_t kKeyText = 0x79b600, kDrawText = 0x7d6aa0, kFontAdvance = 0x7d6fc0, kFontGlyph = 0x7d6f90;
static uintptr_t kSiteButtonKeyText = 0x939db9, kSiteButtonKeyDraw = 0x939e52;
static char g_buttonKey[24];   // "ALT+Y", or empty for a single key

static void __fastcall Hook_ButtonKeyText(void* map, void* edx, int action, char* out, int size, int brackets)
{
    ((PFN_KeyText)kKeyText)(map, edx, action, out, size, brackets);
    g_buttonKey[0] = 0;
    const uintptr_t m = (uintptr_t)map;
    if (At<int>(m, 0x3898 + action * 12) < 1) return;
    const GameKeyCombo& combo = At<GameKeyCombo*>(m, 0x389c + action * 12)[0];
    if (combo.count != 2) return;
    const GameKey* keys = (const GameKey*)(m + 4);
    const char* first = keys[combo.keys[0]].name;
    _snprintf_s(g_buttonKey, _TRUNCATE, "%s+%s", strcmp(first, "CONTROL") ? first : "CTRL", keys[combo.keys[1]].name);
}

static void __fastcall Hook_ButtonKeyDraw(void* canvas, void* edx, void* font, int x, int y, uint32_t color, const char* text, int a6)
{
    if (g_buttonKey[0]) {
        text = g_buttonKey;
        int width = 0;
        for (const char* c = text; *c; c++)
            width += ((PFN_FontAdvance)kFontAdvance)(font, nullptr, ((PFN_FontGlyph)kFontGlyph)(font, nullptr, (uint8_t)*c));
        const uintptr_t surf = *(uintptr_t*)canvas;
        const RECT box = { x - 3, y - 7, x + width + 1, y + 3 };
        int pitch;
        if (box.left >= 0 && box.top >= 0 && box.right <= At<int>(surf, 0x10) && box.bottom <= At<int>(surf, 0x14))
            if (uint16_t* px = LockSurface(surf, &pitch)) {
                for (int row = box.top; row < box.bottom; row++)
                    for (int col = box.left; col < box.right; col++)
                        px[(size_t)row * pitch + col] = row == box.top || col == box.left ? 0x6B4D : 0;
                UnlockSurface(surf);
            }
    }
    ((PFN_DrawText)kDrawText)(canvas, edx, font, x, y, color, text, a6);
}

static void PatchButtonKeys()
{
    const bool ok = PatchBranch(kSiteButtonKeyText, kKeyText, (void*)&Hook_ButtonKeyText) &&
                    PatchBranch(kSiteButtonKeyDraw, kDrawText, (void*)&Hook_ButtonKeyDraw);
    Log("key combinations on buttons: %s\n", ok ? "ok" : "failed");
}

// Key presets (key_presets.h)
static uintptr_t kFileManager = 0xbcbaec, kOutputDir = 0x128;   // the path of the OUTPUT folder, or of the game for GOG
static const char* g_outputPrefix = "";
static uintptr_t kReadGameFile = 0x8e7d70, kGameFree = 0x8ff02a, kGame = 0xbcbad4, kReloadKeys = 0x793760;
static uintptr_t kKeysLoad = 0x7c08f0, kKeysSave = 0x7c0820;
static uintptr_t kSiteKeysOpen = 0x7c0e52, kSiteKeysReset = 0x7c0b2a, kSiteKeysClose = 0x7c0e97;

// ---------------------------------------------------------------------------
// Interface scaling (UIScale). The mission's windows are a flat list under the
// root window (V_CVentana, vtable 0xAF2E94, draw = vtbl[2] drawing the children):
// the world viewer covering the screen, plus small interface windows at native
// size (the terminal in the top right corner; in the inventory the grid, faces
// and buttons in the top left). Per screen corner the area covered by interface
// windows is saved right after the world viewer has drawn; after the root has
// drawn all children, whatever changed in that area is the interface (no matter
// which window or routine drew it). The world is put back and the interface is
// drawn enlarged, anchored to its corner. Mouse messages to the game window
// and the game's cursor position reads that fall into an enlarged area are
// mapped back to the original area; the arrow is drawn at the real position.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t VT_RootWindow = 0xAF2E94;   // V_CVentana
}
static PFN_Void1 g_rootWindowDraw = nullptr;

struct UiArea {
    bool right, bottom;      // anchor corner
    int x, y, w, h;          // original area on the surface
    int dx, dy, dw, dh;      // enlarged area
    std::vector<uint16_t> world;   // the world below, saved after the viewer drew
};
static UiArea g_uiAreas[4];
static int g_uiAreaCount = 0;
static bool g_uiSaved = false;
static UiArea g_uiLast[4];     // areas of the last composite (mouse mapping)
static int g_uiDepth = 0;      // >0 while the root window draws
static float g_uiScaleNow = 1.0f;

static float UiScaleFor(int screenH)
{
    float s = g_cfg.uiScale;
    if (s <= 0.0f) s = screenH / 720.0f;
    if (s < 1.0f) s = 1.0f;
    if (s > 4.0f) s = 4.0f;
    return s;
}
static bool UiScalingActive()
{
    return g_active && g_cfg.uiScale != 1.0f;
}
// The mission's root window (window manager mission+0x59C, root at +4): drawn in
// every state that shows the mission (playing, inventory, objectives, the pause
// menu's background...).
static bool UiIsMissionRoot(uintptr_t w)
{
    uintptr_t m = *(uintptr_t*)addr::G_Mision;
    uintptr_t mgr = m ? At<uintptr_t>(m, 0x59c) : 0;
    return mgr && At<uintptr_t>(mgr, 4) == w;
}
static DWORD g_uiLastTime = 0;   // time of the last composite
static float g_ovScale = 1.0f;   // enlarged overlay screen (mission notebook)
static DWORD g_ovTime = 0;
static UiArea g_ovAreas[4];
static int g_ovCount = 0;
static bool UiOverlayShown()
{
    return g_ovTime && GetTickCount() - g_ovTime <= 250 && g_ovScale > 1.0f;
}

// Maps a screen position inside an enlarged interface area to the original area.
static bool UiMapPoint(int& x, int& y)
{
    // not while the scaled pause menu maps the mouse, nor once the mission's
    // interface is no longer drawn (menus)
    if (!UiScalingActive() || g_pauseScaleActive) return false;
    if (UiOverlayShown()) {
        for (int k = 0; k < g_ovCount; k++) {
            const UiArea& a = g_ovAreas[k];
            if (x >= a.dx && x < a.dx + a.dw && y >= a.dy && y < a.dy + a.dh) {
                x = a.x + (int)((x - a.dx) / g_ovScale);
                y = a.y + (int)((y - a.dy) / g_ovScale);
                return true;
            }
        }
    }
    if (g_uiLastCount == 0 || GetTickCount() - g_uiLastTime > 250) return false;
    for (int k = 0; k < g_uiLastCount; k++) {
        const UiArea& a = g_uiLast[k];
        if (x >= a.dx && x < a.dx + a.dw && y >= a.dy && y < a.dy + a.dh) {
            x = a.x + (int)((x - a.dx) / g_uiScaleNow);
            y = a.y + (int)((y - a.dy) / g_uiScaleNow);
            return true;
        }
    }
    return false;
}

// True while the game's mouse position is mapped into interface space.
static bool UiCursorMapped()
{
    return UiScalingActive() && !g_pauseScaleActive &&
           (UiOverlayShown() || (g_uiLastCount > 0 && GetTickCount() - g_uiLastTime <= 250));
}

// Before the root draws: the interface area per screen corner from the children.
static void UiCollectAreas(uintptr_t root, int W, int H)
{
    g_uiAreaCount = 0;
    int x0[4] = {}, y0[4] = {}, x1[4] = {}, y1[4] = {};
    bool used[4] = {};
    __try {
        uintptr_t sentinel = root + 0x4c, node = At<uintptr_t>(root, 0x50);
        for (int i = 0; node && node != sentinel && i < 100; i++) {
            uintptr_t w = At<uintptr_t>(node, 8);
            node = At<uintptr_t>(node, 4);
            if (!w || *(uintptr_t*)w == addr::VT_VisorMundo) continue;   // world views
            int x = At<int>(w, 0x34), y = At<int>(w, 0x38), ww = At<int>(w, 0x3c), hh = At<int>(w, 0x40);
            if (ww <= 0 || hh <= 0 || ww > W / 2 || hh > H / 2) continue;
            int c = (x + ww / 2 > W / 2 ? 1 : 0) | (y + hh / 2 > H / 2 ? 2 : 0);
            if (!used[c]) { used[c] = true; x0[c] = x; y0[c] = y; x1[c] = x + ww; y1[c] = y + hh; }
            else {
                if (x < x0[c]) x0[c] = x;
                if (y < y0[c]) y0[c] = y;
                if (x + ww > x1[c]) x1[c] = x + ww;
                if (y + hh > y1[c]) y1[c] = y + hh;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    for (int c = 0; c < 4; c++) {
        if (!used[c]) continue;
        UiArea& a = g_uiAreas[g_uiAreaCount];
        a.right = (c & 1) != 0; a.bottom = (c & 2) != 0;
        a.x = x0[c] < 0 ? 0 : x0[c]; a.y = y0[c] < 0 ? 0 : y0[c];
        a.w = (x1[c] > W ? W : x1[c]) - a.x; a.h = (y1[c] > H ? H : y1[c]) - a.y;
        if (a.w > 0 && a.h > 0) g_uiAreaCount++;
    }
}

// Called by the world viewer hook right after a viewer has drawn.
static void UiAfterViewer(void* canvas)
{
    if (g_uiDepth == 0 || g_uiSaved || !canvas) return;
    uintptr_t surf = *(uintptr_t*)canvas;
    uint8_t* base = surf ? At<uint8_t*>(surf, 4) : nullptr;
    if (!base) return;
    const int pitch = At<int>(surf, 8);
    for (int k = 0; k < g_uiAreaCount; k++) {
        UiArea& a = g_uiAreas[k];
        a.world.resize((size_t)a.w * a.h);
        for (int y = 0; y < a.h; y++)
            memcpy(&a.world[(size_t)y * a.w], base + (size_t)(a.y + y) * pitch + a.x * 2, (size_t)a.w * 2);
    }
    g_uiSaved = true;
}

static inline uint32_t Unpack565(uint16_t c) { return ((c >> 11) << 16) | (((c >> 5) & 63) << 8) | (c & 31); }
// "Sharp bilinear": pixels stay crisp, only their borders are smoothed.
static inline float SharpFrac(float f, float s)
{
    f = (f - 0.5f) * s + 0.5f;
    return f < 0 ? 0 : (f > 1 ? 1 : f);
}

// Interface pixel masks: 0 = not drawn, 1 = drawn (opaque), 4 = translucent
// (alpha in fac, colour * alpha in the layer).
// A pixel of the interface that happens to have the colour of what was below
// looks "not drawn"; fill such holes between drawn pixels.
static void UiFillHoles(uint8_t* mask, int w, int h)
{
    static std::vector<uint8_t> src;
    src.assign(mask, mask + (size_t)w * h);
    auto on = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && src[(size_t)y * w + x] != 0; };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            if (src[i]) continue;
            if (((on(x - 1, y) || on(x - 2, y)) && (on(x + 1, y) || on(x + 2, y))) ||
                ((on(x, y - 1) || on(x, y - 2)) && (on(x, y + 1) || on(x, y + 2))))
                mask[i] = 1;
        }
}

// Translucent pixel (mask 4): colour * alpha was drawn over black (c).
static inline uint16_t UiApplyTranslucent(uint16_t d, uint16_t c, uint8_t alpha)
{
    const int k = 255 - alpha;
    int r = (d >> 11) * k / 255 + (c >> 11), g = ((d >> 5) & 63) * k / 255 + ((c >> 5) & 63), b = (d & 31) * k / 255 + (c & 31);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// Source position of each destination column (or row) of an enlargement by s:
// the two neighbouring source pixels, the "sharp bilinear" weight of the second
// one (0..BlendOne) and the nearest of the two.
constexpr int BlendShift = 5, BlendOne = 1 << BlendShift;
struct UiSample { int i0, i1, nearest, weight; };
static void UiSamples(std::vector<UiSample>& out, int begin, int end, int srcSize, float s)
{
    out.resize(end > begin ? end - begin : 0);
    for (int d = begin; d < end; d++) {
        const float v = (d + 0.5f) / s - 0.5f;
        int i0 = (int)floorf(v);
        float f = v - i0;
        if (i0 < 0) { i0 = 0; f = 0; }
        if (i0 > srcSize - 1) i0 = srcSize - 1;
        const int i1 = i0 + 1 < srcSize ? i0 + 1 : i0;
        f = SharpFrac(f, s);
        UiSample& o = out[d - begin];
        o.i0 = i0; o.i1 = i1; o.nearest = f < 0.5f ? i0 : i1;
        o.weight = (int)(f * BlendOne + 0.5f);
    }
}

// RGB565 spread over 32 bits (green in the upper half) leaves room above each
// channel, so all three are blended with one multiplication per weight.
constexpr uint32_t Spread565Mask = 0x07E0F81F;
static inline uint32_t Spread565(uint16_t c) { return (c | ((uint32_t)c << 16)) & Spread565Mask; }
static inline uint16_t Pack565(uint32_t v) { v &= Spread565Mask; return (uint16_t)(v | (v >> 16)); }
static inline uint32_t Lerp565(uint32_t a, uint32_t b, int w)
{
    return ((a * (BlendOne - w) + b * w + (Spread565Mask & ~(Spread565Mask << 1)) * (BlendOne / 2)) >> BlendShift) & Spread565Mask;
}
static inline uint16_t UiBlend565(uint16_t c00, uint16_t c01, uint16_t c10, uint16_t c11, int wx, int wy)
{
    const uint32_t top = Lerp565(Spread565(c00), Spread565(c01), wx);
    const uint32_t bottom = Lerp565(Spread565(c10), Spread565(c11), wx);
    return Pack565(Lerp565(top, bottom, wy));
}

// Bounding box (end exclusive) of the non-zero mask pixels; false if there are none.
struct UiBounds { int x0, y0, x1, y1; };
static bool UiMaskBounds(const uint8_t* mask, int w, int h, UiBounds& b)
{
    b = { w, h, 0, 0 };
    for (int y = 0; y < h; y++) {
        const uint8_t* row = mask + (size_t)y * w;
        int first = 0;
        while (first < w && !row[first]) first++;
        if (first == w) continue;
        int last = w - 1;
        while (!row[last]) last--;
        b.x0 = (std::min)(b.x0, first); b.x1 = (std::max)(b.x1, last + 1);
        b.y0 = (std::min)(b.y0, y); b.y1 = y + 1;
    }
    return b.x1 > b.x0;
}

struct UiSpan { int y, x, n; };   // screen row, first column, length

// Screen rectangle UiScaleBlit works on: clipped to the screen and to the
// destination pixels whose source pixels can lie inside the drawn mask bounds.
struct UiBlitRange { int xb, xe, yb, ye; };
static bool UiBlitRangeOf(const uint8_t* mask, int w, int h, int dx, int dy, int dw, int dh, int W, int H, float s,
                          UiBlitRange& r)
{
    UiBounds drawn;
    if (!UiMaskBounds(mask, w, h, drawn)) return false;
    const int margin = (int)ceilf(s) + 2;
    r.yb = (std::max)(dy < 0 ? -dy : 0, (int)floorf(drawn.y0 * s) - margin);
    r.ye = (std::min)(dy + dh > H ? H - dy : dh, (int)ceilf(drawn.y1 * s) + margin);
    r.xb = (std::max)(dx < 0 ? -dx : 0, (int)floorf(drawn.x0 * s) - margin);
    r.xe = (std::min)(dx + dw > W ? W - dx : dw, (int)ceilf(drawn.x1 * s) + margin);
    return true;
}

// Draws the masked layer (w x h) enlarged by s at dx, dy (size dw x dh).
static void UiScaleBlit(uint8_t* base, int pitch, int W, int H, const uint16_t* layer, const uint8_t* mask,
                        int w, int h, int dx, int dy, int dw, int dh, float s, const uint8_t* fac = nullptr)
{
    UiBlitRange r;
    if (!UiBlitRangeOf(mask, w, h, dx, dy, dw, dh, W, H, s, r)) return;
    const int xb = r.xb, xe = r.xe, yb = r.yb, ye = r.ye;
    static std::vector<UiSample> cols, rows;
    UiSamples(cols, xb, xe, w, s);
    UiSamples(rows, yb, ye, h, s);
    for (int y = yb; y < ye; y++) {
        const UiSample& ry = rows[y - yb];
        uint16_t* out = (uint16_t*)(base + (size_t)(dy + y) * pitch) + dx;
        const size_t r0 = (size_t)ry.i0 * w, r1 = (size_t)ry.i1 * w, rn = (size_t)ry.nearest * w;
        const bool rowExact = ry.weight == 0 || ry.weight == BlendOne;
        for (int x = xb; x < xe; x++) {
            const UiSample& cx = cols[x - xb];
            const size_t in = rn + cx.nearest;
            const uint8_t m = mask[in];
            if (!m) continue;
            if (m == 4) { if (fac) out[x] = UiApplyTranslucent(out[x], layer[in], fac[in]); continue; }
            if ((rowExact && (cx.weight == 0 || cx.weight == BlendOne)) ||
                !(mask[r0 + cx.i0] == 1 && mask[r0 + cx.i1] == 1 && mask[r1 + cx.i0] == 1 && mask[r1 + cx.i1] == 1)) {
                out[x] = layer[in];
                continue;
            }
            out[x] = UiBlend565(layer[r0 + cx.i0], layer[r0 + cx.i1], layer[r1 + cx.i0], layer[r1 + cx.i1], cx.weight, ry.weight);
        }
    }
}

// The runs of screen pixels UiScaleBlit draws for an opaque layer (mask 0 / 1).
static void UiDrawnSpans(std::vector<UiSpan>& spans, const uint8_t* mask, int w, int h, int dx, int dy, int dw,
                         int dh, int W, int H, float s)
{
    spans.clear();
    UiBlitRange r;
    if (!UiBlitRangeOf(mask, w, h, dx, dy, dw, dh, W, H, s, r)) return;
    static std::vector<UiSample> cols, rows;
    UiSamples(cols, r.xb, r.xe, w, s);
    UiSamples(rows, r.yb, r.ye, h, s);
    for (int y = r.yb; y < r.ye; y++) {
        const uint8_t* nearestRow = mask + (size_t)rows[y - r.yb].nearest * w;
        int runStart = -1;
        for (int x = r.xb; x < r.xe; x++) {
            const bool drawn = nearestRow[cols[x - r.xb].nearest] != 0;
            if (drawn && runStart < 0) runStart = x;
            else if (!drawn && runStart >= 0) { spans.push_back({ dy + y, dx + runStart, x - runStart }); runStart = -1; }
        }
        if (runStart >= 0) spans.push_back({ dy + y, dx + runStart, r.xe - runStart });
    }
}

// The enlarged interface of one area as drawn last time. The interface mostly
// stays the same from frame to frame; then its drawn pixels are copied instead of
// being enlarged again (without translucency the result does not depend on the
// world below).
struct UiEnlargedCache {
    int x = 0, y = 0, w = 0, h = 0, dx = 0, dy = 0, dw = 0, dh = 0, W = 0, H = 0;
    float s = 0;
    std::vector<uint16_t> layer;
    std::vector<uint8_t> mask;   // before the holes are filled
    std::vector<UiSpan> spans;
    std::vector<uint16_t> pixels;
};

static bool UiCacheMatches(const UiEnlargedCache& c, const UiArea& a, float s, int W, int H,
                           const std::vector<uint16_t>& layer, const std::vector<uint8_t>& mask)
{
    return c.x == a.x && c.y == a.y && c.w == a.w && c.h == a.h && c.dx == a.dx && c.dy == a.dy &&
           c.dw == a.dw && c.dh == a.dh && c.W == W && c.H == H && c.s == s && c.layer.size() == layer.size() &&
           memcmp(c.layer.data(), layer.data(), layer.size() * sizeof(uint16_t)) == 0 &&
           memcmp(c.mask.data(), mask.data(), mask.size()) == 0;
}

static void UiCacheKey(UiEnlargedCache& c, const UiArea& a, float s, int W, int H,
                       const std::vector<uint16_t>& layer, const std::vector<uint8_t>& mask)
{
    c.x = a.x; c.y = a.y; c.w = a.w; c.h = a.h; c.dx = a.dx; c.dy = a.dy; c.dw = a.dw; c.dh = a.dh;
    c.W = W; c.H = H; c.s = s;
    c.layer = layer;
    c.mask = mask;
}

static void UiCacheCapture(UiEnlargedCache& c, const uint8_t* base, int pitch)
{
    c.pixels.clear();
    for (const UiSpan& sp : c.spans) {
        const uint16_t* row = (const uint16_t*)(base + (size_t)sp.y * pitch) + sp.x;
        c.pixels.insert(c.pixels.end(), row, row + sp.n);
    }
}

static void UiCacheReplay(const UiEnlargedCache& c, uint8_t* base, int pitch)
{
    const uint16_t* src = c.pixels.data();
    for (const UiSpan& sp : c.spans) {
        memcpy((uint16_t*)(base + (size_t)sp.y * pitch) + sp.x, src, (size_t)sp.n * sizeof(uint16_t));
        src += sp.n;
    }
}

static UiEnlargedCache g_uiEnlarged[4];   // per entry of g_uiAreas

static void UiComposite(void* canvas)
{
    const int32_t* cv = (const int32_t*)canvas;
    uintptr_t surf = cv ? (uintptr_t)cv[0] : 0;
    uint8_t* base = surf ? At<uint8_t*>(surf, 4) : nullptr;
    if (!base || !g_uiSaved) { g_uiLastCount = 0; return; }
    const int pitch = At<int>(surf, 8), W = At<int>(surf, 0x10), H = At<int>(surf, 0x14);
    const float s = UiScaleFor(H);
    g_uiScaleNow = s;
    static std::vector<uint16_t> layer;
    static std::vector<uint8_t> mask;
    for (int k = 0; k < g_uiAreaCount; k++) {
        UiArea& a = g_uiAreas[k];
        // take the interface layer and put the world back
        layer.resize((size_t)a.w * a.h);
        mask.resize(layer.size());
        bool any = false;
        for (int y = 0; y < a.h; y++) {
            uint16_t* row = (uint16_t*)(base + (size_t)(a.y + y) * pitch) + a.x;
            for (int x = 0; x < a.w; x++) {
                size_t i = (size_t)y * a.w + x;
                layer[i] = row[x];
                mask[i] = row[x] != a.world[i];
                any |= mask[i] != 0;
            }
            memcpy(row, &a.world[(size_t)y * a.w], (size_t)a.w * 2);
        }
        a.dw = (int)(a.w * s + 0.5f); a.dh = (int)(a.h * s + 0.5f);
        a.dx = a.right ? W - (int)((W - a.x) * s + 0.5f) : (int)(a.x * s + 0.5f);
        a.dy = a.bottom ? H - (int)((H - a.y) * s + 0.5f) : (int)(a.y * s + 0.5f);
        if (!any) continue;
        UiEnlargedCache& cache = g_uiEnlarged[k];
        if (UiCacheMatches(cache, a, s, W, H, layer, mask)) {
            UiCacheReplay(cache, base, pitch);
            continue;
        }
        UiCacheKey(cache, a, s, W, H, layer, mask);
        UiFillHoles(mask.data(), a.w, a.h);
        UiScaleBlit(base, pitch, W, H, layer.data(), mask.data(), a.w, a.h, a.dx, a.dy, a.dw, a.dh, s);
        UiDrawnSpans(cache.spans, mask.data(), a.w, a.h, a.dx, a.dy, a.dw, a.dh, W, H, s);
        UiCacheCapture(cache, base, pitch);
    }
    g_uiLastCount = 0;
    g_uiLastTime = GetTickCount();
    for (int k = 0; k < g_uiAreaCount; k++) {
        UiArea& d = g_uiLast[g_uiLastCount++];
        const UiArea& a = g_uiAreas[k];
        d.right = a.right; d.bottom = a.bottom;
        d.x = a.x; d.y = a.y; d.w = a.w; d.h = a.h; d.dx = a.dx; d.dy = a.dy; d.dw = a.dw; d.dh = a.dh;
    }
}

static void __fastcall Hook_RootWindowDraw(void* self, void* edx, void* canvas)
{
    uintptr_t surf = canvas ? *(uintptr_t*)canvas : 0;
    if (g_uiDepth > 0 || !surf || !UiScalingActive() || !UiIsMissionRoot((uintptr_t)self)) {
        g_rootWindowDraw(self, edx, canvas);
        return;
    }
    UiCollectAreas((uintptr_t)self, At<int>(surf, 0x10), At<int>(surf, 0x14));
    g_uiSaved = false;
    g_uiDepth++;
    g_rootWindowDraw(self, edx, canvas);
    g_uiDepth--;
    UiComposite(canvas);
}

// The inventory manager's draw (thunk 0x8a5940 -> 0x8a00b0, from 0x7a7678 and
// 0x7a8486) first draws the mission (0x44bcf0 at 0x8a00cd, which includes the
// root window and so the enlarged interface), then the dragged item at the
// mouse and the pick-up shine in the grid, both in the game's (interface)
// coordinates. Right after the mission draw, save the original interface areas
// and a box around the game's mouse position; after the manager's draw, move
// what it drew there: the areas to their enlarged places, the box enlarged
// around the real mouse position.
namespace addr {
    static uintptr_t InvMgrDraw = 0x8a5940;
    static uintptr_t Site_InvMgrDrawCall = 0x7a7678;
    static uintptr_t Site_InvMgrDrawJmp = 0x7a8486;
    static uintptr_t MissionDraw = 0x44bcf0;
    static uintptr_t Site_InvMissionDraw = 0x8a00cd;
}
struct UiPatch {
    int x, y, w, h;           // drawn here (game coordinates)
    float cx, cy, ox, oy;     // screen = o + (p - c) * s
    std::vector<uint16_t> under, layer;
    std::vector<uint8_t> mask, fac;
};
static void UiPatchBlit(const UiPatch& p, uint8_t* base, int pitch, int W, int H, float sc)
{
    const int dx = (int)floorf(p.ox + (p.x - p.cx) * sc + 0.5f), dy = (int)floorf(p.oy + (p.y - p.cy) * sc + 0.5f);
    UiScaleBlit(base, pitch, W, H, p.layer.data(), p.mask.data(), p.w, p.h, dx, dy,
                (int)(p.w * sc + 0.5f), (int)(p.h * sc + 0.5f), sc, p.fac.data());
}
static UiPatch g_invPatches[5];
static int g_invN = 0, g_invAreas = 0;
static int g_invBox[4];          // box x0, y0, x1, y1
static bool g_invArmed = false;

static void UiFillPatches(uint8_t* base, int pitch, int n, uint16_t colour);
static void __fastcall Hook_InvMissionDraw(void* self, void* edx, void* canvas)
{
    if (g_invSecondPass) return;
    ((PFN_Void1)addr::MissionDraw)(self, edx, canvas);
    if (!g_invArmed) return;
    g_invArmed = false;
    uintptr_t surf = canvas ? *(uintptr_t*)canvas : 0;
    uint8_t* base = surf ? At<uint8_t*>(surf, 4) : nullptr;
    if (!base || g_uiLastCount == 0) return;
    const int pitch = At<int>(surf, 8), W = At<int>(surf, 0x10), H = At<int>(surf, 0x14);
    int n = 0;
    for (int k = 0; k < g_uiLastCount; k++) {
        const UiArea& a = g_uiLast[k];
        UiPatch& p = g_invPatches[n++];
        p.x = a.x; p.y = a.y; p.w = a.w; p.h = a.h;
        p.cx = (float)a.x; p.cy = (float)a.y; p.ox = (float)a.dx; p.oy = (float)a.dy;
    }
    g_invAreas = n;
    g_invBox[0] = g_invBox[1] = g_invBox[2] = g_invBox[3] = 0;
    POINT rp;
    if ((*(BOOL(WINAPI**)(POINT*))addr::IAT_GetCursorPos)(&rp)) {
        if (g_gameWnd) ScreenToClient(g_gameWnd, &rp);
        int gx = rp.x, gy = rp.y;
        UiMapPoint(gx, gy);
        const int R = 192;
        int* b = g_invBox;
        b[0] = gx - R < 0 ? 0 : gx - R; b[1] = gy - R < 0 ? 0 : gy - R;
        b[2] = gx + R > W ? W : gx + R; b[3] = gy + R > H ? H : gy + R;
        if (b[2] > b[0] && b[3] > b[1]) {
            UiPatch& p = g_invPatches[n++];
            p.x = b[0]; p.y = b[1]; p.w = b[2] - b[0]; p.h = b[3] - b[1];
            p.cx = (float)gx; p.cy = (float)gy; p.ox = (float)rp.x; p.oy = (float)rp.y;
        }
    }
    for (int k = 0; k < n; k++) {
        UiPatch& p = g_invPatches[k];
        p.under.resize((size_t)p.w * p.h);
        for (int y = 0; y < p.h; y++)
            memcpy(&p.under[(size_t)y * p.w], base + (size_t)(p.y + y) * pitch + p.x * 2, (size_t)p.w * 2);
    }
    g_invN = n;
    UiFillPatches(base, pitch, n, 0);
}

static void UiFillPatches(uint8_t* base, int pitch, int n, uint16_t colour)
{
    for (int k = 0; k < n; k++) {
        const UiPatch& p = g_invPatches[k];
        for (int y = 0; y < p.h; y++) {
            uint16_t* row = (uint16_t*)(base + (size_t)(p.y + y) * pitch) + p.x;
            for (int x = 0; x < p.w; x++) row[x] = colour;
        }
    }
}

// Bounds of what the manager drew into a patch: pixels that are not black after
// the draw over black (kept in layer) or not white after the draw over white.
static bool UiPatchDrawnBounds(const UiPatch& p, const uint8_t* base, int pitch, UiBounds& b)
{
    constexpr uint16_t Black = 0x0000, White = 0xFFFF;
    b = { p.w, p.h, 0, 0 };
    for (int y = 0; y < p.h; y++) {
        const uint16_t* overBlack = &p.layer[(size_t)y * p.w];
        const uint16_t* overWhite = (const uint16_t*)(base + (size_t)(p.y + y) * pitch) + p.x;
        auto drawnAt = [&](int x) { return overBlack[x] != Black || overWhite[x] != White; };
        int first = 0;
        while (first < p.w && !drawnAt(first)) first++;
        if (first == p.w) continue;
        int last = p.w - 1;
        while (!drawnAt(last)) last--;
        b.x0 = (std::min)(b.x0, first); b.x1 = (std::max)(b.x1, last + 1);
        b.y0 = (std::min)(b.y0, y); b.y1 = y + 1;
    }
    return b.x1 > b.x0;
}

// The item, its shadow and the shine are partly translucent. They are drawn
// twice, over black and over white: over black a pixel is colour * alpha, over
// white colour * alpha + (1 - alpha), which gives both exactly. The second draw
// skips the mission draw and the shine's step.
static void __fastcall Hook_InvMgrDraw(void* self, void* edx, void* canvas)
{
    uintptr_t surf = canvas ? *(uintptr_t*)canvas : 0;
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    if (!surf || !UiScalingActive() || !j || At<int>(j, addr::J_State) != 7) {
        ((PFN_Void1)addr::InvMgrDraw)(self, edx, canvas);
        return;
    }
    g_invN = 0;
    g_invArmed = true;
    ((PFN_Void1)addr::InvMgrDraw)(self, edx, canvas);   // mission, then the item over black
    g_invArmed = false;
    const int n = g_invN, areas = g_invAreas;
    g_invN = 0;
    uint8_t* base = At<uint8_t*>(surf, 4);
    if (n == 0 || !base) return;
    const int pitch = At<int>(surf, 8), W = At<int>(surf, 0x10), H = At<int>(surf, 0x14);
    for (int k = 0; k < n; k++) {
        UiPatch& p = g_invPatches[k];
        p.layer.resize(p.under.size());
        for (int y = 0; y < p.h; y++)
            memcpy(&p.layer[(size_t)y * p.w], base + (size_t)(p.y + y) * pitch + p.x * 2, (size_t)p.w * 2);
    }
    UiFillPatches(base, pitch, n, 0xFFFF);
    g_invSecondPass = true;
    ((PFN_Void1)addr::InvMgrDraw)(self, edx, canvas);   // the item over white
    g_invSecondPass = false;
    const int* b = g_invBox;
    const bool box = n > areas;
    bool any[5] = {};
    for (int k = 0; k < n; k++) {
        UiPatch& p = g_invPatches[k];
        p.mask.assign(p.under.size(), 0);
        p.fac.assign(p.under.size(), 0);
        UiBounds drawn;
        if (!UiPatchDrawnBounds(p, base, pitch, drawn)) continue;
        for (int y = drawn.y0; y < drawn.y1; y++) {
            const uint16_t* row = (const uint16_t*)(base + (size_t)(p.y + y) * pitch) + p.x;
            for (int x = drawn.x0; x < drawn.x1; x++) {
                size_t i = (size_t)y * p.w + x;
                const uint16_t cb = p.layer[i], cw = row[x];
                uint8_t m = 0, a8 = 0;
                if (cb == cw) m = 1;
                else if (cb != 0 || cw != 0xFFFF) {
                    // 1 - alpha per channel = (white - black) / max
                    const int t = ((cw >> 11) - (cb >> 11)) * 255 / 31 + (((cw >> 5) & 63) - ((cb >> 5) & 63)) * 255 / 63 +
                                  ((cw & 31) - (cb & 31)) * 255 / 31;
                    int a = 255 - t / 3;
                    a = a < 0 ? 0 : (a > 255 ? 255 : a);
                    if (a >= 250) m = 1;
                    else if (a >= 6) { m = 4; a8 = (uint8_t)a; }
                }
                // the box takes the dragged item, the areas leave it alone
                if (m && k < areas && box) {
                    int gx = p.x + x, gy = p.y + y;
                    if (gx >= b[0] && gx < b[2] && gy >= b[1] && gy < b[3]) m = 0;
                }
                p.mask[i] = m;
                p.fac[i] = a8;
                any[k] |= m != 0;
            }
        }
    }
    for (int k = 0; k < n; k++) {   // put back what was there
        UiPatch& p = g_invPatches[k];
        for (int y = 0; y < p.h; y++)
            memcpy(base + (size_t)(p.y + y) * pitch + p.x * 2, &p.under[(size_t)y * p.w], (size_t)p.w * 2);
    }
    for (int k = 0; k < n; k++)     // and draw it enlarged
        if (any[k]) UiPatchBlit(g_invPatches[k], base, pitch, W, H, g_uiScaleNow);
}

// Mission notebook (CMAManual, draw 0x7a82b0: the mission, then the notebook by
// 0x5e94c0 at 0x7a82c8) is drawn at native size in the top left corner (and
// redraws parts of the terminal). Whatever it draws over the mission is enlarged
// per screen quarter, anchored to that corner like the interface; the mouse is
// mapped the other way while it is shown.
namespace addr {
    static uintptr_t Site_ManualDraw = 0x7a82c8;
    static uintptr_t ManualDraw = 0x5e94c0;
}
static void __fastcall Hook_ManualDraw(void* self, void* edx, void* canvas)
{
    uintptr_t surf = canvas ? *(uintptr_t*)canvas : 0;
    uint8_t* base = surf ? At<uint8_t*>(surf, 4) : nullptr;
    if (!base || !UiScalingActive()) {
        ((PFN_Void1)addr::ManualDraw)(self, edx, canvas);
        return;
    }
    const int pitch = At<int>(surf, 8), W = At<int>(surf, 0x10), H = At<int>(surf, 0x14);
    const float s = UiScaleFor(H);
    static std::vector<uint16_t> under, layer;
    static std::vector<uint8_t> mask;
    under.resize((size_t)W * H);
    for (int y = 0; y < H; y++) memcpy(&under[(size_t)y * W], base + (size_t)y * pitch, (size_t)W * 2);
    ((PFN_Void1)addr::ManualDraw)(self, edx, canvas);
    if (s <= 1.0f) return;
    // changed pixels: bounding box per screen quarter
    int x0[4], y0[4], x1[4], y1[4];
    for (int c = 0; c < 4; c++) { x0[c] = W; y0[c] = H; x1[c] = -1; y1[c] = -1; }
    for (int y = 0; y < H; y++) {
        const uint16_t* row = (const uint16_t*)(base + (size_t)y * pitch);
        const uint16_t* u = &under[(size_t)y * W];
        const int cy = y < H / 2 ? 0 : 2;
        for (int x = 0; x < W; x++)
            if (row[x] != u[x]) {
                const int c = cy | (x < W / 2 ? 0 : 1);
                if (x < x0[c]) x0[c] = x;
                if (x > x1[c]) x1[c] = x;
                if (y < y0[c]) y0[c] = y;
                if (y > y1[c]) y1[c] = y;
            }
    }
    g_ovCount = 0;
    g_ovTime = GetTickCount();
    g_ovScale = s;
    for (int c = 0; c < 4; c++) {
        if (x1[c] < x0[c]) continue;
        UiArea& a = g_ovAreas[g_ovCount++];
        a.right = (c & 1) != 0; a.bottom = (c & 2) != 0;
        a.x = x0[c]; a.y = y0[c]; a.w = x1[c] - x0[c] + 1; a.h = y1[c] - y0[c] + 1;
        a.dw = (int)(a.w * s + 0.5f); a.dh = (int)(a.h * s + 0.5f);
        a.dx = a.right ? W - (int)((W - a.x) * s + 0.5f) : (int)(a.x * s + 0.5f);
        a.dy = a.bottom ? H - (int)((H - a.y) * s + 0.5f) : (int)(a.y * s + 0.5f);
    }
    // take every quarter's layer first (the enlarged ones overlap other quarters)
    static std::vector<uint16_t> layers[4];
    static std::vector<uint8_t> masks[4];
    for (int k = 0; k < g_ovCount; k++) {
        const UiArea& a = g_ovAreas[k];
        layers[k].resize((size_t)a.w * a.h);
        masks[k].resize((size_t)a.w * a.h);
        for (int y = 0; y < a.h; y++) {
            const uint16_t* row = (const uint16_t*)(base + (size_t)(a.y + y) * pitch) + a.x;
            const uint16_t* u = &under[(size_t)(a.y + y) * W + a.x];
            for (int x = 0; x < a.w; x++) {
                layers[k][(size_t)y * a.w + x] = row[x];
                masks[k][(size_t)y * a.w + x] = row[x] != u[x];
            }
        }
    }
    for (int k = 0; k < g_ovCount; k++) {
        const UiArea& a = g_ovAreas[k];
        for (int y = 0; y < a.h; y++)
            memcpy(base + (size_t)(a.y + y) * pitch + a.x * 2, &under[(size_t)(a.y + y) * W + a.x], (size_t)a.w * 2);
    }
    for (int k = 0; k < g_ovCount; k++) {
        const UiArea& a = g_ovAreas[k];
        UiFillHoles(masks[k].data(), a.w, a.h);
        UiScaleBlit(base, pitch, W, H, layers[k].data(), masks[k].data(), a.w, a.h, a.dx, a.dy, a.dw, a.dh, s);
    }
}

static bool InstallCursorHooks();
static void PatchRootWindowDraw(uintptr_t vtable)
{
    g_rootWindowDraw = (PFN_Void1)PatchVtable(vtable, 2, (void*)&Hook_RootWindowDraw);
    Log("mission root window draw hook (vtable %08X)\n", (unsigned)vtable);
}

// GOG build: the root window class is not known in advance (no RTTI); take the
// vtable of the first mission's root window.
static void PatchRootWindowDrawFromMission()
{
    if (g_rootWindowDraw || !UiScalingActive()) return;
    uintptr_t m = *(uintptr_t*)addr::G_Mision;
    uintptr_t mgr = m ? At<uintptr_t>(m, 0x59c) : 0;
    uintptr_t root = mgr ? At<uintptr_t>(mgr, 4) : 0;
    if (root) PatchRootWindowDraw(*(uintptr_t*)root);
}

static void PatchUiScale()
{
    bool ok = true;
    if (addr::VT_RootWindow) PatchRootWindowDraw(addr::VT_RootWindow);
    ok &= PatchBranch(addr::Site_InvMgrDrawCall, addr::InvMgrDraw, (void*)&Hook_InvMgrDraw);
    ok &= PatchBranch(addr::Site_InvMgrDrawJmp, addr::InvMgrDraw, (void*)&Hook_InvMgrDraw);
    ok &= PatchBranch(addr::Site_InvMissionDraw, addr::MissionDraw, (void*)&Hook_InvMissionDraw);
    ok &= PatchBranch(addr::Site_ManualDraw, addr::ManualDraw, (void*)&Hook_ManualDraw);
    ok &= InstallCursorHooks();
    Log("interface scaling hooks: %s (UIScale=%.2f)\n", ok ? "ok" : "FAILED", g_cfg.uiScale);
}

static bool PatchUiScaleOnce()
{
    static bool done = false;
    if (!done) { done = true; PatchUiScale(); }
    return true;
}

static void PatchCheats()
{
    bool ok = PatchBranch(addr::Site_CheatMatch, addr::CheatMatch, (void*)&Hook_CheatMatch);
    ok &= PatchBranch(addr::Site_CheatInput, addr::CheatInput, (void*)&Hook_CheatInput);
    Log("cheat hooks: %s (Cheats=%d)\n", ok ? "ok" : "FAILED", g_cfg.cheats ? 1 : 0);
}

static void PatchTileBlitOverflow()
{
    bool ok = PatchTileBlitters();
    Log("map background tile-array overflow fix: %s\n", ok ? "ok" : "FAILED");
    // The map tile cache (set up at 0x858730) holds (screen tiles + 1) * zoom-out
    // factor columns, capped at 24 (mov eax, 0x18 at 0x8587ce) to match the blitter
    // arrays above. Zoomed out at 1920x1080 about 62 columns are visible, so tiles
    // outside the cache are skipped and leave holes (old frame contents) in the
    // map. With the blits split, the cap can go: allow 96 columns (rows are not capped).
    PatchImm32(addr::TileCacheColCap, 0xB8, 0x18, 96);
    AddVectoredExceptionHandler(0, CrashVeh);   // last in line: logs crashes in game code
}

// CMAJuego::Activate (0x7abc10) switches the display to the game resolution
// (0x7abc2d) and then, if a mission (re)load is pending (byte +9: restart, loading a
// saved game), loads it (0x447640, call 0x7abc46), drawing the loading screen in a
// fixed 640x480 layout. Originally the display was still 640x480 from the pause menu
// at that point. Load in 640x480 and switch to the game resolution afterwards.
// The mission loading screen (object [0xBCBB14], begin 0x4079d0, called from the
// mission load at 0x44c901) draws a fixed 640x480 layout and presents frames itself
// while the mission loads. Restart / load from the pause menu start it while the
// display is still in the game resolution (originally 640x480 from the pause menu),
// so switch the display to 640x480 first. Only the video mode itself is changed
// (video object [0xC15BDC]: 0x8ed510 get mode, 0x8ed530 set mode; mode = {w, h,
// bpp, flag byte}): the game's SetMode 0x402a00 would also notify the half-loaded
// mission of the new size (0x7920d0), which crashes. The game switches to its
// resolution normally once the mission is activated.
// ---------------------------------------------------------------------------
// HD video mode: an extra entry (index 4) in the game's video modes, after
// 640x480, 800x600, 1024x768 and 1280x720 (Steam) / 1280x1024 (GOG, not offered by
// its options screen), with the size from HDResolution. The mode index lives at
// options+0x54; the size getters (by index 0x413f20/0x413f60, current 0x413fa0 /
// 0x413fe0 / 0x414040) are replaced. The setter (0x415b90) and the options loader
// (0x414d89) clamp the index to 3: raised to 4. Without the patch the original game
// clamps a saved 4 back to 3, so removing the patch is safe.
// Video options screen (CPantallaMenuOpcionesVideo, mode at +0xD4): the previous /
// next steps (Steam 0x7b3970 / 0x7b39d0; inlined five times in the GOG build) are
// replaced by calls to MenuModeStep; applying the mode builds {w, h} from a
// 4-entry switch (0 x 0 for other modes) and calls CJuego::SetVideoMode (Steam
// 0x7920d0): those calls fill in the HD size. The label (0x7b30d0) has no entry for
// mode 4: it is drawn as another mode with the text lookup (resource manager,
// fourcc key) answered with our label.
// ---------------------------------------------------------------------------
namespace addr {
    static uintptr_t G_Options      = 0xBCBADC;
    static uintptr_t ModeWidthOf    = 0x413f20;   // stdcall(int mode)
    static uintptr_t ModeHeightOf   = 0x413f60;   // stdcall(int mode)
    static uintptr_t ModeWidth      = 0x413fa0;   // thiscall(options)
    static uintptr_t ModeHeight     = 0x413fe0;   // thiscall(options)
    static uintptr_t ModeSize       = 0x414040;   // thiscall(options, int out[2])
    static uintptr_t SetterClamp    = 0x415ba2;   // cmp dword [ecx+0x54], 4 (+6: mov dword [ecx+0x54], 3)
    static uintptr_t LoaderClamp    = 0x414d89;   // cmp dword [esi+0x54], 4 (+6: mov dword [esi+0x54], 3)
    static uintptr_t SetVideoMode   = 0x7920d0;   // CJuego::SetVideoMode, thiscall(juego, mode*)
    static uintptr_t Sites_SetVideoMode[6] = { 0x402a76, 0x7b391b, 0, 0, 0, 0 };
    static uintptr_t LabelDraw      = 0x7b30d0;   // thiscall(screen, canvas)
    static uintptr_t Site_LabelDraw = 0x7b3951;
    static uintptr_t TextLookup     = 0x8dfea0;   // thiscall(resources, const char* key, int) -> char*
    static uintptr_t Site_TextLookup = 0x7b3112;
    // mode step code: start, end (the 'cmp [esi+0xD4], reg' after it), result in ecx?
    struct StepSite { uintptr_t start, end; bool next, resultEcx; };
    static StepSite StepSites[5] = {
        { 0x7b3973, 0x7b3998, false, true }, { 0x7b39d3, 0x7b39f9, true, true },
    };
}
static const int kModeIndexHD = 4;
static int g_modeW[4] = { 640, 800, 1024, 1280 }, g_modeH[4] = { 480, 600, 768, 720 };

static int ModeW(int m) { return m == kModeIndexHD ? g_cfg.hdW : (m >= 0 && m < 4 ? g_modeW[m] : 640); }
static int ModeH(int m) { return m == kModeIndexHD ? g_cfg.hdH : (m >= 0 && m < 4 ? g_modeH[m] : 480); }
static int __stdcall Hook_ModeWidthOf(int m) { return ModeW(m); }
static int __stdcall Hook_ModeHeightOf(int m) { return ModeH(m); }
static int __fastcall Hook_ModeWidth(void* opt, void*) { return ModeW(At<int>((uintptr_t)opt, 0x54)); }
static int __fastcall Hook_ModeHeight(void* opt, void*) { return ModeH(At<int>((uintptr_t)opt, 0x54)); }
static int* __fastcall Hook_ModeSize(void* opt, void*, int* out)   // returns out (callers use eax)
{
    int m = At<int>((uintptr_t)opt, 0x54);
    out[0] = ModeW(m); out[1] = ModeH(m);
    return out;
}

// Modes offered by the options screen, in order (the GOG options screen does not
// offer 1280x1024).
static int __fastcall MenuModeStep(void* screen, int next)
{
    static const int steam[] = { 0, 1, 2, 3, kModeIndexHD }, gog[] = { 0, 1, 2, kModeIndexHD };
    const int* order = g_gog ? gog : steam;
    const int n = g_gog ? 4 : 5;
    int m = At<int>((uintptr_t)screen, 0xd4), r = m;
    if (next) { for (int i = 0; i < n; i++) if (order[i] > m) { r = order[i]; break; } }
    else { for (int i = n - 1; i >= 0; i--) if (order[i] < m) { r = order[i]; break; } }
    return r;
}
static int __fastcall MenuModePrev(void* screen, void*) { return MenuModeStep(screen, 0); }
static int __fastcall MenuModeNext(void* screen, void*) { return MenuModeStep(screen, 1); }

struct GameVideoMode { int w, h, bpp; };
typedef int(__fastcall* PFN_SetVideoMode)(void* juego, void* edx, GameVideoMode* m);
static int __fastcall Hook_SetVideoMode(void* juego, void* edx, GameVideoMode* m)
{
    uintptr_t opt = *(uintptr_t*)addr::G_Options;
    if (m && m->w == 0 && m->h == 0 && opt && At<int>(opt, 0x54) == kModeIndexHD) {
        m->w = g_cfg.hdW; m->h = g_cfg.hdH;
    }
    return ((PFN_SetVideoMode)addr::SetVideoMode)(juego, edx, m);
}

static char g_hdLabel[32];
static bool g_hdLabelNow = false;
typedef const char*(__fastcall* PFN_TextLookup)(void* self, void* edx, const char* key, int a);
static const char* __fastcall Hook_TextLookup(void* self, void* edx, const char* key, int a)
{
    if (g_hdLabelNow) {
        int g = g_cfg.hdW, b = g_cfg.hdH;
        while (b) { int t = g % b; g = b; b = t; }
        sprintf_s(g_hdLabel, "%dx%d (%d:%d)", g_cfg.hdW, g_cfg.hdH, g ? g_cfg.hdW / g : 0, g ? g_cfg.hdH / g : 0);
        return g_hdLabel;
    }
    return ((PFN_TextLookup)addr::TextLookup)(self, edx, key, a);
}
static void __fastcall Hook_LabelDraw(void* screen, void* edx, void* canvas)
{
    int& m = At<int>((uintptr_t)screen, 0xd4);
    if (m != kModeIndexHD) { ((PFN_Void1)addr::LabelDraw)(screen, edx, canvas); return; }
    m = 0;
    g_hdLabelNow = true;
    ((PFN_Void1)addr::LabelDraw)(screen, edx, canvas);
    g_hdLabelNow = false;
    m = kModeIndexHD;
}

static bool PatchEntryJmp(uintptr_t at, uint8_t firstByte, void* target)
{
    if (!at || *(uint8_t*)at != firstByte) { Log("patch @%08X: unexpected bytes\n", (unsigned)at); return false; }
    DWORD old;
    VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old);
    *(uint8_t*)at = 0xE9;
    *(int32_t*)(at + 1) = (int32_t)((uintptr_t)target - (at + 5));
    VirtualProtect((void*)at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, 5);
    return true;
}

// cmp dword [reg+0x54], 4 / jl / mov dword [reg+0x54], 3  ->  5 / 4
static bool PatchModeClamp(uintptr_t at)
{
    uint8_t* p = (uint8_t*)at;
    if (!at || p[0] != 0x83 || p[2] != 0x54 || p[3] != 4 || p[6] != 0xC7 || p[8] != 0x54 || p[9] != 3) {
        Log("mode clamp @%08X: unexpected bytes\n", (unsigned)at);
        return false;
    }
    DWORD old;
    VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &old);
    p[3] = kModeIndexHD + 1;
    p[9] = kModeIndexHD;
    VirtualProtect(p, 16, old, &old);
    return true;
}

// Replaces a mode step with: mov ecx, esi; call MenuModePrev/Next; [mov ecx, eax]; jmp end
static bool PatchModeStep(const addr::StepSite& s)
{
    if (!s.start) return true;
    uint8_t* p = (uint8_t*)s.start;
    const size_t len = s.end - s.start;
    // expected: mov e?x, [esi+0xD4] at the start, cmp [esi+0xD4], e?x at the end
    if (len < 12 || len > 64 || p[0] != 0x8B || p[2] != 0xD4 || *(uint8_t*)s.end != 0x39 || ((uint8_t*)s.end)[2] != 0xD4) {
        Log("mode step @%08X: unexpected bytes\n", (unsigned)s.start);
        return false;
    }
    uint8_t code[16];
    size_t n = 0;
    code[n++] = 0x8B; code[n++] = 0xCE;                       // mov ecx, esi
    code[n++] = 0xE8;                                         // call
    *(int32_t*)(code + n) = (int32_t)((uintptr_t)(s.next ? (void*)&MenuModeNext : (void*)&MenuModePrev) - (s.start + n + 4));
    n += 4;
    if (s.resultEcx) { code[n++] = 0x8B; code[n++] = 0xC8; }  // mov ecx, eax
    code[n++] = 0xEB; code[n] = (uint8_t)(len - (n + 1)); n++; // jmp end
    DWORD old;
    VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old);
    memcpy(p, code, n);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}

static void PatchHDMode()
{
    int ok = 0, total = 0;
    total += 5;
    ok += PatchEntryJmp(addr::ModeWidthOf, 0x8B, (void*)&Hook_ModeWidthOf);
    ok += PatchEntryJmp(addr::ModeHeightOf, 0x8B, (void*)&Hook_ModeHeightOf);
    ok += PatchEntryJmp(addr::ModeWidth, 0x8B, (void*)&Hook_ModeWidth);
    ok += PatchEntryJmp(addr::ModeHeight, 0x8B, (void*)&Hook_ModeHeight);
    ok += PatchEntryJmp(addr::ModeSize, 0x8B, (void*)&Hook_ModeSize);
    total += 2;
    ok += PatchModeClamp(addr::SetterClamp);
    ok += PatchModeClamp(addr::LoaderClamp);
    for (uintptr_t site : addr::Sites_SetVideoMode)
        if (site) { total++; ok += PatchBranch(site, addr::SetVideoMode, (void*)&Hook_SetVideoMode); }
    total += 2;
    ok += PatchBranch(addr::Site_LabelDraw, addr::LabelDraw, (void*)&Hook_LabelDraw);
    ok += PatchBranch(addr::Site_TextLookup, addr::TextLookup, (void*)&Hook_TextLookup);
    for (const auto& s : addr::StepSites)
        if (s.start) { total++; ok += PatchModeStep(s); }
    Log("HD video mode (%dx%d, index %d): %d/%d patched\n", g_cfg.hdW, g_cfg.hdH, kModeIndexHD, ok, total);
}

// Before this version mode 3 was replaced by the HD resolution on Steam: move
// players who had chosen it to the new HD mode, once.
static void MigrateHDMode()
{
    char ini[MAX_PATH];
    sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
    if (g_gog || GetPrivateProfileIntA(MOD_NAME, "HDModeMigrated", 0, ini)) return;
    uintptr_t opt = *(uintptr_t*)addr::G_Options;
    if (!opt) return;
    WritePrivateProfileStringA(MOD_NAME, "HDModeMigrated", "1", ini);
    if (At<int>(opt, 0x54) == 3) {
        typedef void(__fastcall* PFN_SetMode)(void* opt, void* edx, int m);
        ((PFN_SetMode)0x415b90)((void*)opt, nullptr, kModeIndexHD);   // options setter (saves)
        Log("video mode 3 (HD in earlier versions) moved to the new HD mode\n");
    }
}

namespace addr {
    static uintptr_t Site_PauseActivateHeight = 0x7ab1a9, MenuHeightFixed = 0x414030;
    static uintptr_t Site_PauseActivateWidth  = 0x7ab1b5, MenuWidthFixed  = 0x414020;
    static uintptr_t ScreenSetMode = 0x7add80, Site_MissionActivateMode = 0x7abc2d;   // thiscall(screen, w, h)
    static uintptr_t MissionReload = 0x447640, Site_MissionReload = 0x7abc46;
    static uintptr_t LoadScreenBegin = 0x4079d0, Site_LoadScreenBegin = 0x44c901;
    static uintptr_t LoadScreenBeginGeneric = 0x4075c0;
    static uintptr_t Sites_LoadScreenBeginGeneric[2] = { 0x44d4c5, 0x44e076 };
    static uintptr_t VideoSetMode = 0x8ed530;   // thiscall(video, mode*); get mode = GetScreenSize
}
static void LoadScreenBeginMode();   // loading_hd.h
typedef void(__fastcall* PFN_LoadScreenBegin)(void* self, void* edx, uint32_t a1, uint32_t a2, uint32_t a3);
static void __fastcall Hook_LoadScreenBegin(void* self, void* edx, uint32_t a1, uint32_t a2, uint32_t a3)
{
    LoadScreenBeginMode();
    ((PFN_LoadScreenBegin)addr::LoadScreenBegin)(self, edx, a1, a2, a3);
}
// Generic loading screen ("Loading, please wait": loading a saved game), 0x4075c0
// (thiscall(kind), called at 0x44d4c5 and 0x44e076).
static void __fastcall Hook_LoadScreenBeginGeneric(void* self, void* edx, uint32_t kind)
{
    LoadScreenBeginMode();
    ((PFN_Void1)addr::LoadScreenBeginGeneric)(self, edx, (void*)(uintptr_t)kind);
}
static VideoMode g_modeBeforeLoadScreen;
static bool g_loadScreenSwitched = false;
static int g_stateBeforeLoadScreen = -1;
static void LoadScreenMode(int w, int h)
{
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    if (!j) return;
    void* video = *(void**)addr::G_Video;
    if (video) {
        VideoMode mode = {};
        ((PFN_VideoMode)addr::GetScreenSize)(video, nullptr, &mode);
        if (mode.w != w || mode.h != h) {
            if (!g_loadScreenSwitched) {
                g_modeBeforeLoadScreen = mode;
                g_stateBeforeLoadScreen = At<int>(j, addr::J_State);
            }
            g_loadScreenSwitched = true;
            mode.w = w; mode.h = h; mode.bpp = 16;
            int r = ((PFN_VideoMode)addr::VideoSetMode)(video, nullptr, &mode);
            Log("loading screen: display switched to %dx%d (%d)\n", w, h, r);
        }
    }
}
// After the logic update that ran the loading screen: if the game is still on the
// same screen (quick save in the mission or the pause menu, quick load in the
// mission), restore the previous mode. Restarting / loading from the pause menu move
// on to the briefing or mission, which set their resolution themselves.
static void LoadScreenRestoreMode()
{
    if (!g_loadScreenSwitched) return;
    g_loadScreenSwitched = false;
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    void* video = *(void**)addr::G_Video;
    if (j && video && At<int>(j, addr::J_State) == g_stateBeforeLoadScreen) {
        int r = ((PFN_VideoMode)addr::VideoSetMode)(video, nullptr, &g_modeBeforeLoadScreen);
        Log("loading screen ended on the same screen: display restored to %dx%d (%d)\n",
            g_modeBeforeLoadScreen.w, g_modeBeforeLoadScreen.h, r);
    }
}

static uint8_t* g_missionScreen = nullptr;
typedef void(__fastcall* PFN_ScreenSetMode)(void* self, void* edx, int w, int h);
static void __fastcall Hook_MissionActivateMode(void* self, void* edx, int w, int h)
{
    g_missionScreen = (uint8_t*)self;
    if (((uint8_t*)self)[9]) w = 640, h = 480;   // reload pending: switch after it
    ((PFN_ScreenSetMode)addr::ScreenSetMode)(self, edx, w, h);
}
static void __fastcall Hook_MissionReload(void* self, void* edx)
{
    ((PFN_Void0)addr::MissionReload)(self, edx);
    uintptr_t opt = *(uintptr_t*)addr::G_Options;
    int m = At<int>(opt, 0x54);
    if (g_missionScreen) ((PFN_ScreenSetMode)addr::ScreenSetMode)(g_missionScreen, nullptr, ModeW(m), ModeH(m));
}

static void PatchHDMenus()
{
    // CMAMenuInGame::Activate sets the display to the fixed menu size: use the game
    // resolution instead. CMABriefing is NOT patched: its overlay and map viewer have
    // a fixed 640x480 layout without centring.
    int ok = 0;
    ok += PatchBranch(addr::Site_PauseActivateHeight, addr::MenuHeightFixed, (void*)addr::ModeHeight) ? 1 : 0;
    ok += PatchBranch(addr::Site_PauseActivateWidth, addr::MenuWidthFixed, (void*)addr::ModeWidth) ? 1 : 0;
    ok += PatchBranch(addr::Site_MissionActivateMode, addr::ScreenSetMode, (void*)&Hook_MissionActivateMode) ? 1 : 0;
    ok += PatchBranch(addr::Site_MissionReload, addr::MissionReload, (void*)&Hook_MissionReload) ? 1 : 0;
    ok += PatchBranch(addr::Site_LoadScreenBegin, addr::LoadScreenBegin, (void*)&Hook_LoadScreenBegin) ? 1 : 0;
    for (uintptr_t site : addr::Sites_LoadScreenBeginGeneric)
        ok += PatchBranch(site, addr::LoadScreenBeginGeneric, (void*)&Hook_LoadScreenBeginGeneric) ? 1 : 0;
    Log("HD pause menu: %d/7 patched\n", ok);
}

// ---------------------------------------------------------------------------
// Sampling profiler (ini: Profile=1, development only). A background thread
// samples the main thread's EIP about every millisecond and logs the hottest
// code addresses every 10 seconds. Samples outside the game's code are also
// attributed to the nearest game return address on the stack; the patch's own
// offsets can be resolved with a linker map (cl ... /link /MAP).
// ---------------------------------------------------------------------------
static DWORD g_mainThreadId = 0;


// First plausible game return address on a stack (preceded by a call instruction).
static uint32_t FindGameReturn(uint32_t esp)
{
    __try {
        const uint32_t* sp = (const uint32_t*)esp;
        for (int i = 0; i < 256; i++) {
            uint32_t v = sp[i];
            if (!IsGameCode(v)) continue;
            const uint8_t* p = (const uint8_t*)v;
            if (p[-5] == 0xE8 || p[-6] == 0xFF || p[-2] == 0xFF || p[-3] == 0xFF) return v;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

static DWORD WINAPI ProfilerThread(void*)
{
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, g_mainThreadId);
    if (!th) { Log("profiler: OpenThread failed\n"); return 0; }
    std::unordered_map<uint32_t, uint32_t> eip, caller, patchEip;
    uint32_t total = 0, inGame = 0, inMod = 0, other = 0;
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&ProfilerThread, &self);
    uintptr_t selfLo = (uintptr_t)self, selfHi = selfLo + 0x200000;
    DWORD last = GetTickCount();
    for (;;) {
        Sleep(1);
        if (SuspendThread(th) == (DWORD)-1) break;
        CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL;
        bool ok = GetThreadContext(th, &c) != 0;
        uint32_t ret = 0;
        if (ok && !IsGameCode(c.Eip)) {
            ret = FindGameReturn(c.Esp);
        }
        ResumeThread(th);
        if (!ok) continue;
        total++;
        if (IsGameCode(c.Eip)) { inGame++; eip[c.Eip & ~0xFu]++; }
        else {
            if (c.Eip >= selfLo && c.Eip < selfHi) { inMod++; patchEip[(c.Eip - selfLo) & ~0xFu]++; }
            else other++;
            caller[ret & ~0xFu]++;
        }
        DWORD now = GetTickCount();
        if (now - last >= 10000 && total) {
            last = now;
            Log("--- profile: %u samples, game %.1f%%, patch %.1f%%, other (DirectDraw/system) %.1f%%\n", total,
                100.0 * inGame / total, 100.0 * inMod / total, 100.0 * other / total);
            auto dump = [&](std::unordered_map<uint32_t, uint32_t>& m, const char* title) {
                std::vector<std::pair<uint32_t, uint32_t>> v(m.begin(), m.end());
                std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
                Log("  %s:\n", title);
                for (size_t i = 0; i < v.size() && i < 25; i++)
                    Log("    %08X  %5.1f%%\n", v[i].first, 100.0 * v[i].second / total);
            };
            dump(eip, "hottest game code (16-byte buckets)");
            dump(caller, "outside game code, by game caller");
            dump(patchEip, "hottest patch code (offset in ddraw.dll, 16-byte buckets)");
            eip.clear(); caller.clear(); patchEip.clear(); total = inGame = inMod = other = 0;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Game versions. Steam (Comm2.exe, 2016 rebuild) is the reference; the GOG release
// (comm2.exe, original 2001 build, identical to the Steam "Legacy" folder) is the
// same code compiled differently: other addresses, same object layouts. Addresses
// of features not ported to the GOG build are 0 (those features are skipped).
// ---------------------------------------------------------------------------

static bool IsSteamBuild()
{
    const char* sig = (const char*)0xAEC13C;
    return !IsBadReadPtr(sig, 13) && memcmp(sig, "NoLimitedFps", 13) == 0 &&
           *(uint32_t*)(0xAF37C4 + 8) == 0x484820;
}

static bool IsGogBuild()
{
    const char* sig = (const char*)0xB06508;
    return !IsBadReadPtr(sig, 13) && memcmp(sig, "NoLimitedFps", 13) == 0 &&
           !IsBadReadPtr((void*)0xAEB914, 4) && *(uint32_t*)0xAEB914 == 0x520930;
}

static void UseGogAddresses()
{
    using namespace addr;
    // main loop (WinMain)
    Site_Update = 0x40323a; Site_Frame = 0x4032a9; Site_EndIter = 0x403465;
    Update = 0x4523d0; Frame = 0x4526f0; CanvasInit = 0x420dc0; CanvasReset = 0x420f60;
    VideoLock = 0x421510; VideoUnlock = 0x421590; VideoPresent = 0x422220;
    WM_LockInfo = 0x18; WM_NoDraw = 0x17; WM_Canvas = 0x44; WM_Video = 0x90; WM_HaveVideo = 0x9c; WM_SurfInfo = 0x11c;
    G_Juego = 0xB58488; G_Mision = 0xB5A650; G_FrameAdapt = 0xB0925C; G_DrewFrame = 0xB09268;
    G_SkipPresent = 0xB5A648; G_Video = 0xB58654;
    PollCursorPos = 0x4023c0; GetScreen = 0x4522e0;
    VT_Briefing = 0xAE81D4; VT_BriefingRed = 0xAE8184;
    VT_VisorMundo = 0xAEB90C;
    // inventory drag
    G_InventarioMgr = 0xB5A654; VT_GridInv = 0xAEC518;
    // per-draw animations
    SeqDraw = 0x6ced50; SeqDraw_Continue = 0x6ced5f; SeqDraw_DrawOnly = 0x6cedd2; SeqDraw_Exit = 0x6cee29;
    Site_CursorAnimTick = 0x51c839; CursorAnimTick = 0x516080;
    Site_InvEffectStep = 0x4c54dc; InvEffectStep = 0x5d6b70;
    Site_InvEffectDraw = 0x4c54f6; InvEffectDraw = 0x5d6c20; InvEffectFrame = 0x5d6950; G_ShineColour = 0xB64D44;
    TextFieldDraw = 0x8d6ba0;
    {
        const uintptr_t t[] = { 0x474840, 0x474c77, 0x481890, 0x482f17, 0x484477, 0x8d6cba };
        for (int i = 0; i < 6; i++) Sites_TextFieldDraw[i] = t[i];
    }
    // moving objects
    ObjProject = 0x937d30;
    Site_ObjProject[0] = 0x90ec14; Site_ObjProject[1] = 0x90f96a; Site_ObjProject[2] = 0x93b171;
    VT_VisualPolygon = 0xAECBAC;
    // cursor
    DrawCursor = 0x90ac80; Site_DrawCursorFrame = 0x452a93; Site_DrawCursorJmp = 0x452c1e;
    Site_CursorDrawNow = 0; CursorDrawNow = 0;
    Sites_CursorDrawInner[0] = 0x90ac69; Sites_CursorDrawInner[1] = 0x90ad5f; CursorDrawInner = 0x90ad70;
    IAT_GetCursorPos = 0xBAAC14;
    // letter keys, key presets
    kActionHeld = 0x470b30;
    {
        const uintptr_t t[] = { 0x515b15, 0x515b37, 0x515b58, 0x515b7a, 0x515ba8, 0x515bf1,
                                0x4cbb26, 0x4cbb40, 0x4cbb5a, 0x4cbb73, 0x4d8377, 0x4d8391, 0x4d83ab, 0x4d83c4 };
        for (int i = 0; i < 14; i++) kSitesScrollHeld[i] = t[i];
    }
    g_keyListAdd = 0x4668ec; g_keyListSkip = 0x46691e;
    kKeyText = 0x470e50; kDrawText = 0x424980; kFontAdvance = 0x4310c0; kFontGlyph = 0x431090;
    kSiteButtonKeyText = 0x871239; kSiteButtonKeyDraw = 0x871313;
    kFileManager = 0xb584a0; kOutputDir = 1; g_outputPrefix = "OUTPUT\\";
    kReadGameFile = 0x41cfa0; kGameFree = 0x411410; kGame = 0xb58488; kReloadKeys = 0x455980;
    kKeysLoad = 0x487520; kKeysSave = 0x486d60;
    kSiteKeysOpen = 0x48682e; kSiteKeysReset = 0x48abb9; kSiteKeysClose = 0x4868a6;
    // not available: faster water rendering (inlined in this build)
    // HD pause menu
    VT_MenuInGame = 0xAE8E60; Site_PauseWorld = 0x464168; MisionDraw = 0x51c810; Site_PauseScreenSz = 0x464178;
    Site_MenuLayoutSz = 0x47acb6; Site_PauseLayout = 0x4642d0; MenuLayout = 0x47aca0; GetScreenSize = 0x40ee50;
    SurfLock = 0x42feb0; SurfUnlock = 0x42fee0; Site_PauseBackdrop = 0x4641f0; Blit = 0x4325c0;
    Sites_GetCursorPos[0] = 0x415288; Sites_GetCursorPos[1] = 0x40eeb7; Thunk_GetCursorPos = 0x404d88;
    IAT_WindowFromPoint = 0xBAAC18; Sites_WindowFromPoint[0] = 0x402411; Sites_WindowFromPoint[1] = 0x40eecd;
    Site_PauseActivateHeight = 0x46427d; MenuHeightFixed = 0x4ed060;
    Site_PauseActivateWidth = 0x464289; MenuWidthFixed = 0x4ed050;
    ScreenSetMode = 0x474f60; Site_MissionActivateMode = 0x464e9d;
    MissionReload = 0x518ea0; Site_MissionReload = 0x464eb7;
    LoadScreenBegin = 0x4e1490; Site_LoadScreenBegin = 0x517935;
    LoadScreenBeginGeneric = 0x4e0d40; Sites_LoadScreenBeginGeneric[0] = 0x518fbf; Sites_LoadScreenBeginGeneric[1] = 0x51a519;
    VideoSetMode = 0x40ee70;
    // interface scaling (root window vtable: taken at runtime)
    VT_RootWindow = 0;
    InvMgrDraw = 0x49a180; Site_InvMgrDrawCall = 0x45bd08; Site_InvMgrDrawJmp = 0x4619eb;
    MissionDraw = 0x51c810; Site_InvMissionDraw = 0x4c53f2;
    Site_ManualDraw = 0x461828; ManualDraw = 0x52ab20;
    // cheats, inventory quick clicks
    Site_CheatInput = 0x51cb10; CheatInput = 0x60ec10; Site_CheatMatch = 0x60ec66; CheatMatch = 0x718fc0;
    InvGridEventCases = 0x5d5540;
    // right click enemy view
    kSiteIsOwn = 0x49c0ea; kIsOwn = 0x49f330; kPickMouse = 0x49c380; kPickAt = 0x520800; kCamera = 0x5170b0;
    kViewOf = 0x592210; kDriver = 0x5aadc0; kEnemyViewMission = 0xb64a28; kEnemyViewRoot = 0xb5a650;
    kShowView = 0x580260; kHideView = 0x5802c0; kPutEye = 0x580200; kRemoveEye = 0x5802d0;
    GameAlloc = 0x4113f0;
    Sites_PolygonRowAlloc[0] = 0x946a67; Sites_PolygonRowAlloc[1] = 0x946a71; Sites_PolygonRowAlloc[2] = 0x946a7b;
    Site_IncorrectKey = 0x48e1a2; OpenMessage = 0x8d93b0; ListItemAt = 0x8e0e50;
    Site_EffectRowFetch = 0x90c537; EffectRowFetch_Resume = 0x90c541;
    RastEdgeUV = 0; WaterSpanRow = 0;
    Site_MapDraw = 0x90fd50; MapDraw = 0x90e030;   // inner map draw (the wrapper is inlined)

    // HD video mode (index 4, after 1280x1024 which the GOG options screen does not offer)
    G_Options = 0xB58490;
    ModeWidthOf = 0x4ecf30; ModeHeightOf = 0x4ecf80; ModeWidth = 0x4ecfd0; ModeHeight = 0x4ed010; ModeSize = 0x4ed070;
    SetterClamp = 0x4ecf12; LoaderClamp = 0x4ec4cf;
    SetVideoMode = 0x4546e0;
    {
        const uintptr_t t[] = { 0x402198, 0x476c18, 0x476cfd, 0x476dc0, 0x476e83, 0x476f3e };
        for (int i = 0; i < 6; i++) Sites_SetVideoMode[i] = t[i];
    }
    LabelDraw = 0x476110; Site_LabelDraw = 0x476091; TextLookup = 0x414ef0; Site_TextLookup = 0x47614a;
    StepSites[0] = { 0x476374, 0x47638b, false, false };
    StepSites[1] = { 0x476b7e, 0x476b95, false, false };
    StepSites[2] = { 0x476d28, 0x476d3d, false, false };
    StepSites[3] = { 0x476c60, 0x476c7a, true, false };
    StepSites[4] = { 0x476deb, 0x476e00, true, false };
    g_modeH[3] = 1024;   // mode 3 is 1280x1024 in this build
    // map background: tile-array overflow and tile cache cap (game bugs at high resolutions)
    const TileBlitter gogTileBlitters[] = {
        { 0x95ef80, 0x953c15, true },  { 0x95f7f0, 0x953c22, true },  { 0x95c140, 0x953bdb, true },
        { 0x958e20, 0x953e34, false }, { 0x95dc70, 0x953e68, false }, { 0x95e4b0, 0x953e75, false },
    };
    static_assert(sizeof(gogTileBlitters) == sizeof(TileBlitters), "one GOG entry per Steam blitter");
    memcpy(TileBlitters, gogTileBlitters, sizeof(TileBlitters));
    TileCacheColCap = 0x9522ce;
    // zoom memory
    ShowScene = 0x51e780; ShowScene_Resume = 0x51e785; G_SceneOwner = 0xB64A28; SceneListOffset = 0x79c;
    Game_ShowScene = (PFN_ShowScene)&Orig_ShowSceneGog;

    Game_Update = (PFN_Void0)Update; Game_Frame = (PFN_Void1)Frame;
    Game_CanvasInit = (PFN_Int1)CanvasInit; Game_CanvasReset = (PFN_Void0)CanvasReset;
    Game_VideoLock = (PFN_Int1)VideoLock; Game_VideoUnlock = (PFN_Int1)VideoUnlock;
    Game_VideoPresent = (PFN_Int1)VideoPresent;
    Game_CursorAnimTick = (PFN_Void0)CursorAnimTick;
    Game_ObjProject = (PFN_Project)ObjProject;
}

#include "key_presets.h"
#include "menu_hd.h"
#include "video_hd.h"
#include "controls_hd.h"
#include "loading_hd.h"
#include "history_hd.h"
#include "photo_hd.h"
#include "back_hd.h"
#include "settings_menu.h"

static void UseGogMenuAddresses()
{
    using namespace addr;
    // screens (menu_hd.h)
    VT_MainMenu = 0xAE8A08; VT_MainPanel = 0xAE9DD4; VT_OptionsPanel = 0xAE84F0; VT_SoundPanel = 0xAE90E0;
    VT_GamePanel = 0xAE83C8; VT_ControlsPanel = 0xAE9930; VT_PlayersPanel = 0xAE9D40; VT_Slider = 0xAF9500;
    VT_List = 0xAF9590; VT_PlayerItem = 0xAE9D1C; VT_MsgBox = 0xAF9658; VT_MissionsPanel = 0xAE9BF4;
    VT_MissionItem = 0xAE9BD0; VT_KeyItem = 0xAE9BAC; VT_SavesPanel = 0xAE9250; VT_SaveItem = 0xAE922C;
    VT_SaveGamePanel = 0xAE9198; VT_SaveGameItem = 0xAE9174; VT_InGamePanel = 0xAEA04C; VT_MedalsPanel = 0xAE9A84;
    VT_Notices = 0xAE8878; VT_NoticeDone = 0xAE9530; VT_NoticeFailed = 0xAE95C8; VT_PhotoScreen = 0xAE8738;
    VT_NoticePhoto = 0xAE9400; VT_NoticeScore = 0xAE9498; VT_CreditsPanel = 0xAE9E68; VT_ScorePanel = 0xAE9B18;
    PreviousRank = 0x5094e0; PlayerRank = 0x5094b0; RankName = 0x586950; GameText = 0x414e20; G_Texts = 0xb584c4;
    LevelNumber = 0x5176f0; LevelName = 0x517680; G_Medals = 0xb0c9c8; G_Players = 0xb58498; CurrentPlayer = 0x5058d0;
    // videos (video_hd.h); the introduction has one call for each
    VideoOpen = 0x9133b0; Site_SceneVideoOpen = 0x8f1998; VideoStep = 0x9138e0; Site_SceneVideoStep = 0x8f34cf;
    {
        const uintptr_t t[] = { 0x48269a, 0x48271d, 0x4827a0, 0x4828ca };
        for (int i = 0; i < 4; i++) Sites_IntroVideoOpen[i] = t[i];
    }
    // loading screens (loading_hd.h)
    G_LoadScreen = 0xb584c8; Site_LoadScreenUnlock = 0x4e12ab; Site_MissionLoadUnlock = 0x4e1aad;
    GalleryLoad = 0x41fcd0; Site_MissionLoadGallery = 0x4e1783; MissionIndex = 0x50bd70; MissionEntry = 0x50bcc0;
    G_LoadSpark = 0xb10130;
    // the texts that open a mission (history_hd.h)
    VT_BriefingPicture = 0xAF9C10;
}

static void Init()
{
    g_mainThreadId = GetCurrentThreadId();
    GetModuleFileNameA(nullptr, g_dir, MAX_PATH);
    char* slash = strrchr(g_dir, '\\');
    if (slash) *slash = 0;

    char path[MAX_PATH];
    sprintf_s(path, "%s\\" MOD_NAME ".log", g_dir);
    fopen_s(&g_log, path, "a");
    LoadConfig();
    sprintf_s(g_modDir, "%s\\" MOD_NAME, g_dir);
    g_useCnc = g_cfg.cnc;
    SYSTEMTIME st; GetLocalTime(&st);
    Log("\n=== %02d:%02d:%02d ===\n", st.wHour, st.wMinute, st.wSecond);
    {
        char ini[MAX_PATH];
        sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
        if (GetPrivateProfileIntA(MOD_NAME, "Profile", 0, ini)) {
            CreateThread(nullptr, 0, ProfilerThread, nullptr, 0, nullptr);
            Log("profiler started (main thread %u)\n", g_mainThreadId);
        }
    }
    Log(MOD_NAME " " MOD_VERSION " loaded. enabled=%d camera=%d objects=%d maxFps=%d hd=%dx%d\n", g_cfg.enabled, g_cfg.camera,
        g_cfg.objects, g_cfg.maxFps, g_cfg.hdW, g_cfg.hdH);

    // Which executable is this?
    if (IsSteamBuild()) {
        Log("game version: Steam\n");
    } else if (IsGogBuild()) {
        g_gog = true;
        UseGogAddresses();
        UseGogMenuAddresses();
        if (g_cfg.debug > 1) g_cfg.debug = 1;
        Log("game version: GOG / original 2001 build (no water rendering optimization)\n");
    } else {
        Log("unexpected Comm2.exe build - hooks disabled\n");
        return;
    }
    g_seqAddr[0] = addr::SeqDraw_Continue; g_seqAddr[1] = addr::SeqDraw_DrawOnly; g_seqAddr[2] = addr::SeqDraw_Exit;
    PatchHDMode();
    PatchTileBlitOverflow();   // game bug fix, needed for resolutions above 1280x720
    PatchCursorBeyondDesktop();
    PatchCheats();
    PatchInventoryDoubleClick();   // game bug fix
    PatchEnemyView();
    PatchPolygonRowOverread();     // game bug fix
    PatchIncorrectKey();           // game bug fix
    PatchEffectRowOverread();      // game bug fix
    PatchKeyListOverflow();        // game bug fix
    PatchLetterScroll();
    PatchButtonKeys();
    PatchKeysScreen();
    if (!g_gog) {
        char ini[MAX_PATH];
        sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
        if (GetPrivateProfileIntA(MOD_NAME, "Optimizations", 1, ini)) PatchPerformance();
    }
    if (g_cfg.hdMenus) PatchHDMenus();
    if (g_cfg.hdMenus && g_cfg.pauseScale) PatchScaledPauseOnce();
    if (g_cfg.hdMenus && g_cfg.cnc) {
        char ini[MAX_PATH];
        sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
        g_menuHdEnabled = g_cfg.enabled && GetPrivateProfileIntA(MOD_NAME, "HDMenuArt", 1, ini) != 0;
        if (g_menuHdEnabled) PatchScaledPauseOnce();   // shares its layout and mouse hooks
        if (g_menuHdEnabled) { PatchVideos(); PatchLoadingScreens(); PatchHistoryPictures(); }
    }
    // Load the DirectDraw backend now, so cnc-ddraw can install its input
    // hooks before the game creates its DirectInput devices.
    LoadRealDDraw();
    // The hooks are installed also with Enabled=0 (they then pass everything
    // through), so smoothing can be switched on from the settings menu.
    g_active = g_cfg.enabled;
    InstallCursorHooks();   // the settings menu hides the game's arrow

    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpcToMs = 1000.0 / (double)f.QuadPart;
    timeBeginPeriod(1);

    bool ok = PatchBranch(addr::Site_Update, addr::Update, (void*)&Hook_Update);
    ok = ok && PatchBranch(addr::Site_Frame, addr::Frame, (void*)&Hook_Frame);
    ok = ok && PatchBranch(addr::Site_EndIter, addr::CanvasReset, (void*)&Hook_EndIter);
    if (!ok) { Log("patching failed\n"); return; }
    Game_VisorDraw = (PFN_Void1)PatchVtable(addr::VT_VisorMundo, addr::VT_VisorMundo_Draw, (void*)&Hook_VisorDraw);
    static const uint8_t seqProlog[] = { 0x56, 0x8B, 0xF1, 0x80, 0x7E, 0x44, 0x00, 0x0F, 0x84 };
    static const uint8_t seqPrologGog[] = { 0x56, 0x8B, 0xF1, 0x57, 0x8A, 0x46, 0x44, 0x84, 0xC0, 0x0F, 0x84 };
    if (g_gog ? PatchJmp(addr::SeqDraw, seqPrologGog, sizeof(seqPrologGog), (void*)&Stub_SeqDrawGog)
              : PatchJmp(addr::SeqDraw, seqProlog, sizeof(seqProlog), (void*)&Stub_SeqDraw))
        Log("face sequence hook installed\n");
    if (PatchBranch(addr::Site_CursorAnimTick, addr::CursorAnimTick, (void*)&Hook_CursorAnimTick))
        Log("cursor animation hook installed\n");
    if (PatchBranch(addr::Site_InvEffectStep, addr::InvEffectStep, (void*)&Hook_InvEffectStep))
        Log("inventory effect hook installed\n");
    if (PatchBranch(addr::Site_InvEffectDraw, addr::InvEffectDraw, (void*)&Hook_InvEffectDraw))
        Log("inventory effect draw hook installed\n");
    int caretOk = 0;
    int caretSites = 0;
    for (uintptr_t site : addr::Sites_TextFieldDraw) {
        if (!site) continue;
        caretSites++;
        caretOk += PatchBranch(site, addr::TextFieldDraw, (void*)&Hook_TextFieldDraw) ? 1 : 0;
    }
    Log("text caret hooks installed: %d/%d\n", caretOk, caretSites);
    PatchZoomMemory();
    int projOk = 0;
    for (uintptr_t site : addr::Site_ObjProject)
        projOk += PatchBranch(site, addr::ObjProject, (void*)&Hook_ObjProject) ? 1 : 0;
    Log("object projection hooks installed: %d/3\n", projOk);
    {
        char ini[MAX_PATH];
        sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
        if (GetPrivateProfileIntA(MOD_NAME, "Optimizations", 1, ini)) PatchMapCache();
        if (g_cfg.uiScale != 1.0f) PatchUiScaleOnce();
    }
    Log("hooks installed\n");
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        Init();
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_log) fclose(g_log);
    }
    return TRUE;
}
