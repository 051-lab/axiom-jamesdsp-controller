#pragma once
#include <cstdint>
#include <atomic>
#include "WindowsLiveprogOutput.h"
#include <functional>
#include <map>
#include <mutex>
#include <string>
extern "C" {
#include "jdsp/jdsp_header.h"
#include "jdsp/Effects/liveprogRuntime.h"
}

struct LiveprogRequest {
    uint64_t generation=0;
    std::string path,source;
    std::map<std::string,float> parameters,initialParameters;
    bool enabled=false,frozen=false;
};
enum class LiveprogState { Updated,Published,Busy,Stale,CompileFailed,ReloadRequired,Rejected,Closed,ReadFailed };
struct LiveprogResult {
    LiveprogState state=LiveprogState::Updated;
    uint64_t generation=0;
    std::string path,sourceHash;
    LiveProgDiagnostic diagnostic{};
    std::map<std::string,LiveProgParameterResult> parameters;
};
/* One serialized control owner calls submit/pump/close. Only generation
 * invalidation may come from another producer. DSP processing borrows the fixed
 * runtime through process(), which uses bounded bridge admission and owned output.
 * Stop future callers and drain processing before destruction. */
class LiveprogSession {
public:
    explicit LiveprogSession(JamesDSPLib *dsp);
    ~LiveprogSession();
    LiveprogSession(const LiveprogSession&)=delete;
    LiveprogSession& operator=(const LiveprogSession&)=delete;
    void setDesiredGeneration(uint64_t generation);
    LiveprogResult submit(const LiveprogRequest& request,bool force=false,std::function<bool()> stillCurrent={});
    LiveprogResult pump();
    LiveProgRuntimeResult close();
    void process(float *interleaved,size_t frames) noexcept;
    uint64_t activeGeneration() const noexcept {return m_activeGeneration.load(std::memory_order_acquire);}
    const std::string& activeHash() const noexcept {return m_activeHash;} // Control owner only.
    WindowsLiveprogOutput& output() noexcept {return m_output;}
    const LiveprogResult& result() const {return m_result;}
    LiveProgRuntime *runtime() const {return m_runtime;}
private:
    WindowsLiveprogOutput m_output;
    std::atomic<uint64_t> m_activeGeneration{0};
    JamesDSPLib *m_dsp;
    LiveProgRuntime *m_runtime=nullptr;
    LiveProgCandidate *m_candidate=nullptr;
    std::mutex m_generationMutex;
    uint64_t m_desiredGeneration=0;
    LiveprogRequest m_request;
    LiveprogResult m_result;
    std::string m_activeSource,m_activeHash;
    std::map<std::string,float> m_appliedParameters,m_activeInitialParameters;
    std::function<bool()> m_stillCurrent;
    bool m_pending=false,m_published=false,m_closing=false,m_needPrepare=false;
    static std::string hash(const std::string& source);
};
