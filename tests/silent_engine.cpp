// The mod's player on a sound device that makes no sound and takes as long over it as a real one, for auxvi_panel_test.
#include "../src/radio_engine.hpp"   // before windows.h, whose `far` its headers do not know
#include <windows.h>
#include <mmsystem.h>

namespace {
DWORD g_wave_rate = 44100, g_wave_frame = 4;
MMRESULT silent_open(HWAVEOUT* dev, UINT, LPCWAVEFORMATEX fmt, DWORD_PTR, DWORD_PTR, DWORD)
{
    g_wave_rate = fmt->nSamplesPerSec;
    g_wave_frame = fmt->nBlockAlign;
    *dev = reinterpret_cast<HWAVEOUT>(1);
    return MMSYSERR_NOERROR;
}
MMRESULT silent_device(HWAVEOUT) { return MMSYSERR_NOERROR; }
MMRESULT silent_header(HWAVEOUT, WAVEHDR*, UINT) { return MMSYSERR_NOERROR; }
MMRESULT silent_write(HWAVEOUT, WAVEHDR* hdr, UINT)
{
    Sleep(hdr->dwBufferLength * 1000 / (g_wave_rate * g_wave_frame));
    hdr->dwFlags |= WHDR_DONE;
    return MMSYSERR_NOERROR;
}
}
#define waveOutOpen silent_open
#define waveOutClose silent_device
#define waveOutPause silent_device
#define waveOutRestart silent_device
#define waveOutReset silent_device
#define waveOutPrepareHeader silent_header
#define waveOutUnprepareHeader silent_header
#define waveOutWrite silent_write
#include "../src/radio_engine.cpp"
