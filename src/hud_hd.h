// HD pictures for the enlarged interface of the missions, part of ddraw_proxy.cpp
//
// Built on the player's own PC by the Modding Toolkit: Commandos2-ModernPatch\hd\hud.bin, with the
// pictures of DATA\INTERFAZ 3x larger, in 0xAARRGGBB with the colours already multiplied by the
// alpha. The game still draws its own interface; its blitter is watched meanwhile, so that once the
// interface is enlarged (UiComposite, Hook_ManualDraw) the HD pictures are put where the game drew
// theirs. What the game drew over a picture (texts, 3D portraits) is found by comparing, and stays.
// Included before the interface scaling. Without the file nothing changes.
#pragma once
#include <memory>
#include "hud_text.h"

namespace addr {
    static uintptr_t PictureBlit = 0x7d3fe0;                  // thiscall(target, x, y, picture, brightness, colours, mode, ...)
    constexpr int PB_Painter = 5;                             // entry of a picture: gives the function that paints a row
    static uintptr_t PictureColours = 0x6c3fe0;               // thiscall(colours, brightness); 0: inlined in the blitter (GOG)
    static uintptr_t FillColours = 0x80ab70;                  // thiscall(converter, brightness, ?, table, source, count)
}

constexpr uint32_t kHudMagic = 0x48483243;                    // "C2HH"
constexpr uint32_t kHudScale = 3;

struct HudEntry { uint32_t w, h; int32_t x, y; uint32_t own, at; };   // size and anchor in the game; its pixels there; the HD ones
enum : uint8_t { HudClear, HudSolid, HudHalf };                // of a pixel of the game; half is mixed with what is behind
struct HudPicture { int w, h; std::vector<uint32_t> pixels; };        // reduced to a size on the screen
static std::vector<HudEntry> g_hud;
static std::vector<std::map<std::pair<int, int>, HudPicture>> g_hudPictures;
static FILE* g_hudFile = nullptr;

// How the game shows a picture, and which one of the file it is
struct HudSeen {
    uint32_t head[9];                                         // of the game's picture, to notice another one in its place
    uint32_t brightness; uintptr_t colours;
    int entry;                                                // -1: not in the file
    int gain[3];                                              // of its colours, in 1 / 256
    std::vector<uint16_t> tile;                               // as drawn over black
    std::vector<uint8_t> kind;                                // HudClear, HudSolid or HudHalf
};
static std::map<uintptr_t, std::vector<std::unique_ptr<HudSeen>>> g_hudSeen;
static uintptr_t g_hudSeenMission = 0;

struct HudDraw {
    const HudSeen* seen;
    int x, y;                                                 // of its corner on the canvas
    int x0, y0, x1, y1;                                       // the part that is drawn
    std::vector<uint16_t> under;                              // that part, before
};
static std::vector<HudDraw> g_hudDraws;
static size_t g_hudDrawCount = 0;                             // the vectors are kept for the next frame
static bool g_hudWatching = false;

static bool OpenHud(const char* path)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb")) return false;
    uint32_t head[4];
    std::vector<HudEntry> found;
    bool ok = fread(head, 4, 4, f) == 4 && head[0] == kHudMagic && head[1] == 1 && head[2] && head[2] <= 8192 && head[3] == kHudScale;
    if (ok) {
        found.resize(head[2]);
        ok = fread(found.data(), sizeof(HudEntry), found.size(), f) == found.size() && !fseek(f, 0, SEEK_END);
        const long size = ok ? ftell(f) : 0;
        for (const HudEntry& e : found)
            ok &= e.w && e.h && e.w <= 1024 && e.h <= 1024 && e.own + (uint64_t)e.w * e.h * 4 <= (uint64_t)size &&
                  e.at + (uint64_t)e.w * e.h * 4 * kHudScale * kHudScale <= (uint64_t)size;
    }
    if (!ok) { fclose(f); return false; }
    g_hudFile = f;
    g_hud = std::move(found);
    g_hudPictures.assign(g_hud.size(), {});
    return true;
}

