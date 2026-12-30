// HD letters for the texts of the interface, part of hud_hd.h
//
// Commandos2-ModernPatch\hd\text.bin (Modding Toolkit) has the letters of some fonts of the game,
// 6x larger, as coverage. While the interface is watched, the game does not paint those: where each
// letter goes is noted, and it is drawn after the HD pictures. Without the file nothing changes.
#pragma once

namespace addr {
    static uintptr_t VT_FontMono = 0xb1985c;                  // CFontMono
    static uintptr_t FontRow = 0x833780;                      // its entry 3: thiscall(char, row, dst, count, skip, colour, mode)
    constexpr int FM_Row = 3;
    constexpr int FM_Sizes = 0x1c, FM_Count = 0x24, FM_Codes = 0x28, FM_Pixels = 0x128, FM_Starts = 0x12c;
}

constexpr uint32_t kHudTextMagic = 0x54483243;                // "C2HT"
struct HudGlyph { uint32_t w, h, at; };                       // size in the game; its coverage in the file
struct HudFont { size_t first; uint32_t count, hash; };        // its glyphs; of the pixels of the game's
struct HudTextFile { uint32_t scale, margin; std::vector<HudFont> fonts; std::vector<HudGlyph> glyphs; std::vector<uint8_t> bytes; };
static HudTextFile g_hudFont;

struct HudText {
    int glyph, x, y;                                          // of the letter's corner on the canvas
    int x0, y0, x1, y1;                                       // the part of the letter that is drawn
    uint16_t colour;
    std::vector<uint16_t> under;
    std::vector<uint8_t> covered;                             // the game drew something else here afterwards
};
static std::vector<HudText> g_hudTexts;
static size_t g_hudTextCount = 0;
struct HudCanvas { uint8_t* base; int pitch, w, h; };
static HudCanvas g_hudCanvas = {};                            // while the interface is watched

static bool OpenHudText(const char* path)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb")) return false;
    uint32_t head[5];
    HudTextFile file;
    bool ok = fread(head, 4, 5, f) == 5 && head[0] == kHudTextMagic && head[1] == 1 && head[2] && head[2] <= 16 && head[3] && head[3] <= 16 && head[4] <= 8;
    size_t count = 0;
    for (uint32_t i = 0; ok && i < head[2]; i++) {
        uint32_t font[2];
        ok = fread(font, 4, 2, f) == 2 && font[0] && font[0] <= 256;
        if (ok) file.fonts.push_back({ count, font[0], font[1] });
        count += ok ? font[0] : 0;
    }
    file.glyphs.resize(count);
    ok = ok && fread(file.glyphs.data(), sizeof(HudGlyph), count, f) == count && !fseek(f, 0, SEEK_END);
    const long size = ok ? ftell(f) : 0;
    ok = ok && size <= 64 << 20 && !fseek(f, 0, SEEK_SET);
    if (ok) {
        file.scale = head[3]; file.margin = head[4];
        file.bytes.resize(size);
        ok = fread(file.bytes.data(), 1, size, f) == (size_t)size;
    }
    fclose(f);
    for (const HudGlyph& g : file.glyphs)
        ok = ok && g.w <= 64 && g.h <= 64 && g.at + (uint64_t)(g.w + 2 * head[4]) * (g.h + 2 * head[4]) * head[3] * head[3] <= (uint64_t)size;
    if (ok) g_hudFont = std::move(file);
    return ok;
}

// The font of the file that a font of the game is, or null
static const HudFont* FindHudFont(uintptr_t font)
{
    static std::map<std::pair<uintptr_t, uintptr_t>, const HudFont*> known;
    const uint8_t* pixels = At<const uint8_t*>(font, addr::FM_Pixels);
    const auto key = std::make_pair(font, (uintptr_t)pixels);
    const auto found = known.find(key);
    if (found != known.end()) return found->second;
    const int32_t* sizes = At<const int32_t*>(font, addr::FM_Sizes);
    const uint32_t* starts = At<const uint32_t*>(font, addr::FM_Starts);
    for (const HudFont& f : g_hudFont.fonts) {
        const HudGlyph* g = &g_hudFont.glyphs[f.first];
        bool same = pixels && sizes && starts && At<uint32_t>(font, addr::FM_Count) == f.count;
        for (size_t i = 0; same && i < f.count; i++) same = sizes[i * 4] == (int)g[i].w && sizes[i * 4 + 1] == (int)g[i].h;
        uint32_t hash = 2166136261u;
        for (size_t i = 0; same && i < f.count; i++)
            for (uint32_t p = 0; p < g[i].w * g[i].h; p++) hash = (hash ^ pixels[starts[i] + p]) * 16777619u;
        if (same && hash == f.hash) return known[key] = &f;
    }
    return known[key] = nullptr;
}

