#include "LiveprogSession.h"
#include "DspConfig.h"
#include "DspControlWorker.h"
#include <filesystem>
#include <fstream>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <future>
#include <limits>
#include <sstream>

#define REQUIRE(x) do { if(!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while(0)
static const char *gainSource="@init\ngain=.5; history=0;\n@slider\ncoefficient=gain;\n@block\nactive_gain=coefficient;\n@sample\nhistory+=1;spl0*=active_gain;spl1*=active_gain;";
static void output(JamesDSPLib *d,float gain) {
    float data[130];data[0]=123;data[129]=456;
    for(int i=1;i<129;i++)data[i]=(i%2)?.2f:-.4f;
    d->processFloatMultiplexd(d,data+1,data+1,64);
    REQUIRE(data[0]==123 && data[129]==456);
    for(int i=1;i<129;i++)REQUIRE(std::fabs(data[i]-((i%2)?.2f:-.4f)*gain)<1e-5f);
}
int main(int argc,char**) {
    if(argc>1)REQUIRE(false);
    JamesDSPGlobalMemoryAllocation();
    auto d=std::make_unique<JamesDSPLib>();std::memset(d.get(),0,sizeof(*d));
    JamesDSPInit(d.get(),64,48000);JLimiterSetEnabled(d.get(),0);
    {
        LiveprogSession session(d.get());
        LiveprogRequest request;request.generation=1;request.path="same.eel";
        request.source=gainSource;request.enabled=true;
        session.setDesiredGeneration(1);
        auto result=session.submit(request);
        REQUIRE(result.state==LiveprogState::Published);
        REQUIRE(result.sourceHash.size()==64 && result.generation==1 && result.path==request.path);
        const std::string firstHash=result.sourceHash;output(d.get(),.5f);
        request.generation=2;request.parameters["gain"]=.75f;session.setDesiredGeneration(2);
        result=session.submit(request);REQUIRE(result.parameters.at("gain")==LIVEPROG_PARAMETER_APPLIED);output(d.get(),.75f);
        request.generation=3;request.frozen=true;session.setDesiredGeneration(3);
        session.submit(request);output(d.get(),1);
        request.generation=4;request.source="@init\ngain=.25;\n@slider\nc=gain;\n@block\na=c;\n@sample\nspl0*=a;spl1*=a;";
        request.parameters.clear();session.setDesiredGeneration(4);
        result=session.submit(request);REQUIRE(result.state==LiveprogState::Published && result.sourceHash!=firstHash);output(d.get(),1);
        request.generation=5;request.frozen=false;session.setDesiredGeneration(5);session.submit(request);output(d.get(),.25f);
        request.generation=6;request.source="@sample\nspl0=;";session.setDesiredGeneration(6);
        result=session.submit(request);REQUIRE(result.state==LiveprogState::CompileFailed && result.diagnostic.sourceLine==2);output(d.get(),.25f);
        request.generation=7;request.source=gainSource;session.setDesiredGeneration(8);
        REQUIRE(session.submit(request).state==LiveprogState::Stale);output(d.get(),.25f);
        auto *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);
        REQUIRE(LiveProgRuntimeTryAcquire(session.runtime(),lease)==LIVEPROG_RUNTIME_OK);
        request.generation=8;
        result=session.submit(request);REQUIRE(result.state==LiveprogState::Busy);
        session.setDesiredGeneration(9);
        REQUIRE(session.pump().state==LiveprogState::Stale);
        REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);output(d.get(),.25f);
        request.generation=9;request.source="@init\ngain=.5;\n@sample\nspl0*=gain;spl1*=gain;";request.parameters["gain"]=.1f;
        result=session.submit(request);REQUIRE(result.state==LiveprogState::ReloadRequired);
        REQUIRE(result.parameters.at("gain")==LIVEPROG_PARAMETER_RELOAD_REQUIRED);output(d.get(),.5f);
        request.generation=10;request.source=gainSource;request.parameters.clear();session.setDesiredGeneration(10);
        REQUIRE(LiveProgRuntimeTryAcquire(session.runtime(),lease=LiveProgProcessingLeaseCreate())==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.submit(request).state==LiveprogState::Busy);
        REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.pump().state==LiveprogState::Published);output(d.get(),.5f);
        request.generation=11;request.source="@sample\nspl0*=seed;spl1*=seed;";request.initialParameters["seed"]=.125f;
        session.setDesiredGeneration(11);REQUIRE(session.submit(request).state==LiveprogState::Published);output(d.get(),.125f);
        request.generation=12;request.source=gainSource;request.initialParameters.clear();session.setDesiredGeneration(12);
        REQUIRE(session.submit(request,false,[]{return false;}).state==LiveprogState::Stale);output(d.get(),.125f);
        request.generation=13;request.source="@init\nseed=.2;\n@sample\nspl0*=seed;spl1*=seed;";request.initialParameters["seed"]=.125f;
        session.setDesiredGeneration(13);REQUIRE(session.submit(request).state==LiveprogState::Published);output(d.get(),.2f);
        request.generation=14;request.source=gainSource;request.initialParameters.clear();request.parameters["gain"]=.75f;
        session.setDesiredGeneration(14);REQUIRE(session.submit(request).state==LiveprogState::Published);output(d.get(),.75f);
        const auto oldRate=d->trueSampleRate;
        JamesDSPSetSampleRate(d.get(),std::numeric_limits<float>::quiet_NaN(),0);
        REQUIRE(d->trueSampleRate==oldRate);output(d.get(),.75f);
        JamesDSPSetSampleRate(d.get(),44100,0);JamesDSPSetBlockSize(d.get(),128);
        LiveProgRuntimeInfo info{};REQUIRE(LiveProgRuntimeGetInfo(session.runtime(),&info)==LIVEPROG_RUNTIME_OK);
        REQUIRE(d->trueSampleRate==44100 && info.format.effectiveRate==d->fs && info.format.frameCapacity==d->workChannelCapacity);
        output(d.get(),.75f);
        JamesDSPSetSampleRate(d.get(),48000,0);
        request.generation=15;request.parameters.clear();session.setDesiredGeneration(15);
        std::promise<void> prepared,release;auto released=release.get_future().share();
        auto finished=std::async(std::launch::async,[&]{return session.submit(request,true,[&]{prepared.set_value();released.wait();return true;});});
        REQUIRE(prepared.get_future().wait_for(std::chrono::seconds(5))==std::future_status::ready);
        output(d.get(),.75f); // Held pre-publication control never blocks/breaks admitted audio.
        release.set_value();REQUIRE(finished.wait_for(std::chrono::seconds(5))==std::future_status::ready);
        REQUIRE(finished.get().state==LiveprogState::Published);output(d.get(),.5f);
        REQUIRE(LiveProgRuntimeTryAcquire(session.runtime(),lease=LiveProgProcessingLeaseCreate())==LIVEPROG_RUNTIME_OK);
        request.generation=16;session.setDesiredGeneration(16);
        REQUIRE(session.submit(request,true).state==LiveprogState::Busy);
        auto oldRequest=request;oldRequest.generation=15;
        REQUIRE(session.submit(oldRequest).state==LiveprogState::Stale);
        REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.pump().state==LiveprogState::Published);output(d.get(),.5f);
        REQUIRE(LiveProgRuntimeTryAcquire(session.runtime(),lease=LiveProgProcessingLeaseCreate())==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.close()==LIVEPROG_RUNTIME_BUSY);
        REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.close()==LIVEPROG_RUNTIME_OK);
        REQUIRE(session.submit(request).state==LiveprogState::Closed);
    }
    {
        const auto path=std::filesystem::temp_directory_path()/("jdsp-reload-"+std::to_string(GetCurrentProcessId())+".eel");
        auto write=[&](const char *text){std::ofstream f(path,std::ios::binary|std::ios::trunc);f<<text;};
        write(gainSource);
        DspController controller(d.get(),48000,64);
        DspConfig config;config.bassBoostEnabled=false;config.stereoWideEnabled=false;
        config.liveprogEnabled=true;config.liveprogFile=path.string();
        controller.applyConfig(config,true);JLimiterSetEnabled(d.get(),0);output(d.get(),.5f);
        write("@init\ng=.25;\n@slider\nc=g;\n@block\na=c;\n@sample\nspl0*=a;spl1*=a;");
        controller.applyConfig(config);output(d.get(),.25f);
        float large[262];large[0]=123;large[261]=456;
        for(int i=1;i<261;i++)large[i]=.2f;
        controller.process(large+1,130);
        REQUIRE(large[0]==123 && large[261]==456);
        for(int i=1;i<261;i++)REQUIRE(std::fabs(large[i]-.05f)<1e-5f);
        write("@sample\nspl0=;");controller.applyConfig(config);output(d.get(),.25f);
        const auto ini=path.string()+".ini";
        write(gainSource);REQUIRE(ConfigFile::save(ini,config));
        std::ostringstream healthOutput;auto originalOutput=std::cout.rdbuf(healthOutput.rdbuf());
        {
            DspControlWorker worker(controller,ini,false);
            AudioHealth health;health.processedFrames=123456;health.packets=7;
            REQUIRE(worker.publishHealth(health));
            JLimiterSetEnabled(d.get(),0);output(d.get(),.5f);
            write("@init\ng=.125;\n@slider\nc=g;\n@block\na=c;\n@sample\nspl0*=a;spl1*=a;");
            const auto generation=worker.requestReload();
            REQUIRE(worker.waitForControl(generation,std::chrono::seconds(5)));
            JLimiterSetEnabled(d.get(),0);output(d.get(),.125f);
        }
        std::cout.rdbuf(originalOutput);
        REQUIRE(healthOutput.str().find("[AUDIO] frames=123456 dropped=0 silent=0 packets=7")!=std::string::npos);
        std::filesystem::remove(ini);
        std::filesystem::remove(path);
    }
    JamesDSPFree(d.get());JamesDSPGlobalMemoryDeallocation();
    std::cout << "owned LiveProg session passed\n";
}
