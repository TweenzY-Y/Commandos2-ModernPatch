// Key presets: the original keys, WASD or ESDF for the camera and vehicles.
// The game reads its keys from MAPEADOINPUT.MSB in the player's OUTPUT folder and, if
// there is none, from its own data. A preset is that file written from the game's
// defaults. Keys the player chose are kept in a file of their own.
// ---------------------------------------------------------------------------
// Key mapping file: lines "( ACTION ( KEY KEY ) )", several for some actions.
// ---------------------------------------------------------------------------
struct KeyBinding { size_t line; std::string action; std::vector<std::string> keys; };
struct KeyMap {
    std::vector<std::string> lines;
    std::vector<KeyBinding> bindings;
};
enum KeyPreset { PresetClassic, PresetWasd, PresetEsdf, PresetCount };
// A key of a button: a letter, plus KeyAlt for ALT + letter. 0 = any other key.
constexpr int KeyAlt = 0x100;

static const char* const kDirections[4] = { "UP", "DOWN", "LEFT", "RIGHT" };
static const char* CameraLetters(int preset) { return preset == PresetWasd ? "WSAD" : preset == PresetEsdf ? "EDSF" : ""; }

static bool ParseBinding(const std::string& line, KeyBinding& b)
{
    std::vector<std::string> t;
    for (size_t i = 0; i < line.size(); ) {
        const char c = line[i];
        if (c == ' ' || c == '\t') { i++; continue; }
        size_t end = i + 1;
        if (c != '(' && c != ')') while (end < line.size() && !strchr(" \t()", line[end])) end++;
        t.push_back(line.substr(i, end - i));
        i = end;
    }
    const size_t n = t.size();
    if (n < 6 || t[0] != "(" || t[1] == "(" || t[2] != "(" || t[n - 2] != ")" || t[n - 1] != ")") return false;
    b.action = t[1];
    b.keys.assign(t.begin() + 3, t.end() - 2);
    for (const std::string& k : b.keys) if (k == "(" || k == ")") return false;
    return true;
}

static KeyMap ParseKeyMap(const std::string& text)
{
    KeyMap m;
    for (size_t pos = 0; pos < text.size(); ) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        KeyBinding b = { m.lines.size() };
        if (ParseBinding(line, b)) m.bindings.push_back(b);
        m.lines.push_back(line);
        pos = end + 1;
    }
    return m;
}

static std::string KeyMapText(const KeyMap& m)
{
    std::string s;
    for (const std::string& line : m.lines) s += line + "\r\n";
    return s;
}

static int KeyOf(const KeyBinding& b)
{
    const std::string& last = b.keys.back();
    if (last.size() != 5 || last.compare(0, 4, "KEY_") || last[4] < 'A' || last[4] > 'Z') return 0;
    if (b.keys.size() == 1) return last[4];
    return b.keys.size() == 2 && b.keys[0] == "KEY_ALT" ? last[4] | KeyAlt : 0;
}

static std::string BindingLine(const std::string& action, int key)
{
    return "    ( " + action + " ( " + (key & KeyAlt ? "KEY_ALT " : "") + "KEY_" + (char)(key & 0xFF) + " ) )";
}

static void SetKey(KeyMap& m, KeyBinding& b, int key)
{
    b.keys.clear();
    if (key & KeyAlt) b.keys.push_back("KEY_ALT");
    b.keys.push_back(std::string("KEY_") + (char)(key & 0xFF));
    m.lines[b.line] = BindingLine(b.action, key);
}

// The rest (camera, saving..) is not a button.
static bool IsButtonAction(const std::string& action) { return !action.compare(0, 6, "BOTON_"); }

static int ActionKey(const KeyMap& m, const std::string& action)
{
    for (const KeyBinding& b : m.bindings) if (b.action == action) return KeyOf(b);
    return 0;
}