static bool ReadHud(uint32_t at, std::vector<uint32_t>& out)
{
    return !fseek(g_hudFile, (long)at, SEEK_SET) && fread(out.data(), 4, out.size(), g_hudFile) == out.size();
}

// Each pixel is the average of the area that it covers
static void ShrinkHud(const std::vector<uint32_t>& src, int w, int h, HudPicture& to)
{
    to.pixels.assign((size_t)to.w * to.h, 0);
    const float sx = (float)w / to.w, sy = (float)h / to.h;
    for (int y = 0; y < to.h; y++) {
        const float top = y * sy, bottom = (std::min)(top + sy, (float)h);
        for (int x = 0; x < to.w; x++) {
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
            for (int i = 0; i < 4; i++) to.pixels[(size_t)y * to.w + x] |= (uint32_t)(sum[i] / area + 0.5f) << 8 * i;
        }
    }
}

static const HudPicture* HudPictureAt(int entry, int w, int h)
{
    auto& sizes = g_hudPictures[entry];
    auto found = sizes.find({ w, h });
    if (found != sizes.end()) return found->second.pixels.empty() ? nullptr : &found->second;
    if (sizes.size() > 16) sizes.clear();
    HudPicture& made = sizes[{ w, h }];
    made.w = w; made.h = h;
    const HudEntry& e = g_hud[entry];
    std::vector<uint32_t> large((size_t)e.w * e.h * kHudScale * kHudScale);
    if (!ReadHud(e.at, large)) return nullptr;
    ShrinkHud(large, (int)(e.w * kHudScale), (int)(e.h * kHudScale), made);
    return &made;
}

typedef void* (__fastcall* PFN_RowPainter)(void* picture, void* edx, uint32_t mode, uint32_t, uint32_t, uint32_t);
typedef void (__cdecl* PFN_PaintRow)(void* picture, int row, uint16_t* dst, int count, int x, const void* colours, void*);
typedef const void* (__fastcall* PFN_PictureColours)(uintptr_t colours, void* edx, uint32_t brightness);
typedef void (__fastcall* PFN_FillColours)(uintptr_t converter, void* edx, uint32_t brightness, uint32_t, void* table, uint32_t source, uint32_t count);

// The table of a brightness, filled again when the converter to the screen's format has changed
static const void* HudColours(uintptr_t colours, uint32_t brightness)
{
    if (addr::PictureColours) return ((PFN_PictureColours)addr::PictureColours)(colours, nullptr, brightness);
    const uint32_t count = At<uint32_t>(colours, 0);
    uint16_t* table = At<uint16_t*>(colours, 0xC) + (size_t)count * brightness;
    const uintptr_t converter = At<uintptr_t>(colours, 0x14);
    if (converter) {
        uint32_t& filledFor = At<uint32_t*>(colours, 0x10)[brightness];
        if (filledFor != At<uint32_t>(converter, 4)) {
            ((PFN_FillColours)addr::FillColours)(converter, nullptr, brightness, At<uint32_t>(colours, 4), table, At<uint32_t>(colours, 8), count);
            filledFor = At<uint32_t>(converter, 4);
        }
    }
    return table;
}

static uint16_t HudOver(uint16_t tile, uint8_t kind, uint16_t under) { return kind == HudHalf ? (uint16_t)(tile + ((under & 0xF7DE) >> 1)) : tile; }
static int RedOf(uint32_t c) { return c >> 11; }
static int GreenOf(uint32_t c) { return c >> 5 & 63; }
static int BlueOf(uint32_t c) { return c & 31; }

