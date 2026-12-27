#pragma once
#include <algorithm>
#include <atomic>
#include <array>
#include <mutex>
#include <cmath>
#include <cstdint>

struct Mixer {
    struct Frame { short l,r; };
    std::array<Frame, 9600> fifo{};
    std::mutex lock;
    size_t first=0, count=0;
    float gain=1;
    int hold=0,remoteHold=0;
    bool primed=false;
    std::atomic<int> music{35}, mic{100}, peak{0}, callbacks{0}, sent{0};
    std::atomic<bool> duck{true},selfTalking{false};
    std::atomic<bool> duckOthers{false},othersTalking{false};
    std::atomic<uint64_t> server{0};

    void reset() {
        std::lock_guard guard(lock);
        first=count=hold=remoteHold=0;
        othersTalking=selfTalking=false;
        gain=1; primed=false; peak=callbacks=sent=0;
    }
    void push(const short *pcm, unsigned frames) {
        std::lock_guard guard(lock);
        int level=0;
        for(unsigned i=0;i<frames;i++) {
            Frame f=pcm ? Frame{pcm[i*2],pcm[i*2+1]} : Frame{};
            level=std::max({level,std::abs(int(f.l)),std::abs(int(f.r))});
            fifo[(first+count)%fifo.size()]=f;
            if(count==fifo.size()) first=(first+1)%fifo.size();
            else ++count;
        }
        peak=std::max(level,peak.load());
    }
    // A missed lock is not silence: the bot must not end the Opus stream for it.
    bool mix(uint64_t id,short *dst,int n,int ch,int *flags,bool musicOnly=false) {
        if(musicOnly && dst && flags && n>0 && ch>0){
            std::fill_n(dst,size_t(n)*ch,short(0));
            *flags=(*flags|1)&~2;
        }
        if(!id || server!=id || !dst || !flags || n<=0 || n>4800 || (ch!=1 && ch!=2)) return false;
        ++callbacks;
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard || server!=id) return false;
        const bool voice=(*flags&2)!=0;
        const float mv=mic.load()*.01f, song=music.load()*.01f;
        if(duck && selfTalking) hold=14400;
        if(voice && mv>0 && duck) {
            double energy=0;
            for(int i=0;i<n*ch;i++) energy+=double(dst[i])*dst[i];
            if(energy>double(n*ch)*450*450) hold=14400;
        }
        if(!duckOthers) remoteHold=0;
        else if(othersTalking) remoteHold=14400;
        const float target=((duck && hold>0) || remoteHold>0) ? .30f : 1.f;
        remoteHold=std::max(0,remoteHold-n);
        hold=std::max(0,hold-n);
        if(!primed && count>=size_t(std::max(1440,n))) primed=true;
        if(count>7200) { first=(first+count-3360)%fifo.size(); count=3360; }
        int available=primed ? std::min<int>(n,int(count)) : 0;
        // Never transmit a microphone frame TS would have suppressed.
        bool audible=false;
        if(song>0) for(int i=0;i<available;i++) {
            auto f=fifo[(first+i)%fifo.size()];
            if(f.l || f.r) { audible=true; break; }
        }
        if(audible || (voice && mv!=1)) {
            for(int i=0;i<n;i++) {
                gain+=(target-gain)*(target<gain ? .0015f : .00012f);
                auto f=i<available ? fifo[(first+i)%fifo.size()] : Frame{};
                for(int j=0;j<ch;j++) {
                    float x=ch==1 ? (f.l+f.r)*.5f : (j ? f.r : f.l);
                    short &v=dst[i*ch+j];
                    v=short(std::clamp((voice ? v*mv : 0.f)+x*song*gain,-32768.f,32767.f));
                }
            }
            *flags|=1;
            if(audible) { *flags|=2; ++sent; }
        }
        first=(first+available)%fifo.size(); count-=available;
        if(available<n) primed=false;
        return true;
    }
};
