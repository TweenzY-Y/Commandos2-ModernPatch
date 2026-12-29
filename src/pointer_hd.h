// The mouse pointers in HD, at the size of the interface, part of ddraw_proxy.cpp
//
// Built on the player's own PC by the Modding Toolkit: Commandos2-ModernPatch\hd\pointer.bin, with
// each picture of CURSORES.GRL 4x larger, in 0xAARRGGBB with the colours already multiplied by the
// alpha. While the game draws the arrow it is given a larger picture in place of its own: it saves
// and restores what is behind the arrow by the size of that. Without the file nothing changes.
#pragma once

namespace addr {
    constexpr int JG_Pointers = 0xc8;                         // of CJuego: starts with the gallery CURSORES.GRL
    constexpr int GL_Count = 4, GL_Pictures = 0x20;           // of a gallery
    constexpr int CU_Window = 4, CU_Picture = 8, WN_Height = 8;   // of the cursor; of its window
}

constexpr uint32_t kPointerMagic = 0x50483243;                // "C2HP"
constexpr uint32_t kPointerScale = 4;

struct PointerEntry { uint32_t w, h; int32_t x, y; uint32_t at; };   // as in the game; at = 0: leave it
struct PointerPicture {                                       // the start is as in a picture of the game
    const uintptr_t* vtable;
    uint32_t w, h, format;
    int x, y;
    uint32_t colours, size;
    std::vector<uint32_t> pixels;
};
static std::vector<PointerEntry> g_pointers;
static std::vector<std::unique_ptr<PointerPicture>> g_pointerPictures;   // at g_pointerSize, made when first shown
static float g_pointerSize = 0;
static FILE* g_pointerFile = nullptr;

// Like the game's row painters
static void __cdecl PaintPointerRow(const PointerPicture* p, int row, uint16_t* dst, int count, int x, void*, void*)
{
    const uint32_t* src = &p->pixels[(size_t)row * p->w + x];
    for (int i = 0; i < count; i++) {
        const uint32_t own = src[i], behind = 255 - (own >> 24), c = dst[i];
        if (behind == 255) continue;
        const uint32_t r = (own >> 16 & 255) + ((c >> 8 & 0xF8 | c >> 13) * behind + 127) / 255;
        const uint32_t g = (own >> 8 & 255) + ((c >> 3 & 0xFC | c >> 9 & 3) * behind + 127) / 255;
        const uint32_t b = (own & 255) + ((c << 3 & 0xF8 | c >> 2 & 7) * behind + 127) / 255;
        dst[i] = (uint16_t)((std::min)(r, 255u) >> 3 << 11 | (std::min)(g, 255u) >> 2 << 5 | (std::min)(b, 255u) >> 3);
    }
}
static void* __fastcall PointerRowPainter(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t) { return (void*)&PaintPointerRow; }

// Each pixel is the average of the area that it covers
static std::vector<uint32_t> ShrinkPointer(const std::vector<uint32_t>& src, int w, int h, int toW, int toH)
{
    std::vector<uint32_t> out((size_t)toW * toH);
    const float sx = (float)w / toW, sy = (float)h / toH;
    for (int y = 0; y < toH; y++) {
        const float top = y * sy, bottom = (std::min)(top + sy, (float)h);
        for (int x = 0; x < toW; x++) {
            const float left = x * sx, right = (std::min)(left + sx, (float)w);
            float sum[4] = {}, area = 0;
            for (int v = (int)top; v < h && v < bottom; v++) {
                const float ky = (std::min)(v + 1.0f, bottom) - (std::max)((float)v, top);
                for (int u = (int)left; u < w && u < right; u++) {
                    const float k = ky * ((std::min)(u + 1.0f, right) - (std::max)((float)u, left));
                    const uint32_t c = src[(size_t)v * w + u];
                    for (int i = 0; i < 4; i++) sum[i] += k * (c >> 8 * i & 255);
                    area += k;
                }
            }
            for (int i = 0; i < 4; i++) out[(size_t)y * toW + x] |= (uint32_t)(sum[i] / area + 0.5f) << 8 * i;
        }
    }
    return out;
}

