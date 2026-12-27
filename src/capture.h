#pragma once
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <wrl.h>
#include <thread>
#include "mixer.h"
using Microsoft::WRL::ComPtr;

struct Activation final : Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
    IActivateAudioInterfaceCompletionHandler,Microsoft::WRL::FtmBase> {
    HANDLE done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    ~Activation() { if(done) CloseHandle(done); }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) override {
        SetEvent(done);
        return S_OK;
    }
};

struct Capture {
    Mixer &mix;
    std::atomic<HRESULT> result{S_FALSE};
    std::atomic<bool> cancel{false};
    std::thread worker;
    explicit Capture(Mixer &m):mix(m){}
    ~Capture(){ stop(); }
    void stop(){
        mix.server=0;
        cancel=true;
        if(worker.joinable()) worker.join();
        mix.reset();
    }
    void start(DWORD pid,uint64_t server,HANDLE process){
        stop();
        cancel=false;
        result=E_PENDING;
        mix.server=server;
        worker=std::thread([=]{
            HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            if(SUCCEEDED(hr)){
                hr=run(pid,process);
                CoUninitialize();
            }
            CloseHandle(process);
            mix.server=0;
            result=hr;
        });
    }
    HRESULT run(DWORD pid,HANDLE process){
        AUDIOCLIENT_ACTIVATION_PARAMS params{};
        params.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId=pid;
        params.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT arg{};
        arg.vt=VT_BLOB;
        arg.blob={sizeof(params),reinterpret_cast<BYTE*>(&params)};
        auto handler=Microsoft::WRL::Make<Activation>();
        if(!handler || !handler->done) return E_OUTOFMEMORY;
        ComPtr<IActivateAudioInterfaceAsyncOperation> op;
#define CHECK(call) do { HRESULT code=(call); if(FAILED(code)) return code; } while(false)
        CHECK(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
              __uuidof(IAudioClient),&arg,handler.Get(),&op));
        // The completion handler lives in the plugin. Keep the module alive until it fires.
        if(WaitForSingleObject(handler->done,INFINITE)!=WAIT_OBJECT_0) return E_FAIL;
        ComPtr<IUnknown> iface;
        HRESULT activation=E_FAIL;
        CHECK(op->GetActivateResult(&activation,&iface));
        CHECK(activation);
        ComPtr<IAudioClient> audio;
        CHECK(iface.As(&audio));
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        CHECK(audio->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK |
            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            1000000,0,&fmt,nullptr));
        ComPtr<IAudioCaptureClient> input;
        CHECK(audio->GetService(IID_PPV_ARGS(&input)));
        CHECK(audio->Start());
        result=S_OK;
        while(!cancel && mix.server!=0){
            if(WaitForSingleObject(process,5)!=WAIT_TIMEOUT) return S_FALSE;
            for(;;){
                UINT32 frames=0;
                CHECK(input->GetNextPacketSize(&frames));
                if(!frames) break;
                BYTE *data=nullptr;
                DWORD flags=0;
                CHECK(input->GetBuffer(&data,&frames,&flags,nullptr,nullptr));
                mix.push((flags&AUDCLNT_BUFFERFLAGS_SILENT) ? nullptr : reinterpret_cast<short*>(data),frames);
                CHECK(input->ReleaseBuffer(frames));
            }
        }
        return audio->Stop();
#undef CHECK
    }
};
