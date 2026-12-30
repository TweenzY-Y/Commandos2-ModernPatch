// Redesigned menu screens. While a screen with an art pack is shown, the
// display runs at the pack's resolution (in a mission: the picture is fitted to the
// mission's resolution, see also PauseUpdate) and the finished artwork covers the
// game's own 640x480 drawing. The game keeps laying out and handling its original
// controls: the mouse is translated from the new controls to the old ones.
//
// Pack: <game>\Commandos2-ModernPatch\hd\{main,main-multiplayer,options,sound,game,controls,players,missions,load,medals,confirm,notice}\
//       and, of the menu opened in a mission, {ingame,ingame-options,ingame-game,save}\
//   normal.bmp, hover.bmp   the whole screen, with no / every control highlighted
//   thumb.bmp               slider pin: colour | coverage, normal over highlighted
//   anim.bin                main menu: the frames of the two swaying palms
//   ranks.bmp               missions: the insignias, plain over highlighted, colour | coverage
//   row.bmp, bar.bmp        lists: strip behind the selected row; scroll bar, plain over
//                           highlighted, colour | coverage
//   font.ttf                font of the texts that change
//   layout.ini              where the controls are now (to) and were (from)
// The pack is made from the player's own game files and is not part of the patch.
#include <algorithm>
#include <map>

namespace addr {
    static uintptr_t VT_MainMenu     = 0xB17624;  // main menu screen; panel shown at +0xC
    static uintptr_t VT_MainPanel    = 0xB1909C;  // CPantallaMenuPrincipal
    static uintptr_t VT_OptionsPanel = 0xB16B94;  // CPantallaMenuOpciones; +0x94: 0 = opened from the main menu
    static uintptr_t VT_SoundPanel   = 0xB180CC;  // CPantallaMenuOpcionesSonido, same +0x94
    static uintptr_t VT_GamePanel    = 0xB16CC4;  // CPantallaMenuOpcionesJuego, same +0x94
    static uintptr_t VT_ControlsPanel = 0xB18894; // Configure Controls, same +0x94; see controls_hd.h
    static uintptr_t VT_PlayersPanel = 0xB19004;  // CPantallaMenuJugadores, same +0x94
    static uintptr_t VT_Slider       = 0xB1C98C;
    static uintptr_t VT_List         = 0xB1CA4C;  // V_CLista
    static uintptr_t VT_PlayerItem   = 0xB18FD8;  // CObjeto_V_CLista_Jugadores
    static uintptr_t VT_MsgBox       = 0xB1CB14;  // V_CMsgBox
    static uintptr_t VT_MissionsPanel = 0xB18D4C; // CPantallaMenuMisiones, same +0x94
    static uintptr_t VT_MissionItem  = 0xB18D24;
    static uintptr_t VT_KeyItem      = 0xB18CFC;  // the only row of the list that takes a mission's key
    static uintptr_t VT_SavesPanel   = 0xB182CC;  // CPantallaMenuPartidas (Load Game), same +0x94
    static uintptr_t VT_SaveItem     = 0xB182A4;  // CObjeto_V_CLista_Partidas
    static uintptr_t VT_SaveGamePanel = 0xB181B4; // CPantallaMenuSavePartidas, same +0x94
    static uintptr_t VT_SaveGameItem = 0xB1818C;  // CObjeto_V_CLista_SavePartidas, like VT_SaveItem
    static uintptr_t VT_InGamePanel  = 0xB194AC;  // CPantallaMenuInGame, same +0x94
    static uintptr_t VT_MedalsPanel  = 0xB18BAC;  // CPantallaMenuCondec, same +0x94
    // The screens after a mission, and the object that has them; J_Notices of the game.
    static uintptr_t VT_Notices      = 0xB1662C;
    static uintptr_t VT_NoticeDone   = 0xB17ADC;  // CPantallaAvisoMisionCompleta
    static uintptr_t VT_NoticeFailed = 0xB17BBC;  // CPantallaAvisoMisionFracasada
    static uintptr_t VT_PhotoScreen  = 0xB16D9C;  // CMAColeccionario: the photo, opened in a mission
    static uintptr_t VT_NoticePhoto  = 0xB17A3C;  // CPantallaAvisoIntendenciaColeccionario
    static uintptr_t VT_NoticeScore  = 0xB1793C;  // CPantallaAvisoIntendenciaScore
    static uintptr_t VT_CreditsPanel = 0xB1922C;  // CPantallaMenuCreditos_0
    static uintptr_t VT_ScorePanel   = 0xB18C64;  // CPantallaMenuScore: the same one in the main menu, same +0x94
    static uintptr_t PreviousRank    = 0x4168D0;  // thiscall(player): before the mission
    static uintptr_t GameText        = 0x8DFE10;  // thiscall(*G_Texts, id, 0)
    static uintptr_t G_Texts         = 0xBCBB10;
    static uintptr_t LevelNumber     = 0x48A0C0;  // cdecl()
    static uintptr_t LevelName       = 0x48A050;  // cdecl(number)
    constexpr int J_Multiplayer = 0xfc;     // byte
    constexpr int J_Notices = 0x94, NT_Score = 0x14, NT_Current = 0x1c, NT_Text = 0x28;
    // Of the results: the texts at the right and which page is shown (2 = the medal).
    constexpr int SC_Time = 0xd0, SC_Loaded = 0xd9, SC_Key = 0x108, SC_Page = 0x118;
    constexpr int CR_Page = 0xc8;           // of the credits panel
    static uintptr_t G_Medals        = 0xBB9D40;  // ten of 0x18 bytes: ..., byte won, name of the mission
    static uintptr_t G_Players       = 0xBCBAE4;  // the player who was chosen
    static uintptr_t CurrentPlayer   = 0x41A750;  // thiscall(*G_Players)
    static uintptr_t PlayerRank      = 0x4168A0;  // thiscall(player): at the difficulty chosen, 0 = none yet
    static uintptr_t RankName        = 0x5907F0;  // cdecl(rank)
    constexpr int PP_List = 0xd8, MS_List = 0xd0, MS_Key = 0xd4, MS_Level = 0xe8, PL_Name = 0x2c;
    constexpr int LG_List = 0xcc;           // also of Save Game
    constexpr int MD_Size = 0x18, MD_Won = 0x10, MD_Name = 0x14;
    // Of a slot: the saved game's name (or "unused slot"), time and date, whether it is used, its number.
    constexpr int SI_Name = 0xc, SI_Time = 0x10, SI_Date = 0x14, SI_Used = 0x18, SI_Slot = 0x1c;
    // Of a mission: its name (or the file's), and per difficulty the points and the state
    // (0 = locked, 1 = open, 2 = only its preview).
    constexpr int MI_Name = 0xc, MI_File = 0x10, MI_Points = 0x18, MI_State = 0x24;
    // Of a window: its place on the screen. Of a list: ring of nodes {previous, next, item}
    // starting with one that holds no item, then what is being shown.
    constexpr int W_Left = 0x34, W_Top = 0x38, W_Right = 0x3c, W_Children = 0x4c;
    constexpr int LS_Nodes = 0x94, LS_Count = 0xa0, LS_Editing = 0xa8, LS_Selected = 0xac, LS_First = 0xb0, LS_RowHeight = 0xb4, LS_Rows = 0xb8;
    constexpr int PI_Editor = 8, PI_Name = 0xc, PI_Number = 0x10;
    constexpr int ED_Text = 4, ED_Replacing = 0xc, ED_MaxWidth = 0x14, ED_Cursor = 0x18, ED_CursorVisible = 0x20;
    // Message box, a child of its panel with an empty place while closed. Kind 1 has OK and
    // Cancel, kind 2 its own OK, each {left, top, width, height}. The window that asked has the question.
    constexpr int MB_Kind = 0xb4, MB_Ok = 0xc4, MB_Cancel = 0xe0, MB_NoticeOk = 0xfc, W_Parent = 0x48, W_Asking = 0x70, W_Question = 0x78;
    constexpr int SL_Min = 0xb0, SL_Max = 0xb4, SL_Value = 0xbc, SL_Dragging = 0xc0;
    constexpr int SL_Texts = 0xdc, SL_TextCount = 0xe0;     // char*[], indexed by the value
    // Of a slider: distance from its left edge to the pin's centre at the minimum, and the pin's travel.
    constexpr int SL_PinStart = 0xa8, SL_PinTravel = 0xac;
    constexpr int J_PerfResult = 0xf0, GP_Performance = 0xd4;  // 1..3; slider with the matching texts
    constexpr int MP_OtherLayout = 0xc8;   // of the main panel: byte, five picture buttons instead of the texts
    // Background animation of the main menu (tst.arlc): parts of 0x4c bytes, each with its
    // own position in time; the game shows its frames back and forth (0x81edc0).
    constexpr int MM_Anim = 0x9c, AN_PartCount = 0x38, AN_Parts = 0x3c, AN_PartSize = 0x4c, AN_Time = 0x44;
    constexpr int MM_Panel = 0xc, MM_Popup = 0x18, OP_Owner = 0x94, OP_Mode = 0xd4;
}

