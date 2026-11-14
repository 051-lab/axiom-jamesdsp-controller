#include "LiveprogSession.h"
#include "DspConfig.h"
#include <stdexcept>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#define REQUIRE(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(0)
static void output(LiveprogSession& session){
    float data[130];data[0]=123;data[129]=456;for(unsigned i=1;i<129;i++)data[i]=.2f;
    session.process(data+1,64);REQUIRE(data[0]==123 && data[129]==456);
    for(unsigned i=1;i<129;i++)REQUIRE(std::fabs(data[i]-.1f)<1e-5f);
}
int main(int argc,char**){
    if(argc>1)REQUIRE(false);
    JamesDSPGlobalMemoryAllocation();auto d=std::make_unique<JamesDSPLib>();std::memset(d.get(),0,sizeof(*d));JamesDSPInit(d.get(),64,48000);JLimiterSetEnabled(d.get(),0);
    {
        LiveprogSession s(d.get());LiveprogRequest r;r.generation=1;r.path="original.eel";r.source="@init\ng=.5;\n@slider\nc=g;\n@sample\nspl0*=c;spl1*=c;";r.enabled=true;
        s.setDesiredGeneration(1);REQUIRE(s.submit(r).state==LiveprogState::Published);output(s);
        auto original=d->tmpBuffer[0];
        auto unchanged=[&]{LiveProgRuntimeInfo info{};REQUIRE(LiveProgRuntimeGetInfo(s.runtime(),&info)==LIVEPROG_RUNTIME_OK);REQUIRE(d->tmpBuffer[0]==original && d->blockSizeMax==64 && d->trueSampleRate==48000 && d->fs==48000 && !d->directSampleRate && info.format.frameCapacity==64 && info.format.effectiveRate==48000);output(s);};
        JamesDSPFailNextEngineBufferForTests();JamesDSPSetBlockSize(d.get(),128);unchanged();
        JamesDSPSetDirectSampleRate(d.get(),1);JamesDSPFailNextEngineBufferForTests();JamesDSPSetSampleRate(d.get(),96000,0);unchanged();
        r.generation=2;r.source="@sample\nspl0*=.25;spl1*=.25;";s.setDesiredGeneration(2);
        LiveProgRuntimeFailNextCandidateAllocationForTests();auto result=s.submit(r);
        REQUIRE(result.state==LiveprogState::CompileFailed && result.diagnostic.kind==LIVEPROG_DIAGNOSTIC_ALLOCATION);unchanged();
        REQUIRE(LiveProgRuntimeSetRevisionForTests(s.runtime(),UINT64_MAX)==LIVEPROG_RUNTIME_OK);
        JamesDSPSetBlockSize(d.get(),128);unchanged();
        JamesDSPSetDirectSampleRate(d.get(),1);JamesDSPSetSampleRate(d.get(),96000,0);unchanged();
        REQUIRE(s.close()==LIVEPROG_RUNTIME_OK);
    }
    JamesDSPFree(d.get());
    std::memset(d.get(),0,sizeof(*d));PSRCFailAllocationAfterForTests(1);JamesDSPInit(d.get(),64,22050);PSRCFailAllocationAfterForTests(0);
    REQUIRE(!d->tmpBuffer[0]);bool rejected=false;
    try{DspController controller(d.get(),22050,64);}catch(const std::runtime_error&){rejected=true;}
    REQUIRE(rejected);JamesDSPFree(d.get());JamesDSPGlobalMemoryDeallocation();
    std::cout<<"Windows allocation/revision failure transactions passed; probe-only binary\n";
}