// A row of a letter that the game is about to paint. False: not noted, the game has to paint it
static bool HudNoteRow(int glyph, int row, const uint16_t* dst, int count, int skip, uint16_t colour)
{
    const HudGlyph& g = g_hudFont.glyphs[glyph];
    const HudCanvas& c = g_hudCanvas;
    const ptrdiff_t at = (const uint8_t*)dst - c.base;
    if (at < 0 || at >= (ptrdiff_t)c.pitch * c.h || row < 0 || row >= (int)g.h || skip < 0 || count <= 0 || skip + count > (int)g.w) return false;
    const int x = (int)(at % c.pitch / 2) - skip, y = (int)(at / c.pitch) - row;
    HudText* t = nullptr;
    for (size_t i = g_hudTextCount; i-- > 0 && i + 256 > g_hudTextCount && !t;) {
        HudText& o = g_hudTexts[i];
        if (o.glyph == glyph && o.x == x && o.y == y && o.colour == colour && o.y1 == row && o.x0 == skip && o.x1 == skip + count) t = &o;
    }
    if (!t) {
        if (g_hudTextCount >= 8192) return false;
        if (g_hudTextCount == g_hudTexts.size()) g_hudTexts.emplace_back();
        t = &g_hudTexts[g_hudTextCount++];
        t->glyph = glyph; t->x = x; t->y = y; t->colour = colour;
        t->x0 = skip; t->x1 = skip + count; t->y0 = row;
        t->under.assign((size_t)g.w * g.h, 0);
    }
    t->y1 = row + 1;
    memcpy(&t->under[(size_t)row * g.w + skip], dst, (size_t)count * 2);
    return true;
}

typedef void(__fastcall* PFN_FontRow)(uintptr_t font, void* edx, uint32_t code, int row, uint16_t* dst, int count, int skip, uint32_t colour, uint32_t mode);
static PFN_FontRow Game_FontRow = nullptr;
static void __fastcall Hook_FontRow(uintptr_t font, void* edx, uint32_t code, int row, uint16_t* dst, int count, int skip, uint32_t colour, uint32_t mode)
{
    const HudFont* f = g_hudCanvas.base && mode == 1 && (code & 0xFFFF) < 256 ? FindHudFont(font) : nullptr;
    if (f) {
        const uint8_t glyph = At<uint8_t>(font, addr::FM_Codes + (code & 0xFF));
        if (glyph < f->count && HudNoteRow((int)f->first + glyph, row, dst, count, skip, (uint16_t)colour)) return;
    }
    Game_FontRow(font, edx, code, row, dst, count, skip, colour, mode);
}

static void HudWatchText(uintptr_t surf)
{
    g_hudTextCount = 0;
    g_hudCanvas = {};
    if (!g_hudFont.glyphs.empty()) g_hudCanvas = { At<uint8_t*>(surf, 4), At<int>(surf, 8), At<int>(surf, 0x10), At<int>(surf, 0x14) };
}

static void HudWatchTextEnd()
{
    for (size_t i = 0; i < g_hudTextCount; i++) {
        HudText& t = g_hudTexts[i];
        const int w = (int)g_hudFont.glyphs[t.glyph].w;
        t.covered.assign(t.under.size(), 0);
        for (int v = t.y0; v < t.y1; v++) {
            const uint16_t* now = (const uint16_t*)(g_hudCanvas.base + (size_t)(t.y + v) * g_hudCanvas.pitch) + t.x;
            for (int u = t.x0; u < t.x1; u++) t.covered[(size_t)v * w + u] = now[u] != t.under[(size_t)v * w + u];
        }
    }
    g_hudCanvas = {};
}

