#pragma once
#include "song.h"

struct Rename {
    QString pending,confirmed,notice,failed;
    int limit=64,retries=0;
    qint64 sentAt=0,next=0;
    bool blocked=false;

    QString update(qint64 now,QString base,QString track,QString actual,QByteArray reply){
        if(blocked) return {};
        if(confirmed.isEmpty()) confirmed=base;
        if(!pending.isEmpty()){
            if(actual==pending){
                confirmed=pending;
                notice.clear(); failed.clear(); retries=0;
            }else{
                if(now-sentAt<1500 || ((reply.isEmpty() || reply=="OK") && now-sentAt<12000)) return {};
                int code=reply.split(' ').first().toInt();
                auto detail=reply.isEmpty() || reply=="OK" ? QString("未收到频道确认") : QString::fromLatin1(reply);
                if(code==0xa08 || code==0xa0c){
                    notice="机器人没有改名权限："+detail;
                    blocked=true;
                }else if(code==0x20c || code==0xd03){
                    notice="改名过于频繁，稍后重试："+detail;
                    next=now+60000;
                    if(++retries>1){failed=pending;notice="改名受到限制："+detail;}
                }else if(limit==64 && pending.size()>30 && (code==0x605 || code==0x602 || code==0x202 || !code)){
                    limit=30;
                    notice="将尝试较短的昵称："+detail;
                }else if(!code && retries++==0){
                    notice="改名未确认，稍后重试："+detail;
                    next=now+20000;
                }else{
                    failed=pending;
                    notice=(code==0x201?"昵称已被占用：":"昵称未更新：")+detail;
                }
            }
            pending.clear();
        }
        if(blocked || now<next) return {};
        auto desired=Song::format(base,track,limit);
        if(desired==base && !track.isEmpty()){
            notice="昵称剩余空间不足，请缩短主昵称";
        }
        if(desired==confirmed || desired==failed) return {};
        if(!failed.isEmpty()){failed.clear();retries=0;}
        pending=desired;sentAt=now;next=now+10000;
        return pending;
    }
};
