// The yellow ring under the mouse at the resolution of the screen, part of ddraw_proxy.cpp
//
// The game draws it as an object of the map: a picture of 38x38 enlarged with the zoom. Here it is
// worked out for each pixel of the screen instead. The game's own blitter still does the clipping
// and the position: it is given a picture whose rows are painted here.
#pragma once

namespace addr {
    static uintptr_t VT_VisualSprite = 0xAFCEFC;    // CVisualGraficoSprite; its entry 15 draws it
    static uintptr_t VisualSpriteDraw = 0x800f90;
    static uintptr_t RingBlit = 0x7d4280;
    constexpr int RG_Of = 0x30;                     // of what the animation tick gets: the ring
    constexpr int RG_Visual = 4, RG_Frame = 0x58, RG_Ticks = 0x5c;   // 15 frames of 2 ticks each
    constexpr int RG_Rect = 0x44;                   // of the visual, per angle: x, y, w, h in the map's pixels
}

constexpr int kRingSide = 38, kRingFine = 16;       // size of the picture; positions told apart in each pixel of it
constexpr float kRingX = 18.6f, kRingY = 18.9f, kRingRx = 15.7f, kRingRy = 10.4f, kRingHalf = 0.55f;
constexpr float kArrowOut = 1.15f, kArrowTip = 0.76f, kArrowHalf = 0.17f;   // radius of the ring = 1
constexpr float kShadowX = -0.3f, kShadowY = 1.0f, kShadow = 0.8f;

struct RingEdge { float x, y, c; };                 // distance to a side, in pixels of the map: x*X + y*Y + c
struct RingShape { RingEdge arrow[4][3]; float arrowX[4], arrowY[4], zoom; };

// turn: quarters of a turn, one for the whole animation
static RingShape MakeRing(float turn, float zoom)
{
    RingShape s;
    s.zoom = zoom;
    for (int i = 0; i < 4; i++) {
        // the arrows are upright at frame 7 of 15
        const float a = (turn - 7 / 15.0f + i) * 1.5707963f, c = cosf(a), n = sinf(a);
        const float side = kArrowHalf / (kArrowOut - kArrowTip);
        const float edges[3][3] = { { -c, -n, kArrowOut }, { side * c - n, side * n + c, -side * kArrowTip }, { side * c + n, side * n - c, -side * kArrowTip } };
        for (int k = 0; k < 3; k++) {
            const float x = edges[k][0] / kRingRx, y = edges[k][1] / kRingRy, unit = 1 / sqrtf(x * x + y * y);
            s.arrow[i][k] = { x * unit, y * unit, edges[k][2] * unit };
        }
        s.arrowX[i] = c * kRingRx * 0.95f; s.arrowY[i] = n * kRingRy * 0.95f;
    }
    return s;
}

struct RingCover { float line, arrow, depth; };     // how much of the pixel each covers; how far inside the arrow

static RingCover RingAt(const RingShape& s, float x, float y)
{
    RingCover out = { 0, 0, 0 };
    const float qx = x / kRingRx, qy = y / kRingRy, r = sqrtf(qx * qx + qy * qy);
    if (r < 0.55f || r > 1.35f) return out;
    const float gx = qx / (r * kRingRx), gy = qy / (r * kRingRy);
    const float line = (std::max)(kRingHalf, 0.6f / s.zoom) - fabsf(r - 1) / sqrtf(gx * gx + gy * gy);
    out.line = (std::max)(0.0f, (std::min)(line * s.zoom + 0.5f, 1.0f));
    for (int i = 0; i < 4; i++) {
        if (fabsf(x - s.arrowX[i]) > 5 || fabsf(y - s.arrowY[i]) > 5) continue;
        float in = 1e9f;
        for (const RingEdge& e : s.arrow[i]) in = (std::min)(in, x * e.x + y * e.y + e.c);
        const float cover = (std::max)(0.0f, (std::min)(in * s.zoom + 0.5f, 1.0f));
        if (cover > out.arrow) { out.arrow = cover; out.depth = in; }
    }
    return out;
}

// Colour of a pixel over the one behind it. x, y from the centre of the ring, in pixels of the map.
static uint16_t RingPixel(const RingShape& s, float x, float y, uint16_t behind, float shown)
{
    const RingCover own = RingAt(s, x, y), dark = RingAt(s, x - kShadowX, y - kShadowY);
    const float shadow = (std::max)(dark.line, dark.arrow) * kShadow * shown;
    if (shadow <= 0 && own.line <= 0 && own.arrow <= 0) return behind;
    float c[3] = { (float)(behind >> 11) * (255 / 31.0f), (float)(behind >> 5 & 63) * (255 / 63.0f), (float)(behind & 31) * (255 / 31.0f) };
    const float light = 0.72f + 0.28f * fabsf(x) / kRingRx;    // the line is darker far and near, as in the original
    const float line[3] = { 222 * light, 166 * light, 4 * light };
    const float k = (std::max)(0.0f, (std::min)(own.depth / 0.7f, 1.0f));
    const float arrow[3] = { 214 + 34 * k, 158 + 70 * k, 8 * k };
    for (int i = 0; i < 3; i++) {
        c[i] *= 1 - shadow;
        c[i] += (line[i] - c[i]) * own.line * shown;
        c[i] += (arrow[i] - c[i]) * own.arrow * shown;
    }
    return (uint16_t)((int)(c[0] * (31 / 255.0f) + 0.5f) << 11 | (int)(c[1] * (63 / 255.0f) + 0.5f) << 5 | (int)(c[2] * (31 / 255.0f) + 0.5f));
}

