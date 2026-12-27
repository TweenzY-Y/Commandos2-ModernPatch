// HD pictures with the text that opens a mission, part of ddraw_proxy.cpp
//
// They come from <game>\Commandos2-ModernPatch\hd\history-<mission>. The mission's
// script shows the original on a 640x480 screen, which video_hd.h changes to HD.
#pragma once

namespace addr {
    static uintptr_t VT_BriefingPicture = 0xB1BE14;     // CLineaBriefing_STARTBMP
    constexpr int VT_BriefingPicture_Draw = 13, BP_File = 0x30;
}

// BH_SBN.GRL -> history-sbn; nothing for the other pictures.
static std::string HistoryFolder(const char* file)
{
    std::string name = file ? file : "";
    for (char& c : name) c = (char)tolower((unsigned char)c);
    const size_t dot = name.find('.');
    if (name.compare(0, 3, "bh_") || dot == std::string::npos || dot == 3) return std::string();
    return "history-" + name.substr(3, dot - 3);
}

typedef void(__fastcall* PFN_BriefingPictureDraw)(void* line, void* edx, void* canvas);
static PFN_BriefingPictureDraw Game_BriefingPictureDraw = nullptr;

static void __fastcall Hook_BriefingPictureDraw(void* line, void* edx, void* canvas)
{
    static std::string name;
    static HdMenuArt art;
    const std::string wanted = HistoryFolder(At<const char*>((uintptr_t)line, addr::BP_File));
    const uintptr_t surf = canvas ? *(uintptr_t*)canvas : 0;
    if (!wanted.empty() && wanted != name) { name = wanted; art = HdMenuArt(name.c_str()); }
    if (!surf || wanted.empty() || !MenuArtReady(art)) { Game_BriefingPictureDraw(line, edx, canvas); return; }
    g_sceneDrawn = true;
    ShowPicture(surf, art.normal, art.w, art.h);
}

static void PatchHistoryPictures()
{
    Game_BriefingPictureDraw = (PFN_BriefingPictureDraw)PatchVtable(addr::VT_BriefingPicture, addr::VT_BriefingPicture_Draw, (void*)&Hook_BriefingPictureDraw);
}
