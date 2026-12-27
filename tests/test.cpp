#include "capture.h"
#include <ts3_functions.h>
#include "talkers.h"
#include <cassert>
#include <cstdio>
#include <mmsystem.h>
int main(){
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_USER_DIRS);
    const auto qtBin = _wgetenv(L"QT_BIN_DIR");
    assert(qtBin && AddDllDirectory(qtBin));
    wchar_t path[MAX_PATH];
    GetFullPathNameW(L".\\plugins\\audio_share_win64.dll",MAX_PATH,path,nullptr);
    auto dll=LoadLibraryW(path);
    if(!dll){printf("DLL error %lu\n",GetLastError());return 1;}
    auto version=(int(*)())GetProcAddress(dll,"ts3plugin_apiVersion");
    assert(version && version()==26);
    for(auto name:{"name","author","init","shutdown","configure","initMenus","initHotkeys",
                   "onEditCapturedVoiceDataEvent","setFunctionPointers","registerPluginID","freeMemory"}){
        char key[128]; sprintf_s(key,"ts3plugin_%s",name);
        assert(GetProcAddress(dll,key));
    }
    auto init=(int(*)())GetProcAddress(dll,"ts3plugin_init");
    auto edit=(void(*)(uint64,short*,int,int,int*))GetProcAddress(dll,"ts3plugin_onEditCapturedVoiceDataEvent");
    auto shutdown=(void(*)())GetProcAddress(dll,"ts3plugin_shutdown");
    _putenv_s("TS3_AUDIO_SHARE_MODE","music-only");
    assert(init()==0);
    short probe[]={1000,-3000,42,32767};
    int bits=2;
    edit(1,probe,2,2,&bits);
    assert(bits==1 && std::all_of(probe,probe+4,[](short v){return v==0;}));
    shutdown();
    _putenv_s("TS3_AUDIO_SHARE_MODE","");
    assert(init()==0);
    probe[0]=3200; bits=2;
    edit(1,probe,2,2,&bits);
    assert(bits==2 && probe[0]==3200);
    shutdown();
    FreeLibrary(dll);
    Mixer m;
    short in[5760],out[1920];
    std::fill_n(in,5760,10000); std::fill_n(out,1920,3000);
    int flags=0;
    m.server=1; m.duck=false; m.music=50;
    m.push(in,2880);
    m.mix(2,out,960,1,&flags); assert(!flags && out[0]==3000);
    m.mix(1,out,960,1,&flags); assert(flags==3 && out[959]==5000);
    flags=2; m.mix(1,out,960,1,&flags); assert(flags==3 && out[0]==10000);
    out[1]=32000; m.mix(1,out,960,2,&flags); assert(out[1]==32767 && out[1919]==8000);
    flags=0; m.mix(1,out,960,1,&flags); assert(!flags);
    m.reset(); m.duck=true; m.push(in,2880);
    std::fill_n(out,1920,3000); flags=2;
    m.mix(1,out,960,1,&flags); assert(out[959]<out[0] && out[959]>3000);
    m.server=0; flags=2; out[0]=2345;
    m.mix(1,out,960,1,&flags); assert(out[0]==2345 && flags==2);
    puts("DLL + mixer OK");
    m.reset(); m.server=1; m.push(in,2880);
    flags=2; out[0]=25000;
    m.mix(1,out,960,1,&flags,true);
    assert(out[0]==5000 && flags==3);
    m.server=0; flags=2; out[0]=25000;
    m.mix(1,out,960,1,&flags,true);
    assert(out[0]==0 && flags==1);
    puts("Music-only isolation OK");
    {
        TS3Functions api{};
        static anyID clients[]={1,2,3,4,0};
        static int speaking[]={0,1,0,0,1};
        api.getChannelClientList=[](uint64,uint64,anyID **p){*p=clients;return 0u;};
        api.getClientVariableAsInt=[](uint64,anyID id,size_t,int *p){*p=speaking[id];return 0u;};
        api.isReceivingWhisper=[](uint64,anyID id,int *p){*p=id==4;return 0u;};
        api.freeMemory=[](void*){return 0u;};
        assert(!channelSpeaking(api,1,5,1));
        m.reset(); m.server=1; m.duck=false;
        auto play=[&](int frames){
            m.othersTalking=channelSpeaking(api,1,5,1);
            for(int i=0;i<frames;i++){
                m.push(in,i==0 && m.count==0?1920:960);
                m.mix(1,out,960,1,&flags,true);
            }
            return out[959];
        };
        speaking[2]=1;
        assert(play(5)==5000);
        m.duckOthers=true;
        assert(play(10)<=1501);
        speaking[3]=1; play(1); speaking[2]=0;
        assert(play(30)<=1501);
        speaking[3]=0;
        assert(play(10)<=1501);
        assert(play(70)>4950);
        speaking[2]=1;
        assert(play(10)<=1501);
        m.duckOthers=false;
        assert(play(40)>4950);
        puts("Channel ducking OK");
    }
    Capture c(m);
    DWORD pid=GetCurrentProcessId();
    c.start(pid,1,OpenProcess(SYNCHRONIZE,FALSE,pid));
    for(int i=0;i<100 && c.result==E_PENDING;i++) Sleep(20);
    Sleep(150);
    printf("WASAPI process capture: 0x%08lx\n",c.result.load());
    bool ok=c.result==S_OK;
    if(ok){
        HWAVEOUT device=nullptr;
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        auto err=waveOutOpen(&device,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL);
        if(err){printf("waveOutOpen: %u\n",err);return 3;}
        short signal[24000];
        for(int i=0;i<24000;i++) signal[i]=short((i/32)%2 ? 4 : -4);
        WAVEHDR hdr{};
        hdr.lpData=(LPSTR)signal;
        hdr.dwBufferLength=sizeof(signal);
        assert(!waveOutPrepareHeader(device,&hdr,sizeof(hdr)));
        m.peak=0;
        assert(!waveOutWrite(device,&hdr,sizeof(hdr)));
        Sleep(550);
        waveOutReset(device);
        waveOutUnprepareHeader(device,&hdr,sizeof(hdr));
        waveOutClose(device);
        printf("Loopback peak: %d\n",m.peak.load());
        ok=m.peak>0;
    }
    c.stop();
    return ok?0:2;
}
