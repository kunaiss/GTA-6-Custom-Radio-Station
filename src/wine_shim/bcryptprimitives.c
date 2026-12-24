// bcryptprimitives.dll for older Wine / Proton (before Wine 8.13), which doesn't have it.
// ffmpeg.exe needs its one function, ProcessPrng; without the DLL Windows can't start ffmpeg at all
// (exit code 0xC0000135, "DLL not found"), so YouTube songs had no sound. Written next to ffmpeg.exe
// only under Wine, and only when Wine has no bcryptprimitives.dll of its own. Same as Wine's own version:
// it hands the request to RtlGenRandom in advapi32.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// RtlGenRandom's real name in advapi32.
BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);

__declspec(dllexport) BOOL WINAPI ProcessPrng(PBYTE data, SIZE_T size)
{
    while (size) {
        const ULONG n = size > 0x40000000 ? 0x40000000 : (ULONG)size;
        if (!SystemFunction036(data, n)) return FALSE;
        data += n;
        size -= n;
    }
    return TRUE;
}

BOOL WINAPI ShimMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance; (void)reason; (void)reserved;
    return TRUE;
}