static int KeyMapPreset(const KeyMap& m)
{
    for (int p = PresetWasd; p < PresetCount; p++)
        for (const KeyBinding& b : m.bindings)
            if (b.action == "SCROLL_UP" && KeyOf(b) == CameraLetters(p)[0]) return p;
    return PresetClassic;
}

static KeyMap MakePreset(const KeyMap& defaults, int preset)
{
    if (preset == PresetClassic) return defaults;
    // from, to; the letters of the camera are freed and the rest stays where it was
    struct Move { char from; int to; };
    static const Move wasd[] = { { 'A', 'Q' }, { 'Q', 'E' }, { 'S', 'F' }, { 'W', 'V' }, { 'F', 'U' }, { 'D', 'Y' },
                                 { 'E', KeyAlt | 'E' }, { 'V', KeyAlt | 'V' }, { 'U', KeyAlt | 'U' }, { 0, 0 } };
    static const Move esdf[] = { { 'S', 'V' }, { 'F', 'U' }, { 'D', 'Y' },
                                 { 'E', KeyAlt | 'E' }, { 'V', KeyAlt | 'V' }, { 'U', KeyAlt | 'U' }, { 0, 0 } };
    const char* camera = CameraLetters(preset);
    KeyMap m = defaults;
    for (KeyBinding& b : m.bindings) {
        const int key = KeyOf(b);
        if (!key || !IsButtonAction(b.action)) continue;
        int to = key;
        for (const Move* s = preset == PresetWasd ? wasd : esdf; s->from; s++) if (s->from == key) to = s->to;
        if (b.action == "BOTON_ESPIAIRA") to = 'O';
        if (b.action == "BOTON_DETECTOR") to = KeyAlt | 'Y';   // the same commando has the bomb on Y
        if (to != key) SetKey(m, b, to);
    }
    // ALT and the letters for left and right turn the camera. In ESDF one of them is
    // the game's key for showing sounds.
    for (KeyBinding& b : m.bindings)
        if (b.action == "PINTAR_SONIDOS" && KeyOf(b) == (KeyAlt | camera[2])) SetKey(m, b, KeyAlt | 'N');
    // The letters move the camera and drive the vehicles, and the arrows still do.
    std::string text;
    for (size_t i = 0; i < m.lines.size(); i++) {
        text += m.lines[i] + "\r\n";
        for (const KeyBinding& b : m.bindings) {
            if (b.line != i) continue;
            for (int d = 2; d < 4; d++)
                if (b.action == std::string("CAMARA_") + kDirections[d]) text += BindingLine(b.action, KeyAlt | camera[d]) + "\r\n";
            for (int d = 0; d < 4; d++)
                for (const char* group : { "SCROLL_", "VEHICULO_" })
                    if (b.action == std::string(group) + kDirections[d]) text += BindingLine(b.action, camera[d]) + "\r\n";
        }
    }
    return ParseKeyMap(text);
}

static bool ReadTextFile(const char* path, std::string& out)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") || !f) return false;
    char buf[4096];
    out.clear();
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 1024 * 1024; ) out.append(buf, n);
    fclose(f);
    return true;
}

