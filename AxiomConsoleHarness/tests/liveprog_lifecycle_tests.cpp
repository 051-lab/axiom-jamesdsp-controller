#include "LiveprogSession.h"
extern "C" {
#include "jdsp/Effects/eel2/compilerGate.h"
}
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <memory>
#include <new>
#ifdef _DEBUG
#include <crtdbg.h>
#endif
#define REQUIRE(x) do { if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);} } while(0)
static thread_local bool countHeap=false;
static thread_local unsigned cppAllocations=0,cppFrees=0,crtEvents=0;
void* operator new(std::size_t size){if(countHeap)++cppAllocations;if(auto p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void *p) noexcept {if(countHeap && p)++cppFrees;std::free(p);}
void operator delete[](void *p) noexcept {::operator delete(p);}
void operator delete(void *p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void *p,std::size_t) noexcept {::operator delete(p);}
#ifdef _DEBUG
static int __cdecl allocationHook(int,void*,size_t,int,long,const unsigned char*,int){if(countHeap)++crtEvents;return TRUE;}
#endif
static const char *half="@init\ngain=.5;\n@slider\nc=gain;\n@block\na=c;\n@sample\nprintf(\"audio\");spl0*=a;spl1*=a;";
static std::unique_ptr<JamesDSPLib> engine(){
    auto d=std::make_unique<JamesDSPLib>();std::memset(d.get(),0,sizeof(*d));JamesDSPInit(d.get(),64,48000);JLimiterSetEnabled(d.get(),0);return d;
}
static LiveprogResult load(LiveprogSession& s,uint64_t generation,const char *source){
    LiveprogRequest r;r.generation=generation;r.source=source;r.path="same.eel";r.enabled=true;s.setDesiredGeneration(generation);return s.submit(r);
}
static void block(LiveprogSession& s,float expected,bool allowBypass=false){
    float data[130];data[0]=123;data[129]=456;
    for(unsigned i=1;i<129;i++)data[i]=(i%2)? .2f:-.4f;
    s.process(data+1,64);REQUIRE(data[0]==123 && data[129]==456);
    const bool bypass=allowBypass && std::fabs(data[1]-.2f)<1e-5f;
    for(unsigned i=1;i<129;i++){
        const float input=(i%2)? .2f:-.4f;
        REQUIRE(std::isfinite(data[i]) && std::fabs(data[i]-input*(bypass?1:expected))<1e-3f);
    }
}
static void asrcAndCapacity(){
    auto d=engine();
    {
        LiveprogSession s(d.get());REQUIRE(load(s,1,half).state==LiveprogState::Published);
        for(const float rate:{22050.0f,96000.0f,48000.0f}){
            JamesDSPSetSampleRate(d.get(),rate,0);
            LiveProgRuntimeInfo info{};REQUIRE(LiveProgRuntimeGetInfo(s.runtime(),&info)==LIVEPROG_RUNTIME_OK);
            REQUIRE(d->trueSampleRate==rate && info.format.effectiveRate==d->fs && info.format.frameCapacity==d->workChannelCapacity);
            if(rate!=48000)REQUIRE(d->enableASRC);
            // Warm real resamplers/formatter, then watch processing only.
            for(unsigned i=0;i<16;i++){
                float data[128];for(unsigned j=0;j<128;j++)data[j]=(j%2)?-.4f:.2f;s.process(data,64);
            }
            cppAllocations=cppFrees=crtEvents=0;countHeap=true;
            block(s,.5f);
            countHeap=false;REQUIRE(!cppAllocations && !cppFrees);
#ifdef _DEBUG
            REQUIRE(!crtEvents);
#endif
        }
        JamesDSPSetBlockSize(d.get(),128);
        LiveProgRuntimeInfo info{};REQUIRE(LiveProgRuntimeGetInfo(s.runtime(),&info)==LIVEPROG_RUNTIME_OK);
        REQUIRE(d->blockSizeMax==128 && info.format.frameCapacity==d->workChannelCapacity);
        float overflow[260];overflow[0]=123;overflow[259]=456;for(unsigned i=1;i<259;i++)overflow[i]=.2f;
        cppAllocations=cppFrees=crtEvents=0;countHeap=true;s.process(overflow+1,129);countHeap=false;
        REQUIRE(!cppAllocations && !cppFrees);
#ifdef _DEBUG
        REQUIRE(!crtEvents);
#endif
        REQUIRE(overflow[0]==123 && overflow[259]==456);
        for(unsigned i=1;i<259;i++)REQUIRE(overflow[i]==0);
        REQUIRE(s.close()==LIVEPROG_RUNTIME_OK);
    }
    JamesDSPFree(d.get());
}
static void heldCompiler(){
    auto d=engine();
    {
        LiveprogSession s(d.get());REQUIRE(load(s,1,half).state==LiveprogState::Published);s.output().drain();
        JDSPCompilerGateEnter();
        // Run audio on a different thread: recursive compiler ownership cannot mask an accidental wait.
        auto initialAudio=std::async(std::launch::async,[&]{block(s,.5f);});
        REQUIRE(initialAudio.wait_for(std::chrono::seconds(5))==std::future_status::ready);initialAudio.get();
        std::promise<void> started;
        auto compile=std::async(std::launch::async,[&]{started.set_value();return load(s,2,"@init\ng=.25;\n@sample\nprintf(\"replacement\");spl0*=g;spl1*=g;");});
        REQUIRE(started.get_future().wait_for(std::chrono::seconds(5))==std::future_status::ready);
        REQUIRE(compile.wait_for(std::chrono::milliseconds(0))==std::future_status::timeout);
        auto audio=std::async(std::launch::async,[&]{for(unsigned i=0;i<32;i++)block(s,.5f,true);});
        REQUIRE(audio.wait_for(std::chrono::seconds(5))==std::future_status::ready);audio.get();
        JDSPCompilerGateLeave();
        REQUIRE(compile.wait_for(std::chrono::seconds(5))==std::future_status::ready);
        auto result=compile.get();while(result.state==LiveprogState::Busy)result=s.pump();
        REQUIRE(result.state==LiveprogState::Published);s.output().drain();block(s,.25f);
        for(const auto& record:s.output().drain())REQUIRE(record.generation==2 && record.text=="replacement");
        REQUIRE(s.close()==LIVEPROG_RUNTIME_OK);
    }
    JamesDSPFree(d.get());
}
int main(int argc,char**){
    if(argc>1)REQUIRE(false);
#ifdef _DEBUG
    auto oldHook=_CrtSetAllocHook(allocationHook);
#endif
    JamesDSPGlobalMemoryAllocation();asrcAndCapacity();heldCompiler();JamesDSPGlobalMemoryDeallocation();
#ifdef _DEBUG
    _CrtSetAllocHook(oldHook);std::cout<<"Debug CRT heap processing monitor: zero events\n";
#else
    std::cout<<"Release C++ new/delete monitor: zero events; CRT heap monitor is Debug-only\n";
#endif
    std::cout<<"native lifecycle matrix passed\n";
}