constexpr int kMedals = 10;
struct HdControl { RECT to; POINT from; };
// Slides horizontally: x maps linearly from `to` to fromX0..fromX1.
struct HdSlider { RECT to; int fromX0, fromX1, fromY; int field; RECT value; };
// A part of the screen that moves. Every frame holds, per row, a count of runs and the
// runs: pixels to skip, pixels that follow, and those in RGB565.
struct HdAnimPart { int x, y, w, h; std::vector<size_t> frames; };
struct HdMenuArt {
    const char* dir;
    uintptr_t* panelVt;
    int owner;                      // +0x94 of the panel: 0 = main menu, 1 = menu of a mission, -1 = both
    bool tried = false, ready = false;
    int w = 0, h = 0;
    std::vector<uint16_t> normal, hover;
    std::vector<uint8_t> thumb;     // 24-bit bottom-up rows
    int thumbW = 0, thumbH = 0, thumbPitch = 0;
    POINT thumbCenter = {};
    std::vector<HdControl> controls;
    std::vector<HdSlider> sliders;
    std::vector<uint16_t> anim;     // anim.bin; the frames are offsets into it
    std::vector<HdAnimPart> animParts;
    RECT label = {}, result = {};   // empty: not on this screen
    RECT enemyView = {};            // On/Off slider of the mod's own option
    int enemyViewPins[2] = {};      // where its pin is for On and for Off
    RECT list = {};                 // of the players; the rows fill it
    int listName = 0, listNumber = 0;   // left edge of the names, right edge of the numbers
    int rowW = 0, rowH = 0;         // the strip behind the selected row
    std::vector<uint16_t> row;
    RECT scroll = {};               // column at the right of the list, only used when some rows do not fit:
    std::vector<uint8_t> bar;       // an arrow (a square) at each end and the rail, plain and lit
    int barPitch = 0;
    int level = -1, rank = -1;      // missions: the first difficulty's control and the insignia's
    RECT playerName = {}, rankName = {}, insignia = {}, key = {};
    std::vector<uint8_t> ranks;     // the insignias, plain and lit
    int ranksPitch = 0;
    int saveDate = 0, saveTime = 0; // saved games: left edges of these columns
    bool medals = false;            // the controls are the medals, hover.bmp has them all
    bool anywhere = false;          // no controls: a click anywhere goes on
    RECT notice = {};               // a text of the game
    int scoreY = 0, scoreRowH = 0, scoreX = 0, scoreStep = 0;   // centre of the first medal of the results, and the next ones
    int medalW = 0, medalH = 0, medalPitch = 0;
    std::vector<uint8_t> medal;
    RECT facts[4] = {}, promotion = {};     // time, difficulty, times loaded, mission's key
    RECT message = {};              // the question, in the confirmation box
    int textSize = 0;
    char face[LF_FACESIZE] = {};
    HdMenuArt(const char* d = "", uintptr_t* vt = nullptr, int o = 0) : dir(d), panelVt(vt), owner(o) {}
};
static HdMenuArt g_menuArts[] = {
    { "main", &addr::VT_MainPanel }, { "options", &addr::VT_OptionsPanel },
    { "sound", &addr::VT_SoundPanel, -1 }, { "game", &addr::VT_GamePanel },
    { "controls", &addr::VT_ControlsPanel }, { "players", &addr::VT_PlayersPanel },
    { "missions", &addr::VT_MissionsPanel }, { "load", &addr::VT_SavesPanel, -1 },
    { "medals", &addr::VT_MedalsPanel }, { "ingame", &addr::VT_InGamePanel, 1 },
    { "ingame-options", &addr::VT_OptionsPanel, 1 }, { "ingame-game", &addr::VT_GamePanel, 1 },
    { "save", &addr::VT_SaveGamePanel, 1 },
};
// The main menu with its Multiplayer button.
static HdMenuArt g_mainNetArt = { "main-multiplayer" };
// Drawn over any of them; black pixels are transparent.
static HdMenuArt g_confirmArt = { "confirm" }, g_noticeArt = { "notice" };
static HdMenuArt g_doneArt = { "completed" }, g_scoreArt = { "results" }, g_awardArt = { "congratulations" };
// The pages of the credits.
static HdMenuArt g_creditsArt[] = {
    { "credits-0" }, { "credits-1" }, { "credits-2" }, { "credits-3" }, { "credits-4" },
    { "credits-5" }, { "credits-6" }, { "credits-7" }, { "credits-8" },
};
static HdMenuArt g_failedArt = { "failed" }, g_photoArt = { "photo" };
static HdMenuArt* g_menuArt = nullptr;   // of the screen being shown while g_menuHdActive
static bool g_menuHdEnabled = false;
// A place on the original screens where nothing reacts to the mouse.
static const POINT kNoControl = { 2, 2 };
// Highlights have soft shadows outside the clickable area.
static const int kHighlightMargin = 16;
static const int kLevels = 3, kRanks = 10;

static int HdControlAt(const HdMenuArt& art, int x, int y)
{
    for (size_t i = 0; i < art.controls.size(); i++)
        if (PtInRect(&art.controls[i].to, POINT{ x, y })) return (int)i;
    return -1;
}

static POINT HdToOriginal(const HdMenuArt& art, int x, int y)
{
    int i = HdControlAt(art, x, y);
    return i < 0 ? kNoControl : art.controls[i].from;
}

static int HdSliderAt(const HdMenuArt& art, int x, int y)
{
    for (size_t i = 0; i < art.sliders.size(); i++)
        if (PtInRect(&art.sliders[i].to, POINT{ x, y })) return (int)i;
    return -1;
}

// Also used past the slider's ends while dragging; the game limits the value.
static POINT SliderToOriginal(const HdSlider& s, int x)
{
    int ox = s.fromX0 + (int)floor((x + 0.5 - s.to.left) * (s.fromX1 - s.fromX0) / (s.to.right - s.to.left));
    return { (std::max)(0, (std::min)(639, ox)), s.fromY };
}

static int SliderFromOriginal(const HdSlider& s, double ox)
{
    return (int)(s.to.left + (ox - s.fromX0) * (s.to.right - s.to.left) / (s.fromX1 - s.fromX0) + 0.5);
}

// 24-bit bottom-up DIB rows -> RGB565 with a 4x4 ordered dither (the canvas has 16
// bits per pixel; without it the soft shadows show bands).
static std::vector<uint16_t> DitherTo565(const uint8_t* bits, int pitch, int w, int h)
{
    static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    std::vector<uint16_t> out((size_t)w * h);
    for (int y = 0; y < h; y++) {
        const uint8_t* p = bits + (size_t)(h - 1 - y) * pitch;
        for (int x = 0; x < w; x++, p += 3) {
            int d = bayer[y & 3][x & 3];
            int b = (std::min)(255, p[0] + d / 2), g = (std::min)(255, p[1] + d / 4), r = (std::min)(255, p[2] + d / 2);
            out[(size_t)y * w + x] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
        }
    }
    return out;
}