// A letter reduced to the size on the screen, starting `phase` quarters of a pixel after a whole one
struct HudLetter { int w, h, margin; std::vector<uint8_t> cover; };
static const HudLetter& HudLetterAt(int glyph, int phase, float s)
{
    static std::map<std::pair<int, int>, HudLetter> made;
    static float madeFor = 0;
    if (madeFor != s) { made.clear(); madeFor = s; }
    HudLetter& l = made[{ glyph, phase }];
    if (!l.cover.empty()) return l;
    const HudGlyph& g = g_hudFont.glyphs[glyph];
    const int m = (int)g_hudFont.margin, k = (int)g_hudFont.scale, fw = ((int)g.w + 2 * m) * k, fh = ((int)g.h + 2 * m) * k;
    const uint8_t* from = &g_hudFont.bytes[g.at];
    l.margin = (int)ceilf(m * s);
    l.w = (int)ceilf(g.w * s) + 2 * l.margin + 1; l.h = (int)ceilf(g.h * s) + 2 * l.margin;
    l.cover.resize((size_t)l.w * l.h);
    const float step = k / s;
    for (int y = 0; y < l.h; y++) {
        const float v0 = (y - l.margin) * step + m * k, v1 = v0 + step;
        for (int x = 0; x < l.w; x++) {
            const float u0 = (x - l.margin - phase / 4.0f) * step + m * k, u1 = u0 + step;
            float sum = 0;
            for (int v = (std::max)(0, (int)floorf(v0)); v < (std::min)((float)fh, v1); v++)
                for (int u = (std::max)(0, (int)floorf(u0)); u < (std::min)((float)fw, u1); u++)
                    sum += from[(size_t)v * fw + u] * ((std::min)(v1, v + 1.0f) - (std::max)(v0, (float)v)) * ((std::min)(u1, u + 1.0f) - (std::max)(u0, (float)u));
            l.cover[(size_t)y * l.w + x] = (uint8_t)(std::min)(255.0f, sum / (step * step) + 0.5f);
        }
    }
    return l;
}

// The letters of an area that has been enlarged: x, y on the canvas is dx + (x - ax) * s on the screen
static void HudPaintText(uint8_t* base, int pitch, int W, int H, int ax, int ay, int aw, int ah, int dx, int dy, float s)
{
    for (size_t i = 0; i < g_hudTextCount; i++) {
        const HudText& t = g_hudTexts[i];
        if (t.x + t.x0 >= ax + aw || t.x + t.x1 <= ax || t.y + t.y0 >= ay + ah || t.y + t.y1 <= ay) continue;
        const int quarters = (int)floorf((dx + (t.x - ax) * s) * 4 + 0.5f), w = (int)g_hudFont.glyphs[t.glyph].w, h = (int)g_hudFont.glyphs[t.glyph].h;
        const HudLetter& l = HudLetterAt(t.glyph, quarters & 3, s);
        const int left = (quarters >> 2) - l.margin, top = dy + (int)floorf((t.y - ay) * s + 0.5f) - l.margin;
        for (int y = (std::max)(0, -top); y < l.h && top + y < H; y++) {
            const int v = (std::max)(0, (std::min)(h - 1, (int)floorf((y - l.margin + 0.5f) / s)));
            if (v < t.y0 || v >= t.y1 || t.y + v < ay || t.y + v >= ay + ah) continue;
            uint16_t* out = (uint16_t*)(base + (size_t)(top + y) * pitch);
            for (int x = (std::max)(0, -left); x < l.w && left + x < W; x++) {
                const int cover = l.cover[(size_t)y * l.w + x];
                if (!cover) continue;
                const int u = (std::max)(0, (std::min)(w - 1, (int)floorf((x - l.margin + 0.5f) / s)));
                if (u < t.x0 || u >= t.x1 || t.x + u < ax || t.x + u >= ax + aw || t.covered[(size_t)v * w + u]) continue;
                const int c = out[left + x], n = t.colour;
                const int r = ((c >> 11) * (255 - cover) + (n >> 11) * cover + 127) / 255;
                const int g = ((c >> 5 & 63) * (255 - cover) + (n >> 5 & 63) * cover + 127) / 255;
                const int b = ((c & 31) * (255 - cover) + (n & 31) * cover + 127) / 255;
                out[left + x] = (uint16_t)(r << 11 | g << 5 | b);
            }
        }
    }
}

static void PatchHudText()
{
    char path[MAX_PATH];
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\text.bin", g_modDir) < 0 || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
    const bool ok = ((uintptr_t*)addr::VT_FontMono)[addr::FM_Row] == addr::FontRow && OpenHudText(path);
    if (ok) Game_FontRow = (PFN_FontRow)PatchVtable(addr::VT_FontMono, addr::FM_Row, (void*)&Hook_FontRow);
    Log("HD texts: %s\n", ok ? "found" : "invalid");
}
