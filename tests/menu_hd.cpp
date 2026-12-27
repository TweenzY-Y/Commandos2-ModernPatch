// x86 console test of the redesigned menu's layout, mouse mapping and pixel
// conversion. The game is not started; DllMain is never invoked.
#include "../src/ddraw_proxy.cpp"

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); g_failed++; } } while (0)

static bool LoadText(const char* text, HdMenuArt& art)
{
    char dir[MAX_PATH], path[MAX_PATH];
    GetTempPathA(MAX_PATH, dir);
    GetTempFileNameA(dir, "c2m", 0, path);
    FILE* f = nullptr;
    fopen_s(&f, path, "wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    bool ok = LoadMenuLayout(path, art);
    DeleteFileA(path);
    return ok;
}

int main(int argc, char** argv)
{
    const char* good = "[screen]\nsize=1920,1080\n[text]\nsize=27\nfont=Test Face\n[label]\nrect=760,380,1160,418\n"
                       "[control0]\nto=714,377,758,421\nfrom=202,138\n[control1]\nto=625,477,1295,527\nfrom=320,202\n";
    HdMenuArt art;
    CHECK(LoadText(good, art));
    CHECK(art.controls.size() == 2 && art.w == 1920 && art.h == 1080 && !strcmp(art.face, "Test Face"));

    // Every edge of a control maps to its original; one pixel outside does nothing.
    POINT p = HdToOriginal(art, 625, 477);
    CHECK(p.x == 320 && p.y == 202);
    p = HdToOriginal(art, 1294, 526);
    CHECK(p.x == 320 && p.y == 202);
    p = HdToOriginal(art, 1295, 526);
    CHECK(p.x == kNoControl.x && p.y == kNoControl.y);
    p = HdToOriginal(art, 736, 399);
    CHECK(p.x == 202 && p.y == 138);
    CHECK(HdControlAt(art, -1, -1) == -1);

    HdMenuArt bad;
    CHECK(!LoadText("", bad));
    CHECK(!LoadText("[screen]\nsize=1920,1080\n[text]\nsize=9\n", bad));                       // no controls
    CHECK(!LoadText("[screen]\nsize=1920,1080\n[text]\nsize=9\n"
                    "[control0]\nto=1900,0,1921,10\nfrom=1,1\n", bad));                                        // off screen
    CHECK(!LoadText("[screen]\nsize=1920,1080\n[text]\nsize=9\n"
                    "[control0]\nto=0,0,10,10\nfrom=640,1\n", bad));                                           // outside 640x480

    // Sliders: both ends and the pin's place agree in the two layouts.
    const char* sliders = "[screen]\nsize=1920,1080\n[text]\nsize=27\n[thumb]\nsize=64,76\ncenter=32,36\n"
                          "[slider0]\nto=1042,322,1554,382\nfrom=354,610,123\nfield=204\n";
    HdMenuArt sl;
    CHECK(LoadText(sliders, sl));
    CHECK(sl.sliders.size() == 1 && sl.controls.empty() && sl.sliders[0].value.right == 0);
    CHECK(HdSliderAt(sl, 1042, 322) == 0 && HdSliderAt(sl, 1553, 381) == 0 && HdSliderAt(sl, 1554, 381) == -1);
    p = SliderToOriginal(sl.sliders[0], 1042);
    CHECK(p.x == 354 && p.y == 123);
    p = SliderToOriginal(sl.sliders[0], 1553);
    CHECK(p.x == 609);
    p = SliderToOriginal(sl.sliders[0], -5000);
    CHECK(p.x == 0);
    p = SliderToOriginal(sl.sliders[0], 5000);
    CHECK(p.x == 639);
    // Dragging the pin to where a value is drawn gives that value back (the game's formula, 0x8859f1).
    for (int v = 0; v <= 100; v++) {
        double ox = 354 + 25 + 206.0 * v / 100;
        int back = SliderToOriginal(sl.sliders[0], SliderFromOriginal(sl.sliders[0], ox)).x;
        CHECK(abs((int)floor((back - 354 - 25) * 100 / 206.0 + 0.5) - v) <= 1);
    }
    // The mod's own On/Off slider: the pin goes to the side of the mouse.
    const char* own = "[screen]\nsize=1920,1080\n[text]\nsize=27\n[thumb]\nsize=64,76\ncenter=32,36\n"
                      "[control0]\nto=0,0,10,10\nfrom=1,1\n[enemyview]\nto=1028,882,1416,942\npins=1182,1262\n";
    HdMenuArt ev;
    CHECK(LoadText(own, ev) && ev.enemyViewPins[1] == 1262);
    g_cfg.enemyView = true;     // no change: nothing is written
    CHECK(EnemyViewSlider(ev, WM_LBUTTONDOWN, MAKELPARAM(1100, 900)) && g_cfg.enemyView && g_enemyViewDragged);
    CHECK(!EnemyViewSlider(ev, WM_MOUSEMOVE, MAKELPARAM(1200, 300)));
    CHECK(EnemyViewSlider(ev, WM_LBUTTONUP, MAKELPARAM(1200, 300)) && !g_enemyViewDragged);
    CHECK(!EnemyViewSlider(ev, WM_LBUTTONDOWN, MAKELPARAM(1100, 800)) && !EnemyViewSlider(ev, WM_LBUTTONUP, MAKELPARAM(1300, 900)) && g_cfg.enemyView);
    HdMenuArt bad2;
    CHECK(!LoadText("[screen]\nsize=1920,1080\n[text]\nsize=27\n[thumb]\nsize=64,76\ncenter=32,36\n"
                    "[slider0]\nto=1042,322,1554,382\nfrom=354,610,123\nfield=300\n", bad2));               // not a child window
    CHECK(!LoadText("[screen]\nsize=1920,1080\n[text]\nsize=27\n"
                    "[slider0]\nto=1042,322,1554,382\nfrom=354,610,123\nfield=204\n", bad2));               // no pin

    // The players' list and the confirmation box lead to the game's own rows and buttons.
    const char* players = "[screen]\nsize=1920,1080\n[text]\nsize=31\n[control0]\nto=0,0,10,10\nfrom=1,1\n"
                          "[thumb]\nsize=76,64\ncenter=36,31\n[scroll]\nrect=1232,249,1284,789\n"
                          "[list]\nrect=640,249,1284,789\nname=650\nrow=644,46\nnumber=%d\n";
    char text[400];
    HdMenuArt pl, bad3;
    sprintf_s(text, players, 1268);
    CHECK(LoadText(text, pl) && pl.list.right == 1284 && pl.listNumber == 1268 && pl.level == -1);
    sprintf_s(text, players, 1300);
    CHECK(!LoadText(text, bad3));
    std::vector<int> window(0x50);
    const uintptr_t w = (uintptr_t)window.data();
    At<int>(w, addr::W_Left) = 173; At<int>(w, addr::W_Top) = 106;
    At<int>(w, addr::LS_Rows) = 10; At<int>(w, addr::LS_RowHeight) = 22;
    for (int row = 0; row < 10; row++) for (int y : { 0, 53 }) {
        p = ListToOriginal(pl, w, 249 + row * 54 + y);
        CHECK(p.x > 173 && p.x < 465 && (p.y - 106) / 22 == row);
    }
    // Scrolling: nothing to do while everything fits; then the pin, the arrows and the wheel.
    At<int>(w, addr::LS_Count) = 10;
    CHECK(!ScrollUsable(pl, w));
    ListScrollMessage(pl, w, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
    CHECK(At<int>(w, addr::LS_First) == 0 && !ListScrollMessage(pl, w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(1258, 260)));
    At<int>(w, addr::LS_Count) = 34;
    CHECK(ScrollUsable(pl, w));
    for (int f = 0; f <= 24; f++) {
        ListScrollTo(w, f);
        CHECK(ScrollFirstAt(pl, w, ScrollPinY(pl, w)) == f && ScrollPartAt(pl, w, ScrollPinY(pl, w)) == 0);
    }
    ListScrollTo(w, 99);
    CHECK(At<int>(w, addr::LS_First) == 24);
    ListScrollMessage(pl, w, WM_MOUSEWHEEL, MAKEWPARAM(0, 120), 0);
    CHECK(At<int>(w, addr::LS_First) == 23);
    CHECK(ListScrollMessage(pl, w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(1258, 260)) && At<int>(w, addr::LS_First) == 22);
    CHECK(ListScrollMessage(pl, w, WM_LBUTTONUP, 0, MAKELPARAM(900, 400)));                 // not a click on a name
    CHECK(!ListScrollMessage(pl, w, WM_LBUTTONUP, 0, MAKELPARAM(900, 400)));
    CHECK(ListScrollMessage(pl, w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(1258, 310)) && At<int>(w, addr::LS_First) == 12);
    const int pin = ScrollPinY(pl, w);
    ListScrollMessage(pl, w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(1258, pin + 9));
    CHECK(g_scrollDragged && At<int>(w, addr::LS_First) == 12);
    ListScrollMessage(pl, w, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(300, pin + 9));
    CHECK(At<int>(w, addr::LS_First) == 12);
    ListScrollMessage(pl, w, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(300, 5000));
    CHECK(At<int>(w, addr::LS_First) == 24);
    ListScrollMessage(pl, w, WM_LBUTTONUP, 0, MAKELPARAM(300, 5000));
    CHECK(!g_scrollDragged && !g_scrollPressed);

    // Missions: which one the insignia opens the results of, and the layout.
    {
        std::vector<int> panelData(0x40), itemData(0x10);
        const uintptr_t panel = (uintptr_t)panelData.data(), item = (uintptr_t)itemData.data(), ring = w + addr::LS_Nodes;
        int first[3] = { (int)ring, 0, 0 }, second[3] = { (int)first, (int)ring, (int)item };
        first[1] = (int)second;
        At<uintptr_t>(ring, 4) = (uintptr_t)first;
        *(uintptr_t*)item = addr::VT_MissionItem;
        At<int>(w, addr::LS_Selected) = 1;
        At<int>(panel, addr::MS_Level) = 2;
        CHECK(!HasResults(panel, w));
        At<int>(item, addr::MI_Points + 8) = 40;
        for (int state : { 0, 1, 2 }) {
            At<int>(item, addr::MI_State + 8) = state;
            CHECK(HasResults(panel, w) == (state == 1));
        }
        At<int>(item, addr::MI_State + 8) = 1;
        At<int>(panel, addr::MS_Level) = 0;                 // other difficulty
        CHECK(!HasResults(panel, w));
        At<int>(panel, addr::MS_Level) = 2;
        for (int none : { -1, 0, 2 }) {
            At<int>(w, addr::LS_Selected) = none;
            CHECK(!HasResults(panel, w));
        }
        *(uintptr_t*)panel = addr::VT_MissionsPanel;
        *(uintptr_t*)w = addr::VT_List;
        At<uintptr_t>(panel, addr::MS_List) = w;
        CHECK(ListObject(panel) == w);

        std::string ini = "[screen]\nsize=1920,1080\n[text]\nsize=40\n[thumb]\nsize=76,64\ncenter=36,31\n[scroll]\nrect=1232,249,1284,789\n"
                          "[list]\nrect=640,249,1284,789\nname=650\nrow=592,46\nnumber=1284\n[missions]\nlevel=0\nplayer=690,850,1190,898\n"
                          "rankname=1236,850,1842,898\ninsignia=1342,904,1736,1014\nkey=1517,700,1710,752\nrank=";
        std::string controls;
        for (int i = 0; i < 4; i++) controls += "\n[control" + std::to_string(i) + "]\nto=0," + std::to_string(i * 10) + ",10," + std::to_string(i * 10 + 10) + "\nfrom=1,1";
        HdMenuArt ms, bad4, bad5;
        CHECK(LoadText((ini + "3" + controls).c_str(), ms) && ms.level == 0 && ms.rank == 3 && ms.key.left == 1517);
        CHECK(!LoadText((ini + "4" + controls).c_str(), bad4));
        ini.replace(ini.find("level=0"), 7, "level=2");
        CHECK(!LoadText((ini + "3" + controls).c_str(), bad5));
        CHECK(PlainText("\t666  Bonus \t9991") == "  BONUS 1" && PlainText("\t66") == "66" && PlainText(nullptr).empty());
        const std::string longName = "THE GREEN BERET OF SAINT NAZAIRE";
        const int size = FitText(ms, longName.c_str(), 500, 48);
        CHECK(FitText(ms, "SHORT", 500, 48) == 40 && size < 40 && TextEnd(ms, longName.c_str(), 540, 48, size) <= 500);

        // Saved games: no scroll bar nor pin, and the columns in order.
        *(uintptr_t*)panel = addr::VT_SavesPanel;
        At<uintptr_t>(panel, addr::LG_List) = w;
        At<uintptr_t>(panel, addr::PP_List) = 0;
        CHECK(ListObject(panel) == w);
        const std::string saves = "[screen]\nsize=1920,1080\n[text]\nsize=40\n[list]\nrect=76,232,1844,752\nname=110\nnumber=1814\nrow=1768,46\n"
                                  "[control0]\nto=754,975,1166,1080\nfrom=312,455\n";
        HdMenuArt lg, bad6, bad7;
        CHECK(LoadText((saves + "[saves]\ndate=1240\ntime=1480\n").c_str(), lg) && lg.saveTime == 1480 && !ScrollUsable(lg, w));
        CHECK(ListRow(lg, w, 0).right == 1814);
        CHECK(!LoadText((saves + "[saves]\ndate=1480\ntime=1240\n").c_str(), bad6));
        CHECK(!LoadText(saves.c_str(), bad7));                // a list without either
        *(uintptr_t*)panel = addr::VT_SaveGamePanel;
        CHECK(ListObject(panel) == w);

        // Medals: always the ten the game has.
        std::string medals = "[screen]\nsize=1920,1080\n[text]\nsize=34\n[medals]\ncount=10\n";
        HdMenuArt nine, ten;
        for (int i = 0; i < 9; i++) medals += "[control" + std::to_string(i) + "]\nto=0,0,10,10\nfrom=1,1\n";
        CHECK(!LoadText(medals.c_str(), nine));
        CHECK(LoadText((medals + "[control9]\nto=0,0,10,10\nfrom=1,1\n").c_str(), ten) && ten.medals && !lg.medals);
        *(uintptr_t*)w = 0;
    }

    // After a mission: no controls, and the results' second page is the medal.
    {
        const std::string still = "[screen]\nsize=1920,1080\n";
        const std::string rest = "[text]\nsize=36\n[results]\nrows=152,91\nmedals=940,84\nmedal=54,79\ntime=0,0,9,9\ndifficulty=0,0,9,9\nloaded=0,0,9,9\n";
        HdMenuArt none, half, whole;
        CHECK(!LoadText((still + rest + "key=0,0,9,9\npromotion=0,0,9,9\n").c_str(), none));
        CHECK(!LoadText((still + "anywhere=1\n" + rest).c_str(), half));
        CHECK(LoadText((still + "anywhere=1\n" + rest + "key=0,0,9,9\npromotion=0,0,9,9\n").c_str(), whole) && whole.anywhere && whole.medalH == 79);

        static uint8_t game[0x100], notices[0x40], score[0x120], done[0x100], photo[0x100];
        uintptr_t juego = (uintptr_t)game;
        const uintptr_t old = addr::G_Juego, n = (uintptr_t)notices;
        addr::G_Juego = (uintptr_t)&juego;
        *(uintptr_t*)notices = addr::VT_Notices;
        *(uintptr_t*)score = addr::VT_NoticeScore;
        *(uintptr_t*)done = addr::VT_NoticeDone;
        At<uintptr_t>(juego, addr::J_Notices) = n;
        At<uintptr_t>(n, addr::NT_Score) = (uintptr_t)score;
        HdMenuArt* art = nullptr;
        CHECK(IsNotices(n) && !IsNotices(0) && !CurrentNotice(n, &art) && !art);
        At<uintptr_t>(n, addr::NT_Current) = (uintptr_t)done;
        CHECK(CurrentNotice(n, &art) == (uintptr_t)done && art == &g_doneArt);
        At<uintptr_t>(n, addr::NT_Current) = (uintptr_t)score;
        At<int>((uintptr_t)score, addr::SC_Page) = 3;
        CHECK(CurrentNotice(n, &art) == (uintptr_t)score && art == &g_scoreArt);
        At<int>((uintptr_t)score, addr::SC_Page) = 2;
        CHECK(CurrentNotice(n, &art) && art == &g_awardArt);
        art = nullptr;
        At<uintptr_t>(n, addr::NT_Current) = (uintptr_t)photo;      // a screen not redesigned
        CHECK(!CurrentNotice(n, &art) && !art);
        addr::G_Juego = old;
    }

    // The same picture on a screen of another size: edges stay, flat areas keep their colour.
    {
        const uint16_t two[] = { 0xF800, 0x001F, 0xF800, 0x001F };
        std::vector<uint16_t> out(7 * 5, 0x1234);
        StretchPicture(two, 2, 2, out.data(), 7, 6, 5);
        CHECK(out[0] == 0xF800 && out[5] == 0x001F && out[4 * 7] == 0xF800 && out[6] == 0x1234);
        const std::vector<uint16_t> flat(16 * 9, 0xABCD);
        StretchPicture(flat.data(), 16, 9, out.data(), 7, 7, 5);
        CHECK(std::count(out.begin(), out.end(), 0xABCD) == 35);
        const uintptr_t mission[] = { addr::VT_MenuInGame }, main[] = { addr::VT_MainMenu };
        CHECK(IsMissionMenu((uintptr_t)mission) && !IsMissionMenu((uintptr_t)main) && !IsMissionMenu(0));
    }

    // A name takes letters while it fits; the first one replaces the old name, however long.
    std::vector<int> typing(0x10);
    const uintptr_t editor = (uintptr_t)typing.data();
    LimitName(pl, editor, "SHORT", 500, 54);
    CHECK(At<int>(editor, addr::ED_MaxWidth) > 245);
    LimitName(pl, editor, std::string(60, 'W'), 500, 54);
    CHECK(At<int>(editor, addr::ED_MaxWidth) == 0);
    At<uint8_t>(editor, addr::ED_Replacing) = 1;
    LimitName(pl, editor, std::string(60, 'W'), 500, 54);
    CHECK(At<int>(editor, addr::ED_MaxWidth) > 245);

    CHECK(LoadText("[screen]\nsize=840,364\n[text]\nsize=31\n[control0]\nto=111,212,361,304\nfrom=1,1\n"
                   "[control1]\nto=479,212,729,304\nfrom=1,1\n[message]\nrect=50,50,790,196\n", g_confirmArt));
    *(uintptr_t*)w = addr::VT_MsgBox;
    At<int>(w, addr::MB_Kind) = 1;
    const int ok[] = { 177, 244, 120, 48 }, cancel[] = { 341, 244, 120, 48 };
    memcpy(&At<int>(w, addr::MB_Ok), ok, sizeof(ok));
    memcpy(&At<int>(w, addr::MB_Cancel), cancel, sizeof(cancel));
    p = PopupToOriginal(pl, w, 540 + 111, 358 + 212);
    CHECK(p.x == 237 && p.y == 268);
    p = PopupToOriginal(pl, w, 540 + 728, 358 + 303);
    CHECK(p.x == 401 && p.y == 268);
    p = PopupToOriginal(pl, w, 1500, 336);       // over a button of the screen behind it
    CHECK(p.x == kNoControl.x && p.y == kNoControl.y);

    // Pressing and letting go outside the box is Cancel; not when either happens inside it.
    auto leads = [&](POINT down, POINT up) {
        PopupMouseButton(pl, w, WM_LBUTTONDOWN, MAKELPARAM(down.x, down.y));
        PopupMouseButton(pl, w, WM_LBUTTONUP, MAKELPARAM(up.x, up.y));
        return (int)PopupToOriginal(pl, w, up.x, up.y).x;
    };
    const POINT out = { 100, 100 }, plain = { 960, 400 }, okButton = { 776, 616 };
    CHECK(leads(out, out) == 401);
    CHECK(leads(plain, out) == kNoControl.x && leads(okButton, out) == kNoControl.x && leads(out, plain) == kNoControl.x);
    CHECK(PopupToOriginal(pl, w, out.x, out.y).x == kNoControl.x);       // just passing over
    PopupMouseButton(pl, w, WM_LBUTTONDOWN, MAKELPARAM(100, 100));
    PopupMouseButton(pl, 0, WM_MOUSEMOVE, MAKELPARAM(100, 100));         // answered: the next box starts afresh
    CHECK(!g_popupLeaving);

    // A notice only has OK, which is also what clicking outside does.
    CHECK(LoadText("[screen]\nsize=840,364\n[text]\nsize=34\n[control0]\nto=295,212,545,304\nfrom=1,1\n"
                   "[message]\nrect=50,50,790,196\n", g_noticeArt));
    const int noticeOk[] = { 260, 244, 120, 48 };
    memcpy(&At<int>(w, addr::MB_NoticeOk), noticeOk, sizeof(noticeOk));
    At<int>(w, addr::MB_Kind) = 2;
    p = PopupToOriginal(pl, w, 960, 616);
    CHECK(p.x == 320 && p.y == 268);
    CHECK(PopupToOriginal(pl, w, 776, 616).x == kNoControl.x);           // where the other box has its OK
    CHECK(leads(out, out) == 320 && leads(plain, out) == kNoControl.x);
    PopupMouseButton(pl, 0, WM_MOUSEMOVE, 0);
    At<int>(w, addr::MB_Kind) = 0;
    CHECK(!PopupArt(w));

    // The message box is found among the panel's children, but only while it is open.
    std::vector<int> panelData(0x40), menuData(0x40);
    const uintptr_t panel = (uintptr_t)panelData.data(), menu = (uintptr_t)menuData.data(), ring = panel + addr::W_Children;
    int node[3] = { (int)ring, (int)ring, (int)w };
    At<uintptr_t>(ring, 0) = At<uintptr_t>(ring, 4) = (uintptr_t)node;
    *(uintptr_t*)w = addr::VT_MsgBox;
    At<int>(w, addr::W_Right) = 0;
    CHECK(CurrentPopup(menu, panel) == 0);
    At<int>(w, addr::W_Right) = 640;
    CHECK(CurrentPopup(menu, panel) == w);

    // Animation: one 4x2 part at (1,1) of an 8x4 screen, two frames.
    HdMenuArt an;
    an.w = 8; an.h = 4;
    const uint16_t A2 = 'C' | '2' << 8, HA = 'H' | 'A' << 8;
    const std::vector<uint16_t> anim = { A2, HA, 8, 4, 1,   1, 1, 4, 2, 2,
                                         4, 0, 0, 0,                                  // nothing changes
                                         16, 0, 2, 1, 1, 7, 1, 1, 8,  0 };            // pixels 1 and 3 of the first row
    an.anim = anim;
    CHECK(ParseMenuAnim(an) && an.animParts.size() == 1 && an.animParts[0].frames.size() == 2);
    uint16_t canvas[4 * 10] = {};
    DrawAnimPart(an, an.animParts[0], 0, canvas, 10);
    for (uint16_t c : canvas) CHECK(c == 0);
    DrawAnimPart(an, an.animParts[0], 1, canvas, 10);
    for (int i = 0; i < 40; i++) CHECK(canvas[i] == (i == 12 ? 7 : i == 14 ? 8 : 0));
    // Damaged files are refused: every truncation, a run past the edge, another screen size.
    for (size_t n = 0; n < anim.size(); n++) {
        an.anim.assign(anim.begin(), anim.begin() + n);
        CHECK(!ParseMenuAnim(an));
    }
    an.anim = anim; an.anim[17] = 4;
    CHECK(!ParseMenuAnim(an));
    an.anim = anim; an.anim[2] = 9;
    CHECK(!ParseMenuAnim(an));
    // Back and forth, like the game.
    const int frames[] = { 0, 1, 2, 2, 1, 0, 0, 1 };
    for (int i = 0; i < 8; i++) CHECK(AnimFrame(i + 0.9f, 3) == frames[i]);
    CHECK(AnimFrame(-1, 3) == 0 && AnimFrame(NAN, 3) == 0);

    // The mouse keeps its place on the screen when the display mode changes.
    p = ScalePoint(POINT{ 1000, 586 }, 1920, 1080, 640, 480);
    CHECK(p.x == 333 && p.y == 260);
    p = ScalePoint(p, 640, 480, 1920, 1080);
    CHECK(abs(p.x - 1000) <= 3 && abs(p.y - 586) <= 3);
    p = ScalePoint(POINT{ 1919, 1079 }, 1920, 1080, 640, 480);
    CHECK(p.x == 639 && p.y == 479);

    // The inactive screen must leave the mouse alone.
    int x = 700, y = 500;
    CHECK(!MenuHdMapPoint(x, y) && x == 700 && y == 500);

    // Bottom-up BGR rows with padding; pure colours survive, mid grey keeps its level.
    const uint8_t two[16] = { 0, 0, 255, 0, 0, 255, 0, 0,   255, 255, 255, 0, 0, 0, 0, 0 };
    std::vector<uint16_t> px = DitherTo565(two, 8, 2, 2);
    CHECK(px[0] == 0xFFFF && px[1] == 0 && px[2] == 0xF800 && px[3] == 0xF800);
    std::vector<uint8_t> grey(64 * 64 * 3, 100);
    double sum = 0;
    for (uint16_t c : DitherTo565(grey.data(), 64 * 3, 64, 64)) sum += (c >> 11) * 8;
    CHECK(fabs(sum / (64 * 64) - 100) < 1.0);

    // Key mapping.
    const KeyMap def = ParseKeyMap(
        "[\r\n  .RANGOS_JOYSTICK ( 1 2 )\r\n  (\r\n    ( SCROLL_UP ( KEY_UP ) )\r\n    ( SCROLL_LEFT ( KEY_LEFT ) )\r\n"
        "    ( CAMARA_LEFT ( KEY_ALT KEY_LEFT ) )\r\n    ( CAMARA_UP ( KEY_ALT KEY_UP ) )\r\n"
        "    ( VEHICULO_LEFT ( KEY_LEFT ) )\r\n    ( BOTON_CUCHILLO ( KEY_A ) )\r\n    ( BOTON_RIFLE ( KEY_A ) )\r\n"
        "    ( BOTON_PISTOLA ( KEY_G ) )\r\n    ( BOTON_DETECTOR ( KEY_D ) )\r\n    ( BOTON_BOMBA ( KEY_Y ) )\r\n"
        "    ( BOTON_ESCALA ( KEY_E ) )\r\n    ( BOTON_MINA ( KEY_O ) )\r\n    ( OJO ( KEY_O ) )\r\n"
        "    ( BOTON_ROPA ( KEY_U ) )\r\n    ( BOTON_ROPA ( KEY_U ) )\r\n    ( PINTAR_SONIDOS ( KEY_ALT KEY_S ) )\r\n  )\r\n]\r\n");
    CHECK(def.bindings.size() == 16 && KeyMapPreset(def) == PresetClassic);
    CHECK(KeyMapText(ParseKeyMap(KeyMapText(def))) == KeyMapText(def));
    const KeyMap wasd = MakePreset(def, PresetWasd), esdf = MakePreset(def, PresetEsdf);
    CHECK(KeyMapPreset(wasd) == PresetWasd && KeyMapPreset(esdf) == PresetEsdf);
    CHECK(wasd.bindings.size() == 20);
    CHECK(ActionKey(wasd, "BOTON_CUCHILLO") == 'Q' && ActionKey(esdf, "BOTON_CUCHILLO") == 'A');
    CHECK(ActionKey(wasd, "BOTON_DETECTOR") == (KeyAlt | 'Y') && ActionKey(wasd, "BOTON_ESCALA") == (KeyAlt | 'E'));
    CHECK(KeyMapText(wasd).find("( VEHICULO_LEFT ( KEY_A ) )") != std::string::npos);
    CHECK(KeyMapText(wasd).find("( CAMARA_LEFT ( KEY_ALT KEY_A ) )") != std::string::npos && ActionKey(wasd, "PINTAR_SONIDOS") == (KeyAlt | 'S'));
    CHECK(KeyMapText(esdf).find("( CAMARA_LEFT ( KEY_ALT KEY_S ) )") != std::string::npos && ActionKey(esdf, "PINTAR_SONIDOS") == (KeyAlt | 'N'));
    CHECK(KeyMapText(wasd).find("( BOTON_DETECTOR ( KEY_ALT KEY_Y ) )") != std::string::npos);

    // Two commandos: the first has the knife and the mine, the second the rifle; the rest is common.
    const std::map<std::string, unsigned> owners = { { "BOTON_CUCHILLO", 1 }, { "BOTON_RIFLE", 2 }, { "BOTON_PISTOLA", 3 },
                                                     { "BOTON_ROPA", 3 }, { "BOTON_MINA", 1 } };
    KeyMap m = def;
    CHECK(ChangeKey(m, { "BOTON_CUCHILLO" }, 'K', owners, 3) == KeyChanged);         // free: only the knife moves
    CHECK(ActionKey(m, "BOTON_CUCHILLO") == 'K' && ActionKey(m, "BOTON_RIFLE") == 'A');
    m = def;
    CHECK(ChangeKey(m, { "BOTON_CUCHILLO" }, 'G', owners, 3) == KeySwapped);         // the gun goes to A, so the rifle must leave it
    CHECK(ActionKey(m, "BOTON_CUCHILLO") == 'G' && ActionKey(m, "BOTON_PISTOLA") == 'A' && ActionKey(m, "BOTON_RIFLE") == 'G');
    m = def;
    CHECK(ChangeKey(m, { "BOTON_ROPA" }, KeyAlt | 'K', owners, 3) == KeyChanged);    // both lines
    CHECK(KeyMapText(m).find("KEY_U )") == std::string::npos);
    CHECK(ChangeKey(m, { "BOTON_ROPA" }, KeyAlt | 'S', owners, 3) == KeyReserved);
    CHECK(ChangeKey(m, { "BOTON_ROPA" }, 'O', owners, 3) == KeySwapped);
    CHECK(ActionKey(m, "BOTON_MINA") == (KeyAlt | 'K') && KeyMapText(m).find("( OJO ( KEY_O ) )") != std::string::npos);
    m = wasd;
    CHECK(ChangeKey(m, { "BOTON_CUCHILLO" }, 'A', owners, 3) == KeyReserved && KeyMapText(m) == KeyMapText(wasd));
    std::string full = "    ( BOTON_PISTOLA ( KEY_G ) )\n";
    for (int i = 0; i < 20; i++) full += "    ( BOTON_" + std::to_string(i) + " ( KEY_K ) )\n";
    m = ParseKeyMap(full);
    const std::map<std::string, unsigned> apart = { { "BOTON_PISTOLA", 4 } };
    CHECK(ChangeKey(m, { "BOTON_PISTOLA" }, 'K', apart, 3) == KeyFull && ActionKey(m, "BOTON_PISTOLA") == 'G');

    // The presets' slider: the pin follows the mouse, the keys change when it is let go.
    {
        ControlsScreen& c = g_controls;
        c.pins[0] = 600; c.pins[1] = 800; c.pins[2] = 1000;
        CHECK(PresetAt(c, -50) == 0 && PresetAt(c, 699) == 0 && PresetAt(c, 701) == 1 && PresetAt(c, 5000) == 2);
        HdMenuArt a("controls");
        a.controls.resize(ControlReset + 1);
        a.controls[ControlPreset0].to = { 500, 900, 1100, 1000 };
        c.defaults = def;
        c.map = def;
        for (KeyBinding& b : c.map.bindings) if (b.action == "BOTON_PISTOLA") SetKey(c.map, b, 'K');
        const std::string own = KeyMapText(c.map);
        c.open = true;
        ControlsHandleMessage(a, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(600, 950));
        ControlsHandleMessage(a, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(990, 100));
        CHECK(c.dragged == PresetEsdf && KeyMapText(c.map) == own);
        ControlsHandleMessage(a, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(610, 100));
        ControlsHandleMessage(a, WM_LBUTTONUP, 0, MAKELPARAM(610, 100));
        CHECK(c.dragged == -1 && KeyMapText(c.map) == own && !c.changed);
        ControlsHandleMessage(a, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(790, 950));
        ControlsHandleMessage(a, WM_LBUTTONUP, 0, MAKELPARAM(790, 950));
        CHECK(KeyMapText(c.map) == KeyMapText(wasd) && c.changed);
        c = ControlsScreen();
    }

    // The HD version of a video is used only if the player has it.
    {
        char temp[MAX_PATH], hd[MAX_PATH];
        GetTempPathA(MAX_PATH, temp);
        std::string dir = std::string(temp) + "c2m_videos";
        const std::string folders[] = { dir, dir + "\\" MOD_NAME, dir + "\\" MOD_NAME "\\hd", dir + "\\" MOD_NAME "\\hd\\videos" };
        for (const std::string& f : folders) CreateDirectoryA(f.c_str(), nullptr);
        CHECK(!HdVideoPath(dir.c_str(), "DATA\\WOFIP\\DataRO.pop", hd));
        const std::string file = folders[3] + "\\DATARO.pop";
        FILE* f = nullptr;
        fopen_s(&f, file.c_str(), "wb");
        if (f) fclose(f);
        CHECK(HdVideoPath(dir.c_str(), "DATA\\WOFIP\\DataRO.pop", hd));
        CHECK(!strcmp(hd, MOD_NAME "\\hd\\videos\\DataRO.pop"));
        CHECK(!HdVideoPath(dir.c_str(), "DATA\\WOFIP\\", hd));   // the folder itself
        DeleteFileA(file.c_str());
        for (int k = 3; k >= 0; --k) RemoveDirectoryA(folders[k].c_str());
    }

    // Videos fill the screen without changing their shape.
    {
        VideoRect v = FitVideo(1920, 720, 1920, 1080);
        CHECK(v.x == 0 && v.y == 180 && v.w == 1920 && v.h == 720);
        v = FitVideo(1440, 1080, 1920, 1080);
        CHECK(v.x == 240 && v.y == 0 && v.w == 1440 && v.h == 1080);
        v = FitVideo(1440, 1080, 2560, 1440);
        CHECK(v.x == 320 && v.y == 0 && v.w == 1920 && v.h == 1440);
        v = FitVideo(1920, 720, 800, 600);
        CHECK(v.x == 0 && v.y == 150 && v.w == 800 && v.h == 300);
    }

    // Loading screens.
    {
        CHECK(MissionLoadingFolder("DATA\\MISIONES\\SB\\PROGRESO2_SB_NOCTURNA") == "loading-sb_nocturna");
        CHECK(MissionLoadingFolder("PROGRESO2_BU.GRL") == "loading-bu" && MissionLoadingFolder("DATA\\X").empty());
        CHECK(Add565(0xffff, 0x0821) == 0xffff && Add565(0x0821, 0x0821) == 0x1042);
        HdLoading l;
        l.art.w = 8; l.art.h = 2;
        l.fuse = { 1, 1, 5, 2 };
        l.strip = { 1, 2, 3, 4 };
        l.art.normal.assign(16, 10); l.art.hover.assign(16, 20);
        l.layers = 3;
        l.orderPitch = 8;
        l.order = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 3, 3, 3, 3, 3, 3 };    // the last row comes first
        std::vector<uint16_t> px(16);
        DrawMissionLoading(l, px.data(), 0, "");
        CHECK(px[0] == 10 && px[9] == 10);
        DrawMissionLoading(l, px.data(), 50, "");
        CHECK(px[0] == 20 && px[1] == 20 && px[2] == 10 && px[8] == 20 && px[9] == 1 && px[10] == 2 && px[11] == 20);
        DrawMissionLoading(l, px.data(), 100, "");
        CHECK(px[2] == 20 && px[12] == 4 && px[13] == 20);
        // The spark leaves the picture at every side.
        l.sparkW = 30; l.sparkH = 9; l.sparks = 2;
        l.spark.assign(30 * 9 * 2, 1);
        for (int percent = 0; percent <= 100; percent += 25) {
            DrawFuse(l, px.data(), percent, percent == 100, percent);
            CHECK(px[0] == (percent == 100 ? 21 : 11) && px[9] == (percent == 100 ? 21 : 2) && px[12] == (percent == 0 ? 5 : percent == 100 ? 21 : 11));
        }
    }

    // Texts that open a mission, and the torn photo.
    {
        CHECK(HistoryFolder("BH_SBN.GRL") == "history-sbn" && HistoryFolder("Rolling.grl").empty());
        CHECK(HistoryFolder("BH_.GRL").empty() && HistoryFolder("BH_SBN").empty() && HistoryFolder(nullptr).empty());
        CHECK(PhotoFolder("COLECCIONARIOSB.GRL") == "photo-sb");
        CHECK(PhotoFolder("COLECCIONARIO.GRL").empty() && PhotoFolder("SB.GRL").empty() && PhotoFolder("").empty());
        char temp[MAX_PATH];
        GetTempPathA(MAX_PATH, temp);
        const std::string ini = std::string(temp) + "c2m_photo.ini";
        FILE* f = nullptr;
        fopen_s(&f, ini.c_str(), "w");
        CHECK(f != nullptr);
        if (f) { fputs("[pieces]\nCHICHI01=1,0,2,1,0\nCHICHI02=0,1,1,2,1\nCHICHI03=0,0,1,2,2\nsheet=2,3\n", f); fclose(f); }
        HdPhoto photo;
        CHECK(LoadPhotoLayout(ini.c_str(), { "CHICHI01", "CHICHI02" }, photo) && photo.pieces.size() == 2);
        CHECK(!LoadPhotoLayout(ini.c_str(), { "CHICHI03" }, photo));    // it does not fit the sheet
        CHECK(!LoadPhotoLayout(ini.c_str(), { "CHICHI04" }, photo) && !LoadPhotoLayout(ini.c_str(), {}, photo));
        DeleteFileA(ini.c_str());
        // White pieces: the first one's second column and the other's last row are transparent.
        photo.sheetPitch = 12;
        photo.sheet.assign(36, 255);
        memset(&photo.sheet[24 + 9], 0, 3);     // rows are bottom-up
        memset(&photo.sheet[0 + 6], 0, 3);
        g_photoArt.w = 3; g_photoArt.h = 3;
        std::vector<uint16_t> px(9);
        DrawPiece(photo, photo.pieces["CHICHI01"], px.data(), 3);
        DrawPiece(photo, photo.pieces["CHICHI02"], px.data(), 3);
        CHECK(px[1] == 0xffff && px[2] == 0 && px[3] == 0xffff && px[4] == 0 && px[6] == 0);
    }

    // The real pack, when its folder is given.
    if (argc > 1) {
        const std::string dir = argv[1];
        HdMenuArt a("controls");
        ControlsScreen c;
        std::string text;
        CHECK(LoadMenuLayout((dir + "\\layout.ini").c_str(), a) && LoadControlsLayout((dir + "\\layout.ini").c_str(), a, c));
        CHECK(ReadTextFile((dir + "\\default.msb").c_str(), text));
        const KeyMap game = ParseKeyMap(text);
        for (int p = 0; p < PresetCount; p++) {
            const KeyMap start = MakePreset(game, p);
            CHECK(KeyMapPreset(start) == p);
            std::map<std::string, int> uses;
            for (const KeyBinding& b : start.bindings) uses[b.keys.back()]++;
            for (const auto& u : uses) CHECK(u.second <= (int)MaxActionsPerKey);
            // Every action to every key: nobody ends up with two actions on one that were apart before.
            for (int t = 0; t < ControlTabs; t++) for (const HdAction& e : c.tabs[t]) {
                CHECK(ActionKey(start, e.ids[0]) != 0);
                for (int k = 'A'; k <= 'Z'; k++) for (int alt : { 0, KeyAlt }) {
                    KeyMap n = start;
                    const KeyChange r = ChangeKey(n, e.ids, k | alt, c.owners, kEverybody);
                    if (r != KeyChanged && r != KeySwapped) continue;
                    CHECK(ActionKey(n, e.ids[0]) == (k | alt));
                    for (const auto& x : c.owners) for (const auto& y : c.owners)
                        if ((x.second & y.second) && ActionKey(n, x.first) == ActionKey(n, y.first))
                            CHECK(ActionKey(start, x.first) == ActionKey(start, y.first));
                }
            }
        }
        printf("pack checked: %s\n", dir.c_str());
    }
    {   // the BACK button: which screens have it, and a click that sends Esc
        char dir[MAX_PATH];
        GetTempPathA(MAX_PATH, dir);
        const std::string ini = std::string(dir) + "c2mp_back_test.ini";
        FILE* f = nullptr;
        fopen_s(&f, ini.c_str(), "w");
        if (f) { fputs("[back]\nbox=28,22,228,88\npad=16\n", f); fclose(f); }
        CHECK(LoadBackLayout(ini.c_str(), g_back) && g_back.w == 232 && g_back.h == 98);
        WritePrivateProfileStringA("back", "box", "28,22,28,88", ini.c_str());
        HdBack bad;
        CHECK(!LoadBackLayout(ini.c_str(), bad));
        DeleteFileA(ini.c_str());

        g_back.tried = g_back.ready = true;
        CHECK(!HasBack(g_menuArts[0]) && HasBack(g_menuArts[1]) && HasBack(g_creditsArt[8]));
        CHECK(!HasBack(g_failedArt) && !HasBack(g_photoArt) && !HasBack(g_confirmArt));

        g_gameWnd = nullptr;    // the keys go to this thread's queue
        const HdMenuArt& art = g_creditsArt[0];
        const LPARAM over = MAKELPARAM(100, 50), out = MAKELPARAM(500, 500);
        MSG m;
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {}
        CHECK(!BackMessage(art, WM_LBUTTONDOWN, out) && !BackMessage(art, WM_LBUTTONUP, over));     // pressed elsewhere
        CHECK(BackMessage(art, WM_LBUTTONDOWN, over) && BackMessage(art, WM_LBUTTONUP, out));       // let go elsewhere
        CHECK(!PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE));
        CHECK(BackMessage(art, WM_LBUTTONDOWN, over) && BackMessage(art, WM_LBUTTONUP, over));
        CHECK(PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE) && m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE);
        CHECK(PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE) && m.message == WM_KEYUP && m.wParam == VK_ESCAPE);
        g_back = HdBack();
    }

    if (!g_failed) puts("menu_hd: all checks passed");
    return g_failed ? 1 : 0;
}
