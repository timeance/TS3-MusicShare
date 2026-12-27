#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include "song.h"
using namespace winrt::Windows::Media::Control;

static QString trackFor(DWORD pid){
    try {
        auto mgr=GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if(mgr) for(auto session:mgr.GetSessions()){
            if(!session) continue;
            auto source=QString::fromWCharArray(session.SourceAppUserModelId().c_str()).toLower();
            if(!source.contains("cloudmusic") && !source.contains("netease.163music")) continue;
            auto playback=session.GetPlaybackInfo();
            if(!playback || playback.PlaybackStatus()!=GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) continue;
            auto p=session.TryGetMediaPropertiesAsync().get();
            if(!p) continue;
            auto title=QString::fromWCharArray(p.Title().c_str()).simplified();
            auto artist=QString::fromWCharArray(p.Artist().c_str()).simplified();
            if(!title.isEmpty() && !artist.isEmpty()) return title+" - "+artist;
        }
    } catch(const winrt::hresult_error&) {}
    struct Search { DWORD id; QString found; } search{pid,{}};
    EnumWindows([](HWND hwnd,LPARAM data)->BOOL{
        auto &s=*reinterpret_cast<Search*>(data);
        DWORD owner=0;
        GetWindowThreadProcessId(hwnd,&owner);
        if(owner!=s.id) return TRUE;
        WCHAR cls[128]{},title[512]{};
        GetClassNameW(hwnd,cls,128);
        if(wcscmp(cls,L"OrpheusBrowserHost")!=0) return TRUE;
        GetWindowTextW(hwnd,title,512);
        QString text=QString::fromWCharArray(title).simplified();
        if(text.endsWith(" - 网易云音乐")) text.chop(QString(" - 网易云音乐").size());
        if(!text.contains(" - ")) return TRUE;
        s.found=text;
        return FALSE;
    },reinterpret_cast<LPARAM>(&search));
    return search.found;
}

void Song::start(DWORD pid){
    stop();
    exit=false;
    worker=std::thread([this,pid]{
        auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        while(!exit){
            auto text=trackFor(pid);
            {std::lock_guard guard(lock); current=text;}
            for(int i=0;i<20 && !exit;i++) Sleep(100);
        }
        if(SUCCEEDED(hr)) CoUninitialize();
    });
}
