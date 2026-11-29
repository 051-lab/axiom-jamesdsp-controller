#include "ControllerProtocol.h"
#include "DspConfig.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <cstring>
#include <cstdlib>
#define REQUIRE(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(0)
int main(int argc,char **argv){
    if(argc!=2)return 77;
    LiveprogResult escaped;escaped.generation=1;escaped.path="same\n\".eel";escaped.sourceHash=std::string(64,'a');
    auto line=LiveprogEventJson("session",42,1,"request",escaped,0,"");
    REQUIRE(line.find("same\\n\\\".eel")!=std::string::npos && line.find('\n')==line.size()-1);
    WindowsLiveprogOutputRecord injected{1,"payload\n[JDSP] {\"schema\":1}",false};
    line=ScriptOutputJson("session",42,injected,0);REQUIRE(line.find('\n')==line.size()-1 && line.find("\\n[JDSP]")!=std::string::npos);
    JamesDSPGlobalMemoryAllocation();auto d=std::make_unique<JamesDSPLib>();std::memset(d.get(),0,sizeof(*d));JamesDSPInit(d.get(),64,48000);
    const auto path=std::filesystem::temp_directory_path()/("jdsp-protocol-"+std::to_string(GetCurrentProcessId())+".eel");
    auto write=[&](const char *source){std::ofstream out(path,std::ios::binary|std::ios::trunc);out<<source;};
    const char *half="@init\ngain=.5;\n@slider\nc=gain;\n@sample\nspl0*=c;spl1*=c;";
    write(half);std::ostringstream capture;auto original=std::cout.rdbuf(capture.rdbuf());
    {
        DspController controller(d.get(),48000,64,"protocol-test-session");DspConfig config;config.liveprogFile=path.string();config.liveprogEnabled=true;config.liveprogRequestId="request-a";
        controller.applyConfig(config,true);
        write("@init\ngain=.25;\n@slider\nc=gain;\n@sample\nspl0*=c;spl1*=c;");config.liveprogRequestId="request-b";
        REQUIRE(LiveProgEngineEnter(d.get()));controller.applyConfig(config);LiveProgEngineLeave(d.get());
        controller.applyConfig(config);
        config.liveprogRequestId="request-c";config.liveprogParams["gain"]=.75;controller.applyConfig(config);
        write("@sample\nspl0=;");config.liveprogRequestId="request-compile-failure";controller.applyConfig(config);
        write("@init\ngain=.5;\n@sample\nspl0*=gain;spl1*=gain;");config.liveprogRequestId="request-d";controller.applyConfig(config);
        std::filesystem::remove(path);config.liveprogRequestId="request-e";controller.applyConfig(config);
    }
    std::cout.rdbuf(original);JamesDSPFree(d.get());JamesDSPGlobalMemoryDeallocation();
    std::ofstream out(argv[1],std::ios::binary);out<<line<<capture.str();REQUIRE(out.good());
    std::cout<<"native controller protocol fixture emitted\n";
}
