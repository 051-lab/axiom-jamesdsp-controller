#include "DspControlWorker.h"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
uint64_t stamp(const std::string& file){
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExA(file.c_str(),GetFileExInfoStandard,&data))return 0;
    return (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime)<<32)|data.ftLastWriteTime.dwLowDateTime;
}
}
DspControlWorker::DspControlWorker(DspController& controller,std::string file,bool watch)
    :m_controller(controller),m_configFile(std::move(file)),m_watch(watch){
    m_thread=std::thread([this]{run();});
    std::unique_lock<std::mutex> lock(m_mutex);
    m_changed.wait(lock,[this]{return m_ready;}); // Startup only; audio is not running yet.
    if(m_failed){auto error=m_error;lock.unlock();m_thread.join();throw std::runtime_error(error);}
}
DspControlWorker::~DspControlWorker(){
    {std::lock_guard<std::mutex> lock(m_mutex);m_stop=true;}
    m_changed.notify_all();if(m_thread.joinable())m_thread.join();
}
uint64_t DspControlWorker::requestReload(){
    auto before=m_requested.load();
    if(before==(std::numeric_limits<uint64_t>::max)())return before;
    // One bounded attempt; a racing producer already queued the next generation.
    m_requested.compare_exchange_strong(before,before+1);
    m_changed.notify_all();return m_requested.load();
}
void DspControlWorker::requestStatus(){m_status=true;m_changed.notify_all();}
bool DspControlWorker::waitForControl(uint64_t generation,std::chrono::milliseconds timeout){
    std::unique_lock<std::mutex> lock(m_mutex);
    return m_changed.wait_for(lock,timeout,[&]{return m_completed>=generation || m_failed || m_stop;}) && !m_failed && m_completed>=generation;
}
void DspControlWorker::run(){
    try {
        DspConfig config;uint64_t configStamp=stamp(m_configFile);bool first=true;
        for(;;){
            uint64_t generation;bool reload,status;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                if(!first)m_changed.wait_for(lock,std::chrono::milliseconds(100),[this]{return m_stop || m_requested>m_completed || m_status;});
                if(m_stop){
                    lock.unlock();AudioHealth health;
                    if(m_health.take(health))std::cout<<FormatAudioHealth(health)<<std::endl;
                    break;
                }
                const auto nextStamp=stamp(m_configFile);
                if(m_watch && nextStamp!=configStamp){
                    if(m_requested==(std::numeric_limits<uint64_t>::max)())throw std::overflow_error("watch generation exhausted");
                    ++m_requested;
                }
                generation=m_requested.load();reload=first || generation>m_completed;status=m_status.exchange(false);
            }
            AudioHealth health;
            if(m_health.take(health))std::cout<<FormatAudioHealth(health)<<std::endl;
            if(reload){configStamp=stamp(m_configFile);ConfigFile::load(m_configFile,config);}
            auto current=[this,generation,configStamp]{
                std::lock_guard<std::mutex> lock(m_mutex);
                return !m_stop && generation==m_requested && (!m_watch || stamp(m_configFile)==configStamp);
            };
            m_controller.applyConfig(config,first,std::move(current));
            if(first || status)m_controller.printStatus();
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if(generation>m_completed)m_completed=generation;
                m_ready=true;
            }
            m_changed.notify_all();first=false;
        }
    } catch(const std::exception& error){
        {std::lock_guard<std::mutex> lock(m_mutex);m_failed=true;m_ready=true;m_error=error.what();}
        std::cerr<<"[CONTROL] "<<error.what()<<std::endl;m_changed.notify_all();
    }
}
