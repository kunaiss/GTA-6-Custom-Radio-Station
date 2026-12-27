// fake_vise_core.cpp  --  stands in for the runner in auxvi_panel_test: a vise_core.dll with VISE's game UI table (its
// picture_rgba only), and the XInputGetState and GetAsyncKeyState the "game" imports. What it is given goes to the test.
#define NOMINMAX
#define _USER32_   // GetAsyncKeyState is made here, not taken from Windows
#include <windows.h>
#include <cstring>

#include <vise.h>
#include <vise/game_ui.hpp>

#pragma comment(linker, "/EXPORT:XInputGetState")
#pragma comment(linker, "/EXPORT:GetAsyncKeyState")
#pragma comment(linker, "/EXPORT:vise_core_get_gameui_api")
#pragma comment(linker, "/EXPORT:fake_runner")
#pragma comment(linker, "/EXPORT:fake_key")

using PictureFn = uint64_t (*)(const char* name, uint32_t w, uint32_t h, const uint8_t* rgba);

namespace {
struct State { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } g_pad{};
PictureFn g_picture = nullptr;
bool g_ready = false, g_keys[256] = {};

vise_status_t VISE_CALL picture(void*, const char* name, uint32_t w, uint32_t h, const uint8_t* rgba, size_t size, uint64_t* key)
{
    if (!name || !rgba || !w || !h || w > 4096 || h > 4096 || size != size_t(w) * h * 4) return VISE_ERR_INVALID_ARG;
    *key = g_picture(name, w, h, rgba);
    return *key ? VISE_OK : VISE_ERR_UNAVAILABLE;
}
}

// ready: VISE has put its table up. The pad: the buttons and the right stick, as slot 0 has them.
extern "C" void fake_runner(bool ready, PictureFn on_picture, WORD buttons, SHORT rx, SHORT ry)
{
    g_ready = ready;
    g_picture = on_picture;
    g_pad = {g_pad.packet + 1, buttons, 0, 0, 0, 0, rx, ry};
}

extern "C" void fake_key(int key, bool down) { g_keys[key & 255] = down; }
extern "C" SHORT WINAPI GetAsyncKeyState(int key) { return g_keys[key & 255] ? SHORT(0x8000) : SHORT(0); }

extern "C" DWORD WINAPI XInputGetState(DWORD slot, void* state)
{
    if (slot) return ERROR_DEVICE_NOT_CONNECTED;
    std::memcpy(state, &g_pad, sizeof g_pad);
    return ERROR_SUCCESS;
}

extern "C" int VISE_CALL vise_core_get_gameui_api(void* out, uint32_t size)
{
    if (!g_ready) return 0;
    vise_gameui_api_v1 api{};
    api.size = size < sizeof api ? size : uint32_t(sizeof api);
    api.version = VISE_GAMEUI_API_VERSION;
    api.ctx = &g_pad;
    api.picture_rgba = picture;
    std::memcpy(out, &api, api.size);
    return 1;
}
