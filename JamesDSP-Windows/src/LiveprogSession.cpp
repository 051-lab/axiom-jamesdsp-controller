#include "LiveprogSession.h"
#include <windows.h>
#include <bcrypt.h>
#include <limits>
#include <stdexcept>
#include <exception>
#include <vector>

std::string LiveprogSession::hash(const std::string& source) {
    if(source.size()>(std::numeric_limits<ULONG>::max)())throw std::length_error("EEL source too large");
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE digest=nullptr;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)
        throw std::runtime_error("SHA256 provider unavailable");
    unsigned char bytes[32];
    NTSTATUS status=BCryptCreateHash(algorithm,&digest,nullptr,0,nullptr,0,0);
    if(status>=0)status=BCryptHashData(digest,reinterpret_cast<PUCHAR>(const_cast<char*>(source.data())),static_cast<ULONG>(source.size()),0);
    if(status>=0)status=BCryptFinishHash(digest,bytes,sizeof(bytes),0);
    if(digest)BCryptDestroyHash(digest);
    BCryptCloseAlgorithmProvider(algorithm,0);
    if(status<0)throw std::runtime_error("SHA256 failed");
    static const char hex[]="0123456789abcdef";std::string result;result.reserve(64);
    for(auto byte:bytes){result+=hex[byte>>4];result+=hex[byte&15];}return result;
}
LiveprogSession::LiveprogSession(JamesDSPLib *dsp):m_dsp(dsp) {
    if(!dsp)throw std::invalid_argument("missing engine");
    LiveProgRuntimeFormat format{dsp->fs,dsp->workChannelCapacity,2};
    m_runtime=LiveProgRuntimeCreate(1,&format);
    if(!m_runtime)throw std::runtime_error("runtime allocation failed");
    if(JamesDSPAttachLiveprogRuntime(dsp,m_runtime)!=LIVEPROG_RUNTIME_OK){
        LiveProgRuntimeBeginClose(m_runtime);LiveProgRuntimeDestroy(&m_runtime);
        throw std::runtime_error("runtime attachment failed");
    }
}
LiveprogSession::~LiveprogSession(){if(close()!=LIVEPROG_RUNTIME_OK)std::terminate();}
void LiveprogSession::setDesiredGeneration(uint64_t generation){
    std::lock_guard<std::mutex> lock(m_generationMutex);if(generation>m_desiredGeneration)m_desiredGeneration=generation;
}
LiveprogResult LiveprogSession::submit(const LiveprogRequest& request,bool force,std::function<bool()> stillCurrent){
    if(m_closing){m_result.state=LiveprogState::Closed;return m_result;}
    {
        std::lock_guard<std::mutex> lock(m_generationMutex);
        if(request.generation!=m_desiredGeneration){
            LiveprogResult stale;stale.state=LiveprogState::Stale;stale.generation=request.generation;
            stale.path=request.path;stale.sourceHash=hash(request.source);return stale;
        }
    }
    if(m_candidate)LiveProgCandidateDiscard(&m_candidate);
    m_pending=false;m_published=false;m_request=request;m_stillCurrent=std::move(stillCurrent);
    m_result={};m_result.generation=request.generation;m_result.path=request.path;
    m_result.sourceHash=hash(request.source);
    {
        std::lock_guard<std::mutex> lock(m_generationMutex);
        if(request.generation!=m_desiredGeneration){m_result.state=LiveprogState::Stale;return m_result;}
    }
    if(request.source.find('\0')!=std::string::npos){m_result.state=LiveprogState::Rejected;return m_result;}
    bool removed=false;
    for(const auto& p:m_appliedParameters)if(!request.parameters.count(p.first))removed=true;
    m_needPrepare=!request.source.empty() && (force || request.source!=m_activeSource || request.initialParameters!=m_activeInitialParameters || removed);
    m_pending=true;return pump();
}
LiveprogResult LiveprogSession::pump(){
    if(m_closing){m_result.state=LiveprogState::Closed;return m_result;}
    if(!m_pending)return m_result;
    WindowsLiveprogOutputScope outputScope(m_output,m_request.generation);
    std::unique_lock<std::mutex> lock(m_generationMutex);
    if(m_request.generation!=m_desiredGeneration){
        if(m_candidate)LiveProgCandidateDiscard(&m_candidate);
        m_pending=false;m_result.state=LiveprogState::Stale;return m_result;
    }
    const bool desiredEnabled=m_request.enabled && !m_request.frozen && !m_request.source.empty();
    auto code=desiredEnabled?LIVEPROG_RUNTIME_OK:LiveProgRuntimeSetEnabled(m_runtime,0,0);
    if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
    if(code!=LIVEPROG_RUNTIME_OK){m_pending=false;m_result.state=LiveprogState::Rejected;return m_result;}
    if(m_needPrepare){
        lock.unlock(); // Compilation never holds the producer invalidation lock.
        std::vector<LiveProgInitialParameter> seeds;
        for(const auto& p:m_request.initialParameters)seeds.push_back({p.first.c_str(),p.second});
        code=LiveProgRuntimePrepareWithInitialParameters(m_runtime,0,m_request.source.c_str(),seeds.data(),seeds.size(),&m_candidate,&m_result.diagnostic);
        lock.lock();
        if(m_request.generation!=m_desiredGeneration){
            if(m_candidate)LiveProgCandidateDiscard(&m_candidate);
            m_pending=false;m_result.state=LiveprogState::Stale;return m_result;
        }
        if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
        if(code!=LIVEPROG_RUNTIME_OK){m_pending=false;m_result.state=LiveprogState::CompileFailed;return m_result;}
        m_needPrepare=false;
    }
    if(m_candidate && m_stillCurrent && !m_stillCurrent()){
        LiveProgCandidateDiscard(&m_candidate);m_pending=false;m_result.state=LiveprogState::Stale;return m_result;
    }
    if(m_candidate){
        code=LiveProgEngineControlEnter(m_dsp);
        if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
        if(code!=LIVEPROG_RUNTIME_OK){m_pending=false;m_result.state=LiveprogState::Rejected;return m_result;}
        code=LiveProgRuntimePublish(m_runtime,&m_candidate);
        if(code==LIVEPROG_RUNTIME_OK)m_activeGeneration.store(m_request.generation,std::memory_order_release);
        LiveProgEngineControlLeave(m_dsp);
        if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
        if(code!=LIVEPROG_RUNTIME_OK){LiveProgCandidateDiscard(&m_candidate);m_pending=false;m_result.state=LiveprogState::Rejected;return m_result;}
        m_published=true;m_activeHash=m_result.sourceHash;m_activeSource=m_request.source;m_activeInitialParameters=m_request.initialParameters;m_appliedParameters.clear();
    }
    for(const auto& p:m_request.parameters){
        if(m_result.parameters.count(p.first))continue;
        LiveProgParameterResult outcome=LIVEPROG_PARAMETER_REJECTED;
        auto old=m_appliedParameters.find(p.first);
        if(old!=m_appliedParameters.end() && old->second==p.second)outcome=LIVEPROG_PARAMETER_APPLIED;
        else {
            code=LiveProgRuntimeSetParameter(m_runtime,0,p.first.c_str(),p.second,&outcome);
            if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
            if(code!=LIVEPROG_RUNTIME_OK)outcome=LIVEPROG_PARAMETER_REJECTED;
        }
        m_result.parameters[p.first]=outcome;
        if(outcome==LIVEPROG_PARAMETER_APPLIED)m_appliedParameters[p.first]=p.second;
    }
    if(desiredEnabled){
        code=LiveProgRuntimeSetEnabled(m_runtime,0,1);
        if(code==LIVEPROG_RUNTIME_BUSY){m_result.state=LiveprogState::Busy;return m_result;}
        if(code!=LIVEPROG_RUNTIME_OK){m_pending=false;m_result.state=LiveprogState::Rejected;return m_result;}
    }
    LiveProgRuntimeReclaim(m_runtime,nullptr);
    m_result.state=m_published?LiveprogState::Published:LiveprogState::Updated;
    for(const auto& p:m_result.parameters){
        if(p.second==LIVEPROG_PARAMETER_REJECTED)m_result.state=LiveprogState::Rejected;
        else if(p.second==LIVEPROG_PARAMETER_RELOAD_REQUIRED && m_result.state!=LiveprogState::Rejected)m_result.state=LiveprogState::ReloadRequired;
    }
    m_pending=false;return m_result;
}
LiveProgRuntimeResult LiveprogSession::close(){
    m_closing=true;m_pending=false;
    if(!m_runtime)return LIVEPROG_RUNTIME_OK;
    LiveProgRuntimeBeginClose(m_runtime);
    if(m_candidate)LiveProgCandidateDiscard(&m_candidate);
    auto code=JamesDSPDetachLiveprogRuntime(m_dsp);
    if(code!=LIVEPROG_RUNTIME_OK)return code;
    return LiveProgRuntimeDestroy(&m_runtime);
}

void LiveprogSession::process(float *interleaved,size_t frames) noexcept {
    if(!interleaved || !frames || !m_dsp->processFloatMultiplexd)return;
    if(!LiveProgEngineEnter(m_dsp))return;
    {
        // Read identity only after engine admission. Publish changes both while
        // the same gate excludes processing, preventing mixed-generation logs.
        WindowsLiveprogOutputScope scope(m_output,m_activeGeneration.load(std::memory_order_acquire));
        m_dsp->processFloatMultiplexd(m_dsp,interleaved,interleaved,frames);
    }
    LiveProgEngineLeave(m_dsp);
}
