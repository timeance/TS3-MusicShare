#pragma once
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QElapsedTimer>
#include <ts3_functions.h>
#include "mixer.h"

struct BotLink {
    QProcess process;
    QElapsedTimer waiting;
    inline static std::atomic<anyID> id{0};
    inline static std::atomic<bool> active{false},changed{false};
    // Playback can outlive capture while the helper disconnects and TS drains audio.
    inline static std::atomic<uint64> mutedServer{0},muteUntil{0};
    inline static std::atomic<anyID> mutedClient{0};
    static bool mutePlayback(uint64 s,anyID client){
        return client && client==mutedClient && s==mutedServer && GetTickCount64()<muteUntil;
    }
    static void newConnection(uint64 s,anyID client){
        if(s==mutedServer) mutedClient.compare_exchange_strong(client,0);
    }
    bool streaming=false,requested=false,sounding=false;
    QByteArray nameReply;
    QByteArray uid;
    QString name;
    uint64 destination=0;

    static QString botName(QString user){
        const QString suffix="(bot)";
        user.truncate(30-suffix.size());
        if(!user.isEmpty() && user.at(user.size()-1).isHighSurrogate()) user.chop(1);
        return user+suffix;
    }
    static QString moduleDir(){
        HMODULE mod=nullptr;
        wchar_t file[32768]{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
              reinterpret_cast<LPCWSTR>(&moduleDir),&mod) || !GetModuleFileNameW(mod,file,_countof(file))) return {};
        return QFileInfo(QString::fromWCharArray(file)).absolutePath();
    }
    void stop(){
        active=false;
        if(process.state()!=QProcess::NotRunning){
            process.write("stop\n");
            process.closeWriteChannel();
            if(!process.waitForFinished(1200)){
                process.kill();
                process.waitForFinished(500);
            }
        }
        if(id) muteUntil=GetTickCount64()+350;
        id=0; uid.clear(); changed=false;
        destination=0; streaming=requested=sounding=false;
        nameReply.clear();
    }
    QString start(const TS3Functions &api,uint64 s,anyID me,uint64 channel,QString user){
        const auto helper=moduleDir()+"/audio_share/Musie.dll";
        if(!QFileInfo::exists(helper)) return "缺少机器人组件，请重新安装完整插件";
        char host[4096]{},password[4096]{},path[4096]{},cpw[4096]{};
        unsigned short port=0;
        if(api.getServerConnectInfo(s,host,&port,password,sizeof(host)) ||
           api.getChannelConnectInfo(s,channel,path,cpw,sizeof(path))) return "无法读取当前服务器或频道信息";
        char *ip=nullptr; uint64 actualPort=0;
        QString address=QString::fromUtf8(host);
        if(!api.getConnectionVariableAsString(s,me,CONNECTION_SERVER_IP,&ip) && ip){
            if(*ip) address=QString::fromUtf8(ip);
            api.freeMemory(ip);
        }
        if(!api.getConnectionVariableAsUInt64(s,me,CONNECTION_SERVER_PORT,&actualPort) && actualPort && actualPort<=65535)
            port=static_cast<unsigned short>(actualPort);
        if(address.contains(':') && !address.startsWith('[')) address="["+address+"]";
        if(address.isEmpty() || !port || user.isEmpty()) return "无法确定服务器地址或当前昵称";
        name=botName(user);
        QJsonObject data{{"name",name},{"address",address+":"+QString::number(port)},
                         {"password",QString::fromUtf8(password)},{"path",QString::fromUtf8(path)},
                         {"cpw",QString::fromUtf8(cpw)}};
        SecureZeroMemory(password,sizeof(password)); SecureZeroMemory(cpw,sizeof(cpw));
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){
            args->flags|=CREATE_NO_WINDOW;
        });
        process.setWorkingDirectory(QFileInfo(helper).absolutePath());
        process.start(qEnvironmentVariable("ProgramFiles")+"/dotnet/dotnet.exe",QStringList{helper});
        if(!process.waitForStarted(1500)) return "机器人启动失败，请检查 .NET 运行环境";
        process.write(QJsonDocument(data).toJson(QJsonDocument::Compact)+"\n");
        destination=channel; active=true; waiting.start();
        return {};
    }
    void pause(){
        if(streaming) process.write("pause\n");
        streaming=sounding=false;
        waiting.restart();
    }
    QString sync(const TS3Functions &api,uint64 s,uint64 channel){
        while(process.canReadLine()){
            auto line=process.readLine().trimmed();
            auto parts=line.split(' ');
            if(parts.size()==3 && parts[0]=="ID"){
                id=parts[1].toUShort(); uid=parts[2]; waiting.restart();
            } else if(line.startsWith("NAME ")) nameReply=line.mid(5);
            else if(line.startsWith("MOVE ")) return "机器人无法进入频道："+QString::fromLatin1(line.mid(5));
            else if(line.startsWith("LEFT ")) return "机器人已断开："+QString::fromLatin1(line.mid(5));
            else if(line.startsWith("ERROR ")) return "机器人启动异常："+QString::fromLatin1(line.mid(6));
        }
        if(process.state()==QProcess::NotRunning) return "机器人已退出，请检查连接权限和 .NET 环境";
        const bool displaced=streaming && channel==destination;
        if(changed.exchange(false) || channel!=destination){
            pause();
            if(channel!=destination) requested=false;
            destination=channel;
        }
        if(!id) return waiting.elapsed()>18000 ? QString("机器人连接超时") : QString();
        uint64 current=0;
        char *value=nullptr;
        bool visible=!api.getChannelOfClient(s,id,&current) && current==channel &&
            !api.getClientVariableAsString(s,id,CLIENT_UNIQUE_IDENTIFIER,&value) && value;
        bool matched=visible && !uid.isEmpty() && uid==value;
        if(value) api.freeMemory(value);
        if(visible && !matched) return "机器人身份不匹配，已停止共享";
        if(!matched){
            if(displaced) return "机器人已离开当前频道";
            if(waiting.elapsed()>8000) return "无法确认机器人已加入当前频道";
            if(!requested && waiting.elapsed()>350){
                char path[4096]{},cpw[4096]{};
                if(api.getChannelConnectInfo(s,channel,path,cpw,sizeof(path))) return "无法获取目标频道信息";
                process.write("move "+QByteArray::number(channel)+" "+QByteArray(cpw).toBase64()+"\n");
                SecureZeroMemory(cpw,sizeof(cpw));
                requested=true;
            }
            return {};
        }
        if(!streaming){
            int codec=0;
            if(api.getChannelVariableAsInt(s,channel,CHANNEL_CODEC,&codec) ||
               (codec!=CODEC_OPUS_VOICE && codec!=CODEC_OPUS_MUSIC)) return "机器人需要 Opus 语音或音乐频道";
            requested=false;
            mutedClient=0;
            mutedServer=s;
            muteUntil=UINT64_MAX;
            mutedClient=id.load();
            process.write(codec==CODEC_OPUS_MUSIC?"stereo\n":"mono\n");
            streaming=true;
        }
        return {};
    }
    void send(Mixer &mix){
        auto s=mix.server.load();
        if(!active || !streaming || changed || !s || process.state()!=QProcess::Running) return;
        short frames[1920]{};
        int flags=0;
        if(!mix.mix(s,frames,960,2,&flags,true)) return;
        if(changed || mix.server!=s || process.bytesToWrite()>24576) return;
        if(flags&2){
            auto pcm=QByteArray::fromRawData(reinterpret_cast<const char*>(frames),sizeof(frames));
            process.write("a "+pcm.toBase64()+"\n");
            sounding=true;
        }else if(sounding){
            process.write("silence\n"); sounding=false;
        }
    }
};