// The game's picture drawn alone, by the game: over black and over white, to know which pixels are its own
static bool HudDrawAlone(uintptr_t picture, int w, int h, uint32_t brightness, uintptr_t colours, std::vector<uint16_t>& tile, std::vector<uint8_t>& kind)
{
    void* paint = (*(PFN_RowPainter**)picture)[addr::PB_Painter]((void*)picture, nullptr, 1, 0, 0, 0);
    if (!paint) return false;
    const uintptr_t from = colours ? colours : At<uintptr_t>(picture, 0x18);
    const void* lut = from ? HudColours(from, brightness) : nullptr;
    tile.assign((size_t)w * h, 0);
    kind.assign(tile.size(), HudClear);
    std::vector<uint16_t> white(w);
    for (int y = 0; y < h; y++) {
        uint16_t* row = &tile[(size_t)y * w];
        std::fill(white.begin(), white.end(), (uint16_t)0xFFFF);
        ((PFN_PaintRow)paint)((void*)picture, y, row, w, 0, lut, nullptr);
        ((PFN_PaintRow)paint)((void*)picture, y, white.data(), w, 0, lut, nullptr);
        for (int x = 0; x < w; x++) kind[(size_t)y * w + x] = row[x] == white[x] ? HudSolid : row[x] || white[x] != 0xFFFF ? HudHalf : HudClear;
    }
    return true;
}

// The picture of the file with these pixels, however bright the game shows it. -1 if none.
static int FindHud(uint32_t w, uint32_t h, int32_t x, int32_t y, const std::vector<uint16_t>& tile, const std::vector<uint8_t>& kind, int gain[3])
{
    int best = -1;
    double bestError = 3.0, nearest = 1e9;                    // mean of a channel, in levels of 0..255 with the noise of 565
    size_t nearestOther = 0;
    std::vector<uint32_t> own((size_t)w * h);
    for (size_t i = 0; i < g_hud.size(); i++) {
        const HudEntry& e = g_hud[i];
        if (e.w != w || e.h != h || e.x != x || e.y != y || !ReadHud(e.own, own)) continue;
        const uint8_t compared = std::count(kind.begin(), kind.end(), HudSolid) ? HudSolid : HudHalf;
        const int full = compared == HudHalf ? 510 : 255;     // half pixels were drawn over black
        double sumOwn[3] = {}, sumTile[3] = {};
        size_t count = 0, other = 0;
        for (size_t p = 0; p < own.size(); p++) {
            other += kind[p] != (own[p] >> 24 == 255 ? HudSolid : own[p] >> 24 ? HudHalf : HudClear);
            if (kind[p] != compared) continue;
            const int t[3] = { RedOf(tile[p]) * full / 31, GreenOf(tile[p]) * full / 63, BlueOf(tile[p]) * full / 31 };
            for (int c = 0; c < 3; c++) { sumOwn[c] += own[p] >> (16 - 8 * c) & 255; sumTile[c] += t[c]; }
            count++;
        }
        if (other * 50 > own.size() || !count) { nearestOther = (std::max)(nearestOther, own.size() - other); continue; }
        double k[3], error = 0;
        // half a step was lost on average in 565
        for (int c = 0; c < 3; c++) k[c] = sumOwn[c] < count ? 1 : (std::min)(2.0, sumTile[c] / (std::max)(1.0, sumOwn[c]));
        for (int c = 0; c < 3; c++) if (k[c] > 0.8 && k[c] < 1.05) k[c] = 1;
        for (size_t p = 0; p < own.size(); p++) {
            if (kind[p] != compared) continue;
            const int t[3] = { RedOf(tile[p]) * full / 31, GreenOf(tile[p]) * full / 63, BlueOf(tile[p]) * full / 31 };
            for (int c = 0; c < 3; c++) error += (std::max)(0.0, fabs((std::min)(255.0, (own[p] >> (16 - 8 * c) & 255) * k[c]) - t[c]) - 5);
        }
        error /= 3.0 * count;
        nearest = (std::min)(nearest, error);
        if (error < bestError) {
            bestError = error;
            best = (int)i;
            for (int c = 0; c < 3; c++) gain[c] = (int)(k[c] * 256 + 0.5);
        }
    }
    if (best < 0 && g_cfg.debug) Log("hud: no match, nearest error %.1f, same outline %u of %u\n", nearest, (unsigned)nearestOther, (unsigned)own.size());
    return best;
}

