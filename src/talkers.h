#pragma once
#include <ts3_functions.h>

inline bool channelSpeaking(const TS3Functions &api,uint64 server,uint64 room,anyID self,anyID bot=0){
    anyID *clients=nullptr;
    if(!server || api.getChannelClientList(server,room,&clients) || !clients) return false;
    bool talking=false;
    for(auto p=clients; *p; ++p){
        if(*p==self || *p==bot) continue;
        int state=0,whisper=0;
        if(!api.getClientVariableAsInt(server,*p,CLIENT_FLAG_TALKING,&state) &&
           state==STATUS_TALKING && !api.isReceivingWhisper(server,*p,&whisper) && !whisper){
            talking=true;
            break;
        }
    }
    api.freeMemory(clients);
    return talking;
}
