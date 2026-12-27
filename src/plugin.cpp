#include "capture.h"
#include "talkers.h"
#include "botlink.h"
#include "song.h"
#include "rename.h"
#include <QProcess>
#include <QElapsedTimer>
#include <tlhelp32.h>
#include <ts3_functions.h>
#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QGridLayout>
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QProgressBar>
#include <QTimer>
#include <QStyle>
#include <QMap>
#include <QSet>
#include <QFileInfo>
#include <QThread>
#include <QCloseEvent>

static TS3Functions api{};
static Mixer mixer;
static bool musicOnly=false;
static std::atomic<anyID> selfId{0};

static bool ready(uint64 s,anyID &me,uint64 &channel,bool bot=false){
    int state=0,muted=1,deaf=1,hw=0;
    return s && s==api.getCurrentServerConnectionHandlerID() &&
        !api.getConnectionStatus(s,&state) && state==STATUS_CONNECTION_ESTABLISHED &&
        !api.getClientID(s,&me) && !api.getChannelOfClient(s,me,&channel) && channel &&
        (bot || (!api.getClientSelfVariableAsInt(s,CLIENT_INPUT_MUTED,&muted) && !muted &&
        !api.getClientSelfVariableAsInt(s,CLIENT_OUTPUT_MUTED,&deaf) && !deaf &&
        !api.getClientSelfVariableAsInt(s,CLIENT_INPUT_HARDWARE,&hw) && hw));
}

