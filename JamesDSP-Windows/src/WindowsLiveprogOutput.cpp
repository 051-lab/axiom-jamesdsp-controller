#include "WindowsLiveprogOutput.h"
#include <cstring>
static_assert(std::atomic<uint64_t>::is_always_lock_free,"Windows output requires lock-free64-bit atomics");
namespace {
thread_local WindowsLiveprogOutput *currentSink=nullptr;
thread_local uint64_t currentGeneration=0;
}
void WindowsLiveprogOutput::write(uint64_t generation,const char *text) noexcept {
    if(!text || !*text)return;
    if(m_gate.test_and_set(std::memory_order_acquire)){m_dropped.fetch_add(1,std::memory_order_relaxed);return;}
    if(m_count==m_slots.size()){
        m_dropped.fetch_add(1,std::memory_order_relaxed);m_gate.clear(std::memory_order_release);return;
    }
    auto& slot=m_slots[m_count++];slot.generation=generation;uint16_t size=0;
    while(size<511 && text[size]){slot.text[size]=text[size];++size;}
    slot.length=size;slot.text[size]=0;slot.truncated=size==511 && text[size]!=0;
    m_gate.clear(std::memory_order_release);
}
std::vector<WindowsLiveprogOutputRecord> WindowsLiveprogOutput::drain(){
    std::array<Slot,64> copy;
    if(m_gate.test_and_set(std::memory_order_acquire))return {};
    const auto count=m_count;
    for(std::size_t i=0;i<count;i++)copy[i]=m_slots[i];
    m_count=0;m_gate.clear(std::memory_order_release);
    std::vector<WindowsLiveprogOutputRecord> result;result.reserve(count);
    for(std::size_t i=0;i<count;i++)result.push_back({copy[i].generation,std::string(copy[i].text,copy[i].length),copy[i].truncated});
    return result;
}
WindowsLiveprogOutputScope::WindowsLiveprogOutputScope(WindowsLiveprogOutput& sink,uint64_t generation) noexcept
    :m_previous(currentSink),m_previousGeneration(currentGeneration){currentSink=&sink;currentGeneration=generation;}
WindowsLiveprogOutputScope::~WindowsLiveprogOutputScope(){currentSink=m_previous;currentGeneration=m_previousGeneration;}
extern "C" void writeCircularStringBuf(char *text){if(currentSink)currentSink->write(currentGeneration,text);}
