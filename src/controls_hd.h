// Redesigned Configure Controls screen (Steam): the actions of one commando at a
// time, each with its key. The game's own panel stays open underneath, but it only
// knows single letters, so this screen reads and writes the key mapping itself, with
// key_presets.h. The game loads the file again when the panel closes.
//
// Added to the pack of menu_hd.h, in hd\controls\:
//   tab0.bmp ..   what changes with the tab, without the keys
//   caps.bmp      key caps A..Z and ?: colour | coverage; rows: plain, with ALT, and
//                 both highlighted
//   layout.ini    control0..: the tabs, the three presets, Reset; [tabT.N]: the actions
constexpr size_t MaxActionsPerKey = 20;    // fixed list in the game

enum KeyChange { KeyChanged, KeySwapped, KeyReserved, KeyFull };

// Gives the actions another key. Whatever already uses it and can be needed by the
// same commando gets the old key, and so on until nobody has two actions on a key.
// Owners: a bit per commando; an action without an entry could be anybody's.
static KeyChange ChangeKey(KeyMap& map, const std::vector<std::string>& actions, int to,
                           const std::map<std::string, unsigned>& owners, unsigned everybody)
{
    const int from = ActionKey(map, actions[0]);
    if (from == to) return KeyChanged;
    // The two letters some indicators share with buttons (O, I) are not taken.
    for (const KeyBinding& b : map.bindings)
        if (KeyOf(b) == to && !IsButtonAction(b.action) && ((to & KeyAlt) || !b.action.compare(0, 7, "SCROLL_"))) return KeyReserved;
    KeyMap m = map;
    auto ownersOf = [&](const std::string& a) {
        auto i = owners.find(a);
        return i == owners.end() ? everybody : i->second;
    };
    std::map<std::string, int> moved;
    for (const std::string& a : actions) moved[a] = to;
    bool swapped = false;
    for (bool again = from != 0; again; ) {
        again = false;
        for (const KeyBinding& b : m.bindings) {
            const int key = KeyOf(b);
            if ((key != to && key != from) || !IsButtonAction(b.action) || moved.count(b.action)) continue;
            for (const auto& other : moved) {
                if (other.second != key || !(ownersOf(other.first) & ownersOf(b.action))) continue;
                moved[b.action] = key == to ? from : to;
                again = swapped = true;
                break;
            }
        }
    }
    std::map<std::string, size_t> perKey;
    for (KeyBinding& b : m.bindings) {
        auto i = moved.find(b.action);
        if (i != moved.end()) SetKey(m, b, i->second);
        if (++perKey[b.keys.back()] > MaxActionsPerKey) return KeyFull;
    }
    map = m;
    return swapped ? KeySwapped : KeyChanged;
}

static std::string KeyName(int key) { return std::string(key & KeyAlt ? "ALT+" : "") + (char)(key & 0xFF); }

// ---------------------------------------------------------------------------
// The screen
// ---------------------------------------------------------------------------
constexpr int ControlTabs = 10, AlliedTab = 9;
constexpr int ControlPreset0 = ControlTabs, ControlReset = ControlTabs + PresetCount;
constexpr int CapColumns = 27, CapWaiting = 26;

struct HdAction { RECT to; POINT cap; std::string name; std::vector<std::string> ids; };
struct ControlsScreen {
    bool tried = false, ready = false;
    RECT area = {}, message = {};
    int cell = 0;
    int pins[PresetCount + 1] = {}; // slider of the presets: x of each, y
    std::vector<HdAction> tabs[ControlTabs];
    std::map<std::string, unsigned> owners;
    std::vector<uint8_t> caps;
    int capsPitch = 0;
    KeyMap defaults;
    // Of the open screen.
    bool open = false, changed = false;
    KeyMap map;
    int tab = 0, waiting = -1;
    int dragged = -1;               // preset under the held pin
    int shownTab = -1;              // the one in tabPixels
    std::vector<uint16_t> tabPixels;
    int swallowKeyUp = 0;
    std::string text;
};
static ControlsScreen g_controls;
static const unsigned kEverybody = ((1u << ControlTabs) - 1) & ~(1u << AlliedTab);