static const HudSeen* SeeHud(uintptr_t picture, uint32_t brightness, uintptr_t colours)
{
    const uintptr_t mission = *(uintptr_t*)addr::G_Mision;
    if (mission != g_hudSeenMission && !g_hudDrawCount) { g_hudSeen.clear(); g_hudSeenMission = mission; }
    uint32_t head[9];
    memcpy(head, (const void*)picture, sizeof(head));
    const uint32_t w = head[1], h = head[2];
    if (!w || !h || w > 1024 || h > 1024) return nullptr;
    auto& all = g_hudSeen[picture];
    for (auto& s : all)
        if (s->brightness == brightness && s->colours == colours && !memcmp(s->head, head, sizeof(head))) return s->entry < 0 ? nullptr : s.get();
    if (all.size() >= 64) return nullptr;                     // a colour that keeps changing: leave it to the game
    std::unique_ptr<HudSeen> seen(new HudSeen{});
    memcpy(seen->head, head, sizeof(head));
    seen->brightness = brightness;
    seen->colours = colours;
    seen->entry = -1;
    const bool any = std::any_of(g_hud.begin(), g_hud.end(), [&](const HudEntry& e) { return e.w == w && e.h == h && e.x == (int)head[4] && e.y == (int)head[5]; });
    if (any && HudDrawAlone(picture, (int)w, (int)h, brightness, colours, seen->tile, seen->kind))
        seen->entry = FindHud(w, h, (int)head[4], (int)head[5], seen->tile, seen->kind, seen->gain);
    if (g_cfg.debug) Log("hud picture %08X %ux%u at %d,%d brightness %u colours %08X: %d gain %d %d %d\n", (unsigned)picture, w, h, (int)head[4], (int)head[5],
        brightness, (unsigned)colours, seen->entry, seen->gain[0], seen->gain[1], seen->gain[2]);
    all.push_back(std::move(seen));
    return all.back()->entry < 0 ? nullptr : all.back().get();
}

// Before the game draws a picture of the interface
static void HudNote(const int32_t* canvas, int x, int y, uintptr_t picture, uint32_t brightness, uintptr_t colours)
{
    const uintptr_t surf = (uintptr_t)canvas[0];              // then the part of it to draw on: x, y, width, height
    const uint8_t* base = surf ? At<const uint8_t*>(surf, 4) : nullptr;
    if (!base) return;
    const int pitch = At<int>(surf, 8);
    const HudSeen* seen = SeeHud(picture, brightness, colours);
    if (!seen || g_hudDrawCount >= 512) return;
    if (g_hudDrawCount == g_hudDraws.size()) g_hudDraws.emplace_back();
    HudDraw& d = g_hudDraws[g_hudDrawCount];
    const HudEntry& e = g_hud[seen->entry];
    d.seen = seen;
    d.x = canvas[1] + x - e.x; d.y = canvas[2] + y - e.y;
    d.x0 = (std::max)((std::max)(0, canvas[1]), d.x); d.y0 = (std::max)((std::max)(0, canvas[2]), d.y);
    d.x1 = (std::min)((std::min)(At<int>(surf, 0x10), canvas[1] + canvas[3]), d.x + (int)e.w);
    d.y1 = (std::min)((std::min)(At<int>(surf, 0x14), canvas[2] + canvas[4]), d.y + (int)e.h);
    if (d.x0 >= d.x1 || d.y0 >= d.y1) return;
    const int w = d.x1 - d.x0;
    d.under.resize((size_t)w * (d.y1 - d.y0));
    for (int v = d.y0; v < d.y1; v++) memcpy(&d.under[(size_t)(v - d.y0) * w], base + (size_t)v * pitch + d.x0 * 2, (size_t)w * 2);
    g_hudDrawCount++;
}
typedef void(__fastcall* PFN_PictureBlit)(void* target, void* edx, int x, int y, uintptr_t picture, uint32_t brightness, uintptr_t colours,
    uint32_t mode, uint32_t, void* mask, uint32_t shift, float maskScale);