static bool ReadBitmap(const char* path, int w, int h, int bits, std::vector<uint8_t>& out, int* pitch)
{
    HBITMAP bmp = (HBITMAP)LoadImageA(nullptr, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
    DIBSECTION ds = {};
    bool ok = bmp && GetObjectA(bmp, sizeof(ds), &ds) == sizeof(ds) && ds.dsBm.bmBits &&
              ds.dsBm.bmBitsPixel == bits && ds.dsBm.bmWidth == w && ds.dsBm.bmHeight == h && ds.dsBmih.biHeight > 0;
    if (ok) {
        const uint8_t* rows = (const uint8_t*)ds.dsBm.bmBits;
        *pitch = ds.dsBm.bmWidthBytes;
        out.assign(rows, rows + (size_t)*pitch * h);
    } else Log("HD menu: %s is missing or not a %dx%d %d-bit BMP\n", path, w, h, bits);
    if (bmp) DeleteObject(bmp);
    return ok;
}

static bool ReadBitmap24(const char* path, int w, int h, std::vector<uint8_t>& out, int* pitch)
{
    return ReadBitmap(path, w, h, 24, out, pitch);
}

static bool LoadMenuBitmap(const char* path, int w, int h, std::vector<uint16_t>& out)
{
    std::vector<uint8_t> bits;
    int pitch;
    if (!ReadBitmap24(path, w, h, bits, &pitch)) return false;
    out = DitherTo565(bits.data(), pitch, w, h);
    return true;
}

static bool ReadInts(const char* ini, const char* section, const char* key, int* out, int n)
{
    char s[128];
    GetPrivateProfileStringA(section, key, "", s, sizeof(s), ini);
    const char* p = s;
    for (int i = 0; i < n; i++) {
        char* end;
        out[i] = (int)strtol(p, &end, 10);
        if (end == p) return false;
        p = *end == ',' ? end + 1 : end;
    }
    return true;
}

static bool ReadRect(const char* ini, const char* section, const char* key, RECT* r)
{
    int v[4];
    if (!ReadInts(ini, section, key, v, 4)) return false;
    *r = { v[0], v[1], v[2], v[3] };
    return true;
}

static bool LoadMenuLayout(const char* ini, HdMenuArt& art)
{
    int size[2];
    if (!ReadInts(ini, "screen", "size", size, 2) || size[0] < 64 || size[1] < 64 || size[0] > 7680 || size[1] > 4320)
        return false;
    art.w = size[0]; art.h = size[1];
    if (!ReadInts(ini, "text", "size", &art.textSize, 1)) return false;
    GetPrivateProfileStringA("text", "font", "", art.face, sizeof(art.face), ini);
    auto inside = [&](const RECT& r) {
        return r.left >= 0 && r.top >= 0 && r.right <= art.w && r.bottom <= art.h && r.left < r.right && r.top < r.bottom;
    };
    if (ReadRect(ini, "label", "rect", &art.label) && !inside(art.label)) return false;
    if (ReadRect(ini, "result", "rect", &art.result) && !inside(art.result)) return false;
    if (ReadRect(ini, "enemyview", "to", &art.enemyView) &&
        (!inside(art.enemyView) || !ReadInts(ini, "enemyview", "pins", art.enemyViewPins, 2))) return false;
    if (ReadRect(ini, "message", "rect", &art.message) && !inside(art.message)) return false;
    if (ReadRect(ini, "list", "rect", &art.list) &&
        (!inside(art.list) || !ReadInts(ini, "list", "name", &art.listName, 1) || !ReadInts(ini, "list", "number", &art.listNumber, 1) ||
         art.listName < art.list.left || art.listName >= art.listNumber || art.listNumber > art.list.right)) return false;
    if (art.list.right) {
        if (!ReadInts(ini, "list", "row", size, 2) || size[0] < 1 || size[1] < 1 ||
            size[0] > art.list.right - art.list.left || size[1] > art.list.bottom - art.list.top) return false;
        art.rowW = size[0]; art.rowH = size[1];
        // The saved games always fit: no scroll bar.
        if (ReadInts(ini, "saves", "date", &art.saveDate, 1)) {
            if (!ReadInts(ini, "saves", "time", &art.saveTime, 1) || art.saveDate <= art.listName ||
                art.saveTime <= art.saveDate || art.saveTime >= art.listNumber) return false;
        }
        else if (!ReadRect(ini, "scroll", "rect", &art.scroll) || !inside(art.scroll) || art.scroll.right != art.list.right ||
            art.scroll.top != art.list.top || art.scroll.bottom != art.list.bottom ||
            art.scroll.left - art.listName < art.list.right - art.scroll.left ||
            art.scroll.bottom - art.scroll.top < 4 * (art.scroll.right - art.scroll.left)) return false;
    }
    int anywhere;
    art.anywhere = ReadInts(ini, "screen", "anywhere", &anywhere, 1) && anywhere;
    if (ReadRect(ini, "notice", "rect", &art.notice) && !inside(art.notice)) return false;
    int two[2];
    if (ReadInts(ini, "results", "medal", size, 2)) {
        if (size[0] < 1 || size[1] < 1 || size[0] > 512 || size[1] > 512 || !ReadInts(ini, "results", "rows", two, 2)) return false;
        art.medalW = size[0]; art.medalH = size[1];
        art.scoreY = two[0]; art.scoreRowH = two[1];
        if (!ReadInts(ini, "results", "medals", two, 2)) return false;
        art.scoreX = two[0]; art.scoreStep = two[1];
        const char* const keys[] = { "time", "difficulty", "loaded", "key" };
        for (int i = 0; i < 4; i++)
            if (!ReadRect(ini, "results", keys[i], &art.facts[i]) || !inside(art.facts[i])) return false;
        if (!ReadRect(ini, "results", "promotion", &art.promotion) || !inside(art.promotion)) return false;
    }
    art.controls.clear();
    art.sliders.clear();
    char section[16];
    for (int i = 0; ; i++) {
        int from[2];
        HdControl c = {};
        sprintf_s(section, "control%d", i);
        if (!ReadRect(ini, section, "to", &c.to)) break;
        if (!ReadInts(ini, section, "from", from, 2)) return false;
        c.from = { from[0], from[1] };
        if (!inside(c.to) || c.from.x < 0 || c.from.x > 639 || c.from.y < 0 || c.from.y > 479) return false;
        art.controls.push_back(c);
    }
    for (int i = 0; ; i++) {
        int from[3];
        HdSlider s = {};
        sprintf_s(section, "slider%d", i);
        if (!ReadRect(ini, section, "to", &s.to)) break;
        if (!ReadInts(ini, section, "from", from, 3) || !ReadInts(ini, section, "field", &s.field, 1)) return false;
        s.fromX0 = from[0]; s.fromX1 = from[1]; s.fromY = from[2];
        if (!inside(s.to) || s.fromX0 < 0 || s.fromX1 > 640 || s.fromX0 >= s.fromX1 || s.fromY < 0 || s.fromY > 479) return false;
        if (s.field < 0xc8 || s.field > 0xdc || (s.field & 3)) return false;   // the panels' child windows
        if (ReadRect(ini, section, "value", &s.value) && !inside(s.value)) return false;
        art.sliders.push_back(s);
    }
    int medals;
    art.medals = ReadInts(ini, "medals", "count", &medals, 1);
    if (art.medals && (medals != kMedals || art.controls.size() != (size_t)medals)) return false;
    if (!ReadInts(ini, "missions", "level", &art.level, 1)) art.level = -1;
    else {
        const int controls = (int)art.controls.size();
        if (!ReadInts(ini, "missions", "rank", &art.rank, 1) || !art.list.right ||
            art.level < 0 || art.level + kLevels > controls || art.rank < 0 || art.rank >= controls) return false;
        const struct { const char* key; RECT* to; } places[] = {
            { "player", &art.playerName }, { "rankname", &art.rankName }, { "insignia", &art.insignia }, { "key", &art.key } };
        for (const auto& place : places)
            if (!ReadRect(ini, "missions", place.key, place.to) || !inside(*place.to)) return false;
    }
    const bool thumb = ReadInts(ini, "thumb", "size", size, 2);
    if (!thumb && (!art.sliders.empty() || art.enemyView.right || art.scroll.right)) return false;
    if (thumb) {
        int center[2];
        if (!ReadInts(ini, "thumb", "center", center, 2)) return false;
        if (size[0] < 1 || size[1] < 1 || size[0] > 1024 || size[1] > 1024) return false;
        art.thumbW = size[0]; art.thumbH = size[1];
        art.thumbCenter = { center[0], center[1] };
    }
    return art.anywhere || !art.controls.empty() || !art.sliders.empty();
}

// Checks every run, so that drawing a frame needs no tests.
static bool ParseMenuAnim(HdMenuArt& art)
{
    const std::vector<uint16_t>& d = art.anim;
    if (d.size() < 5 || memcmp(d.data(), "C2HA", 4) || d[2] != art.w || d[3] != art.h || d[4] > 8) return false;
    size_t pos = 5;
    art.animParts.clear();
    for (int i = 0; i < d[4]; i++) {
        if (d.size() - pos < 5) return false;
        HdAnimPart part = { d[pos], d[pos + 1], d[pos + 2], d[pos + 3] };
        const int count = d[pos + 4];
        pos += 5;
        if (!count || part.x + part.w > art.w || part.y + part.h > art.h) return false;
        for (int f = 0; f < count; f++) {
            if (d.size() - pos < 2) return false;
            const size_t bytes = d[pos] | (size_t)d[pos + 1] << 16;
            pos += 2;
            if ((bytes & 1) || bytes / 2 > d.size() - pos) return false;
            const size_t end = pos + bytes / 2;
            part.frames.push_back(pos);
            for (int y = 0; y < part.h; y++) {
                if (pos >= end) return false;
                int x = 0;
                for (int runs = d[pos++]; runs > 0; runs--) {
                    if (end - pos < 2) return false;
                    const int skip = d[pos], len = d[pos + 1];
                    pos += 2;
                    x += skip + len;
                    if (x > part.w || (size_t)len > end - pos) return false;
                    pos += len;
                }
            }
            if (pos != end) return false;
        }
        art.animParts.push_back(part);
    }
    return pos == d.size();
}

static bool LoadMenuAnim(const char* path, HdMenuArt& art)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") || !f) return false;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    bool ok = size > 0 && !(size & 1) && size < 128 * 1024 * 1024;
    if (ok) {
        art.anim.resize(size / 2);
        ok = fread(art.anim.data(), 1, size, f) == (size_t)size && ParseMenuAnim(art);
    }
    fclose(f);
    if (!ok) { art.anim.clear(); art.animParts.clear(); }
    return ok;
}

// The game's own choice of a frame (0x81edc0): 0 1 .. n-1 n-1 .. 1 0 0 1 ..
static int AnimFrame(float time, int count)
{
    if (!(time >= 0) || time > 1e9f) return 0;
    const int i = (int)time % (count * 2);
    return i < count ? i : count * 2 - 1 - i;
}

static void DrawAnimPart(const HdMenuArt& art, const HdAnimPart& part, int frame, uint16_t* px, int pitch)
{
    const uint16_t* p = &art.anim[part.frames[frame]];
    for (int y = 0; y < part.h; y++) {
        uint16_t* row = px + (size_t)(part.y + y) * pitch + part.x;
        for (int runs = *p++; runs > 0; runs--) {
            row += p[0];
            const int len = p[1];
            memcpy(row, p + 2, len * 2);
            row += len;
            p += 2 + len;
        }
    }
}

// Loaded when the screen is first opened.
static bool MenuArtReady(HdMenuArt& art)
{
    if (art.tried) return art.ready;
    art.tried = true;
    char dir[MAX_PATH], path[MAX_PATH];
    sprintf_s(dir, "%s\\hd\\%s", g_modDir, art.dir);
    sprintf_s(path, "%s\\layout.ini", dir);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { Log("HD menu: no art pack in %s\n", dir); return false; }
    const size_t boxButtons = &art == &g_confirmArt ? 2 : &art == &g_noticeArt ? 1 : 0;
    if (!LoadMenuLayout(path, art) || (boxButtons ? art.controls.size() != boxButtons || !art.message.right : art.w < 640 || art.h < 480)) {
        Log("HD menu: invalid %s\n", path);
        return false;
    }
    sprintf_s(path, "%s\\normal.bmp", dir);
    if (!LoadMenuBitmap(path, art.w, art.h, art.normal)) return false;
    sprintf_s(path, "%s\\hover.bmp", dir);
    if (!art.anywhere && !LoadMenuBitmap(path, art.w, art.h, art.hover)) return false;
    if (art.medalW) {
        sprintf_s(path, "%s\\medal.bmp", dir);
        if (!ReadBitmap24(path, art.medalW * 2, art.medalH, art.medal, &art.medalPitch)) return false;
    }
    if (art.thumbW) {
        sprintf_s(path, "%s\\thumb.bmp", dir);
        if (!ReadBitmap24(path, art.thumbW * 2, art.thumbH * 2, art.thumb, &art.thumbPitch)) return false;
    }
    if (art.list.right) {
        sprintf_s(path, "%s\\row.bmp", dir);
        if (!LoadMenuBitmap(path, art.rowW, art.rowH, art.row)) return false;
    }
    if (art.scroll.right) {
        sprintf_s(path, "%s\\bar.bmp", dir);
        if (!ReadBitmap24(path, (art.scroll.right - art.scroll.left) * 2, (art.scroll.bottom - art.scroll.top) * 2, art.bar, &art.barPitch)) return false;
    }
    if (art.level >= 0) {
        sprintf_s(path, "%s\\ranks.bmp", dir);
        if (!ReadBitmap24(path, (art.insignia.right - art.insignia.left) * 2, (art.insignia.bottom - art.insignia.top) * kRanks * 2,
                          art.ranks, &art.ranksPitch)) return false;
    }
    // Without it the picture just stands still.
    sprintf_s(path, "%s\\anim.bin", dir);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && !LoadMenuAnim(path, art)) Log("HD menu: invalid %s\n", path);
    sprintf_s(path, "%s\\font.ttf", dir);
    if (!AddFontResourceExA(path, FR_PRIVATE, nullptr)) Log("HD menu: font.ttf not loaded, using a system font\n");
    Log("HD menu: %s art loaded (%dx%d, %d controls, %d sliders)\n", art.dir, art.w, art.h,
        (int)art.controls.size(), (int)art.sliders.size());
    return art.ready = true;
}

static bool IsControlsArt(const HdMenuArt& art) { return art.panelVt == &addr::VT_ControlsPanel; }
static bool ControlsReady(const HdMenuArt& art);
static void ControlsOpen();
static int ControlsTab();
static uintptr_t PhotoWindow();     // photo_hd.h
static void DrawPhoto(uint16_t* px, int pitch);
static void DrawBack(const HdMenuArt& art, uint16_t* px, int pitch, POINT mouse);   // back_hd.h
static bool BackMessage(const HdMenuArt& art, UINT msg, LPARAM lp);
static void ControlsDrawTab(uint16_t* px, int pitch);
static void ControlsDrawKeys(const HdMenuArt& art, uint16_t* px, int pitch, POINT mouse);
static bool ControlsHandleMessage(const HdMenuArt& art, UINT msg, WPARAM wp, LPARAM lp);

