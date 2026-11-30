#pragma once
#include "DspConfig.h"
#include "AudioHealth.h"
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <thread>

/* Owns serialized config I/O, source compilation, publication retries and
 * retirement. Destruction invalidates pending publication and joins control;
 * the host must stop audio before destroying the controller itself. */
class DspControlWorker {
public:
    DspControlWorker(DspController& controller,std::string configFile,bool watch);
    ~DspControlWorker();
    DspControlWorker(const DspControlWorker&)=delete;
    DspControlWorker& operator=(const DspControlWorker&)=delete;
    uint64_t requestReload();
    void requestStatus();
    bool publishHealth(const AudioHealth& snapshot) noexcept {return m_health.publish(snapshot);}
    // Acknowledges the control attempt, not publication or physical audio.
    bool waitForControl(uint64_t generation,std::chrono::milliseconds timeout);
private:
    AudioHealthMailbox m_health;
    DspController& m_controller;
    std::string m_configFile;
    bool m_watch;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::atomic<uint64_t> m_requested{1};
    uint64_t m_completed=0;
    std::atomic<bool> m_stop{false},m_status{false};
    bool m_ready=false,m_failed=false;
    std::string m_error;
    std::thread m_thread;
    void run();
};
