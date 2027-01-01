// build.bat test
#include "../src/ddraw_proxy.cpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("ring_hd: line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static int g_wall = 0;   // columns of the map hidden from the left
static int __fastcall MaskRow(void*, void*, int, int x, int w, uint8_t* out, int)
{
    for (int i = 0; i < w; i++) out[i] = x + i < g_wall ? 2 : 0;
    return 0;
}

// the ring as the blitter would paint it, over green
static std::vector<uint16_t> Paint(int zoom, float turn, bool masked)
{
    static const uintptr_t vtable[] = { 0, 0, 0, (uintptr_t)&MaskRow };
    static const uintptr_t* mask = vtable;
    const int side = kRingSide * zoom;
    std::vector<uint16_t> out(side * side, 0x07E0);
    g_ring.shape = MakeRing(turn, (float)zoom);
    g_ring.mask = masked ? &mask : nullptr;
    g_ring.rowsAt = INT_MIN;
    const uint32_t step = (uint32_t)(65536 * kRingFine / zoom);
    for (int y = 0; y < side; y++) PaintRingRow(nullptr, y * kRingFine / zoom, &out[y * side], side, step / 2, step, nullptr, nullptr);
    return out;
}

int main(int argc, char** argv)
{
    const int zoom = 4, side = kRingSide * zoom;
    auto ring = Paint(zoom, 0.2f, false);
    auto at = [&](const std::vector<uint16_t>& p, float x, float y) { return p[(int)((kRingY + y) * zoom) * side + (int)((kRingX + x) * zoom)]; };
    CHECK(at(ring, 0, 0) == 0x07E0 && ring[0] == 0x07E0);              // clear inside and outside

    auto upright = Paint(zoom, 7 / 15.0f, false);                       // an arrow at the top, pointing down
    CHECK((at(upright, 0, -kRingRy) >> 11) > 28);
    CHECK((at(upright, 2, -kRingRy * 1.08f) >> 11) > 24 && (at(upright, 2, -kRingRy * 0.85f) >> 11) < 8);
    CHECK((at(upright, kRingRx * 0.7071f, kRingRy * 0.7071f) >> 11) > 18);   // the line between two arrows

    CHECK(Paint(zoom, 0, false) == Paint(zoom, 1, false));              // the animation ends where it starts

    g_wall = 0;
    CHECK(Paint(zoom, 0.2f, true) == ring);
    g_wall = 19;
    auto half = Paint(zoom, 0.2f, true);
    CHECK(at(half, -kRingRx, 0) == 0x07E0 && at(half, kRingRx, 0) == at(ring, kRingRx, 0));

    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    for (int i = 0; i < 100; i++) Paint(zoom, i / 100.0f, true);
    QueryPerformanceCounter(&b);
    printf("ring_hd: %.3f ms at %dx\n", (b.QuadPart - a.QuadPart) * 10.0 / f.QuadPart, zoom);
    if (argc > 1) {                                                     // the 15 frames at 12x, to look at
        FILE* out = nullptr;
        if (fopen_s(&out, argv[1], "wb")) return 1;
        for (int i = 0; i < 15; i++) { auto p = Paint(12, i / 15.0f, false); fwrite(p.data(), 2, p.size(), out); }
        fclose(out);
    }
    if (!failures) puts("ring_hd: all checks passed");
    return failures;
}