static bool WriteTextFile(const std::string& path, const std::string& text)
{
    const std::string tmp = path + ".tmp";
    FILE* f = nullptr;
    if (fopen_s(&f, tmp.c_str(), "wb") || !f) return false;
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    return (fclose(f) == 0) && ok && MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---------------------------------------------------------------------------
// The files
// ---------------------------------------------------------------------------
static std::string OutputFile(const char* name) { return std::string((const char*)(*(uintptr_t*)kFileManager + kOutputDir)) + g_outputPrefix + name; }
static std::string KeyMapPath() { return OutputFile("MAPEADOINPUT.MSB"); }
static std::string OwnKeysPath() { return OutputFile("MAPEADOINPUT-OWN.MSB"); }

// The GOG version has its own file in a binary form ("BSMB"), which holds the same as the
// text: nodes (type, value), then where the tables, their entries and the lists are in the
// node list, then the names of the entries and the texts.
struct BinaryKeyMap {
    const uint32_t *nodes, *tables, *entries, *lists, *pool;
    const char *names, *texts;
    explicit BinaryKeyMap(const char* data)
    {
        const uint32_t* p = (const uint32_t*)(data + 4);
        auto block = [&p](int size) { const uint32_t* start = p + 1; p = start + *p * size; return start; };
        nodes = block(2); tables = block(2); entries = block(2); lists = block(2); pool = block(1);
        names = (const char*)(p + 2);
        texts = names + p[0];
    }
    std::string Text(uint32_t node, int depth) const
    {
        const uint32_t type = nodes[node * 2], value = nodes[node * 2 + 1];
        if (type == 'C') return texts + value;
        if (type == 'N') { char s[32]; sprintf_s(s, "%g", *(const float*)&nodes[node * 2 + 1]); return s; }
        const uint32_t* range = (type == 'T' ? tables : lists) + value * 2;     // count, first
        std::string s = type == 'T' ? "[\r\n" : "(";
        for (uint32_t i = range[1]; i < range[1] + range[0]; i++) {
            if (type == 'T') s += std::string("  .") + (names + entries[i * 2]) + " " + Text(entries[i * 2 + 1], depth + 1) + "\r\n";
            else s += (depth == 1 && nodes[pool[i] * 2] == 'I' ? "\r\n    " : " ") + Text(pool[i], depth + 1);
        }
        return s + (type == 'T' ? "]" : depth == 1 ? "\r\n  )" : " )");
    }
};

static bool GameDefaultKeys(KeyMap& m)
{
    typedef char* (__cdecl* PFN_ReadGameFile)(const char* name, int where);     // 0 = the game's data (GOG: always)
    typedef void (__cdecl* PFN_GameFree)(void* p);
    char* text = ((PFN_ReadGameFile)kReadGameFile)("DATA\\INTERFAZ\\MAPEADOINPUT.MSB", 0);
    if (!text) return false;
    m = ParseKeyMap(memcmp(text, "BSMB", 4) ? text : BinaryKeyMap(text).Text(0, 0));
    ((PFN_GameFree)kGameFree)(text);
    return !m.bindings.empty();
}

static bool ReadKeyMap(const std::string& path, KeyMap& m)
{
    std::string text;
    if (!ReadTextFile(path.c_str(), text)) return false;
    m = ParseKeyMap(text);
    return !m.bindings.empty();
}

static bool SameKeys(const KeyMap& a, const KeyMap& b)
{
    auto list = [](const KeyMap& m) {
        std::vector<std::string> v;
        for (const KeyBinding& k : m.bindings) {
            v.push_back(k.action);
            for (const std::string& key : k.keys) v.back() += " " + key;
        }
        std::sort(v.begin(), v.end());
        return v;
    };
    return list(a) == list(b);
}

// The preset in use; PresetCount = the player's own keys, -1 = unknown.
static int CurrentKeys()
{
    KeyMap defaults, m;
    if (!GameDefaultKeys(defaults)) return -1;
    if (!ReadKeyMap(KeyMapPath(), m)) return PresetClassic;
    for (int p = 0; p < PresetCount; p++) if (SameKeys(m, MakePreset(defaults, p))) return p;
    return PresetCount;
}

static bool HaveOwnKeys() { KeyMap m; return ReadKeyMap(OwnKeysPath(), m); }

// Before a preset replaces them.
static bool KeepOwnKeys()
{
    KeyMap now;
    return CurrentKeys() != PresetCount || (ReadKeyMap(KeyMapPath(), now) && WriteTextFile(OwnKeysPath(), KeyMapText(now)));
}

// Writes a preset (PresetCount = the player's own keys) and lets the game load it.
static bool UseKeys(int preset)
{
    KeyMap m;
    if (preset == PresetCount ? !ReadKeyMap(OwnKeysPath(), m) : !GameDefaultKeys(m)) return false;
    if (preset != PresetCount) m = MakePreset(m, preset);
    if (!KeepOwnKeys() || !WriteTextFile(KeyMapPath(), KeyMapText(m))) return false;
    ((void (__fastcall*)(void*, void*))kReloadKeys)(*(void**)kGame, nullptr);
    return true;
}

// ---------------------------------------------------------------------------
// The game's Configure Controls screen only knows single letters: when it closes it
// writes the default mapping with those letters, without the camera keys and the
// ALT combinations of a preset. Carry just what the player changed there, the
// difference between two such files, into the real mapping.
// ---------------------------------------------------------------------------
typedef void (__fastcall* PFN_KeysLoad)(void* panel, void* edx, int useDefaults);
typedef void (__fastcall* PFN_KeysSave)(void* panel, void* edx);
static KeyMap g_keysReal, g_keysBefore;     // no lines: nothing to protect

static void MergeKeys(KeyMap& map, const KeyMap& before, const KeyMap& after)
{
    const char* camera = CameraLetters(KeyMapPreset(map));
    for (KeyBinding& b : map.bindings) {
        const int key = ActionKey(after, b.action);
        if (!IsButtonAction(b.action) || !key || key == ActionKey(before, b.action) || strchr(camera, key & 0xFF)) continue;
        SetKey(map, b, key);
    }
}

static bool OnlyLetters(const KeyMap& m)
{
    if (KeyMapPreset(m) != PresetClassic) return false;
    for (const KeyBinding& b : m.bindings) if (IsButtonAction(b.action) && (KeyOf(b) & KeyAlt)) return false;
    return true;
}

static void __fastcall Hook_KeysLoad(void* panel, void* edx, int useDefaults)
{
    const std::string path = KeyMapPath();
    KeyMap defaults;
    // Reset: the defaults of the preset in use.
    if (useDefaults && !g_keysReal.lines.empty() && GameDefaultKeys(defaults) &&
        WriteTextFile(path, KeyMapText(MakePreset(defaults, KeyMapPreset(g_keysReal))))) useDefaults = 0;
    ((PFN_KeysLoad)kKeysLoad)(panel, edx, useDefaults);
    g_keysReal = g_keysBefore = KeyMap();
    std::string text;
    if (useDefaults || !ReadTextFile(path.c_str(), text)) return;
    const KeyMap real = ParseKeyMap(text);
    if (OnlyLetters(real)) return;
    // What the screen would write if nothing is changed.
    ((PFN_KeysSave)kKeysSave)(panel, edx);
    if (ReadKeyMap(path, g_keysBefore)) g_keysReal = real;
    if (!WriteTextFile(path, text)) Log("keys: could not restore %s\n", path.c_str());
}

static bool ControlsSave();      // controls_hd.h

static void __fastcall Hook_KeysSave(void* panel, void* edx)
{
    if (ControlsSave()) return;
    ((PFN_KeysSave)kKeysSave)(panel, edx);
    KeyMap after;
    if (g_keysReal.lines.empty() || !ReadKeyMap(KeyMapPath(), after)) return;
    MergeKeys(g_keysReal, g_keysBefore, after);
    Log("keys: changes of the controls screen %s\n", WriteTextFile(KeyMapPath(), KeyMapText(g_keysReal)) ? "merged" : "not merged");
}

static void PatchKeysScreen()
{
    const bool ok = PatchBranch(kSiteKeysOpen, kKeysLoad, (void*)&Hook_KeysLoad) &&      // opening
                    PatchBranch(kSiteKeysReset, kKeysLoad, (void*)&Hook_KeysLoad) &&      // Reset
                    PatchBranch(kSiteKeysClose, kKeysSave, (void*)&Hook_KeysSave);        // closing
    Log("key presets: %s\n", ok ? "ok" : "failed");
}
