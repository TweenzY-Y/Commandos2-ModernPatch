// BACK button of the HD menu screens, part of ddraw_proxy.cpp
//
// In the original, most screens are only left with Esc: the button sends that key. In
// <game>\Commandos2-ModernPatch\hd\back:
//   back.bmp    the button, plain and lit below, colour | coverage
//   layout.ini  its place on every screen, and the pixels around it for the shadow
#pragma once

struct HdBack {
    bool tried = false, ready = false, pressed = false;
    RECT box = {};
    int pad = 0, w = 0, h = 0, pitch = 0;   // w, h: with the shadow
    std::vector<uint8_t> sheet;             // 24-bit bottom-up rows
};
static HdBack g_back;

static bool LoadBackLayout(const char* ini, HdBack& back)
{
    int v[4];
    if (!ReadInts(ini, "back", "box", v, 4) || v[0] < 0 || v[1] < 0 || v[2] <= v[0] || v[3] <= v[1] || v[2] > 4096 || v[3] > 4096) return false;
    back.box = { v[0], v[1], v[2], v[3] };
    if (!ReadInts(ini, "back", "pad", &back.pad, 1) || back.pad < 0 || back.pad > 256) return false;
    back.w = v[2] - v[0] + 2 * back.pad;
    back.h = v[3] - v[1] + 2 * back.pad;
    return true;
}

static bool BackReady()
{
    if (g_back.tried) return g_back.ready;
    g_back.tried = true;
    char path[MAX_PATH];
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\back\\layout.ini", g_modDir) < 0 || !LoadBackLayout(path, g_back)) return false;
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\back\\back.bmp", g_modDir) < 0) return false;
    return g_back.ready = ReadBitmap24(path, g_back.w * 2, g_back.h * 2, g_back.sheet, &g_back.pitch);
}

// The main menu has EXIT, and the screens after a mission go on with a click.
static bool HasBack(const HdMenuArt& art)
{
    const bool menu = &art > g_menuArts && &art < g_menuArts + _countof(g_menuArts);
    return (menu || (&art >= g_creditsArt && &art < g_creditsArt + _countof(g_creditsArt))) && BackReady();
}

static void DrawBack(const HdMenuArt& art, uint16_t* px, int pitch, POINT mouse)
{
    if (!HasBack(art)) return;
    const int row = PtInRect(&g_back.box, mouse) ? 1 : 2;
    DrawSprite(art, px, pitch, &g_back.sheet[(size_t)(g_back.h * row - 1) * g_back.pitch], g_back.pitch, g_back.w,
               g_back.w, g_back.h, g_back.box.left - g_back.pad, g_back.box.top - g_back.pad);
}

// `lp`: on the art. Keeps the clicks on the button from the screen below.
static bool BackMessage(const HdMenuArt& art, UINT msg, LPARAM lp)
{
    if (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONDBLCLK && msg != WM_LBUTTONUP) return false;
    const bool over = HasBack(art) && PtInRect(&g_back.box, POINT{ (short)LOWORD(lp), (short)HIWORD(lp) });
    const bool pressed = g_back.pressed;
    g_back.pressed = msg != WM_LBUTTONUP && over;
    if (msg != WM_LBUTTONUP) return over;
    if (pressed && over) {
        PostMessageA(g_gameWnd, WM_KEYDOWN, VK_ESCAPE, 0x00010001);
        PostMessageA(g_gameWnd, WM_KEYUP, VK_ESCAPE, (LPARAM)0xC0010001);
    }
    return pressed;
}
