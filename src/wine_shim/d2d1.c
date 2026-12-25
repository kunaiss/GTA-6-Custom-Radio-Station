// d2d1.dll stand-in for ffmpeg.exe under Wine / Proton runners that lock the graphics DLLs to the game folder.
//
// ffmpeg.exe imports D2D1CreateFactory from d2d1.dll, but only uses it to draw ARIB (Japanese TV) subtitles,
// which this mod never asks for. Wine's own d2d1.dll loads d3d10_1 -> d3d10core, dxgi, d3d11 and d3dcompiler_47,
// and runners like vodka start the game with WINEDLLOVERRIDES that allow only the DXVK / vkd3d copies of those
// (in the game folder). From the mod's tools folder Windows then couldn't start ffmpeg at all (0xC0000135,
// DLL not found), so no song had sound (#147). This stand-in, written next to ffmpeg.exe only in that case,
// imports nothing and answers "not available" if anything ever asks it for a Direct2D factory.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllexport) HRESULT WINAPI D2D1CreateFactory(DWORD factory_type, const void* riid, const void* options,
                                                       void** factory)
{
    (void)factory_type; (void)riid; (void)options;
    if (factory) *factory = NULL;
    return E_NOTIMPL;
}

BOOL WINAPI StandInMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance; (void)reason; (void)reserved;
    return TRUE;
}
