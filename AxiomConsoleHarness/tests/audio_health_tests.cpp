#include "AudioHealth.h"
#include <atomic>
#include <iostream>
#include <thread>
int main(){
    auto check=[](bool ok){if(!ok)throw std::runtime_error("health check failed");};
    AudioHealthMailbox box;AudioHealth snapshot{};
    check(!box.take(snapshot));snapshot.processedFrames=1;check(box.publish(snapshot));
    snapshot.processedFrames=2;check(box.publish(snapshot));snapshot={};
    check(box.take(snapshot));check(snapshot.processedFrames==2);check(!box.take(snapshot));
    auto text=FormatAudioHealth(snapshot);check(text.find("[AUDIO] frames=2 dropped=0") == 0);
    check(text.find("dspAvgUs=0")!=std::string::npos);check(text.find("paddingMin=0")!=std::string::npos);
    snapshot.dspCalls=2;snapshot.dspTotalMicros=12;snapshot.minRenderPadding=3;
    check(FormatAudioHealth(snapshot).find("dspAvgUs=6")!=std::string::npos);
    std::atomic<bool> done{false};std::atomic<unsigned> observed{0};
    std::thread consumer([&]{AudioHealth value;while(!done.load()){if(box.take(value)){check(value.packets==value.processedFrames);observed++;}}});
    snapshot={};box.publish(snapshot);
    while(observed.load()==0)std::this_thread::yield();
    for(unsigned i=0;i<100000;i++){AudioHealth value{};value.packets=value.processedFrames=i;box.publish(value);}
    done=true;consumer.join();check(observed>0);
    std::cout<<"health snapshot/format/coherence checks passed\n";
}