class Panel final : public QDialog {
    BotLink bot;
    QTimer pump;
    QComboBox *mode=new QComboBox;
    Song song;
    QCheckBox *publish=new QCheckBox("在昵称后显示「正在听：歌曲名 - 歌手」");
    QLabel *trackLabel=new QLabel;
    QString original,last;
    uint64 nickServer=0;
    QElapsedTimer changed;
    Rename renameState;
    QString nickname(){
        char *data=nullptr;
        if(!nickServer || api.getClientSelfVariableAsString(nickServer,CLIENT_NICKNAME,&data) || !data) return {};
        auto name=QString::fromUtf8(data);
        api.freeMemory(data);
        return name;
    }
    bool renameTo(const QString &text){
        return !api.setClientSelfVariableAsString(nickServer,CLIENT_NICKNAME,text.toUtf8().constData()) &&
            !api.flushClientSelfUpdates(nickServer,nullptr);
    }
    void endSong(){
        song.stop();
        if(mode->currentIndex()!=0 && !original.isEmpty() && last!=original && nickname()==last) renameTo(original);
        nickServer=0; original.clear(); last.clear(); changed.invalidate();
        renameState=Rename{};
        trackLabel->clear(); trackLabel->hide();
    }
    void showSong(){
        if(!nickServer) return;
        QString track=quiet>20 ? QString() : song.read();
        QString display=track.isEmpty()?QString("等待网易云歌曲信息"):track;
        if(bot.active){
            char *value=nullptr;
            QString actual;
            if(!renameState.pending.isEmpty() && !api.getClientVariableAsString(nickServer,bot.id,CLIENT_NICKNAME,&value) && value){
                actual=QString::fromUtf8(value);
                api.freeMemory(value);
            }
            auto request=renameState.update(GetTickCount64(),original,track,actual,bot.nameReply);
            if(!request.isEmpty()){
                bot.nameReply.clear();
                bot.process.write("name "+request.toUtf8()+"\n");
            }
            if(!renameState.notice.isEmpty()) display+="\n"+renameState.notice;
            trackLabel->setText(display);
            return;
        }
        trackLabel->setText(display);
        // In mic mode the TS3 client can reject a long rename asynchronously.
        const auto desired=Song::format(original,track,original.size()>30 ? 64 : 30);
        if(original.isEmpty() || desired==last || (changed.isValid() && changed.elapsed()<10000)) return;
        if(nickname()!=last || !renameTo(desired)){
            original.clear();
            trackLabel->setText("昵称已改变或服务器拒绝改名，已停止同步");
            nickServer=0;
            return;
        }
        last=desired; changed.start();
    }
    Capture capture{mixer};
    QComboBox *apps=new QComboBox;
    QPushButton *refresh=new QPushButton("刷新");
    QPushButton *action=new QPushButton;
    QLabel *status=new QLabel("未共享");
    QProgressBar *level=new QProgressBar;
    QTimer timer;
    uint64 room=0;
    int idle=0,quiet=0;
    void scan(){
        auto last=apps->currentData().toUInt();
        apps->clear();
        HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(snap==INVALID_HANDLE_VALUE) return;
        PROCESSENTRY32W p{sizeof(p)};
        QMap<DWORD,QString> names;
        QMap<DWORD,DWORD> parents;
        for(BOOL ok=Process32FirstW(snap,&p);ok;ok=Process32NextW(snap,&p)){
            names[p.th32ProcessID]=QString::fromWCharArray(p.szExeFile);
            parents[p.th32ProcessID]=p.th32ParentProcessID;
        }
        CloseHandle(snap);
        QSet<DWORD> visible;
        EnumWindows([](HWND w,LPARAM arg)->BOOL{
            if(IsWindowVisible(w) && GetWindowTextLengthW(w)){
                DWORD id=0; GetWindowThreadProcessId(w,&id);
                reinterpret_cast<QSet<DWORD>*>(arg)->insert(id);
            }
            return TRUE;
        },reinterpret_cast<LPARAM>(&visible));
        QMap<QString,DWORD> choices;
        for(auto id:names.keys()){
            if(!id || id==GetCurrentProcessId()) continue;
            QString exe=names[id];
            bool cloud=exe.compare("cloudmusic.exe",Qt::CaseInsensitive)==0;
            if(!cloud && !visible.contains(id)) continue;
            for(int i=0;i<16 && parents.value(id) && names.value(parents.value(id))==exe;i++)
                id=parents.value(id);
            if(id==GetCurrentProcessId()) continue;
            choices[QString("%1%2  ·  %3").arg(cloud?"网易云音乐  ":"").arg(exe).arg(id)]=id;
        }
        int selected=-1;
        for(auto it=choices.begin();it!=choices.end();++it){
            auto id=it.value();
            apps->addItem(it.key(),uint(id));
            apps->setItemData(apps->count()-1,names[id],Qt::UserRole+1);
            if(id==last || (selected<0 && it.key().startsWith("网易云"))) selected=apps->count()-1;
        }
        apps->setCurrentIndex(selected);
        status->setText(selected<0?"请选择应用，或打开网易云音乐后刷新":"未共享");
    }
    void buttons(bool live){
        apps->setEnabled(!live); refresh->setEnabled(!live);
        publish->setEnabled(!live);
        mode->setEnabled(!live);
        action->setText(live?"停止共享":"开始共享");
        action->setIcon(style()->standardIcon(live?QStyle::SP_MediaStop:QStyle::SP_MediaPlay));
    }
    void stop(QString why="未共享"){
        timer.stop(); pump.stop();
        mixer.server=0;
        bot.stop(); capture.stop(); selfId=0; endSong();
        level->setValue(0); buttons(false); status->setText(why);
    }
    void toggle(){
        if(timer.isActive()) return stop();
        DWORD pid=apps->currentData().toUInt();
        if(!pid) {status->setText("请先选择共享应用");return;}
        uint64 s=api.getCurrentServerConnectionHandlerID();
        anyID me=0;
        bool useBot=mode->currentIndex()==0;
        if(!ready(s,me,room,useBot)){status->setText(useBot?"请先加入频道":"请先加入频道，启用麦克风并解除静音");return;}
        HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
        WCHAR path[32768]; DWORD size=_countof(path);
        if(!h || !QueryFullProcessImageNameW(h,0,path,&size) ||
            QFileInfo(QString::fromWCharArray(path)).fileName().compare(apps->currentData(Qt::UserRole+1).toString(),Qt::CaseInsensitive)!=0){
            if(h) CloseHandle(h);
            status->setText("无法访问应用，请刷新后重新选择");return;
        }
        selfId=me; idle=quiet=0;
        if(useBot){
            nickServer=s;
            auto error=bot.start(api,s,me,room,nickname());
            nickServer=0;
            if(!error.isEmpty()){CloseHandle(h);return stop(error);}
            pump.start(20);
        }
        capture.start(pid,s,h);
        if(publish->isChecked() && apps->currentData(Qt::UserRole+1).toString().compare("cloudmusic.exe",Qt::CaseInsensitive)==0){
            nickServer=s;
            original=last=useBot?bot.name:nickname();
            song.start(pid);
            trackLabel->show();
        }
        buttons(true); status->setText("正在连接应用音频…"); timer.start(150);
    }
    void tick(){
        auto hr=capture.result.load();
        if(FAILED(hr) && hr!=E_PENDING)
            return stop(QString("音频采集失败：0x%1").arg(uint(hr),8,16,QChar('0')));
        anyID me=0; uint64 channel=0;
        auto s=mixer.server.load();
        if(!ready(s,me,channel,bot.active) || (!bot.active && channel!=room) || me!=selfId)
            return stop("共享已停止，请检查应用、频道及静音状态");
        if(hr==E_PENDING) return;
        if(bot.active){
            const bool joining=!bot.streaming || bot.changed || channel!=room;
            room=channel;
            auto error=bot.sync(api,s,room);
            if(!error.isEmpty()) return stop(error);
            if(!bot.streaming){
                status->setText(bot.id?"正在跟随你进入频道…":"正在连接音乐机器人…");
                return;
            }
            if(joining) mixer.reset();
            int state=0;
            mixer.selfTalking=mixer.duck && !api.getClientVariableAsInt(s,me,CLIENT_FLAG_TALKING,&state) && state==STATUS_TALKING;
        }
        mixer.othersTalking=mixer.duckOthers && channelSpeaking(api,s,room,me,bot.id);
        int peak=mixer.peak.exchange(0);
        level->setValue(int(100*std::sqrt(peak/32768.0)));
        idle=mixer.callbacks.exchange(0)?0:idle+1;
        quiet=mixer.sent.exchange(0)?0:quiet+1;
        if(quiet==0 || quiet>20) showSong();
        if(idle>10) status->setText("TS3 没有录音回调，请检查录音设备或按键说话模式");
        else if(!mixer.music) status->setText("应用音量为零");
        else if(quiet>4) status->setText("共享已开启，等待应用播放");
        else if(quiet==0) status->setText(bot.active?"共享中 · 音乐机器人已入频":"共享中 · 已混入 TS3 语音");
    }
public:
    Panel(){
        setWindowTitle(musicOnly?"独立音乐窗口 · 麦克风已隔离":"应用音频共享");
        setWindowFlags(Qt::Window|Qt::WindowMinimizeButtonHint|Qt::WindowCloseButtonHint);
        auto grid=new QGridLayout(this);
        grid->setContentsMargins(20,18,20,18); grid->setSpacing(12);
        apps->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        apps->setMinimumContentsLength(24);
        grid->addWidget(new QLabel("共享应用"),1,0);
        grid->addWidget(apps,1,1); grid->addWidget(refresh,1,2);
        level->setRange(0,100); level->setTextVisible(false); level->setValue(0);
        level->setMaximumHeight(10);
        grid->addWidget(new QLabel("应用电平"),2,0); grid->addWidget(level,2,1,1,2);
        auto slider=[&](int row,QString title,std::atomic<int> *value){
            auto bar=new QSlider(Qt::Horizontal);
            auto readout=new QLabel;
            readout->setAlignment(Qt::AlignCenter);
            readout->setMinimumWidth(fontMetrics().horizontalAdvance("100%")+8);
            grid->addWidget(new QLabel(title),row,0);
            grid->addWidget(bar,row,1); grid->addWidget(readout,row,2);
            bar->setRange(0,100);
            connect(bar,&QSlider::valueChanged,this,[=](int v){
                *value=v; readout->setText(QString::number(v)+"%");
            });
            bar->setValue(value->load());
            readout->setText(QString::number(value->load())+"%");
            return bar;
        };
        slider(3,"共享音量",&mixer.music);
        QSlider *voice=musicOnly?nullptr:slider(4,"人声音量",&mixer.mic);
        auto duck=new QCheckBox("自己说话时降低音乐音量");
        duck->setChecked(mixer.duck);
        connect(duck,&QCheckBox::toggled,this,[](bool on){mixer.duck=on;});
        grid->addWidget(duck,5,0,1,3);
        duck->setVisible(!musicOnly);
        auto others=new QCheckBox("其他人说话时降低音乐音量");
        others->setChecked(mixer.duckOthers);
        connect(others,&QCheckBox::toggled,this,[](bool on){
            mixer.duckOthers=on;
            if(!on) mixer.othersTalking=false;
        });
        grid->addWidget(others,6,0,1,3);
        grid->addWidget(publish,7,0,1,3);
        publish->setChecked(true);
        trackLabel->setTextFormat(Qt::PlainText);
        trackLabel->setWordWrap(true);
        grid->addWidget(trackLabel,8,0,1,3);
        trackLabel->hide();
        status->setWordWrap(true); status->setMinimumHeight(fontMetrics().lineSpacing()*2+6);
        grid->addWidget(status,9,0,1,3); grid->addWidget(action,10,0,1,3);
        mode->addItems({"后台音乐机器人","麦克风混音"});
        grid->addWidget(new QLabel("传输方式"),0,0);
        grid->addWidget(mode,0,1,1,2);
        if(musicOnly) mode->setCurrentIndex(1);
        if(voice) voice->setEnabled(false);
        publish->setText("在机器人昵称后显示「正在听：歌曲名 - 歌手」");
        connect(mode,qOverload<int>(&QComboBox::currentIndexChanged),this,[=](int i){
            if(voice) voice->setEnabled(i!=0);
            publish->setText(i?"在本人昵称后显示正在听的歌曲":"在机器人昵称后显示「正在听：歌曲名 - 歌手」");
            publish->setChecked(!i);
        });
        pump.setTimerType(Qt::PreciseTimer);
        connect(&pump,&QTimer::timeout,this,[this]{bot.send(mixer);});
        grid->setColumnStretch(1,1);
        connect(action,&QPushButton::clicked,this,[this]{toggle();});
        connect(refresh,&QPushButton::clicked,this,[this]{scan();});
        connect(&timer,&QTimer::timeout,this,[this]{tick();});
        buttons(false); scan(); adjustSize();
    }
    ~Panel() override {stop();}
    void reject() override { stop(); hide(); }
    void closeEvent(QCloseEvent *e) override { stop(); e->accept(); }
    void openPanel(){
        if(!timer.isActive()) scan();
        showNormal(); raise(); activateWindow();
    }
};

