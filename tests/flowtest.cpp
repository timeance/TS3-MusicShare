#include "capture.h"
#include "botlink.h"
#include "rename.h"
#include <QCoreApplication>
#include <cassert>
#include <iostream>

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    if(argc>1){
        std::cout<<"ID 12 test-id"<<std::endl;
        bool allowed=false;
        for(std::string line; std::getline(std::cin,line);){
            if(line=="stop") return 0;
            if(line=="pause") allowed=false;
            if(line=="mono" || line=="stereo") allowed=true;
            if(line.rfind("a ",0)==0) std::cout<<(allowed?"audio":"leak")<<std::endl;
            if(line.rfind("move ",0)==0){
                if(allowed) return 4;
                std::cout<<(line=="move 20 "?"moving":"MOVE denied")<<std::endl;
            }
        }
        return 5;
    }
    TS3Functions api{};
    static uint64 actual=10;
    api.getChannelOfClient=[](uint64,anyID client,uint64 *where){assert(client==12);*where=actual;return 0u;};
    api.getClientVariableAsString=[](uint64,anyID,size_t,char **out){*out=_strdup("test-id");return 0u;};
    api.freeMemory=[](void *p){free(p);return 0u;};
    api.getChannelConnectInfo=[](uint64,uint64,char*,char*,size_t){return 0u;};
    api.getChannelVariableAsInt=[](uint64,uint64,size_t,int *out){*out=CODEC_OPUS_MUSIC;return 0u;};
    BotLink bot;
    assert(bot.botName("小明")=="小明(bot)");
    assert(bot.botName(QString(30,'a'))==QString(25,'a')+"(bot)");
    assert(bot.botName(QString(24,'a')+"🎧")==QString(24,'a')+"(bot)");
    {
        Rename r;
        auto base=bot.botName("Melody");
        QString song="这是一首用于测试长昵称的歌曲 - 测试歌手";
        auto full=r.update(0,base,song,{},{});
        assert(full.size()>30);
        assert(r.update(2000,base,song,base,"1541 invalid_size").isEmpty());
        auto brief=r.update(10000,base,song,base,{});
        assert(brief.startsWith(base) && brief.size()<=30 && brief.endsWith("…"));
        r.update(12000,base,song,brief,"LOCAL TimeoutException");
        assert(r.confirmed==brief && r.notice.isEmpty());
        assert(!r.update(20000,base,"短歌",brief,{}).isEmpty());
        r.update(22000,base,"短歌",brief,"524 flooding");
        assert(r.update(80000,base,"短歌",brief,{}).isEmpty());
        assert(!r.update(83000,base,"新歌",brief,{}).isEmpty());
        r.update(85000,base,"新歌",brief,"2568 insufficient");
        assert(r.blocked && r.notice.contains("权限"));
        puts("Nickname fallback, readback, flood delay and permissions OK");
    }
    bot.process.start(app.applicationFilePath(),QStringList{"--mock"});
    assert(bot.process.waitForStarted() && bot.process.waitForReadyRead(3000));
    bot.active=true; bot.destination=10; bot.waiting.start();
    assert(bot.sync(api,1,10).isEmpty() && bot.streaming);
    assert(bot.mutePlayback(1,12) && !bot.mutePlayback(2,12) && !bot.mutePlayback(1,13));
    Mixer m; m.server=1;
    {
        std::lock_guard guard(m.lock);
        std::thread callback([&]{
            int flags=0;
            short pcm[1920]{};
            assert(!m.mix(1,pcm,960,2,&flags,true));
        });
        callback.join();
    }
    short signal[5760]; std::fill_n(signal,5760,1000);
    auto frame=[&]{m.push(signal,2880);bot.send(m);};
    frame();
    assert(bot.process.waitForReadyRead(2000) && bot.process.readLine().trimmed()=="audio");
    bot.changed=true;
    frame();
    assert(bot.sync(api,1,20).isEmpty() && !bot.streaming);
    frame(); Sleep(380);
    assert(bot.sync(api,1,20).isEmpty() && !bot.streaming);
    assert(bot.process.waitForReadyRead(2000) && bot.process.readLine().trimmed()=="moving");
    actual=20;
    assert(bot.sync(api,1,20).isEmpty() && bot.streaming);
    assert(!bot.requested);
    frame();
    assert(bot.process.waitForReadyRead(2000) && bot.process.readLine().trimmed()=="audio");
    assert(bot.sync(api,1,30).isEmpty() && !bot.streaming);
    Sleep(380);
    assert(bot.sync(api,1,30).isEmpty());
    assert(bot.process.waitForReadyRead(2000) && bot.sync(api,1,30).contains("denied"));
    bot.stop();
    assert(!bot.active && !bot.id && bot.process.exitCode()==0);
    assert(bot.mutePlayback(1,12));
    bot.newConnection(1,12);
    assert(!bot.mutePlayback(1,12));
    bot.process.start(app.applicationFilePath(),QStringList{"--mock"});
    assert(bot.process.waitForStarted() && bot.process.waitForReadyRead(3000));
    bot.active=true; bot.destination=20; bot.waiting.start();
    assert(bot.sync(api,1,20).isEmpty() && bot.streaming);
    // Only the bot was moved. Never pull it back into the owner's channel.
    actual=30; bot.changed=true;
    assert(bot.sync(api,1,20).contains("已离开") && !bot.streaming && !bot.requested);
    bot.stop();
    Sleep(400);
    assert(!bot.mutePlayback(1,12));
    puts("Bot removal, local playback tail and client ID reuse OK");
    puts("Follow: initial join, pause, transfer, resume, denial, stop OK");
}
