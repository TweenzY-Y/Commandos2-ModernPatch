// build.bat test
#include "../src/ddraw_proxy.cpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("hud_hd: line %d: %s\n", __LINE__, #x); failures++; } } while (0)

// A picture like the game's: 4x4 pixels, clear at the left column
constexpr int S = 4;
static uint16_t g_colour = 0;
static void __cdecl TestRow(void*, int, uint16_t* dst, int count, int x, const void*, void*) { for (int i = 0; i < count; i++) if (x + i > 0) dst[i] = g_colour; }
static void* __fastcall TestPainter(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t) { return (void*)&TestRow; }
static uint16_t To565(uint32_t c) { return (uint16_t)((c >> 19 & 31) << 11 | (c >> 10 & 63) << 5 | (c >> 3 & 31)); }

constexpr int W = 32, H = 32;
static uint16_t g_canvas[W * H];
static uint32_t g_surface[8] = { 0, (uint32_t)(uintptr_t)g_canvas, W * 2, 0, W, H };
// On the part of the surface that starts at 2, 1 and is cut at the right
static void Draw(uintptr_t picture, int x, int y, int right = W)
{
    const int32_t canvas[] = { (int32_t)(uintptr_t)g_surface, 2, 1, right - 2, H - 1 };
    HudNote(canvas, x - 2, y - 1, picture, 0, 0);
    for (int v = 0; v < S; v++) for (int u = 1; u < S; u++) if (x + u < right) g_canvas[(y + v) * W + x + u] = g_colour;
}

