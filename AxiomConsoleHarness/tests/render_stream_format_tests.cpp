#include "RenderStreamFormat.h"
#include <iostream>
#include <limits>

int main()
{
    for (const DWORD outputRate : {44100UL, 48000UL}) {
        for (const DWORD captureRate : {44100UL, 48000UL}) {
            WAVEFORMATEXTENSIBLE mix{};
            mix.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
            mix.Format.nChannels = 2;
            mix.Format.nSamplesPerSec = outputRate;
            mix.Format.nBlockAlign = 8;
            mix.Format.nAvgBytesPerSec = outputRate * mix.Format.nBlockAlign;
            mix.Format.cbSize = 22;
            mix.dwChannelMask = 3;
            DWORD flags = 123;
            const DWORD expectedFlags = outputRate == captureRate ? 0 :
                AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
            if (!ConfigureRenderStreamFormat(mix.Format, captureRate, flags) ||
                mix.Format.nSamplesPerSec != captureRate ||
                mix.Format.nAvgBytesPerSec != captureRate * 8 ||
                mix.Format.nChannels != 2 || mix.Format.nBlockAlign != 8 ||
                mix.Format.cbSize != 22 || mix.dwChannelMask != 3 || flags != expectedFlags) {
                std::cerr << "Incorrect render stream format for " << captureRate << " -> " << outputRate << '\n';
                return 1;
            }
        }
    }
    WAVEFORMATEX invalid{};
    invalid.nBlockAlign = 8;
    invalid.nSamplesPerSec = 48000;
    DWORD flags = 0;
    if (ConfigureRenderStreamFormat(invalid, 0, flags) ||
        ConfigureRenderStreamFormat(invalid, (std::numeric_limits<DWORD>::max)(), flags)) {
        std::cerr << "Invalid render format accepted\n";
        return 1;
    }
    std::cout << "Same-rate and mixed-rate stream formats passed\n";
}