static bool LoadControlsLayout(const char* ini, const HdMenuArt& art, ControlsScreen& c)
{
    const RECT screen = { 0, 0, art.w, art.h };
    auto inside = [&](const RECT& r) { RECT u; return r.left < r.right && r.top < r.bottom && UnionRect(&u, &r, &screen) && EqualRect(&u, &screen); };
    if (art.controls.size() != ControlReset + 1 || !ReadRect(ini, "keys", "area", &c.area) || !inside(c.area) ||
        !ReadRect(ini, "keys", "message", &c.message) || !inside(c.message) ||
        !ReadInts(ini, "keys", "cell", &c.cell, 1) || c.cell < 8 || c.cell > 256) return false;
    char key[16], s[512];
    if (!art.thumbW || !ReadInts(ini, "keys", "pins", c.pins, PresetCount + 1)) return false;
    for (int t = 0; t < ControlTabs; t++) {
        c.tabs[t].clear();
        for (int n = 0; ; n++) {
            HdAction a = {};
            int cap[2];
            sprintf_s(key, "tab%d.%d", t, n);
            if (!ReadRect(ini, key, "to", &a.to)) break;
            if (!inside(a.to) || !ReadInts(ini, key, "cap", cap, 2)) return false;
            a.cap = { cap[0], cap[1] };
            GetPrivateProfileStringA(key, "name", "", s, sizeof(s), ini);
            a.name = s;
            GetPrivateProfileStringA(key, "actions", "", s, sizeof(s), ini);
            char* next = nullptr;
            for (char* id = strtok_s(s, " ", &next); id; id = strtok_s(nullptr, " ", &next)) {
                a.ids.push_back(id);
                c.owners[id] |= t == 0 ? kEverybody : 1u << t;
            }
            if (a.ids.empty()) return false;
            c.tabs[t].push_back(a);
        }
        if (c.tabs[t].empty()) return false;
    }
    return true;
}

static bool ControlsReady(const HdMenuArt& art)
{
    ControlsScreen& c = g_controls;
    if (c.tried) return c.ready;
    c.tried = true;
    const std::string dir = std::string(g_modDir) + "\\hd\\" + art.dir + "\\";
    if (!LoadControlsLayout((dir + "layout.ini").c_str(), art, c)) { Log("HD menu: invalid %slayout.ini\n", dir.c_str()); return false; }
    if (!GameDefaultKeys(c.defaults)) { Log("HD menu: no default keys\n"); return false; }
    if (!ReadBitmap24((dir + "caps.bmp").c_str(), c.cell * CapColumns * 2, c.cell * 4, c.caps, &c.capsPitch)) return false;
    return c.ready = true;
}

static bool ControlsShowTab(ControlsScreen& c)
{
    if (c.shownTab == c.tab) return true;
    char path[MAX_PATH];
    sprintf_s(path, "%s\\hd\\controls\\tab%d.bmp", g_modDir, c.tab);
    if (!LoadMenuBitmap(path, c.area.right - c.area.left, c.area.bottom - c.area.top, c.tabPixels)) return false;
    c.shownTab = c.tab;
    return true;
}

static void ControlsOpen()
{
    ControlsScreen& c = g_controls;
    if (c.open) return;
    if (!ReadKeyMap(KeyMapPath(), c.map)) c.map = c.defaults;
    c.open = true;
    c.changed = false;
    c.waiting = c.dragged = -1;
    c.swallowKeyUp = 0;
    c.text.clear();
}

static void ControlsLoadPreset(ControlsScreen& c, int preset)
{
    c.map = MakePreset(c.defaults, preset);
    c.changed = true;
}

static int PresetAt(const ControlsScreen& c, int x)
{
    int p = 0;
    for (int i = 1; i < PresetCount; i++) if (abs(x - c.pins[i]) < abs(x - c.pins[p])) p = i;
    return p;
}

