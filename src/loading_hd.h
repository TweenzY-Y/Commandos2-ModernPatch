// HD loading screens, part of ddraw_proxy.cpp
//
// Drawn over the game's own just before it shows them, from the pictures built like those
// of the HD menus, in <game>\Commandos2-ModernPatch\hd:
//   loading\           the fuse: loading (normal.bmp) and saving (hover.bmp)
//   loading-<mission>\ from grey (normal.bmp) to colour (hover.bmp); order.bmp has the
//                      layer with which each pixel changes
// The progress is the game's.
#pragma once

namespace addr {
    static uintptr_t G_LoadScreen = 0xbcbb14;
    static uintptr_t Site_LoadScreenUnlock = 0x406f1b;        // the last step before showing it
    static uintptr_t Site_MissionLoadUnlock = 0x4078de;
    static uintptr_t GalleryLoad = 0x7cbf50;                  // thiscall(path) -> 0 ok
    static uintptr_t Site_MissionLoadGallery = 0x407724;
    static uintptr_t MissionIndex = 0x436120;                 // thiscall(id, folder)
    static uintptr_t MissionEntry = 0x4360d0;                 // thiscall(index)
    static uintptr_t G_LoadSpark = 0xb91178;                  // 1 to 9
    constexpr int LP_Kind = 0x14, LP_Shown = 0x18, LP_Folder = 0x40, LP_Id = 0x44;   // of the loading screen
    constexpr int VD_Surface = 0x8c, J_MissionList = 0xbc, ME_Name = 0x0c;
}

struct HdLoading {
    HdMenuArt art;                  // the two pictures and the font
    std::string name;               // folder
    bool ready = false;
    RECT fuse = {}, title = {};     // for a mission: the bar's filling, and its name
    std::vector<uint16_t> strip;    // the fuse, or the filling
    int sparkW = 0, sparkH = 0, sparks = 0, layers = 0, orderPitch = 0;
    std::vector<uint16_t> spark;
    std::vector<uint8_t> order;     // bottom-up rows
};
static HdLoading g_fuseLoading, g_missionLoading;
static std::string g_missionLoadName;

static bool LoadLoadingLayout(const char* ini, bool mission, HdLoading& l)
{
    int v[3];
    HdMenuArt& art = l.art;
    if (!ReadInts(ini, "screen", "size", v, 2) || v[0] < 640 || v[1] < 480 || v[0] > 7680 || v[1] > 4320) return false;
    art.w = v[0]; art.h = v[1];
    auto inside = [&](const RECT& r) {
        return r.left >= 0 && r.top >= 0 && r.right <= art.w && r.bottom <= art.h && r.left < r.right && r.top < r.bottom;
    };
    if (!ReadRect(ini, "loading", mission ? "fill" : "fuse", &l.fuse) || !inside(l.fuse)) return false;
    if (!mission) {
        if (!ReadInts(ini, "loading", "spark", v, 3) || v[0] < 1 || v[1] < 1 || v[0] > 2000 || v[1] > 2000 || v[2] < 1 || v[2] > 9) return false;
        l.sparkW = v[0]; l.sparkH = v[1]; l.sparks = v[2];
        return true;
    }
    GetPrivateProfileStringA("text", "font", "", art.face, sizeof(art.face), ini);
    return ReadInts(ini, "text", "size", &art.textSize, 1) && ReadRect(ini, "loading", "name", &l.title) && inside(l.title) &&
           ReadInts(ini, "loading", "layers", &l.layers, 1) && l.layers > 0 && l.layers < 100;
}

// Loads it the first time, and again when another mission takes its place.
static bool LoadingReady(HdLoading& l, const char* name, bool mission)
{
    if (l.name == name) return l.ready;
    l = HdLoading();
    l.name = name;
    char dir[MAX_PATH], path[MAX_PATH];
    if (_snprintf_s(dir, _TRUNCATE, "%s\\hd\\%s", g_modDir, name) < 0 || strlen(dir) > MAX_PATH - 20) return false;
    sprintf_s(path, "%s\\layout.ini", dir);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { Log("HD loading: no art pack in %s\n", dir); return false; }
    if (!LoadLoadingLayout(path, mission, l)) { Log("HD loading: invalid %s\n", path); return false; }
    auto bitmap = [&](const char* file, int w, int h, std::vector<uint16_t>& out) {
        sprintf_s(path, "%s\\%s.bmp", dir, file);
        return LoadMenuBitmap(path, w, h, out);
    };
    const int w = l.fuse.right - l.fuse.left, h = l.fuse.bottom - l.fuse.top;
    if (!bitmap("normal", l.art.w, l.art.h, l.art.normal) || !bitmap("hover", l.art.w, l.art.h, l.art.hover) ||
        !bitmap(mission ? "fill" : "fuse", w, h, l.strip)) return false;
    if (mission) {
        sprintf_s(path, "%s\\order.bmp", dir);
        if (!ReadBitmap(path, l.art.w, l.art.h, 8, l.order, &l.orderPitch)) return false;
        sprintf_s(path, "%s\\font.ttf", dir);
        static bool font = false;
        if (!font && !(font = AddFontResourceExA(path, FR_PRIVATE, nullptr) > 0)) Log("HD loading: font.ttf not loaded\n");
    }
    else if (!bitmap("spark", l.sparkW, l.sparkH * l.sparks, l.spark)) return false;
    Log("HD loading: %s art loaded\n", name);
    return l.ready = true;
}