// The message box over the panel, null without one.
static uintptr_t CurrentPopup(uintptr_t mainMenu, uintptr_t panel)
{
    if (*(uintptr_t*)mainMenu == addr::VT_Notices || *(uintptr_t*)mainMenu == addr::VT_PhotoScreen) return 0;
    const uintptr_t nodes = panel + addr::W_Children;
    for (uintptr_t n = At<uintptr_t>(nodes, 4); n && n != nodes; n = At<uintptr_t>(n, 4)) {
        const uintptr_t w = At<uintptr_t>(n, 8);
        if (w && *(uintptr_t*)w == addr::VT_MsgBox && At<int>(w, addr::W_Right) > 0) return w;
    }
    uintptr_t windows = At<uintptr_t>(mainMenu, 8);
    return windows ? At<uintptr_t>(windows, addr::MM_Popup) : 0;
}

// Also while its message box has yet to open: until the answer, no click may reach the panel.
static bool PanelAsking(uintptr_t panel) { return At<uint8_t>(panel, addr::W_Asking) != 0; }

static const char* PopupQuestion(uintptr_t popup)
{
    for (uintptr_t w = At<uintptr_t>(popup, addr::W_Parent); w; w = At<uintptr_t>(w, addr::W_Parent))
        if (At<uint8_t>(w, addr::W_Asking)) return At<const char*>(w, addr::W_Question);
    return nullptr;
}

// The art of a message box: with OK and Cancel or just OK, null for any other.
static HdMenuArt* PopupArt(uintptr_t popup)
{
    if (*(uintptr_t*)popup != addr::VT_MsgBox) return nullptr;
    const int kind = At<int>(popup, addr::MB_Kind);
    return kind == 1 ? &g_confirmArt : kind == 2 ? &g_noticeArt : nullptr;
}

static bool PopupRedesigned(uintptr_t popup)
{
    HdMenuArt* box = PopupArt(popup);
    return box && MenuArtReady(*box);
}

static POINT PopupOrigin(const HdMenuArt& screen, const HdMenuArt& box)
{
    return { (screen.w - box.w) / 2, (screen.h - box.h) / 2 };
}

static bool OutsidePopup(const HdMenuArt& screen, const HdMenuArt& box, int x, int y)
{
    const POINT o = PopupOrigin(screen, box);
    return x < o.x || y < o.y || x >= o.x + box.w || y >= o.y + box.h;
}

// The mouse button went down outside the message box: letting go outside it too is
// Cancel, or OK if that is all it has.
static bool g_popupLeaving;

static void PopupMouseButton(const HdMenuArt& screen, uintptr_t popup, UINT msg, LPARAM lp)
{
    const HdMenuArt* box = popup ? PopupArt(popup) : nullptr;
    const bool outside = box && OutsidePopup(screen, *box, (short)LOWORD(lp), (short)HIWORD(lp));
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) g_popupLeaving = outside;
    else if (!popup || (msg == WM_LBUTTONUP && !outside)) g_popupLeaving = false;
}

static POINT PopupToOriginal(const HdMenuArt& screen, uintptr_t popup, int x, int y)
{
    const HdMenuArt& box = *PopupArt(popup);
    const POINT o = PopupOrigin(screen, box);
    int i = HdControlAt(box, x - o.x, y - o.y);
    if (g_popupLeaving && OutsidePopup(screen, box, x, y)) i = (int)box.controls.size() - 1;
    if (i < 0) return kNoControl;
    const int* r = &At<int>(popup, &box == &g_noticeArt ? addr::MB_NoticeOk : i ? addr::MB_Cancel : addr::MB_Ok);
    return { r[0] + r[2] / 2, r[1] + r[3] / 2 };
}

// The menu opened in a mission: laid out as on a 640x480 screen like the main menu,
// but the display stays in the mission's resolution.
static bool IsMissionMenu(uintptr_t screen) { return screen && *(uintptr_t*)screen == addr::VT_MenuInGame; }

// The results of a mission, for the screen after it and for the one in the main menu.
static uintptr_t Score()
{
    const uintptr_t notices = At<uintptr_t>(*(uintptr_t*)addr::G_Juego, addr::J_Notices);
    return notices ? At<uintptr_t>(notices, addr::NT_Score) : 0;
}

static HdMenuArt* ScoreArt()
{
    const uintptr_t score = Score();
    if (!score) return nullptr;
    return At<int>(score, addr::SC_Page) == 2 ? &g_awardArt : &g_scoreArt;
}

// The screen shown after a mission. `screen`: the object that has them all.
static uintptr_t CurrentNotice(uintptr_t screen, HdMenuArt** art)
{
    const uintptr_t notice = At<uintptr_t>(screen, addr::NT_Current);
    if (!notice) return 0;
    if (*(uintptr_t*)notice == addr::VT_NoticeDone) *art = &g_doneArt;
    if (*(uintptr_t*)notice == addr::VT_NoticeFailed) *art = &g_failedArt;
    if (*(uintptr_t*)notice == addr::VT_NoticeScore) *art = ScoreArt();
    if (*(uintptr_t*)notice == addr::VT_NoticePhoto && PhotoWindow()) *art = &g_photoArt;
    return *art ? notice : 0;
}

static bool IsNotices(uintptr_t screen) { return screen && *(uintptr_t*)screen == addr::VT_Notices; }

// The original 2001 version always has the button; the Steam one, only when started with -multienable.
static bool HasMultiplayer(uintptr_t juego) { return g_gog || At<uint8_t>(juego, addr::J_Multiplayer) != 0; }

// The panel of the main menu, or of the menu of a mission, and its art (null when the
// screen, or a message box over it, has not been redesigned). `screen`: that menu, or null.
static uintptr_t CurrentMenuPanel(uintptr_t* screen, HdMenuArt** art)
{
    *art = nullptr;
    uintptr_t j = *(uintptr_t*)addr::G_Juego;
    uintptr_t scr = j ? CurrentScreen(j) : 0;
    if (IsNotices(scr)) return CurrentNotice(*screen = scr, art);
    if (scr && *(uintptr_t*)scr == addr::VT_PhotoScreen) {
        const uintptr_t window = PhotoWindow();
        if (window) { *screen = scr; *art = &g_photoArt; }
        return window;
    }
    const bool mission = IsMissionMenu(scr);
    *screen = scr && (mission || *(uintptr_t*)scr == addr::VT_MainMenu) ? scr : 0;
    if (!*screen || (mission && !g_pauseScaleActive)) return 0;
    uintptr_t panel = At<uintptr_t>(scr, addr::MM_Panel), popup = panel ? CurrentPopup(scr, panel) : 0;
    if (!panel || (popup && !PopupRedesigned(popup))) return 0;
    const bool main = *(uintptr_t*)panel == addr::VT_MainPanel;
    const int owner = main ? 0 : At<int>(panel, addr::OP_Owner);
    if (owner != (int)mission || (main && At<uint8_t>(panel, addr::MP_OtherLayout))) return 0;
    for (HdMenuArt& a : g_menuArts)
        if (*(uintptr_t*)panel == *a.panelVt && (a.owner < 0 || a.owner == owner)) *art = &a;
    if (main && HasMultiplayer(j)) *art = &g_mainNetArt;
    if (*(uintptr_t*)panel == addr::VT_ScorePanel) *art = ScoreArt();
    if (*(uintptr_t*)panel == addr::VT_CreditsPanel) {
        const unsigned page = At<unsigned>(panel, addr::CR_Page);
        if (page < _countof(g_creditsArt)) *art = &g_creditsArt[page];
    }
    return *art ? panel : 0;
}

static uintptr_t ListObject(uintptr_t panel)
{
    const uintptr_t vt = *(uintptr_t*)panel;
    uintptr_t l = At<uintptr_t>(panel, vt == addr::VT_MissionsPanel ? addr::MS_List : vt == addr::VT_SavesPanel || vt == addr::VT_SaveGamePanel ? addr::LG_List : addr::PP_List);
    return l && *(uintptr_t*)l == addr::VT_List && At<int>(l, addr::LS_Rows) > 0 && At<int>(l, addr::LS_RowHeight) > 0 ? l : 0;
}

// How many rows are above the first one when scrolled all the way down.
static int ListScrollMax(uintptr_t list)
{
    return (std::max)(0, At<int>(list, addr::LS_Count) - At<int>(list, addr::LS_Rows));
}

static void ListScrollTo(uintptr_t list, int first)
{
    At<int>(list, addr::LS_First) = (std::max)(0, (std::min)(ListScrollMax(list), first));
}

// The pin's centre: its first place and how far it goes, between the arrows.
static void ScrollRail(const HdMenuArt& art, int* start, int* travel)
{
    const int arrow = art.scroll.right - art.scroll.left, half = art.thumbH / 2;
    *start = art.scroll.top + arrow + half;
    *travel = art.scroll.bottom - arrow - half - *start;
}

static int ScrollPinY(const HdMenuArt& art, uintptr_t list)
{
    int start, travel;
    ScrollRail(art, &start, &travel);
    const int most = ListScrollMax(list);
    return start + (most ? travel * At<int>(list, addr::LS_First) / most : 0);
}

static int ScrollFirstAt(const HdMenuArt& art, uintptr_t list, int y)
{
    int start, travel;
    ScrollRail(art, &start, &travel);
    return (int)floor((double)(y - start) * ListScrollMax(list) / travel + 0.5);
}

// The bar is always there, but locked while every row fits.
static bool ScrollUsable(const HdMenuArt& art, uintptr_t list) { return art.scroll.right && ListScrollMax(list) > 0; }

// -1 and 1: above and below the pin, 0: on it, -2 and 2: the arrows.
static int ScrollPartAt(const HdMenuArt& art, uintptr_t list, int y)
{
    const int arrow = art.scroll.right - art.scroll.left, pin = ScrollPinY(art, list);
    if (y < art.scroll.top + arrow) return -2;
    if (y >= art.scroll.bottom - arrow) return 2;
    return y < pin - art.thumbH / 2 ? -1 : y > pin + art.thumbH / 2 ? 1 : 0;
}

