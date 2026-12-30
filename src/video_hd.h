// HD versions of the game's videos, part of ddraw_proxy.cpp
//
// Built like the HD menus, on the player's own PC, and played instead of DATA\WOFIP\<name>.pop:
//   <game>\Commandos2-ModernPatch\hd\videos\<name>.pop
// The game plays its videos with DirectShow, which takes any size, and stretches them to
// the rectangle it asks for. The files have to be in a Windows Media format, as the originals.
#pragma once

namespace addr {
    static uintptr_t VideoOpen = 0x81fec0;            // thiscall(player, video, path, surface, rect*, flags)
    static uintptr_t Sites_IntroVideoOpen[4] = { 0x7bc60e };  // the three videos before the main menu
    static uintptr_t Site_SceneVideoOpen = 0x87c659;  // the scenes of the missions
    static uintptr_t VideoStep = 0x81fd50;            // thiscall(player)
    static uintptr_t Site_SceneVideoStep = 0x87bb6f;
    constexpr int VP_Width = 0x24, VP_Height = 0x28, VP_Rect = 0x2c, VP_OwnSize = 0x3d, VP_Path = 0x48;   // of the player
}

struct VideoRect { int x, y, w, h; };
typedef int(__fastcall* PFN_VideoOpen)(void* player, void* edx, void* video, const char* path, void* surface, const VideoRect* rect, uint32_t flags);
typedef int(__fastcall* PFN_VideoCall)(void* player, void* edx);

// The path of the HD version, relative to the game's folder as the original one.
static bool HdVideoPath(const char* dir, const char* path, char (&hd)[MAX_PATH])
{
    const char* slash = strrchr(path, '\\');
    char file[MAX_PATH];
    if (_snprintf_s(hd, _TRUNCATE, MOD_NAME "\\hd\\videos\\%s", slash ? slash + 1 : path) < 0) return false;
    if (_snprintf_s(file, _TRUNCATE, "%s\\%s", dir, hd) < 0) return false;
    const DWORD attributes = GetFileAttributesA(file);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// Whether cnc-ddraw stretches the 640x480 screens to the whole monitor (maintas=false).
static bool StretchesScreen()
{
    if (!g_useCnc) return false;
    char ini[MAX_PATH], value[16];
    sprintf_s(ini, "%s\\cnc-ddraw\\ddraw.ini", g_modDir);
    GetPrivateProfileStringA("ddraw", "maintas", "true", value, sizeof(value), ini);
    GetPrivateProfileStringA("comm2", "maintas", value, value, sizeof(value), ini);   // of this game only
    return !_stricmp(value, "false") || !strcmp(value, "0");
}

// The introduction runs at 640x480: go to HD, where the picture fills the screen or stays
// at 4:3, as the original does.
static int __fastcall Hook_IntroVideoOpen(void* player, void* edx, void* video, const char* path, void* surface, const VideoRect* rect, uint32_t flags)
{
    static const VideoRect kMiddle = { 240, 0, 1440, 1080 }, kWhole = { 0, 0, 1920, 1080 };
    char hd[MAX_PATH];
    uintptr_t mainMenu;
    HdMenuArt* art;
    CurrentMenuPanel(&mainMenu, &art);
    if (mainMenu && !IsMissionMenu(mainMenu) && HdVideoPath(g_dir, path, hd)) {
        g_introPanel = At<uintptr_t>(mainMenu, addr::MM_Panel);
        MenuHdSetMode(1920, 1080);
        path = hd;
    }
    if (g_introPanel) rect = StretchesScreen() ? &kWhole : &kMiddle;   // also for an original that follows an HD one
    return ((PFN_VideoOpen)addr::VideoOpen)(player, edx, video, path, surface, rect, flags);
}

static int __fastcall Hook_SceneVideoOpen(void* player, void* edx, void* video, const char* path, void* surface, const VideoRect* rect, uint32_t flags)
{
    char hd[MAX_PATH];
    if (HdVideoPath(g_dir, path, hd)) path = hd;
    return ((PFN_VideoOpen)addr::VideoOpen)(player, edx, video, path, surface, rect, flags);
}

// As large as the screen allows, in the middle.
static VideoRect FitVideo(int w, int h, int screenW, int screenH)
{
    VideoRect r = { 0, 0, screenW, h * screenW / w };
    if (r.h > screenH) { r.w = w * screenH / h; r.h = screenH; }
    r.x = (screenW - r.w) / 2;
    r.y = (screenH - r.h) / 2;
    return r;
}

static void CurrentDisplay(int* w, int* h)
{
    VideoMode mode = {};
    ((PFN_VideoMode)addr::GetScreenSize)(*(void**)addr::G_Video, nullptr, &mode);
    *w = mode.w; *h = mode.h;
}

// The scenes only say where the original starts, at its own size, on a 640x480 screen
// before a mission and on the mission's afterwards. So do the pictures of history_hd.h.
static void* g_scenePlayer;       // playing an HD video
static bool g_sceneDrawn;         // an HD video or picture, in the last frame
static bool g_sceneChangedMode;   // from 640x480
static uintptr_t g_sceneScreen;

static void SceneSetMode()
{
    int w, h;
    CurrentDisplay(&w, &h);
    if (w != 640 || h != 480) return;
    g_sceneChangedMode = true;
    g_sceneScreen = CurrentScreen(*(uintptr_t*)addr::G_Juego);
    MenuHdSetMode(1920, 1080);
}

static int __fastcall Hook_SceneVideoStep(void* player, void* edx)
{
    const uintptr_t p = (uintptr_t)player;
    const int videoW = At<int>(p, addr::VP_Width), videoH = At<int>(p, addr::VP_Height);
    if (!strncmp(&At<char>(p, addr::VP_Path), MOD_NAME, sizeof(MOD_NAME) - 1) && videoW > 0 && videoH > 0) {
        g_sceneDrawn = true;
        if (g_scenePlayer != player) {
            g_scenePlayer = player;
            SceneSetMode();
        }
        int w, h;
        CurrentDisplay(&w, &h);
        At<VideoRect>(p, addr::VP_Rect) = FitVideo(videoW, videoH, w, h);
        At<uint8_t>(p, addr::VP_OwnSize) = 0;   // use the rectangle's
    }
    return ((PFN_VideoCall)addr::VideoStep)(player, edx);
}

// Every frame, before it is drawn. The game keeps the player until the end of the
// briefing, so a scene is over (or skipped) when it is no longer drawn.
static void SceneVideoUpdate()
{
    if (g_sceneDrawn && !g_scenePlayer) SceneSetMode();    // a picture, which is drawn with the frame locked
    if (!g_sceneDrawn && (g_scenePlayer || g_sceneChangedMode)) {
        g_scenePlayer = nullptr;
        int w, h;
        CurrentDisplay(&w, &h);
        // Another screen has already set its own resolution.
        if (g_sceneChangedMode && w == 1920 && h == 1080 && CurrentScreen(*(uintptr_t*)addr::G_Juego) == g_sceneScreen) MenuHdSetMode(640, 480);
        g_sceneChangedMode = false;
    }
    g_sceneDrawn = false;
}

static void PatchVideos()
{
    for (uintptr_t site : addr::Sites_IntroVideoOpen)
        if (site) PatchBranch(site, addr::VideoOpen, (void*)&Hook_IntroVideoOpen);
    PatchBranch(addr::Site_SceneVideoOpen, addr::VideoOpen, (void*)&Hook_SceneVideoOpen);
    PatchBranch(addr::Site_SceneVideoStep, addr::VideoStep, (void*)&Hook_SceneVideoStep);
}