static inline uint16_t Add565(uint16_t a, uint16_t b)
{
    const int r = (a >> 11) + (b >> 11), g = (a >> 5 & 63) + (b >> 5 & 63), bl = (a & 31) + (b & 31);
    return (uint16_t)((std::min)(r, 31) << 11 | (std::min)(g, 63) << 5 | (std::min)(bl, 31));
}

// Both take a buffer of the art's size.
static void DrawStrip(const HdLoading& l, uint16_t* px, int columns)
{
    const int w = l.fuse.right - l.fuse.left;
    for (int y = l.fuse.top; y < l.fuse.bottom; y++)
        memcpy(px + (size_t)y * l.art.w + l.fuse.left, &l.strip[(size_t)(y - l.fuse.top) * w], (std::min)((std::max)(columns, 0), w) * 2);
}

static void DrawFuse(const HdLoading& l, uint16_t* px, int percent, bool saving, int spark)
{
    const HdMenuArt& art = l.art;
    memcpy(px, (saving ? art.hover : art.normal).data(), (size_t)art.w * art.h * 2);
    const int w = l.fuse.right - l.fuse.left, left = w - w * percent / 100;
    DrawStrip(l, px, left);
    const int x0 = l.fuse.left + (std::max)(left, w * 20 / 333) - l.sparkW / 2;   // the game's shortest fuse
    const int y0 = (l.fuse.top + l.fuse.bottom) / 2 - l.sparkH / 2;
    const uint16_t* from = &l.spark[(size_t)(spark % l.sparks) * l.sparkH * l.sparkW];
    for (int y = 0; y < l.sparkH; y++) for (int x = 0; x < l.sparkW; x++) {
        const int tx = x0 + x, ty = y0 + y;
        if (tx < 0 || ty < 0 || tx >= art.w || ty >= art.h) continue;
        uint16_t& p = px[(size_t)ty * art.w + tx];
        p = Add565(p, from[(size_t)y * l.sparkW + x]);
    }
}

static void DrawMissionLoading(const HdLoading& l, uint16_t* px, int percent, const char* title)
{
    const HdMenuArt& art = l.art;
    const int layer = percent / (100 / (l.layers + 1));
    for (int y = 0; y < art.h; y++) {
        const size_t row = (size_t)y * art.w;
        const uint8_t* order = &l.order[(size_t)(art.h - 1 - y) * l.orderPitch];
        for (int x = 0; x < art.w; x++) px[row + x] = (order[x] <= layer ? art.hover : art.normal)[row + x];
    }
    DrawStrip(l, px, (l.fuse.right - l.fuse.left) * percent / 100);
    DrawMenuText(art, px, art.w, l.title, title);
}

static void ShowLoading(uintptr_t surf, const std::vector<uint16_t>& picture, int w, int h)
{
    int pitch;
    const int screenW = At<int>(surf, 0x10), screenH = At<int>(surf, 0x14);
    uint16_t* screen = LockSurface(surf, &pitch);
    if (!screen) return;
    if (screenW == w && screenH == h)
        for (int y = 0; y < h; y++) memcpy(screen + (size_t)y * pitch, &picture[(size_t)y * w], w * 2);
    else StretchPicture(picture.data(), w, h, screen, pitch, screenW, screenH);
    UnlockSurface(surf);
}

static int LoadingPercent(uintptr_t screen) { return (std::max)(0, (std::min)(At<int>(screen, addr::LP_Shown), 100)); }

