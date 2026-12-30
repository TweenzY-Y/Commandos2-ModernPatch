// HD torn photo of a mission, part of ddraw_proxy.cpp
//
// The game shows the pieces found so far over a desk, in a mission and after it. It is
// one of the screens of menu_hd.h. In <game>\Commandos2-ModernPatch\hd:
//   photo\           the empty desk
//   photo-<mission>\ pieces.bmp, one piece above the other, colour | coverage, and
//                    layout.ini with each one: left, top, width, height, row in the sheet
#pragma once

namespace addr {
    constexpr int MS_Album = 0x644, PL_Collection = 0x70;
    constexpr int AL_Window = 0x7c, AL_Page = 0, AL_Pages = 0x24, AL_PageList = 0x28, AL_File = 0x30;     // the first page is 1
    constexpr int PC_Size = 0x24, PC_Id = 0, PC_Name = 0x10;    // of a piece
    constexpr int CL_Ready = 1, CL_Count = 4, CL_Found = 0x10;  // of the player's collection: a byte per piece
}

struct HdPiece { int x, y, w, h, row; };
struct HdPhoto {
    std::string name;               // folder
    bool ready = false;
    int sheetW = 0, sheetH = 0, sheetPitch = 0;
    std::vector<uint8_t> sheet;     // 24-bit bottom-up rows
    std::map<std::string, HdPiece> pieces;
};
static HdPhoto g_photo;

// COLECCIONARIOSB.GRL -> photo-sb
static std::string PhotoFolder(const char* file)
{
    std::string name = file;
    for (char& c : name) c = (char)tolower((unsigned char)c);
    const size_t dot = name.find('.');
    if (name.compare(0, 13, "coleccionario") || dot == std::string::npos || dot == 13) return std::string();
    return "photo-" + name.substr(13, dot - 13);
}

// `names`: the pieces of the mission, which all have to be there.
static bool LoadPhotoLayout(const char* ini, const std::vector<std::string>& names, HdPhoto& photo)
{
    int v[5];
    if (!ReadInts(ini, "pieces", "sheet", v, 2) || v[0] < 1 || v[1] < 1 || v[0] > 4096 || v[1] > 65536) return false;
    photo.sheetW = v[0]; photo.sheetH = v[1];
    for (const std::string& name : names) {
        if (!ReadInts(ini, "pieces", name.c_str(), v, 5) || v[2] < 1 || v[3] < 1 || v[2] > photo.sheetW ||
            v[4] < 0 || v[3] > photo.sheetH || v[4] > photo.sheetH - v[3]) return false;
        photo.pieces[name] = { v[0], v[1], v[2], v[3], v[4] };
    }
    return !names.empty();
}

static uintptr_t Album()
{
    const uintptr_t mission = *(uintptr_t*)addr::G_Mision;
    return mission ? At<uintptr_t>(mission, addr::MS_Album) : 0;
}

static bool PhotoReady(uintptr_t album)
{
    // All of the game's photos have a single page.
    if (!album || At<int>(album, addr::AL_Pages) != 1 || At<int>(album, addr::AL_Page) != 1) return false;
    const std::string name = PhotoFolder(&At<char>(album, addr::AL_File));
    if (name.empty() || !MenuArtReady(g_photoArt)) return false;
    if (g_photo.name == name) return g_photo.ready;
    g_photo = HdPhoto();
    g_photo.name = name;
    std::vector<std::string> names;
    const uintptr_t page = At<uintptr_t>(album, addr::AL_PageList);
    for (int i = 0; i < At<int>(page, 0); i++) names.push_back(&At<char>(At<uintptr_t>(page, 4), i * addr::PC_Size + addr::PC_Name));
    char path[MAX_PATH];
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\%s\\layout.ini", g_modDir, name.c_str()) < 0) return false;
    if (!LoadPhotoLayout(path, names, g_photo)) { Log("HD photo: no pieces in %s\n", path); return false; }
    if (_snprintf_s(path, _TRUNCATE, "%s\\hd\\%s\\pieces.bmp", g_modDir, name.c_str()) < 0 ||
        !ReadBitmap24(path, g_photo.sheetW * 2, g_photo.sheetH, g_photo.sheet, &g_photo.sheetPitch)) return false;
    Log("HD photo: %s loaded (%d pieces)\n", name.c_str(), (int)names.size());
    return g_photo.ready = true;
}

// Its window, when it has been redesigned.
static uintptr_t PhotoWindow()
{
    const uintptr_t album = Album();
    return PhotoReady(album) ? At<uintptr_t>(album, addr::AL_Window) : 0;
}

static bool PieceFound(uintptr_t collection, int id)
{
    return At<uint8_t>(collection, addr::CL_Ready) && id >= 0 && id < At<int>(collection, addr::CL_Count) &&
           At<uint8_t>(At<uintptr_t>(collection, addr::CL_Found), id) != 0;
}

static void DrawPiece(const HdPhoto& photo, const HdPiece& piece, uint16_t* px, int pitch)
{
    DrawSprite(g_photoArt, px, pitch, &photo.sheet[(size_t)(photo.sheetH - 1 - piece.row) * photo.sheetPitch], photo.sheetPitch,
               photo.sheetW, piece.w, piece.h, piece.x, piece.y);
}

static void DrawPhoto(uint16_t* px, int pitch)
{
    const uintptr_t album = Album();
    if (!PhotoReady(album)) return;
    const uintptr_t page = At<uintptr_t>(album, addr::AL_PageList), pieces = At<uintptr_t>(page, 4);
    const uintptr_t collection = At<uintptr_t>(At<uintptr_t>(*(uintptr_t*)addr::G_SceneOwner, 4), addr::PL_Collection);
    for (int i = 0; i < At<int>(page, 0); i++) {
        const uintptr_t piece = pieces + i * addr::PC_Size;
        if (!PieceFound(collection, At<int>(piece, addr::PC_Id))) continue;
        const auto found = g_photo.pieces.find(&At<char>(piece, addr::PC_Name));
        if (found != g_photo.pieces.end()) DrawPiece(g_photo, found->second, px, pitch);
    }
}