static Panel *panel=nullptr;
static void openPanel(){
    if(!panel) panel=new Panel;
    panel->openPanel();
}
#define API extern "C" __declspec(dllexport)
API const char *ts3plugin_name(){return "TS3 Audio Share";}
API const char *ts3plugin_version(){return "1.3.3";}
API int ts3plugin_apiVersion(){return 26;}
API const char *ts3plugin_author(){return "Codex";}
API const char *ts3plugin_description(){return "使用跟随频道的后台音乐机器人共享应用音频，或与麦克风混音。";}
API void ts3plugin_setFunctionPointers(const TS3Functions f){api=f;}
API int ts3plugin_init(){
    musicOnly=qgetenv("TS3_AUDIO_SHARE_MODE")=="music-only";
    return 0;
}
API void ts3plugin_shutdown(){
    mixer.server=0;
    auto dispose=[](){delete panel; panel=nullptr;};
    if(qApp && QThread::currentThread()!=qApp->thread())
        QMetaObject::invokeMethod(qApp,dispose,Qt::BlockingQueuedConnection);
    else dispose();
}
API int ts3plugin_offersConfigure(){return PLUGIN_OFFERS_CONFIGURE_QT_THREAD;}
API void ts3plugin_configure(void*,void*){openPanel();}
API void ts3plugin_registerPluginID(const char*){}
API void ts3plugin_freeMemory(void *p){free(p);}
API void ts3plugin_initMenus(PluginMenuItem ***items,char **icon){
    *icon=nullptr;
    *items=(PluginMenuItem**)calloc(3,sizeof(PluginMenuItem*));
    for(int i=0;i<2;i++){
        auto item=(PluginMenuItem*)calloc(1,sizeof(PluginMenuItem));
        item->type=PLUGIN_MENU_TYPE_GLOBAL; item->id=i+1;
        strcpy_s(item->text,i?"停止共享":(musicOnly?"独立音乐窗口 · 麦克风已隔离":"应用音频共享"));
        (*items)[i]=item;
    }
}
API void ts3plugin_initHotkeys(PluginHotkey ***keys){
    *keys=(PluginHotkey**)calloc(2,sizeof(PluginHotkey*));
    auto key=(PluginHotkey*)calloc(1,sizeof(PluginHotkey));
    strcpy_s(key->keyword,"stop_share");
    strcpy_s(key->description,"停止应用音频共享");
    (*keys)[0]=key;
}
API void ts3plugin_onHotkeyEvent(const char *key){
    if(key && !strcmp(key,"stop_share")) mixer.server=0;
}
API void ts3plugin_onMenuItemEvent(uint64,PluginMenuType type,int id,uint64){
    if(type!=PLUGIN_MENU_TYPE_GLOBAL) return;
    if(id==2) mixer.server=0;
    else if(id==1 && qApp) {
        if(QThread::currentThread()==qApp->thread()) openPanel();
        else QMetaObject::invokeMethod(qApp,openPanel,Qt::BlockingQueuedConnection);
    }
}
API void ts3plugin_onEditCapturedVoiceDataEvent(uint64 s,short* data,int n,int ch,int* flags){
    if(BotLink::active) return;
    mixer.mix(s,data,n,ch,flags,musicOnly);
}
API void ts3plugin_onEditPlaybackVoiceDataEvent(uint64 s,anyID client,short *data,int n,int ch){
    if(BotLink::mutePlayback(s,client) && data && n>0 && ch>0)
        std::fill_n(data,size_t(n)*ch,short(0));
}
API void ts3plugin_onEditMixedPlaybackVoiceDataEvent(uint64,short *data,int n,int ch,const unsigned int*,unsigned int *mask){
    if(musicOnly && data && n>0 && ch>0){
        std::fill_n(data,size_t(n)*ch,short(0));
        if(mask) *mask=0;
    }
}
API void ts3plugin_currentServerConnectionChanged(uint64 s){
    if(s!=mixer.server) mixer.server=0;
}
API void ts3plugin_onConnectStatusChangeEvent(uint64 s,int state,unsigned){
    if(s==mixer.server && state!=STATUS_CONNECTION_ESTABLISHED) mixer.server=0;
}
API void ts3plugin_onClientSelfVariableUpdateEvent(uint64 s,int flag,const char*,const char *value){
    if(!BotLink::active && s==mixer.server && (flag==CLIENT_INPUT_MUTED || flag==CLIENT_OUTPUT_MUTED) &&
       value && strcmp(value,"0")) mixer.server=0;
}
static void moved(uint64 s,anyID client){
    if(s!=mixer.server) return;
    if(BotLink::active){
        if(client==selfId || client==BotLink::id) BotLink::changed=true;
    }else if(client==selfId) mixer.server=0;
}
API void ts3plugin_onClientMoveEvent(uint64 s,anyID c,uint64 from,uint64,int,const char*){
    if(!from) BotLink::newConnection(s,c);
    moved(s,c);
}
API void ts3plugin_onClientMoveMovedEvent(uint64 s,anyID c,uint64,uint64,int,anyID,const char*,const char*,const char*){moved(s,c);}
API void ts3plugin_onClientKickFromChannelEvent(uint64 s,anyID c,uint64,uint64,int,anyID,const char*,const char*,const char*){
    if(s==mixer.server && BotLink::active && c==BotLink::id) mixer.server=0;
    else moved(s,c);
}