static void ControlsClick(const HdMenuArt& art, int x, int y)
{
    ControlsScreen& c = g_controls;
    c.waiting = -1;
    c.text.clear();
    const int i = HdControlAt(art, x, y);
    if (i >= 0 && i < ControlTabs) c.tab = i;
    else if (i == ControlReset) { ControlsLoadPreset(c, KeyMapPreset(c.map)); c.text = "KEYS RESET"; }
    else if (i >= ControlPreset0) c.dragged = PresetAt(c, x);
    else for (size_t n = 0; n < c.tabs[c.tab].size(); n++)
        if (PtInRect(&c.tabs[c.tab][n].to, POINT{ x, y })) c.waiting = (int)n;
}

static void ControlsPressKey(int vk, bool alt)
{
    ControlsScreen& c = g_controls;
    if (vk == VK_ESCAPE) { c.waiting = -1; c.text.clear(); return; }
    if (vk < 'A' || vk > 'Z') { c.text = "USE A LETTER, OR ALT AND A LETTER"; return; }
    const HdAction& a = c.tabs[c.tab][c.waiting];
    const int key = vk | (alt ? KeyAlt : 0), old = ActionKey(c.map, a.ids[0]);
    const KeyChange r = ChangeKey(c.map, a.ids, key, c.owners, c.tab == AlliedTab ? 1u << AlliedTab : kEverybody);
    if (r == KeyReserved) { c.text = KeyName(key) + (alt ? " IS USED BY THE GAME" : " MOVES THE CAMERA"); return; }
    if (r == KeyFull) { c.text = KeyName(key) + " HAS TOO MANY ACTIONS"; return; }
    c.changed |= old != key;
    c.waiting = -1;
    c.text = r == KeySwapped ? KeyName(key) + " AND " + KeyName(old) + " CHANGED PLACES" : "";
}

// Window messages while the screen is shown. True: not for the game.
static bool ControlsHandleMessage(const HdMenuArt& art, UINT msg, WPARAM wp, LPARAM lp)
{
    ControlsScreen& c = g_controls;
    if (!c.open) return false;
    switch (msg) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        ControlsClick(art, (short)LOWORD(lp), (short)HIWORD(lp));
        return true;
    case WM_MOUSEMOVE:
        if (c.dragged >= 0) c.dragged = wp & MK_LBUTTON ? PresetAt(c, (short)LOWORD(lp)) : -1;
        return false;
    case WM_LBUTTONUP:
        // Only when the pin is let go: passing over a preset, or choosing the one in
        // use again, must not undo the player's own keys.
        if (c.dragged >= 0 && c.dragged != KeyMapPreset(c.map)) ControlsLoadPreset(c, c.dragged);
        c.dragged = -1;
        return true;
    case WM_MOUSEWHEEL:
        return true;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
        if (c.waiting < 0) return false;           // the game goes back to the previous screen
        c.waiting = -1;
        c.text.clear();
        c.swallowKeyUp = VK_RBUTTON;
        return true;
    case WM_RBUTTONUP:
        if (c.swallowKeyUp != VK_RBUTTON) return false;
        c.swallowKeyUp = 0;
        return true;
    case WM_CHAR: case WM_SYSCHAR:
        return true;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        const int vk = (int)wp;
        const bool alt = msg == WM_SYSKEYDOWN;
        if (alt && (vk == VK_F4 || vk == VK_RETURN || vk == VK_TAB)) return false;
        if (c.waiting < 0) return vk != VK_ESCAPE;
        if (lp & (1 << 30)) return true;           // held down
        if (vk == VK_MENU || vk == VK_SHIFT || vk == VK_CONTROL) return true;
        c.swallowKeyUp = vk;
        ControlsPressKey(vk, alt);
        return true;
    }
    case WM_KEYUP: case WM_SYSKEYUP:
        // The game leaves the screen when Esc is released.
        if (wp != VK_ESCAPE) return true;
        if (c.swallowKeyUp != VK_ESCAPE) return false;
        c.swallowKeyUp = 0;
        return true;
    }
    return false;
}