static bool OpenPointers(const char* path)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb")) return false;
    uint32_t head[4];
    std::vector<PointerEntry> found;
    bool ok = fread(head, 4, 4, f) == 4 && head[0] == kPointerMagic && head[1] == 1 && head[2] && head[2] <= 4096 && head[3] == kPointerScale;
    if (ok) {
        found.resize(head[2]);
        ok = fread(found.data(), sizeof(PointerEntry), found.size(), f) == found.size() && !fseek(f, 0, SEEK_END);
        const long size = ok ? ftell(f) : 0;
        for (const PointerEntry& e : found)
            ok &= e.w && e.h && e.w <= 256 && e.h <= 256 && (!e.at || e.at + (uint64_t)e.w * e.h * 4 * kPointerScale * kPointerScale <= (uint64_t)size);
    }
    if (!ok) { fclose(f); return false; }
    g_pointerFile = f;
    g_pointers = std::move(found);
    return true;
}

static PointerPicture* PointerAt(size_t index, float size)
{
    if (g_pointerSize != size) { g_pointerSize = size; g_pointerPictures.clear(); g_pointerPictures.resize(g_pointers.size()); }
    std::unique_ptr<PointerPicture>& made = g_pointerPictures[index];
    if (made) return made.get();
    PointerEntry& e = g_pointers[index];
    const int w = (int)(e.w * kPointerScale), h = (int)(e.h * kPointerScale);
    std::vector<uint32_t> large((size_t)w * h);
    if (fseek(g_pointerFile, (long)e.at, SEEK_SET) || fread(large.data(), 4, large.size(), g_pointerFile) != large.size()) { e.at = 0; return nullptr; }
    static const uintptr_t vtable[] = { 0, 0, 0, 0, 0, (uintptr_t)&PointerRowPainter };
    made.reset(new PointerPicture{ vtable, (uint32_t)lroundf(e.w * size), (uint32_t)lroundf(e.h * size), 0,
        (int)lroundf(e.x * size), (int)lroundf(e.y * size), 0, 0, {} });
    made->pixels = ShrinkPointer(large, w, h, (int)made->w, (int)made->h);
    return made.get();
}

static PointerPicture* HdPointerOf(uintptr_t cursor)
{
    if (!g_active || g_pointers.empty()) return nullptr;
    const uintptr_t game = *(uintptr_t*)addr::G_Juego, picture = At<uintptr_t>(cursor, addr::CU_Picture), window = At<uintptr_t>(cursor, addr::CU_Window);
    const uintptr_t holder = game ? At<uintptr_t>(game, addr::JG_Pointers) : 0, gallery = holder ? *(uintptr_t*)holder : 0;
    if (!picture || !window || !gallery || At<uint32_t>(gallery, addr::GL_Count) != g_pointers.size()) return nullptr;
    const float size = UiScaleFor(At<int>(window, addr::WN_Height));
    if (size <= 1) return nullptr;
    const uintptr_t* all = At<const uintptr_t*>(gallery, addr::GL_Pictures);
    if (!all) return nullptr;
    static size_t last = 0;
    if (last >= g_pointers.size() || all[last] != picture) last = std::find(all, all + g_pointers.size(), picture) - all;
    if (last == g_pointers.size() || !g_pointers[last].at) return nullptr;
    const PointerEntry& e = g_pointers[last];
    if (memcmp(&e.w, (const void*)(picture + 4), 8) || memcmp(&e.x, (const void*)(picture + 0x10), 8)) return nullptr;
    return PointerAt(last, size);
}

// The game's drawing of the arrow, with the HD picture in the cursor meanwhile
template <class Draw>
static void WithHdPointer(void* cur, Draw draw)
{
    uintptr_t& shown = At<uintptr_t>((uintptr_t)cur, addr::CU_Picture);
    const uintptr_t own = shown;
    if (PointerPicture* hd = HdPointerOf((uintptr_t)cur)) shown = (uintptr_t)hd;
    draw();
    shown = own;
}
static void DrawPointer(void* cur, void* canvas) { WithHdPointer(cur, [&] { ((PFN_Void1)addr::DrawCursor)(cur, nullptr, canvas); }); }
static void DrawPointerNow(void* cur) { WithHdPointer(cur, [&] { ((PFN_Void0)addr::CursorDrawNow)(cur, nullptr); }); }

static void FindPointers()
{
    char path[MAX_PATH];
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\pointer.bin", g_modDir) < 0 || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
    Log("HD pointers: %s\n", OpenPointers(path) ? "found" : "invalid");
}
