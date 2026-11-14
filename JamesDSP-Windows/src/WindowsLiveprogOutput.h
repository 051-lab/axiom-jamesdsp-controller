#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct WindowsLiveprogOutputRecord {
    uint64_t generation;
    std::string text;
    bool truncated;
};
/* Multi-producer, one control consumer. One try only on contention; never wait
 * or allocate in write(). Full/contended writes count as dropped. The control
 * owner may allocate and deliver I/O after drain() releases the queue gate. */
class WindowsLiveprogOutput {
public:
    void write(uint64_t generation,const char *text) noexcept;
    std::vector<WindowsLiveprogOutputRecord> drain();
    uint64_t dropped() const noexcept {return m_dropped.load(std::memory_order_relaxed);}
private:
    struct Slot {uint64_t generation;uint16_t length;bool truncated;char text[512];};
    std::array<Slot,64> m_slots{};
    std::size_t m_count=0;
    std::atomic_flag m_gate=ATOMIC_FLAG_INIT;
    std::atomic<uint64_t> m_dropped{0};
};
class WindowsLiveprogOutputScope {
public:
    WindowsLiveprogOutputScope(WindowsLiveprogOutput& sink,uint64_t generation) noexcept;
    ~WindowsLiveprogOutputScope();
    WindowsLiveprogOutputScope(const WindowsLiveprogOutputScope&)=delete;
    WindowsLiveprogOutputScope& operator=(const WindowsLiveprogOutputScope&)=delete;
private:
    WindowsLiveprogOutput *m_previous;
    uint64_t m_previousGeneration;
};
extern "C" void writeCircularStringBuf(char *text);