static PFN_PictureBlit Game_PictureBlit = nullptr;

static void __fastcall Hook_PictureBlit(void* target, void* edx, int x, int y, uintptr_t picture, uint32_t brightness, uintptr_t colours,
    uint32_t mode, uint32_t a7, void* mask, uint32_t shift, float maskScale)
{
    if (g_hudWatching && target && picture && mode == 1 && !mask) HudNote((const int32_t*)target, x, y, picture, brightness, colours);
    Game_PictureBlit(target, edx, x, y, picture, brightness, colours, mode, a7, mask, shift, maskScale);
}

static void HudWatch(uintptr_t surf) { g_hudDrawCount = 0; g_hudWatching = !g_hud.empty(); HudWatchText(surf); }
static void HudWatchEnd() { g_hudWatching = false; HudWatchTextEnd(); }

// The HD pictures of one enlarged area. HudTake takes the game's own out of the area's layer (what was
// below them is left), and HudPaint draws the HD ones after that layer has been enlarged.
struct HudLayer {
    std::vector<uint8_t> covered;                             // the game drew something else here afterwards
    std::vector<size_t> draws;
};
static HudLayer HudTake(int ax, int ay, int aw, int ah, std::vector<uint16_t>& layer, std::vector<uint8_t>& mask, const uint16_t* world, int worldStride)
{
    HudLayer out;
    for (size_t i = 0; i < g_hudDrawCount; i++) {
        const HudDraw& d = g_hudDraws[i];
        if (d.x0 < ax + aw && d.x1 > ax && d.y0 < ay + ah && d.y1 > ay) out.draws.push_back(i);
    }
    if (out.draws.empty()) return out;
    static std::vector<uint16_t> shown, below;
    static std::vector<uint8_t> owned;
    shown.assign(layer.size(), 0); below.assign(layer.size(), 0); owned.assign(layer.size(), 0);
    for (size_t i : out.draws) {
        const HudDraw& d = g_hudDraws[i];
        const int w = (int)g_hud[d.seen->entry].w, uw = d.x1 - d.x0;
        for (int y = (std::max)(d.y0, ay); y < (std::min)(d.y1, ay + ah); y++)
            for (int x = (std::max)(d.x0, ax); x < (std::min)(d.x1, ax + aw); x++) {
                const size_t from = (size_t)(y - d.y) * w + (x - d.x), at = (size_t)(y - ay) * aw + (x - ax);
                if (!d.seen->kind[from]) continue;
                const uint16_t under = d.under[(size_t)(y - d.y0) * uw + (x - d.x0)];
                if (!owned[at] || under != shown[at]) below[at] = under;   // else still what was below the other HD one
                owned[at] = 1;
                shown[at] = HudOver(d.seen->tile[from], d.seen->kind[from], under);
            }
    }
    out.covered.assign(layer.size(), 0);
    for (size_t at = 0; at < layer.size(); at++) {
        if (!owned[at]) continue;
        if (layer[at] != shown[at]) { out.covered[at] = 1; mask[at] = 1; continue; }
        layer[at] = below[at];
        mask[at] = below[at] != world[at / aw * worldStride + at % aw];
    }
    return out;
}

