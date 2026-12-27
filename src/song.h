#pragma once
#include <QString>
#include <windows.h>
#include <atomic>
#include <thread>
#include <mutex>

class Song {
    std::atomic<bool> exit{false};
    std::thread worker;
    std::mutex lock;
    QString current;
public:
    static QString format(QString base,QString track,int limit=64){
        if(track.isEmpty()) return base;
        track=track.simplified();
        QString prefix=base+" 正在听：";
        if(limit-prefix.size()<3) prefix=base+" ";
        if(limit-prefix.size()<2) return base;
        QString text=prefix+track;
        if(text.size()<=limit) return text;
        text.truncate(limit-1);
        if(text.at(text.size()-1).isHighSurrogate()) text.chop(1);
        return text+"…";
    }
    QString read(){std::lock_guard guard(lock);return current;}
    void start(DWORD pid);
    void stop(){
        exit=true;
        if(worker.joinable()) worker.join();
        current.clear();
    }
    ~Song(){stop();}
};
