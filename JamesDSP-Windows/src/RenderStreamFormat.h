#pragma once

#include <windows.h>
#include <audioclient.h>
#include <limits>

// Keep the render endpoint's sample layout, but submit frames in capture-rate units.
inline bool ConfigureRenderStreamFormat(WAVEFORMATEX& format, DWORD captureRate, DWORD& flags) noexcept
{
    if (captureRate == 0 || format.nSamplesPerSec == 0 || format.nBlockAlign == 0 ||
        captureRate > (std::numeric_limits<DWORD>::max)() / format.nBlockAlign) {
        return false;
    }
    flags = 0;
    if (format.nSamplesPerSec != captureRate) {
        flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        format.nSamplesPerSec = captureRate;
        format.nAvgBytesPerSec = captureRate * format.nBlockAlign;
    }
    return true;
}
