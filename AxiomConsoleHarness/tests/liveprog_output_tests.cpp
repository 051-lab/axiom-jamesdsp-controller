#include "LiveprogSession.h"
#include "WindowsLiveprogOutput.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <thread>
#define REQUIRE(x) do { if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);} } while(0)
static std::unique_ptr<JamesDSPLib> engine(){
    auto d=std::make_unique<JamesDSPLib>();std::memset(d.get(),0,sizeof(*d));
    JamesDSPInit(d.get(),64,48000);JLimiterSetEnabled(d.get(),0);return d;
}
static void load(LiveprogSession& session,uint64_t generation,const char *source){
    LiveprogRequest r;r.generation=generation;r.path="original.eel";r.source=source;r.enabled=true;
    session.setDesiredGeneration(generation);REQUIRE(session.submit(r).state==LiveprogState::Published);
}
int main(int argc,char**){
    if(argc>1)REQUIRE(false);
    JamesDSPGlobalMemoryAllocation();auto a=engine(),b=engine();
    {
        LiveprogSession first(a.get()),second(b.get());
        load(first,1,"@init\nprintf(\"init A\");\n@sample\nprintf(\"audio A\");spl0*=.5;spl1*=.5;");
        load(second,5,"@init\nprintf(\"init B\");\n@sample\nprintf(\"audio B\");spl0*=.25;spl1*=.25;");
        auto records=first.output().drain();REQUIRE(records.size()==1 && records[0].text=="init A" && records[0].generation==1);
        records=second.output().drain();REQUIRE(records.size()==1 && records[0].text=="init B" && records[0].generation==5);
        float data[130];data[0]=123;data[129]=456;
        for(int i=1;i<129;i++)data[i]=.2f;
        first.process(data+1,64);REQUIRE(data[0]==123 && data[129]==456);
        for(int i=1;i<129;i++)REQUIRE(data[i]==.1f);
        records=first.output().drain();REQUIRE(records.size()==64);
        for(const auto& r:records)REQUIRE(r.text=="audio A" && r.generation==1 && !r.truncated);
        REQUIRE(second.output().drain().empty());
        first.process(data+1,64);first.process(data+1,64);
        REQUIRE(first.output().dropped()>=64 && first.output().drain().size()==64);
        second.process(data+1,64);records=second.output().drain();
        for(const auto& r:records)REQUIRE(r.text=="audio B" && r.generation==5);
        REQUIRE(first.output().drain().empty());
        // Nested thread-local ownership restores the prior engine, never a global sink.
        {WindowsLiveprogOutputScope outer(first.output(),8);
         {WindowsLiveprogOutputScope inner(second.output(),9);writeCircularStringBuf(const_cast<char*>("nested B"));}
         writeCircularStringBuf(const_cast<char*>("restored A"));}
        records=first.output().drain();REQUIRE(records.size()==1 && records[0].generation==8 && records[0].text=="restored A");
        records=second.output().drain();REQUIRE(records.size()==1 && records[0].generation==9 && records[0].text=="nested B");
        std::string longText(2048,'x');
        {WindowsLiveprogOutputScope scope(first.output(),10);writeCircularStringBuf(longText.data());}
        records=first.output().drain();REQUIRE(records.size()==1 && records[0].truncated && records[0].text.size()==511);
        writeCircularStringBuf(const_cast<char*>("unowned output"));
        REQUIRE(first.output().drain().empty() && second.output().drain().empty());
        const auto before=first.output().dropped();
        auto flood=[&](uint64_t generation,const char *text){WindowsLiveprogOutputScope scope(first.output(),generation);for(unsigned i=0;i<5000;i++)writeCircularStringBuf(const_cast<char*>(text));};
        std::thread producerA(flood,20,"producer A"),producerB(flood,21,"producer B");
        producerA.join();producerB.join();records=first.output().drain();
        REQUIRE(records.size()==64 && first.output().dropped()-before==10000-64);
        for(const auto& r:records)REQUIRE((r.generation==20 && r.text=="producer A") || (r.generation==21 && r.text=="producer B"));
        // Reload changes audio identity while another engine retains its own identity.
        load(first,2,"@init\nprintf(\"replacement\");\n@sample\nprintf(\"new A\");");
        first.output().drain();first.process(data+1,64);records=first.output().drain();
        for(const auto& r:records)REQUIRE(r.generation==2 && r.text=="new A");
        REQUIRE(second.output().drain().empty());
    }
    JamesDSPFree(a.get());JamesDSPFree(b.get());JamesDSPGlobalMemoryDeallocation();
    std::cout<<"owned bounded output passed\n";
}
