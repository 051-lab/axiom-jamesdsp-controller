#include "ControllerProtocol.h"
#include <sstream>
namespace {
std::string quote(const std::string& text){
    std::string out="\"";static const char hex[]="0123456789abcdef";
    for(unsigned char c:text){
        if(c=='"' || c=='\\'){out+='\\';out+=static_cast<char>(c);}
        else if(c=='\n')out+="\\n";
        else if(c=='\r')out+="\\r";
        else if(c=='\t')out+="\\t";
        else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    out+='"';return out;
}
const char *state(LiveprogState value){
    switch(value){
    case LiveprogState::Published:return "published";case LiveprogState::Busy:return "busy";
    case LiveprogState::Stale:return "stale";case LiveprogState::CompileFailed:return "compile_failed";
    case LiveprogState::ReloadRequired:return "reload_required";case LiveprogState::Rejected:return "rejected";
    case LiveprogState::Closed:return "closed";case LiveprogState::ReadFailed:return "read_failed";
    default:return "updated";
    }
}
const char *section(LiveProgSection value){
    switch(value){case LIVEPROG_SECTION_INIT:return "init";case LIVEPROG_SECTION_SLIDER:return "slider";case LIVEPROG_SECTION_BLOCK:return "block";case LIVEPROG_SECTION_SAMPLE:return "sample";default:return "none";}
}
}
std::string LiveprogEventJson(const std::string& session,uint32_t pid,uint64_t sequence,const std::string& requestId,const LiveprogResult& result,uint64_t activeGeneration,const std::string& activeHash){
    std::ostringstream out;
    out<<"[JDSP] {\"schema\":1,\"kind\":\"liveprog\",\"session\":"<<quote(session)<<",\"pid\":"<<pid<<",\"sequence\":"<<sequence
       <<",\"requestId\":"<<quote(requestId)<<",\"generation\":"<<result.generation<<",\"state\":"<<quote(state(result.state))
       <<",\"path\":"<<quote(result.path)<<",\"sourceHash\":"<<quote(result.sourceHash)<<",\"activeGeneration\":"<<activeGeneration<<",\"activeHash\":"<<quote(activeHash)
       <<",\"message\":"<<quote(result.diagnostic.message)<<",\"sourceLine\":"<<result.diagnostic.sourceLine<<",\"sectionLine\":"<<result.diagnostic.sectionLine
       <<",\"section\":"<<quote(section(result.diagnostic.section))<<",\"parameters\":{";
    bool first=true;for(const auto& p:result.parameters){if(!first)out<<',';first=false;out<<quote(p.first)<<':'<<quote(p.second==LIVEPROG_PARAMETER_APPLIED?"applied":p.second==LIVEPROG_PARAMETER_RELOAD_REQUIRED?"reload_required":"rejected");}
    out<<"}}\n";return out.str();
}
std::string ScriptOutputJson(const std::string& session,uint32_t pid,const WindowsLiveprogOutputRecord& record,uint64_t dropped){
    std::ostringstream out;out<<"[JDSP] {\"schema\":1,\"kind\":\"script_output\",\"session\":"<<quote(session)<<",\"pid\":"<<pid<<",\"generation\":"<<record.generation
        <<",\"text\":"<<quote(record.text)<<",\"truncated\":"<<(record.truncated?"true":"false")<<",\"dropped\":"<<dropped<<"}\n";return out.str();
}