static POINT ListToOriginal(const HdMenuArt& art, uintptr_t list, int y)
{
    const int rows = At<int>(list, addr::LS_Rows), height = At<int>(list, addr::LS_RowHeight);
    const int row = (y - art.list.top) * rows / (art.list.bottom - art.list.top);
    return { At<int>(list, addr::W_Left) + 20, At<int>(list, addr::W_Top) + row * height + height / 2 };
}

static uintptr_t SliderObject(uintptr_t panel, int field)
{
    uintptr_t s = At<uintptr_t>(panel, field);
    return s && *(uintptr_t*)s == addr::VT_Slider ? s : 0;
}

static int DraggedSlider(const HdMenuArt& art, uintptr_t panel)
{
    for (size_t i = 0; i < art.sliders.size(); i++) {
        uintptr_t s = SliderObject(panel, art.sliders[i].field);
        if (s && At<uint8_t>(s, addr::SL_Dragging)) return (int)i;
    }
    return -1;
}

// The same place on the screen in another display mode.
static POINT ScalePoint(POINT p, int fromW, int fromH, int toW, int toH)
{
    return { (LONG)((p.x + 0.5) * toW / fromW), (LONG)((p.y + 0.5) * toH / fromH) };
}

// From the display to the picture, which in a mission may have another size.
static POINT PointInArt(const HdMenuArt& art, uintptr_t screen, POINT p)
{
    void* video = *(void**)addr::G_Video;
    if (!video || !IsMissionMenu(screen)) return p;
    VideoMode mode = {};
    ((PFN_VideoMode)addr::GetScreenSize)(video, nullptr, &mode);
    if (mode.w < 1 || mode.h < 1 || (mode.w == art.w && mode.h == art.h)) return p;
    return ScalePoint(p, mode.w, mode.h, art.w, art.h);
}

static void MenuHdSetMode(int w, int h)
{
    void* video = *(void**)addr::G_Video;
    if (!video) return;
    VideoMode mode = {};
    ((PFN_VideoMode)addr::GetScreenSize)(video, nullptr, &mode);
    if (mode.w == w && mode.h == h) return;
    const int oldW = mode.w, oldH = mode.h;
    mode.w = w; mode.h = h; mode.bpp = 16;
    // The mode change moves the mouse to the middle of the screen: put it back where
    // it was. Under cnc-ddraw positions are in pixels of the current display mode.
    POINT mouse;
    const bool haveMouse = GetForegroundWindow() == g_gameWnd && GetPhysicalCursorPos(&mouse);
    int r = ((PFN_VideoMode)addr::VideoSetMode)(video, nullptr, &mode);
    if (haveMouse && oldW > 0 && oldH > 0) {
        mouse = ScalePoint(mouse, oldW, oldH, w, h);
        SetPhysicalCursorPos(mouse.x, mouse.y);
    }
    Log("HD menu: display %dx%d (%d)\n", w, h, r);
}

// After the logic update, before the frame is locked and drawn.
static void MenuHdUpdate()
{
    if (!g_menuHdEnabled) return;
    uintptr_t mainMenu;
    HdMenuArt* art;
    const bool active = CurrentMenuPanel(&mainMenu, &art) && MenuArtReady(*art) && (!IsControlsArt(*art) || ControlsReady(*art));
    if (active) {
        g_menuArt = art;
        if (IsControlsArt(*art)) ControlsOpen();
        if (!IsMissionMenu(mainMenu)) MenuHdSetMode(art->w, art->h);
    }
    // Any other screen of the main menu is 640x480. Leaving the main menu altogether,
    // the next screen has already set its own resolution.
    else if (g_menuHdActive && mainMenu && !IsMissionMenu(mainMenu)) MenuHdSetMode(640, 480);
    if (g_introPanel && mainMenu && !IsMissionMenu(mainMenu) && At<uintptr_t>(mainMenu, addr::MM_Panel) != g_introPanel) {
        if (!active) MenuHdSetMode(640, 480);
        g_introPanel = 0;
    }
    g_menuHdActive = active;
}

static bool MenuHdMapPoint(int& x, int& y)
{
    if (!g_menuHdActive) return false;
    uintptr_t mainMenu;
    HdMenuArt* art;
    uintptr_t panel = CurrentMenuPanel(&mainMenu, &art);
    if (panel) { const POINT at = PointInArt(*art, mainMenu, POINT{ x, y }); x = at.x; y = at.y; }
    POINT p = kNoControl;
    const uintptr_t popup = panel ? CurrentPopup(mainMenu, panel) : 0;
    const uintptr_t list = panel && art == g_menuArt && PtInRect(&art->list, POINT{ x, y }) ? ListObject(panel) : 0;
    const bool bar = list && PtInRect(&art->scroll, POINT{ x, y });
    if (popup) p = PopupToOriginal(*art, popup, x, y);
    else if (panel && PanelAsking(panel)) {}
    else if (bar) {}
    else if (list) p = ListToOriginal(*art, list, y);
    else if (art && art->medals) {}      // over a medal the game would open its own label; a click anywhere goes back
    else if (panel && art == g_menuArt) {
        // A dragged pin follows the mouse wherever it goes.
        int s = DraggedSlider(*art, panel);
        if (s < 0) s = HdSliderAt(*art, x, y);
        p = s >= 0 ? SliderToOriginal(art->sliders[s], x) : HdToOriginal(*art, x, y);
    }
    x = p.x; y = p.y;
    return true;
}

// The game has no such option: its slider is handled here and kept in the mod's
// settings. The pin goes to the side of the mouse, also while the button is held.
static bool g_enemyViewDragged;

static bool EnemyViewSlider(const HdMenuArt& art, UINT msg, LPARAM lp)
{
    const POINT at = { (short)LOWORD(lp), (short)HIWORD(lp) };
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) g_enemyViewDragged = PtInRect(&art.enemyView, at) != 0;
    if (!g_enemyViewDragged || (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONDBLCLK && msg != WM_MOUSEMOVE && msg != WM_LBUTTONUP)) return false;
    const bool on = at.x < (art.enemyViewPins[0] + art.enemyViewPins[1]) / 2;
    if (on != g_cfg.enemyView) {
        g_cfg.enemyView = on;
        char ini[MAX_PATH];
        sprintf_s(ini, "%s\\" MOD_NAME ".ini", g_dir);
        WritePrivateProfileStringA(MOD_NAME, "RightClickEnemyView", on ? "1" : "0", ini);
    }
    if (msg == WM_LBUTTONUP) g_enemyViewDragged = false;
    return msg != WM_MOUSEMOVE;
}

// The original players' list only scrolls with the keyboard. Here: a bar and the mouse wheel.
static bool g_scrollPressed, g_scrollDragged;
static int g_scrollGrab;    // from the pin's centre to where it was taken

static bool ListScrollMessage(const HdMenuArt& art, uintptr_t list, UINT msg, WPARAM wp, LPARAM lp)
{
    // The game keeps the row being typed in view.
    const bool usable = ScrollUsable(art, list) && !At<uintptr_t>(list, addr::LS_Editing);
    const int first = At<int>(list, addr::LS_First);
    const POINT at = { (short)LOWORD(lp), (short)HIWORD(lp) };
    switch (msg) {
    case WM_MOUSEWHEEL:
        if (usable && !g_scrollDragged) ListScrollTo(list, first + ((short)HIWORD(wp) > 0 ? -1 : 1));
        return true;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        g_scrollDragged = false;
        g_scrollPressed = usable && PtInRect(&art.scroll, at);
        if (!g_scrollPressed) return false;
        const int part = ScrollPartAt(art, list, at.y);
        g_scrollDragged = part == 0;
        g_scrollGrab = at.y - ScrollPinY(art, list);
        if (part) ListScrollTo(list, first + (abs(part) == 2 ? part / 2 : part * At<int>(list, addr::LS_Rows)));
        return true;
    }
    case WM_MOUSEMOVE:
        if (!(wp & MK_LBUTTON)) g_scrollPressed = g_scrollDragged = false;
        if (g_scrollDragged && usable) ListScrollTo(list, ScrollFirstAt(art, list, at.y - g_scrollGrab));
        return false;
    case WM_LBUTTONUP: {
        // Letting go over the names must not choose one.
        const bool pressed = g_scrollPressed;
        g_scrollPressed = g_scrollDragged = false;
        return pressed;
    }
    }
    return false;
}

static bool MenuHdHandleMessage(UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_menuHdActive) {
        uintptr_t mainMenu;
        HdMenuArt* art;
        const uintptr_t panel = CurrentMenuPanel(&mainMenu, &art);
        if (panel && msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && msg != WM_MOUSEWHEEL) {
            const POINT at = PointInArt(*art, mainMenu, POINT{ (short)LOWORD(lp), (short)HIWORD(lp) });
            lp = MAKELPARAM(at.x, at.y);
        }
        if (panel) PopupMouseButton(*art, CurrentPopup(mainMenu, panel), msg, lp);
        if (panel && !CurrentPopup(mainMenu, panel) && !PanelAsking(panel) && BackMessage(*art, msg, lp)) return true;
    }
    if (!g_menuHdActive || !(IsControlsArt(*g_menuArt) || g_menuArt->enemyView.right || g_menuArt->list.right)) { g_enemyViewDragged = false; return false; }
    uintptr_t mainMenu;
    HdMenuArt* art;
    const uintptr_t panel = CurrentMenuPanel(&mainMenu, &art);
    if (!panel || art != g_menuArt || CurrentPopup(mainMenu, panel) || PanelAsking(panel)) return false;
    if (art->list.right) {
        const uintptr_t list = ListObject(panel);
        return list && ListScrollMessage(*art, list, msg, wp, lp);
    }
    return IsControlsArt(*art) ? ControlsHandleMessage(*art, msg, wp, lp) : EnemyViewSlider(*art, msg, lp);
}

// Coverage of a text, kept because the same few are drawn in every frame.
enum TextPlace { TextCentre, TextLeft, TextRight, TextLines };   // Lines: centred, on as many as it needs