int main()
{
    const char* path = "build\\hud_test.bin";
    const uint32_t red = 0xFFC83200, blue = 0xFF1428B4, clear = 0;
    std::vector<uint32_t> body;
    const uint32_t head[] = { kHudMagic, 1, 2, kHudScale }, first = sizeof(head) + 2 * sizeof(HudEntry);
    std::vector<HudEntry> entries;
    for (uint32_t colour : { red, blue }) {
        HudEntry e = { S, S, 0, 0, first + (uint32_t)body.size() * 4, 0 };
        for (int i = 0; i < S * S; i++) body.push_back(i % S ? colour : clear);
        e.at = first + (uint32_t)body.size() * 4;
        for (int i = 0; i < S * S * 9; i++) body.push_back(i % (S * 3) >= 3 ? 0xFF00FF00 | (colour == red ? 0xFF : 0) : clear);
        entries.push_back(e);
    }
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb")) return 1;
    fwrite(head, 1, sizeof(head), f); fwrite(entries.data(), sizeof(HudEntry), 2, f); fwrite(body.data(), 4, body.size() - 1, f);
    fclose(f);
    CHECK(!OpenHud(path) && g_hud.empty());                            // cut short
    if (fopen_s(&f, path, "ab")) return 1;
    fwrite(&body.back(), 4, 1, f);
    fclose(f);
    CHECK(OpenHud(path) && g_hud.size() == 2);

    uintptr_t mission = 1;
    addr::G_Mision = (uintptr_t)&mission;
    const uintptr_t vtable[] = { 0, 0, 0, 0, 0, (uintptr_t)&TestPainter };
    uint32_t red1[10] = { (uint32_t)(uintptr_t)vtable, S, S }, blue1[10] = { (uint32_t)(uintptr_t)vtable, S, S }, other[10] = { (uint32_t)(uintptr_t)vtable, S, S }, dark[10] = { (uint32_t)(uintptr_t)vtable, S, S };
    g_colour = To565(red);
    const HudSeen* seen = SeeHud((uintptr_t)red1, 0, 0);
    CHECK(seen && seen->entry == 0 && seen->gain[0] == 256 && seen->kind[0] == HudClear && seen->kind[1] == HudSolid);
    g_colour = To565(blue);
    seen = SeeHud((uintptr_t)blue1, 0, 0);
    CHECK(seen && seen->entry == 1);
    CHECK(SeeHud((uintptr_t)blue1, 0, 0) == seen);
    g_colour = 0xFFFF;
    CHECK(!SeeHud((uintptr_t)other, 0, 0));                            // white is neither
    blue1[1] = 5;
    CHECK(!SeeHud((uintptr_t)blue1, 0, 0));                            // another picture in its place
    blue1[1] = S;

    CHECK(HudOver(0x7BEF, HudHalf, 0) == 0x7BEF && HudOver(0x7BEF, HudHalf, 0xFFFF) == 0xF7DE && HudOver(5, HudSolid, 0xFFFF) == 5);

    // the world, an HD picture, another one over part of it, and a text of the game over that
    const uint16_t world = 0x1234, text = 0xFFFF;
    std::fill(g_canvas, g_canvas + W * H, world);
    std::vector<uint16_t> under(g_canvas, g_canvas + W * H);
    g_hudDrawCount = 0;
    g_colour = To565(red); Draw((uintptr_t)red1, 8, 8);
    g_colour = To565(blue); Draw((uintptr_t)blue1, 10, 8, 13);         // clipped to two columns
    g_canvas[9 * W + 11] = text;
    CHECK(g_hudDrawCount == 2 && g_hudDraws[1].x1 == 13);
    const int ax = 8, ay = 8, aw = 8, ah = 4;
    std::vector<uint16_t> layer(aw * ah);
    std::vector<uint8_t> mask(aw * ah);
    for (int i = 0; i < aw * ah; i++) { layer[i] = g_canvas[(ay + i / aw) * W + ax + i % aw]; mask[i] = layer[i] != world; }
    HudLayer hud = HudTake(ax, ay, aw, ah, layer, mask, &under[ay * W + ax], W);
    CHECK(hud.draws.size() == 2);
    for (int i = 0; i < aw * ah; i++) CHECK(mask[i] == (i == aw + 3));   // only the text is left to the game
    CHECK(layer[aw + 3] == text && hud.covered[aw + 3]);

    std::vector<uint16_t> screen(64 * 64, world);
    HudPaint(hud, (uint8_t*)screen.data(), 128, 64, 64, ax, ay, aw, ah, 20, 20, 2);
    auto at = [&](int x, int y) { return screen[(20 + y) * 64 + 20 + x]; };
    CHECK(at(0, 0) == world && at(1, 0) == world);                     // clear in the picture
    CHECK(at(2, 0) == 0x07FF && at(5, 0) == 0x07FF);                   // the first
    CHECK(at(6, 0) == 0x07E0 && at(9, 7) == 0x07E0);                   // the second over it
    CHECK(at(10, 0) == world);                                         // clipped
    CHECK(at(6, 2) == world && at(7, 3) == world);                     // the text goes there

    // letters: a font of one letter, 2x2 pixels, drawn over the world and half covered afterwards
    const char* fontPath = "build\\hud_test_text.bin";
    const uint8_t own[] = { 2, 2, 2, 2 };
    uint32_t hash = 2166136261u;
    for (uint8_t p : own) hash = (hash ^ p) * 16777619u;
    const uint32_t fontHead[] = { kHudTextMagic, 1, 2, 6, 1, 1, hash + 1, 1, hash, 2, 2, 60, 2, 2, 60 };
    std::vector<uint8_t> cover(24 * 24);
    for (int i = 0; i < 24 * 24; i++) cover[i] = i % 24 >= 6 && i % 24 < 18 && i / 24 >= 6 && i / 24 < 18 ? 255 : 0;
    if (fopen_s(&f, fontPath, "wb")) return 1;
    fwrite(fontHead, 1, sizeof(fontHead), f); fwrite(cover.data(), 1, cover.size() - 1, f);
    fclose(f);
    CHECK(!OpenHudText(fontPath) && g_hudFont.glyphs.empty());         // cut short
    if (fopen_s(&f, fontPath, "ab")) return 1;
    fwrite(&cover.back(), 1, 1, f);
    fclose(f);
    CHECK(OpenHudText(fontPath));
    uint8_t font[0x130] = {}, wrong[] = { 2, 2, 2, 1 };
    const int32_t sizes[] = { 2, 2, 2, 1 };
    const uint32_t starts[] = { 0 };
    memset(font + addr::FM_Codes, 0xFF, 256);
    font[addr::FM_Codes + 'a'] = 0;
    *(uint32_t*)(font + addr::FM_Count) = 1;
    *(const void**)(font + addr::FM_Sizes) = sizes;
    *(const void**)(font + addr::FM_Starts) = starts;
    *(const void**)(font + addr::FM_Pixels) = wrong;
    CHECK(!FindHudFont((uintptr_t)font));
    *(const void**)(font + addr::FM_Pixels) = own;
    CHECK(FindHudFont((uintptr_t)font) == &g_hudFont.fonts[1]);
    std::fill(g_canvas, g_canvas + W * H, world);
    HudWatch((uintptr_t)g_surface);
    for (int row = 0; row < 2; row++) Hook_FontRow((uintptr_t)font, nullptr, 'a', row, &g_canvas[(9 + row) * W + 9], 2, 0, 0, 1);
    CHECK(g_hudTextCount == 1 && g_canvas[9 * W + 9] == world);        // noted, not painted
    g_canvas[10 * W + 10] = text;
    HudWatchEnd();
    std::fill(screen.begin(), screen.end(), world);
    HudPaint(HudLayer{}, (uint8_t*)screen.data(), 128, 64, 64, ax, ay, aw, ah, 20, 20, 2);
    CHECK(at(2, 2) == 0 && at(5, 3) == 0 && at(3, 5) == 0);
    CHECK(at(1, 2) == world && at(6, 2) == world && at(2, 1) == world && at(2, 6) == world);
    CHECK(at(4, 4) == world && at(5, 5) == world);                     // covered by the game
    DeleteFileA(fontPath);

    // the dragged item over black and over white, with a mark of the game that has no HD picture
    UiPatch dragged;
    dragged.x = 4; dragged.y = 4; dragged.w = dragged.h = 16;
    dragged.under.resize(16 * 16);
    g_colour = To565(red);
    for (uint16_t behind : { 0x0000, 0xFFFF }) {
        std::fill(g_canvas, g_canvas + W * H, behind);
        g_hudDrawCount = 0;
        Draw((uintptr_t)red1, 8, 8);
        g_canvas[5 * W + 6] = text;
        std::vector<uint16_t>& drawn = behind ? dragged.white : dragged.layer;
        UiPatchCopy(dragged, (const uint8_t*)g_canvas, W * 2, drawn);
        CHECK(drawn[4 * 16 + 5] == To565(red));
        hud = UiPatchTake(dragged, behind, drawn);
        CHECK(hud.draws.size() == 1);
        for (int i = 0; i < 16 * 16; i++) CHECK(drawn[i] == (i == 16 + 2 ? text : behind));
    }
    UiBounds bounds;
    CHECK(UiPatchDrawnBounds(dragged, bounds) && bounds.x0 == 2 && bounds.x1 == 3 && bounds.y0 == 1 && bounds.y1 == 2);

    // half as bright
    g_colour = To565(0xFF641900);
    seen = SeeHud((uintptr_t)dark, 1, 0);
    CHECK(seen && seen->entry == 0 && seen->gain[0] > 115 && seen->gain[0] < 140);

    fclose(g_hudFile);
    DeleteFileA(path);
    printf("hud_hd: %s\n", failures ? "FAILED" : "ok");
    return failures;
}
