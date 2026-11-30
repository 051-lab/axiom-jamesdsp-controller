#pragma once
#include <atomic>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>

struct AudioHealth {
    uint64_t processedFrames=0,droppedFrames=0,silentFrames=0,packets=0,conversionErrors=0;
    uint64_t captureDiscontinuities=0,renderStarvations=0,renderErrors=0;
    uint64_t dspCalls=0,dspTotalMicros=0,dspMaxMicros=0,dspDeadlineMisses=0,dspCriticalStalls=0;
    uint32_t minRenderPadding=(std::numeric_limits<uint32_t>::max)(),maxRenderPadding=0,renderBufferFrames=0;
};
// Audio producer performs one lock-free flag attempt and a fixed POD copy.
// Busy handoffs are skipped; no wait, formatting, allocation, notification or I/O.
class AudioHealthMailbox {
public:
    bool publish(const AudioHealth& value) noexcept {
        if(gate.test_and_set(std::memory_order_acquire))return false;
        latest=value;pending=true;gate.clear(std::memory_order_release);return true;
    }
    bool take(AudioHealth& value) noexcept {
        if(gate.test_and_set(std::memory_order_acquire))return false;
        const bool ready=pending;if(ready){value=latest;pending=false;}
        gate.clear(std::memory_order_release);return ready;
    }
private:
    std::atomic_flag gate=ATOMIC_FLAG_INIT;
    AudioHealth latest{};bool pending=false;
};
// Control thread only.
inline std::string FormatAudioHealth(const AudioHealth& h) {
    std::ostringstream text;
    text<<"[AUDIO] frames="<<h.processedFrames<<" dropped="<<h.droppedFrames
        <<" silent="<<h.silentFrames<<" packets="<<h.packets<<" conversionErrors="<<h.conversionErrors
        <<" discontinuities="<<h.captureDiscontinuities<<" renderStarvations="<<h.renderStarvations
        <<" renderErrors="<<h.renderErrors<<" dspAvgUs="<<(h.dspCalls?h.dspTotalMicros/h.dspCalls:0)
        <<" dspMaxUs="<<h.dspMaxMicros<<" dspCalls="<<h.dspCalls<<" dspDeadlineMisses="<<h.dspDeadlineMisses
        <<" dspCriticalStalls="<<h.dspCriticalStalls
        <<" paddingMin="<<(h.minRenderPadding==(std::numeric_limits<uint32_t>::max)()?0:h.minRenderPadding)
        <<" paddingMax="<<h.maxRenderPadding<<" bufferFrames="<<h.renderBufferFrames;
    return text.str();
}
