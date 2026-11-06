#pragma once
#include <cstdint>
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
enum class LiveprogState { Updated,Published,Busy,Stale,CompileFailed,ReloadRequired,Rejected,Closed };
struct LiveprogResult {
    LiveprogState state=LiveprogState::Updated;
    uint64_t generation=0;
    std::string path,sourceHash;
    LiveProgDiagnostic diagnostic{};
    std::map<std::string,LiveProgParameterResult> parameters;
};
/* One serialized control owner calls submit/pump/close. Only generation
 * invalidation may come from another producer. DSP processing borrows the fixed
 * runtime through the shared engine bridge; no session methods run on audio.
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
    const LiveprogResult& result() const {return m_result;}
    LiveProgRuntime *runtime() const {return m_runtime;}
private:
    JamesDSPLib *m_dsp;
    LiveProgRuntime *m_runtime=nullptr;
    LiveProgCandidate *m_candidate=nullptr;
    std::mutex m_generationMutex;
    uint64_t m_desiredGeneration=0;
    LiveprogRequest m_request;
    LiveprogResult m_result;
    std::string m_activeSource;
    std::map<std::string,float> m_appliedParameters,m_activeInitialParameters;
    std::function<bool()> m_stillCurrent;
    bool m_pending=false,m_published=false,m_closing=false,m_needPrepare=false;
    static std::string hash(const std::string& source);
};
