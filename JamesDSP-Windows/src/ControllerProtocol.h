#pragma once
#include "LiveprogSession.h"
std::string LiveprogEventJson(const std::string& session,uint32_t pid,uint64_t sequence,const std::string& requestId,const LiveprogResult& result,uint64_t activeGeneration,const std::string& activeHash);
std::string ScriptOutputJson(const std::string& session,uint32_t pid,const WindowsLiveprogOutputRecord& record,uint64_t dropped);