static const std::vector<uint8_t>& TextMask(const HdMenuArt& art, const char* text, int w, int h, TextPlace place, int textSize = 0)
{
    if (!textSize) textSize = art.textSize;
    static std::map<std::string, std::vector<uint8_t>> cache;
    if (cache.size() > 200) cache.clear();      // names being typed
    char size[48];
    sprintf_s(size, "|%d|%d|%d|%d", w, h, textSize, (int)place);
    std::vector<uint8_t>& mask = cache[std::string(text) + size];
    if (!mask.empty()) return mask;
    mask.assign((size_t)w * h, 0);
    BITMAPINFO bi = {};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HFONT font = CreateFontA(-textSize, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, art.face);
    if (dc && bmp && font) {
        HGDIOBJ oldBmp = SelectObject(dc, bmp), oldFont = SelectObject(dc, font);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        SetTextCharacterExtra(dc, 2);
        const int len = (int)strlen(text);
        SIZE extent = {};
        GetTextExtentPoint32A(dc, text, len, &extent);
        if (place == TextLines) {
            RECT all = { 0, 0, w, h };
            DrawTextA(dc, text, len, &all, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
            all = { 0, (std::max)(0L, (h - all.bottom) / 2), w, h };
            DrawTextA(dc, text, len, &all, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
        } else {
            const int x = place == TextLeft ? 0 : place == TextRight ? w - extent.cx : (w - extent.cx) / 2;
            TextOutA(dc, x, (h - extent.cy) / 2, text, len);
        }
        GdiFlush();
        for (size_t i = 0; i < mask.size(); i++) mask[i] = (uint8_t)(((uint32_t*)bits)[i] & 0xFF);
        SelectObject(dc, oldBmp); SelectObject(dc, oldFont);
    }
    if (font) DeleteObject(font);
    if (bmp) DeleteObject(bmp);
    if (dc) DeleteDC(dc);
    return mask;
}

// r, g, b in 565 units.
static inline uint16_t Blend565(uint16_t under, int r, int g, int b, int a)
{
    int cr, cg, cb;
    Unpack565(under, cr, cg, cb);
    return (uint16_t)((cr + (r - cr) * a / 255) << 11 | (cg + (g - cg) * a / 255) << 5 | (cb + (b - cb) * a / 255));
}

enum TextInk { InkNormal, InkQuiet, InkDark, InkFaint };    // Quiet: not selected; Dark: on the light strip; Faint: nothing there

// With a small shadow, unless it is dark.
static void DrawMenuText(const HdMenuArt& art, uint16_t* px, int pitch, const RECT& r, const char* text,
                         TextPlace place = TextCentre, TextInk ink = InkNormal, int textSize = 0)
{
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || !text || !*text) return;
    const std::vector<uint8_t>& mask = TextMask(art, text, w, h, place, textSize);
    static const int inks[][3] = { { 28, 56, 25 }, { 24, 47, 19 }, { 3, 5, 1 }, { 14, 28, 11 } };
    const int* c = inks[ink];
    for (int shadow = ink != InkDark; shadow >= 0; shadow--) {
        const int o = shadow * 2;
        for (int y = 0; y < h - o; y++) {
            uint16_t* row = px + (size_t)(r.top + y + o) * pitch + r.left + o;
            for (int x = 0; x < w - o; x++) {
                int a = mask[(size_t)y * w + x];
                if (a) row[x] = shadow ? Blend565(row[x], 1, 2, 1, a * 3 / 4) : Blend565(row[x], c[0], c[1], c[2], a);
            }
        }
    }
}

static void DrawModeLabel(const HdMenuArt& art, uint16_t* px, int pitch, int mode)
{
    const int mw = ModeW(mode), mh = ModeH(mode);
    int g = mw, b = mh;
    while (b) { int t = g % b; g = b; b = t; }
    char text[64];
    sprintf_s(text, "%dx%d  (%d:%d)", mw, mh, mw / g, mh / g);
    DrawMenuText(art, px, pitch, art.label, text);
}

// A picture of a 24-bit bottom-up sheet, given by its top left pixel, with its coverage
// some pixels to the right.
static void DrawSprite(const HdMenuArt& art, uint16_t* px, int pitch, const uint8_t* src, int srcPitch, int coverage,
                       int w, int h, int x0, int y0, int percent = 100)
{
    for (int y = 0; y < h; y++, src -= srcPitch) {
        if (y0 + y < 0 || y0 + y >= art.h) continue;
        uint16_t* row = px + (size_t)(y0 + y) * pitch;
        for (int x = 0; x < w; x++) {
            const uint8_t* c = src + x * 3;
            const int a = c[coverage * 3] * percent / 100, dx = x0 + x;
            if (a && dx >= 0 && dx < art.w) row[dx] = Blend565(row[dx], c[2] >> 3, c[1] >> 2, c[0] >> 3, a);
        }
    }
}

static void DrawThumb(const HdMenuArt& art, uint16_t* px, int pitch, int cx, int cy, bool hot)
{
    const uint8_t* src = &art.thumb[(size_t)(art.thumbH * (hot ? 1 : 2) - 1) * art.thumbPitch];
    DrawSprite(art, px, pitch, src, art.thumbPitch, art.thumbW, art.thumbW, art.thumbH, cx - art.thumbCenter.x, cy - art.thumbCenter.y);
}

static const char* SliderText(uintptr_t slider, int index)
{
    const char** texts = At<const char**>(slider, addr::SL_Texts);
    return texts && index >= 0 && index < At<int>(slider, addr::SL_TextCount) ? texts[index] : nullptr;
}

// Draws a control as in hover.bmp, but not the parts of its neighbours.
static void DrawHighlight(const HdMenuArt& art, uint16_t* px, int pitch, int control)
{
    RECT r = art.controls[control].to;
    InflateRect(&r, kHighlightMargin, kHighlightMargin);
    const RECT screen = { 0, 0, art.w, art.h };
    IntersectRect(&r, &r, &screen);
    // Only what the highlight changes: the background around it may be moving.
    for (int y = r.top; y < r.bottom; y++) {
        const uint16_t* from = &art.hover[(size_t)y * art.w], *plain = &art.normal[(size_t)y * art.w];
        for (int x = r.left; x < r.right; x++)
            if (from[x] != plain[x] && (PtInRect(&art.controls[control].to, POINT{ x, y }) || HdControlAt(art, x, y) < 0)) px[(size_t)y * pitch + x] = from[x];
    }
}

// The game's own lettering has capitals only.
static std::string Capitals(const char* text)
{
    std::string s = text ? text : "";
    CharUpperBuffA(&s[0], (DWORD)s.size());
    return s;
}

// Where a text drawn with TextLeft ends.
static int TextEnd(const HdMenuArt& art, const char* text, int w, int h, int textSize = 0)
{
    if (!*text) return 0;
    const std::vector<uint8_t>& mask = TextMask(art, text, w, h, TextLeft, textSize);
    for (int x = w - 1; x >= 0; x--)
        for (int y = 0; y < h; y++)
            if (mask[(size_t)y * w + x]) return x + 1;
    return 0;
}

static void DrawScrollBar(const HdMenuArt& art, uint16_t* px, int pitch, uintptr_t list, POINT mouse)
{
    const int w = art.scroll.right - art.scroll.left, h = art.scroll.bottom - art.scroll.top;
    const bool usable = ScrollUsable(art, list);
    auto draw = [&](bool hot, int y, int height) {
        const uint8_t* src = &art.bar[(size_t)((hot ? h : h * 2) - 1 - y) * art.barPitch];
        DrawSprite(art, px, pitch, src, art.barPitch, w, w, height, art.scroll.left, art.scroll.top + y, usable ? 100 : 35);
    };
    const int part = PtInRect(&art.scroll, mouse) ? ScrollPartAt(art, list, mouse.y) : 1;
    draw(false, 0, h);
    if (!usable) return;
    if (!g_scrollDragged && abs(part) == 2) draw(true, part < 0 ? 0 : h - w, w);
    DrawThumb(art, px, pitch, (art.scroll.left + art.scroll.right) / 2, ScrollPinY(art, list), g_scrollDragged || part == 0);
}

// The game takes letters while the name, in its own font, fits in the narrow list it had.
// Here they are taken while the name fits in this one. Typing over the old name always is.
static void LimitName(const HdMenuArt& art, uintptr_t editor, const std::string& name, int w, int h)
{
    const bool room = At<uint8_t>(editor, addr::ED_Replacing) || TextEnd(art, (name + "W").c_str(), w + art.textSize * 2, h) <= w;
    At<int>(editor, addr::ED_MaxWidth) = room ? 0x7FFF : 0;
}

static RECT ListRow(const HdMenuArt& art, uintptr_t list, int row)
{
    const int rows = At<int>(list, addr::LS_Rows), height = art.list.bottom - art.list.top;
    return { art.listName, art.list.top + row * height / rows,
             art.listNumber - (art.scroll.right - art.scroll.left), art.list.top + (row + 1) * height / rows };
}

// Calls draw(item, place of its text, selected) for the rows in view, over the strip of the selected one.
template <typename F>
static void DrawRows(const HdMenuArt& art, uint16_t* px, int pitch, uintptr_t list, uintptr_t itemVt, F draw)
{
    ListScrollTo(list, At<int>(list, addr::LS_First));     // the game leaves a gap when players are deleted
    const int rows = At<int>(list, addr::LS_Rows), first = At<int>(list, addr::LS_First), selected = At<int>(list, addr::LS_Selected);
    const uintptr_t nodes = list + addr::LS_Nodes;
    int i = 0;
    for (uintptr_t n = At<uintptr_t>(nodes, 4); n && n != nodes && i < first + rows; n = At<uintptr_t>(n, 4), i++) {
        const uintptr_t item = At<uintptr_t>(n, 8);
        if (i < first || !item || *(uintptr_t*)item != itemVt) continue;
        const RECT r = ListRow(art, list, i - first);
        if (i == selected) {
            const int top = (r.top + r.bottom - art.rowH) / 2, w = art.scroll.right ? (std::min)(art.rowW, (int)(art.scroll.left - art.list.left)) : art.rowW;
            for (int y = (std::max)(0, -top); y < art.rowH && top + y < art.h; y++)
                memcpy(px + (size_t)(top + y) * pitch + art.list.left, &art.row[(size_t)y * art.rowW], w * 2);
        }
        draw(item, r, i == selected);
    }
}

static void DrawTextCursor(const HdMenuArt& art, uint16_t* px, int pitch, const RECT& r, uintptr_t editor, const std::string& text, bool dark)
{
    if (!At<uint8_t>(editor, addr::ED_CursorVisible)) return;
    const std::string before = text.substr(0, (std::max)(0, At<int>(editor, addr::ED_Cursor)));
    const int spaces = (int)(before.size() - (before.find_last_not_of(' ') + 1));
    const int x0 = r.left + TextEnd(art, before.c_str(), r.right - r.left, r.bottom - r.top) + 3 + spaces * art.textSize / 3;
    const int y0 = (r.top + r.bottom + art.textSize) / 2 - 4;
    for (int y = y0; y < y0 + 3; y++)
        for (int x = x0; x < (std::min)(x0 + art.textSize / 2, (int)r.right); x++) px[(size_t)y * pitch + x] = dark ? 3 << 11 | 5 << 5 | 1 : 0xFFFF;
}

// The players, as the game's own list has them; the name being typed comes from its editor.
static void DrawPlayers(const HdMenuArt& art, uint16_t* px, int pitch, uintptr_t list, POINT mouse)
{
    const uintptr_t editing = At<uintptr_t>(list, addr::LS_Editing);
    DrawRows(art, px, pitch, list, addr::VT_PlayerItem, [&](uintptr_t item, RECT r, bool selected) {
        const TextInk ink = selected ? InkDark : InkQuiet;
        const RECT row = r;
        char number[16];
        sprintf_s(number, "(%d)", At<int>(item, addr::PI_Number));
        DrawMenuText(art, px, pitch, r, number, TextRight, ink);
        r.right -= TextEnd(art, number, r.right - r.left, r.bottom - r.top) + art.textSize / 2;
        const uintptr_t editor = item == editing ? At<uintptr_t>(item, addr::PI_Editor) : 0;
        const std::string name = Capitals(editor ? At<const char*>(editor, addr::ED_Text) : At<const char*>(item, addr::PI_Name));
        DrawMenuText(art, px, pitch, r, name.c_str(), TextLeft, ink);
        if (!editor) return;
        LimitName(art, editor, name, r.right - r.left, r.bottom - r.top);
        r.right = row.right;
        DrawTextCursor(art, px, pitch, r, editor, name, selected);
    });
    DrawScrollBar(art, px, pitch, list, mouse);
}

// Without the game's colour codes: a tab and three digits.
static std::string PlainText(const char* text)
{
    std::string s;
    for (const char* p = text ? text : ""; *p; p++) {
        if (*p == '\t' && p[1] && p[2] && p[3]) p += 3;
        else if (*p != '\t') s += *p;
    }
    return Capitals(s.c_str());
}

// The size at which a text fits: the screen's, or a smaller one.
static int FitText(const HdMenuArt& art, const char* text, int w, int h)
{
    int size = art.textSize;
    while (size > 16 && TextEnd(art, text, w + art.textSize, h, size) > w) size -= 2;
    return size;
}

static uintptr_t ListItem(uintptr_t list, int index)
{
    const uintptr_t nodes = list + addr::LS_Nodes;
    for (uintptr_t n = At<uintptr_t>(nodes, 4); index >= 0 && n && n != nodes; n = At<uintptr_t>(n, 4))
        if (!index--) return At<uintptr_t>(n, 8);
    return 0;
}

// The insignia opens the results of the selected mission, once it has any (0x7c3dc0).
static bool HasResults(uintptr_t panel, uintptr_t list)
{
    const uintptr_t item = ListItem(list, At<int>(list, addr::LS_Selected));
    const int level = At<int>(panel, addr::MS_Level);
    if (!item || *(uintptr_t*)item != addr::VT_MissionItem || level < 0 || level >= kLevels) return false;
    const int state = At<int>(item, addr::MI_State + level * 4);
    return state != 0 && state != 2 && At<int>(item, addr::MI_Points + level * 4) > 0;
}

static void DrawInsignia(const HdMenuArt& art, uint16_t* px, int pitch, int rank, bool hot)
{
    if (rank < 1 || rank > kRanks) return;
    const int w = art.insignia.right - art.insignia.left, h = art.insignia.bottom - art.insignia.top;
    const int above = (rank - 1 + (hot ? kRanks : 0)) * h;
    const uint8_t* src = &art.ranks[(size_t)(h * kRanks * 2 - 1 - above) * art.ranksPitch];
    DrawSprite(art, px, pitch, src, art.ranksPitch, w, w, h, art.insignia.left, art.insignia.top);
}

static void DrawMissions(const HdMenuArt& art, uint16_t* px, int pitch, uintptr_t panel, uintptr_t list, POINT mouse)
{
    const int level = At<int>(panel, addr::MS_Level);
    if (level >= 0 && level < kLevels) DrawHighlight(art, px, pitch, art.level + level);
    DrawRows(art, px, pitch, list, addr::VT_MissionItem, [&](uintptr_t item, const RECT& r, bool selected) {
        const char* name = At<const char*>(item, addr::MI_Name);
        DrawMenuText(art, px, pitch, r, PlainText(name ? name : At<const char*>(item, addr::MI_File)).c_str(), TextLeft, selected ? InkDark : InkQuiet);
    });
    DrawScrollBar(art, px, pitch, list, mouse);

    const uintptr_t keys = At<uintptr_t>(panel, addr::MS_Key), item = keys ? ListItem(keys, 0) : 0;
    const uintptr_t editor = item && *(uintptr_t*)item == addr::VT_KeyItem && At<uintptr_t>(keys, addr::LS_Editing) ? At<uintptr_t>(item, addr::PI_Editor) : 0;
    if (editor) {
        const std::string key = Capitals(At<const char*>(editor, addr::ED_Text));
        DrawMenuText(art, px, pitch, art.key, key.c_str(), TextLeft);
        DrawTextCursor(art, px, pitch, art.key, editor, key, false);
    }

    void* players = *(void**)addr::G_Players;
    void* player = players ? ((void*(__thiscall*)(void*))addr::CurrentPlayer)(players) : nullptr;
    if (!player) return;
    const std::string name = Capitals(At<const char*>((uintptr_t)player, addr::PL_Name));
    const RECT& n = art.playerName;
    DrawMenuText(art, px, pitch, n, name.c_str(), TextLeft, InkNormal, FitText(art, name.c_str(), n.right - n.left, n.bottom - n.top));
    const int rank = ((int(__thiscall*)(void*))addr::PlayerRank)(player);
    if (rank <= 0) return;
    DrawMenuText(art, px, pitch, art.rankName, PlainText(((const char*(__cdecl*)(int))addr::RankName)(rank)).c_str());
    DrawInsignia(art, px, pitch, rank, HasResults(panel, list) && HdControlAt(art, mouse.x, mouse.y) == art.rank);
}

// Load Game and Save Game; there the name being typed comes from its editor.
static void DrawSaves(const HdMenuArt& art, uint16_t* px, int pitch, uintptr_t list, uintptr_t itemVt)
{
    const uintptr_t editing = At<uintptr_t>(list, addr::LS_Editing);
    DrawRows(art, px, pitch, list, itemVt, [&](uintptr_t item, RECT r, bool selected) {
        const bool used = At<uint8_t>(item, addr::SI_Used) != 0;
        const TextInk ink = selected ? InkDark : used ? InkQuiet : InkFaint;
        const uintptr_t editor = item == editing ? At<uintptr_t>(item, addr::PI_Editor) : 0;
        const std::string name = editor ? Capitals(At<const char*>(editor, addr::ED_Text)) : PlainText(At<const char*>(item, addr::SI_Name));
        const RECT row = r;
        r.right = art.saveDate - art.textSize / 2;
        if (editor) {
            DrawMenuText(art, px, pitch, r, name.c_str(), TextLeft, ink);
            LimitName(art, editor, name, r.right - r.left, r.bottom - r.top);
            DrawTextCursor(art, px, pitch, r, editor, name, selected);
        }
        else if (used) {
            DrawMenuText(art, px, pitch, r, name.c_str(), TextLeft, ink, FitText(art, name.c_str(), r.right - r.left, r.bottom - r.top));
            r.left = art.saveDate; r.right = art.saveTime;
            DrawMenuText(art, px, pitch, r, PlainText(At<const char*>(item, addr::SI_Date)).c_str(), TextLeft, ink);
            r.left = art.saveTime; r.right = row.right;
            DrawMenuText(art, px, pitch, r, PlainText(At<const char*>(item, addr::SI_Time)).c_str(), TextLeft, ink);
            char slot[16];
            sprintf_s(slot, "[%2d]", At<int>(item, addr::SI_Slot));
            DrawMenuText(art, px, pitch, r, slot, TextRight, ink);
        }
        else DrawMenuText(art, px, pitch, r, name.c_str(), TextLeft, ink);
    });
}

// Those won, and the name of the mission of the one under the mouse.
static void DrawMedals(const HdMenuArt& art, uint16_t* px, int pitch, POINT mouse)
{
    for (int i = 0; i < kMedals; i++)
        if (At<uint8_t>(addr::G_Medals, i * addr::MD_Size + addr::MD_Won)) DrawHighlight(art, px, pitch, i);
    const int over = HdControlAt(art, mouse.x, mouse.y);
    const std::string name = over < 0 ? "" : PlainText(At<const char*>(addr::G_Medals, over * addr::MD_Size + addr::MD_Name));
    if (name.empty()) return;
    const RECT& medal = art.controls[over].to;
    const int h = art.textSize * 3 / 2, edge = art.w / 24;     // the board's frame
    const int w = (std::min)(TextEnd(art, name.c_str(), art.w, h) + art.textSize, art.w - edge * 2);
    const int x = (std::max)(edge, (std::min)((int)(medal.left + medal.right - w) / 2, art.w - edge - w));
    const RECT box = { x, medal.bottom - h, x + w, medal.bottom };
    for (int y = (std::max)(0, (int)box.top); y < box.bottom; y++)
        for (int bx = box.left; bx < box.right; bx++) px[(size_t)y * pitch + bx] = Blend565(px[(size_t)y * pitch + bx], 2, 4, 2, 210);
    if (box.top >= 0) DrawMenuText(art, px, pitch, box, name.c_str());
}

// How the mission went: up to five medals for each thing, dashes for none.
static void DrawResults(const HdMenuArt& art, uint16_t* px, int pitch)
{
    static const int rows[] = { 0xe0, 0xe4, 0xec, 0xf0, 0xf4, 0xe8, 0xf8, 0xfc, 0x100 };   // top to bottom
    const uintptr_t score = Score();
    if (!score) return;
    for (int i = 0; i < 9; i++) {
        const int count = At<int>(score, rows[i]), y = art.scoreY + i * art.scoreRowH;
        if (count < 1 || count > 5) {
            const int x = art.scoreX - art.medalW / 2;
            const RECT r = { x, y - art.textSize, x + art.scoreStep * 2, y + art.textSize };
            if (y >= art.textSize && r.right <= art.w && r.bottom <= art.h) DrawMenuText(art, px, pitch, r, "---", TextLeft, InkQuiet);
        }
        else for (int n = 0; n < count; n++)
            DrawSprite(art, px, pitch, &art.medal[(size_t)(art.medalH - 1) * art.medalPitch], art.medalPitch, art.medalW, art.medalW, art.medalH,
                       art.scoreX + n * art.scoreStep - art.medalW / 2, y - art.medalH / 2);
    }
    const int level = ((int(__cdecl*)())addr::LevelNumber)();
    const char* const facts[] = { &At<char>(score, addr::SC_Time), ((const char*(__cdecl*)(int))addr::LevelName)(level),
                                  &At<char>(score, addr::SC_Loaded), At<const char*>(score, addr::SC_Key) };
    for (int i = 0; i < 4; i++) DrawMenuText(art, px, pitch, art.facts[i], PlainText(facts[i]).c_str(), TextLeft);

    void* players = *(void**)addr::G_Players;
    void* player = players ? ((void*(__thiscall*)(void*))addr::CurrentPlayer)(players) : nullptr;
    if (!player) return;
    const int rank = ((int(__thiscall*)(void*))addr::PlayerRank)(player);
    if (rank <= ((int(__thiscall*)(void*))addr::PreviousRank)(player)) return;
    std::string promoted = PlainText(((const char*(__thiscall*)(void*, uint32_t, int))addr::GameText)(*(void**)addr::G_Texts, 'PROM', 0));
    while (!promoted.empty() && (promoted.back() == ':' || promoted.back() == ' ')) promoted.pop_back();     // the English text has its own
    DrawMenuText(art, px, pitch, art.promotion, (promoted + ": " + PlainText(((const char*(__cdecl*)(int))addr::RankName)(rank))).c_str());
}

static void DrawPopup(const HdMenuArt& screen, uint16_t* px, int pitch, uintptr_t popup, POINT mouse)
{
    const HdMenuArt& box = *PopupArt(popup);
    for (int y = 0; y < screen.h; y++)
        for (int x = 0; x < screen.w; x++) {
            uint16_t& p = px[(size_t)y * pitch + x];
            p = (uint16_t)((p >> 1) & 0x7BEF);
        }
    const POINT o = PopupOrigin(screen, box);
    const int hot = HdControlAt(box, mouse.x - o.x, mouse.y - o.y);
    px += (size_t)o.y * pitch + o.x;
    for (int y = 0; y < box.h; y++)
        for (int x = 0; x < box.w; x++)
            if (const uint16_t c = box.normal[(size_t)y * box.w + x]) px[(size_t)y * pitch + x] = c;
    if (hot >= 0) DrawHighlight(box, px, pitch, hot);
    DrawMenuText(box, px, pitch, box.message, Capitals(PopupQuestion(popup)).c_str(), TextLines);
}

// `from` over all of `to`, when a mission has another resolution.
static void StretchPicture(const uint16_t* from, int fw, int fh, uint16_t* to, int pitch, int w, int h)
{
    auto mix = [](uint32_t a, uint32_t b, uint32_t k) { return ((a * (32 - k) + b * k) >> 5) & 0x07E0F81F; };
    auto wide = [](uint32_t c) { return (c | c << 16) & 0x07E0F81F; };
    auto place = [](int i, int n, int size, int* first) {     // in 1/32 of a pixel
        const int at = (std::max)(0, (std::min)((int)(((long long)i * 2 + 1) * size * 16 / n) - 16, (size - 1) * 32));
        *first = (std::min)(at / 32, size - 2);
        return (uint32_t)(at - *first * 32);
    };
    std::vector<int> column(w);
    std::vector<uint32_t> part(w);
    for (int x = 0; x < w; x++) part[x] = place(x, w, fw, &column[x]);
    for (int y = 0; y < h; y++) {
        int top;
        const uint32_t down = place(y, h, fh, &top);
        const uint16_t* a = from + (size_t)top * fw, *b = a + fw;
        uint16_t* out = to + (size_t)y * pitch;
        for (int x = 0; x < w; x++) {
            const int c = column[x];
            const uint32_t p = mix(mix(wide(a[c]), wide(a[c + 1]), part[x]), mix(wide(b[c]), wide(b[c + 1]), part[x]), down);
            out[x] = (uint16_t)(p | p >> 16);
        }
    }
}

// Covers what the game drew in the 640x480 corner with the finished screen.
static void MenuHdComposite(void* canvas)
{
    if (!g_menuHdActive || !canvas) return;
    uintptr_t mainMenu, surf = *(uintptr_t*)canvas;
    HdMenuArt* current;
    uintptr_t panel = CurrentMenuPanel(&mainMenu, &current);
    if (!panel || current != g_menuArt) return;
    const HdMenuArt& art = *current;
    const int screenW = surf ? At<int>(surf, 0x10) : 0, screenH = surf ? At<int>(surf, 0x14) : 0;
    const bool fits = screenW == art.w && screenH == art.h;
    if (!surf || (!fits && !IsMissionMenu(mainMenu))) return;
    // The game's own cursor position may be the translated one: ask Windows.
    POINT mouse = { -1, -1 };
    if ((*(BOOL(WINAPI**)(POINT*))addr::IAT_GetCursorPos)(&mouse) && g_gameWnd) ScreenToClient(g_gameWnd, &mouse);
    mouse = PointInArt(art, mainMenu, mouse);
    static std::vector<uint16_t> picture;
    int pitch, screenPitch;
    uint16_t* const screen = LockSurface(surf, &screenPitch);
    if (!screen) return;
    uint16_t* px = screen;
    pitch = screenPitch;
    if (!fits) { picture.resize((size_t)art.w * art.h); px = picture.data(); pitch = art.w; }
    for (int y = 0; y < art.h; y++) memcpy(px + (size_t)y * pitch, &art.normal[(size_t)y * art.w], art.w * 2);
    const uintptr_t anim = art.animParts.empty() ? 0 : At<uintptr_t>(mainMenu, addr::MM_Anim);
    if (anim && At<uint8_t>(anim, 0) && At<uint32_t>(anim, addr::AN_PartCount) == art.animParts.size()) {
        const uintptr_t parts = At<uintptr_t>(anim, addr::AN_Parts);
        for (size_t i = 0; i < art.animParts.size(); i++) {
            const HdAnimPart& part = art.animParts[i];
            const float time = At<float>(parts + i * addr::AN_PartSize, addr::AN_Time);
            DrawAnimPart(art, part, AnimFrame(time, (int)part.frames.size()), px, pitch);
        }
    }
    const bool controls = IsControlsArt(art);
    if (controls) ControlsDrawTab(px, pitch);
    const uintptr_t popup = CurrentPopup(mainMenu, panel);
    const bool blocked = MenuBlocksGame() || popup || PanelAsking(panel);
    const int dragged = DraggedSlider(art, panel);
    int hot = blocked || dragged >= 0 ? -1 : HdControlAt(art, mouse.x, mouse.y);
    if (hot >= 0 && !art.medals && !(controls && hot == ControlsTab())) DrawHighlight(art, px, pitch, hot);
    if (controls) ControlsDrawKeys(art, px, pitch, blocked ? POINT{ -1, -1 } : mouse);
    if (art.label.right) DrawModeLabel(art, px, pitch, At<int>(panel, addr::OP_Mode));
    if (art.result.right) {
        // The game takes this text from the same list as the performance slider's.
        uintptr_t perf = SliderObject(panel, addr::GP_Performance);
        if (perf) DrawMenuText(art, px, pitch, art.result, SliderText(perf, At<int>(*(uintptr_t*)addr::G_Juego, addr::J_PerfResult) - 1));
    }
    const int hotSlider = blocked ? -1 : dragged >= 0 ? dragged : HdSliderAt(art, mouse.x, mouse.y);
    for (size_t i = 0; i < art.sliders.size(); i++) {
        const HdSlider& s = art.sliders[i];
        uintptr_t obj = SliderObject(panel, s.field);
        if (!obj) continue;
        const int lo = At<int>(obj, addr::SL_Min), hi = At<int>(obj, addr::SL_Max), v = At<int>(obj, addr::SL_Value);
        double ox = s.fromX0 + At<int>(obj, addr::SL_PinStart);
        if (hi > lo) ox += (double)At<int>(obj, addr::SL_PinTravel) * (v - lo) / (hi - lo);
        DrawThumb(art, px, pitch, SliderFromOriginal(s, ox), (s.to.top + s.to.bottom) / 2, (int)i == hotSlider);
        if (s.value.right) DrawMenuText(art, px, pitch, s.value, SliderText(obj, v));
    }
    if (art.enemyView.right)
        DrawThumb(art, px, pitch, art.enemyViewPins[g_cfg.enemyView ? 0 : 1], (art.enemyView.top + art.enemyView.bottom) / 2,
                  g_enemyViewDragged || (!blocked && dragged < 0 && PtInRect(&art.enemyView, mouse)));
    const uintptr_t list = art.list.right ? ListObject(panel) : 0;
    const POINT over = blocked ? POINT{ -1, -1 } : mouse;
    if (list && art.level >= 0) DrawMissions(art, px, pitch, panel, list, over);
    else if (list && art.saveDate) DrawSaves(art, px, pitch, list, *(uintptr_t*)panel == addr::VT_SavesPanel ? addr::VT_SaveItem : addr::VT_SaveGameItem);
    else if (list) DrawPlayers(art, px, pitch, list, over);
    if (art.medals) DrawMedals(art, px, pitch, over);
    if (art.medalW) DrawResults(art, px, pitch);
    if (&art == &g_photoArt) DrawPhoto(px, pitch);
    if (art.notice.right) DrawMenuText(art, px, pitch, art.notice, PlainText(At<const char*>(mainMenu, addr::NT_Text)).c_str(), TextLines);
    DrawBack(art, px, pitch, over);
    if (popup) DrawPopup(art, px, pitch, popup, MenuBlocksGame() ? POINT{ -1, -1 } : mouse);
    if (!fits) StretchPicture(px, art.w, art.h, screen, screenPitch, screenW, screenH);
    UnlockSurface(surf);
    if (!MenuBlocksGame()) DrawRealCursor(canvas);
}