static void HudPaint(const HudLayer& hud, uint8_t* base, int pitch, int W, int H, int ax, int ay, int aw, int ah, int dx, int dy, float s)
{
    for (size_t i : hud.draws) {
        const HudDraw& d = g_hudDraws[i];
        const HudEntry& e = g_hud[d.seen->entry];
        // both borders are rounded, so that pictures side by side still touch
        const int left = dx + (int)floorf((d.x - ax) * s + 0.5f), top = dy + (int)floorf((d.y - ay) * s + 0.5f);
        const int right = dx + (int)floorf((d.x + (int)e.w - ax) * s + 0.5f), bottom = dy + (int)floorf((d.y + (int)e.h - ay) * s + 0.5f);
        const HudPicture* p = HudPictureAt(d.seen->entry, right - left, bottom - top);
        if (!p) continue;
        const int cx0 = dx + (int)floorf(((std::max)(d.x0, ax) - ax) * s + 0.5f), cx1 = dx + (int)floorf(((std::min)(d.x1, ax + aw) - ax) * s + 0.5f);
        const int cy0 = dy + (int)floorf(((std::max)(d.y0, ay) - ay) * s + 0.5f), cy1 = dy + (int)floorf(((std::min)(d.y1, ay + ah) - ay) * s + 0.5f);
        const int* gain = d.seen->gain;
        const bool plain = gain[0] == 256 && gain[1] == 256 && gain[2] == 256;
        for (int y = (std::max)(cy0, 0); y < (std::min)(cy1, H); y++) {
            uint16_t* out = (uint16_t*)(base + (size_t)y * pitch);
            const uint32_t* src = &p->pixels[(size_t)(y - top) * p->w];
            const int v = (std::min)(ah - 1, (int)((y - dy + 0.5f) / s));
            const uint8_t* covered = &hud.covered[(size_t)v * aw];
            for (int x = (std::max)(cx0, 0); x < (std::min)(cx1, W); x++) {
                const uint32_t own = src[x - left], behind = 255 - (own >> 24);
                if (behind == 255 || covered[(std::min)(aw - 1, (int)((x - dx + 0.5f) / s))]) continue;
                uint32_t r = own >> 16 & 255, g = own >> 8 & 255, b = own & 255;
                if (!plain) { r = r * gain[0] >> 8; g = g * gain[1] >> 8; b = b * gain[2] >> 8; }
                if (behind) {
                    const uint32_t c = out[x];
                    r += ((c >> 8 & 0xF8 | c >> 13) * behind + 127) / 255;
                    g += ((c >> 3 & 0xFC | c >> 9 & 3) * behind + 127) / 255;
                    b += ((c << 3 & 0xF8 | c >> 2 & 7) * behind + 127) / 255;
                }
                out[x] = (uint16_t)((std::min)(r, 255u) >> 3 << 11 | (std::min)(g, 255u) >> 2 << 5 | (std::min)(b, 255u) >> 3);
            }
        }
    }
    HudPaintText(base, pitch, W, H, ax, ay, aw, ah, dx, dy, s);
}

// The start of the blitter is moved to a stub, so that every call goes through the hook
static void PatchHud()
{
    char path[MAX_PATH];
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\hud.bin", g_modDir) < 0 || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
    static const uint8_t start[] = { 0x83, 0xEC, 0x30, 0x8B, 0x44, 0x24, 0x34 };   // sub esp, 0x30; mov eax, [esp+0x34]
    bool ok = !memcmp((const void*)addr::PictureBlit, start, sizeof(start)) && OpenHud(path);
    uint8_t* stub = ok ? (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE) : nullptr;
    if (stub) {
        memcpy(stub, start, sizeof(start));
        stub[sizeof(start)] = 0xE9;
        *(int32_t*)(stub + sizeof(start) + 1) = (int32_t)(addr::PictureBlit + sizeof(start) - ((uintptr_t)stub + sizeof(start) + 5));
        Game_PictureBlit = (PFN_PictureBlit)stub;
        ok = PatchJmp(addr::PictureBlit, start, sizeof(start), (void*)&Hook_PictureBlit);
    }
    if (!stub || !ok) g_hud.clear();
    Log("HD interface: %s\n", g_hud.empty() ? "invalid" : "found");
    if (!g_hud.empty()) PatchHudText();
}