// What stands in front of the ring (trees, walls) is a mask at the scale of the map: a byte for each
// pixel, 0 shown, 1 half, others hidden. The row is all hidden if the call does not return 0.
typedef int(__fastcall* PFN_RingMaskRow)(void* mask, void* edx, int y, int x, int w, uint8_t* out, int shift);
typedef int(__fastcall* PFN_RingMaskUsed)(void* mask, void* edx);

static struct {
    RingShape shape;
    void* mask;
    int rowsAt;                                     // first of the two rows read, or INT_MIN
    float rows[2][kRingSide + 3];                   // how much is shown, from column -1
} g_ring;
static uintptr_t g_ringVisual = 0;
static float g_ringTicks = 0;

static void ReadRingMask(int first)
{
    if (g_ring.rowsAt == first) return;
    g_ring.rowsAt = first;
    for (int i = 0; i < 2; i++) {
        uint8_t row[kRingSide + 16] = {};
        const bool hidden = (*(PFN_RingMaskRow**)g_ring.mask)[3](g_ring.mask, nullptr, first + i, -1, kRingSide + 3, row, 0) != 0;
        for (int x = 0; x < kRingSide + 3; x++) g_ring.rows[i][x] = hidden || row[x] > 1 ? 0.0f : row[x] ? 0.5f : 1.0f;
    }
}

// Like the game's row painters: u is 16.16 in pixels of the picture given to the blitter.
static void __cdecl PaintRingRow(void*, int row, uint16_t* dst, int count, uint32_t u, uint32_t step, void*, void*)
{
    const float y = (row + 0.5f) / kRingFine;
    const int maskY = (int)floorf(y - 0.5f);
    if (g_ring.mask) ReadRingMask(maskY);
    const float ky = y - 0.5f - maskY;
    for (int i = 0; i < count; i++, u += step) {
        const float x = u / (65536.0f * kRingFine);
        float shown = 1;
        if (g_ring.mask) {
            const float at = (std::max)(0.0f, (std::min)(x + 0.5f, kRingSide + 1.0f));
            const int c = (int)at;
            const float kx = at - c, *a = g_ring.rows[0] + c, *b = g_ring.rows[1] + c;
            shown = (a[0] * (1 - kx) + a[1] * kx) * (1 - ky) + (b[0] * (1 - kx) + b[1] * kx) * ky;
            if (shown <= 0) continue;
        }
        dst[i] = RingPixel(g_ring.shape, x - kRingX, y - kRingY, dst[i], shown);
    }
}

static void* __fastcall RingRowPainter(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t) { return (void*)&PaintRingRow; }

typedef uint32_t(__fastcall* PFN_VisualDraw)(void* visual, void* edx, uint32_t target, uint32_t view, uint32_t a3, uint32_t camera, void* mask);
typedef void(__fastcall* PFN_RingBlit)(uintptr_t target, void* edx, float x, float y, float zoom, const void* picture,
    uint32_t brightness, void* colours, uint32_t mode, uint32_t, void* mask, uint32_t shift, float maskScale);
static PFN_VisualDraw Game_RingDraw = nullptr;

static uint32_t __fastcall Hook_RingDraw(void* visual, void* edx, uint32_t target, uint32_t view, uint32_t a3, uint32_t camera, void* mask)
{
    const int* rect = (const int*)((uintptr_t)visual + addr::RG_Rect + view * 16);
    if (!g_active || (uintptr_t)visual != g_ringVisual || view >= 4 || rect[2] != kRingSide || rect[3] != kRingSide)
        return Game_RingDraw(visual, edx, target, view, a3, camera, mask);

    const float* at = (const float*)(uintptr_t)camera;   // corner of the screen in the map's pixels; zoom
    const float zoom = at[2];
    g_ring.shape = MakeRing((g_ringTicks + (g_interpolating ? g_alpha : 0)) / 30, zoom);
    g_ring.mask = mask && (*(PFN_RingMaskUsed**)mask)[5](mask, nullptr) & 0xFF ? mask : nullptr;
    g_ring.rowsAt = INT_MIN;
    static const uintptr_t vtable[] = { 0, 0, 0, 0, 0, (uintptr_t)&RingRowPainter };
    struct { const uintptr_t* vtable; uint32_t w, h, format; int x, y; uint32_t colours; } picture =
        { vtable, kRingSide * kRingFine, kRingSide * kRingFine, 0, 0, 0, 0 };
    ((PFN_RingBlit)addr::RingBlit)(target, nullptr, (rect[0] - at[0]) * zoom, (rect[1] - at[1]) * zoom, zoom / kRingFine,
        &picture, 0, nullptr, 1, 0, nullptr, 0, 1);
    return 0;
}

// Called at each tick of the animation, right before the map is drawn
static void NoteRing(void* self)
{
    const uintptr_t ring = At<uintptr_t>((uintptr_t)self, addr::RG_Of);
    g_ringVisual = ring ? At<uintptr_t>(ring, addr::RG_Visual) : 0;
    if (ring) g_ringTicks = (float)(At<int>(ring, addr::RG_Frame) * 2 + At<int>(ring, addr::RG_Ticks));
}

static void PatchRing()
{
    static const uint8_t blit[] = { 0x83, 0xEC, 0x44, 0x55, 0x8B, 0x6C, 0x24, 0x58 };
    static const uint8_t blitGog[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C, 0x53, 0x89 };
    const bool ok = *(uintptr_t*)(addr::VT_VisualSprite + 15 * 4) == addr::VisualSpriteDraw
        && !memcmp((void*)addr::RingBlit, g_gog ? blitGog : blit, sizeof(blit));
    if (ok) Game_RingDraw = (PFN_VisualDraw)PatchVtable(addr::VT_VisualSprite, 15, (void*)&Hook_RingDraw);
    Log("sharp ground ring: %s\n", ok ? "ok" : "unexpected bytes, not applied");
}