static void __fastcall Hook_LoadScreenUnlock(void* display, void* edx, void* lock)
{
    Game_VideoUnlock(display, edx, lock);
    const uintptr_t screen = *(uintptr_t*)addr::G_LoadScreen;
    if (!screen || !LoadingReady(g_fuseLoading, "loading", false)) return;
    const HdMenuArt& art = g_fuseLoading.art;
    std::vector<uint16_t> picture((size_t)art.w * art.h);
    DrawFuse(g_fuseLoading, picture.data(), LoadingPercent(screen), At<int>(screen, addr::LP_Kind) == 2, *(int*)addr::G_LoadSpark - 1);
    ShowLoading((uintptr_t)display + addr::VD_Surface, picture, art.w, art.h);
}

static void __fastcall Hook_MissionLoadUnlock(void* display, void* edx, void* lock)
{
    Game_VideoUnlock(display, edx, lock);
    const uintptr_t screen = *(uintptr_t*)addr::G_LoadScreen;
    if (!screen || !g_missionLoading.ready) return;
    const HdMenuArt& art = g_missionLoading.art;
    std::vector<uint16_t> picture((size_t)art.w * art.h);
    DrawMissionLoading(g_missionLoading, picture.data(), LoadingPercent(screen), g_missionLoadName.c_str());
    ShowLoading((uintptr_t)display + addr::VD_Surface, picture, art.w, art.h);
}

// DATA\MISIONES\SB\PROGRESO2_SB_NOCTURNA -> loading-sb_nocturna
static std::string MissionLoadingFolder(const char* path)
{
    const char* slash = strrchr(path, '\\');
    std::string name = slash ? slash + 1 : path;
    for (char& c : name) c = (char)tolower((unsigned char)c);
    const size_t dot = name.find('.');
    if (dot != std::string::npos) name.resize(dot);
    if (name.compare(0, 10, "progreso2_")) return std::string();
    return "loading-" + name.substr(10);
}

typedef uint32_t(__fastcall* PFN_GalleryLoad)(void* gallery, void* edx, const char* path);
typedef int(__fastcall* PFN_MissionIndex)(void* list, void* edx, const char* id, const char* folder);
typedef uintptr_t(__fastcall* PFN_MissionEntry)(void* list, void* edx, int index);

// The game has just found out which picture the mission has, and nothing is drawn yet.
static uint32_t __fastcall Hook_MissionLoadGallery(void* gallery, void* edx, const char* path)
{
    const uintptr_t screen = *(uintptr_t*)addr::G_LoadScreen, juego = *(uintptr_t*)addr::G_Juego;
    g_missionLoadName.clear();
    if (!LoadingReady(g_missionLoading, MissionLoadingFolder(path).c_str(), true)) LoadScreenMode(640, 480);
    else if (void* list = juego ? At<void*>(juego, addr::J_MissionList) : nullptr) {
        const int index = ((PFN_MissionIndex)addr::MissionIndex)(list, nullptr, At<const char*>(screen, addr::LP_Id), At<const char*>(screen, addr::LP_Folder));
        const uintptr_t entry = index < 0 ? 0 : ((PFN_MissionEntry)addr::MissionEntry)(list, nullptr, index);
        const char* name = entry ? At<const char*>(entry, addr::ME_Name) : nullptr;
        if (name) g_missionLoadName = name;
    }
    return ((PFN_GalleryLoad)addr::GalleryLoad)(gallery, edx, path);
}

static bool g_loadingHd = false;

static void PatchLoadingScreens()
{
    int ok = PatchBranch(addr::Site_LoadScreenUnlock, addr::VideoUnlock, (void*)&Hook_LoadScreenUnlock) ? 1 : 0;
    ok += PatchBranch(addr::Site_MissionLoadUnlock, addr::VideoUnlock, (void*)&Hook_MissionLoadUnlock) ? 1 : 0;
    ok += PatchBranch(addr::Site_MissionLoadGallery, addr::GalleryLoad, (void*)&Hook_MissionLoadGallery) ? 1 : 0;
    g_loadingHd = ok == 3;
    Log("HD loading screens: %d/3 patched\n", ok);
}

// The display mode for a loading screen. Those of a mission being played only have a line
// of text. A mode that is large enough stays: the picture is stretched to it.
static void LoadScreenBeginMode()
{
    const uintptr_t j = *(uintptr_t*)addr::G_Juego;
    void* video = *(void**)addr::G_Video;
    if (!j || !video) return;
    const int state = At<int>(j, addr::J_State);
    if (!g_loadingHd || state == 1 || state == 2 || !LoadingReady(g_fuseLoading, "loading", false)) { LoadScreenMode(640, 480); return; }
    VideoMode mode = {};
    ((PFN_VideoMode)addr::GetScreenSize)(video, nullptr, &mode);
    if (mode.w < 1024 || mode.h < 720) LoadScreenMode(g_fuseLoading.art.w, g_fuseLoading.art.h);
}
