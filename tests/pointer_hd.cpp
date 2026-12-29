// build.bat test
#include "../src/ddraw_proxy.cpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("pointer_hd: line %d: %s\n", __LINE__, #x); failures++; } } while (0)

int main()
{
    // two pictures of 4x2 pixels; the second is left to the game
    const char* path = "build\\pointer_test.bin";
    const uint32_t head[] = { kPointerMagic, 1, 2, 4 }, at = sizeof(head) + 2 * sizeof(PointerEntry);
    const PointerEntry entries[] = { { 4, 2, 2, -1, at }, { 4, 2, 0, 0, 0 } };
    std::vector<uint32_t> pixels(16 * 8, 0xFF204060);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) pixels[y * 16 + x] = 0;   // the left half is clear
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb")) return 1;
    fwrite(head, 1, sizeof(head), f); fwrite(entries, 1, sizeof(entries), f);
    fwrite(pixels.data(), 4, pixels.size() - 1, f);
    fclose(f);
    CHECK(!OpenPointers(path) && g_pointers.empty());                  // cut short
    if (fopen_s(&f, path, "ab")) return 1;
    fwrite(&pixels.back(), 4, 1, f);
    fclose(f);
    CHECK(OpenPointers(path) && g_pointers.size() == 2);

    PointerPicture* p = PointerAt(0, 1.5f);
    CHECK(p && p->w == 6 && p->h == 3 && p->x == 3 && p->y == -2 && p->pixels.size() == 18);
    CHECK(p == PointerAt(0, 1.5f));
    CHECK(p->pixels[0] == 0 && p->pixels[2] == 0 && p->pixels[3] == 0xFF204060 && p->pixels[17] == 0xFF204060);

    uint16_t row[6];
    std::fill(row, row + 6, (uint16_t)0x1234);
    PaintPointerRow(p, 1, row + 2, 4, 2, nullptr, nullptr);             // clipped at the left
    CHECK(row[1] == 0x1234 && row[2] == 0x1234 && row[3] == (0x20 >> 3 << 11 | 0x40 >> 2 << 5 | 0x60 >> 3));
    p->pixels[0] = 0x80800000;                                         // half red over white
    row[0] = 0xFFFF;
    PaintPointerRow(p, 0, row, 1, 0, nullptr, nullptr);
    CHECK(row[0] >> 11 == 31 && (row[0] >> 5 & 63) == 31 && (row[0] & 31) == 15);

    // the game's cursor gets the HD picture only while it is drawn, if it is the one of the file
    uint32_t own[10] = { 0, 4, 2, 2, 2, (uint32_t)-1 }, other[10] = { 0, 4, 2 }, window[4] = { 0, 1920, 1080 };
    uint32_t* all[] = { own, other };
    uint32_t gallery[12] = {}; gallery[1] = 2; gallery[8] = (uint32_t)(uintptr_t)all;
    std::vector<uint8_t> game(addr::JG_Pointers + 4);
    uint32_t* holder = gallery;
    *(uint32_t***)&game[addr::JG_Pointers] = &holder;
    uint8_t* gamePtr = game.data();
    addr::G_Juego = (uintptr_t)&gamePtr;
    uint32_t cursor[4] = { 0, (uint32_t)(uintptr_t)window, (uint32_t)(uintptr_t)own };
    g_cfg.uiScale = 0;
    uint32_t seen = 0;
    WithHdPointer(cursor, [&] { seen = ((PointerPicture*)(uintptr_t)cursor[2])->w; });
    CHECK(seen == 6 && cursor[2] == (uint32_t)(uintptr_t)own);
    g_active = false;                                                  // the patch turned off
    WithHdPointer(cursor, [&] { CHECK(cursor[2] == (uint32_t)(uintptr_t)own); });
    g_active = true;
    cursor[2] = (uint32_t)(uintptr_t)other;
    WithHdPointer(cursor, [&] { CHECK(cursor[2] == (uint32_t)(uintptr_t)other); });
    window[2] = 480;                                                   // the interface has its own size there
    cursor[2] = (uint32_t)(uintptr_t)own;
    WithHdPointer(cursor, [&] { CHECK(cursor[2] == (uint32_t)(uintptr_t)own); });

    fclose(g_pointerFile);
    remove(path);
    if (!failures) puts("pointer_hd: all checks passed");
    return failures;
}