static int ControlsTab() { return g_controls.tab; }

static void ControlsDrawTab(uint16_t* px, int pitch)
{
    ControlsScreen& c = g_controls;
    if (!ControlsShowTab(c)) return;
    const int w = c.area.right - c.area.left;
    for (int y = c.area.top; y < c.area.bottom; y++)
        memcpy(px + (size_t)y * pitch + c.area.left, &c.tabPixels[(size_t)(y - c.area.top) * w], w * 2);
}

static void DrawCap(const HdMenuArt& art, uint16_t* px, int pitch, int column, int row, POINT at)
{
    const ControlsScreen& c = g_controls;
    DrawSprite(art, px, pitch, &c.caps[(size_t)(c.cell * (4 - row) - 1) * c.capsPitch + column * c.cell * 3], c.capsPitch,
               CapColumns * c.cell, c.cell, c.cell, at.x - c.cell / 2, at.y - c.cell / 2);
}

static void ControlsDrawKeys(const HdMenuArt& art, uint16_t* px, int pitch, POINT mouse)
{
    ControlsScreen& c = g_controls;
    const int preset = c.dragged >= 0 ? c.dragged : KeyMapPreset(c.map), under = HdControlAt(art, mouse.x, mouse.y);
    DrawHighlight(art, px, pitch, ControlPreset0 + preset);
    DrawThumb(art, px, pitch, c.pins[preset], c.pins[PresetCount], c.dragged >= 0 || (under >= ControlPreset0 && under < ControlReset));
    for (size_t i = 0; i < c.tabs[c.tab].size(); i++) {
        const HdAction& a = c.tabs[c.tab][i];
        const bool waiting = (int)i == c.waiting, hot = waiting || PtInRect(&a.to, mouse);
        // Lights up the icon and the lettering; the dark background hardly changes.
        if (hot) for (int y = a.to.top; y < a.to.bottom; y++) {
            uint16_t* row = px + (size_t)y * pitch;
            for (int x = a.to.left; x < a.to.right; x++) {
                int r, g, b;
                Unpack565(row[x], r, g, b);
                const int gain = 256 + (std::max)(0, r * 2 + g + b * 2 - 48) * 2;
                row[x] = (uint16_t)((std::min)(31, r * gain >> 8) << 11 | (std::min)(63, g * gain >> 8) << 5 | (std::min)(31, b * gain >> 8));
            }
        }
        const int key = ActionKey(c.map, a.ids[0]);
        if (waiting) DrawCap(art, px, pitch, CapWaiting, GetTickCount() / 400 % 2 ? 0 : 2, a.cap);
        else if (key) DrawCap(art, px, pitch, (key & 0xFF) - 'A', (key & KeyAlt ? 1 : 0) + (hot ? 2 : 0), a.cap);
    }
    const std::string text = !c.text.empty() ? c.text : c.waiting >= 0 ? "PRESS THE NEW KEY FOR " + c.tabs[c.tab][c.waiting].name
                                                                       : "CLICK AN ACTION TO CHANGE ITS KEY";
    DrawMenuText(art, px, pitch, c.message, text.c_str());
}

// Closing the panel (key_presets.h). False: it was the game's own screen.
static bool ControlsSave()
{
    ControlsScreen& c = g_controls;
    if (!c.open) return false;
    c.open = false;
    if (!c.changed) return true;
    // A preset replaces the player's own keys: keep those for the settings menu.
    const bool ok = (!SameKeys(c.map, MakePreset(c.defaults, KeyMapPreset(c.map))) || KeepOwnKeys()) &&
                    WriteTextFile(KeyMapPath(), KeyMapText(c.map));
    Log("controls: key mapping %s\n", ok ? "saved" : "not saved");
    return true;
}
