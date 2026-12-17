#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <spatialaudioclient.h>
#include <cstdio>

int main()
{
    DWORD dummy = 0;
    DWORD vsz = GetFileVersionInfoSizeW(L"C:\\Windows\\System32\\kernel32.dll", &dummy);
    printf("GetFileVersionInfoSizeW(kernel32.dll) = %lu\n", static_cast<unsigned long>(vsz));
    if (vsz == 0) return 1;

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* enm = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enm))))
        return 2;

    IMMDevice* dev = nullptr;
    if (FAILED(enm->GetDefaultAudioEndpoint(eRender, eConsole, &dev))) return 3;

    IAudioClient* ac = nullptr;
    if (SUCCEEDED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(&ac)))) {
        WAVEFORMATEX* mix = nullptr;
        if (SUCCEEDED(ac->GetMixFormat(&mix)) && mix) CoTaskMemFree(mix);
        ac->Release();
    }

    ISpatialAudioClient* sac = nullptr;
    if (SUCCEEDED(dev->Activate(__uuidof(ISpatialAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(&sac)))) {
        AudioObjectType mask = AudioObjectType_None;
        UINT32 maxDyn = 0;
        sac->GetNativeStaticObjectTypeMask(&mask);
        sac->GetMaxDynamicObjectCount(&maxDyn);
        printf("mask=0x%X maxDyn=%u\n", static_cast<unsigned>(mask), maxDyn);

        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        wf.nChannels = 1;
        wf.nSamplesPerSec = 48000;
        wf.wBitsPerSample = 32;
        wf.nBlockAlign = 4;
        wf.nAvgBytesPerSec = 48000 * 4;
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        SpatialAudioObjectRenderStreamActivationParams p{};
        p.ObjectFormat = &wf;
        p.StaticObjectTypeMask = AudioObjectType_FrontLeft | AudioObjectType_FrontRight;
        p.MaxDynamicObjectCount = maxDyn > 4 ? 4 : maxDyn;
        p.Category = AudioCategory_GameEffects;
        p.EventHandle = ev;
        PROPVARIANT pv{};
        pv.vt = VT_BLOB;
        pv.blob.cbSize = sizeof(p);
        pv.blob.pBlobData = reinterpret_cast<BYTE*>(&p);

        ISpatialAudioObjectRenderStream* stream = nullptr;
        if (SUCCEEDED(sac->ActivateSpatialAudioStream(&pv, __uuidof(ISpatialAudioObjectRenderStream),
                                                      reinterpret_cast<void**>(&stream)))) {
            stream->Start();
            if (WaitForSingleObject(ev, 500) == WAIT_OBJECT_0) {
                UINT32 avail = 0, frames = 0;
                if (SUCCEEDED(stream->BeginUpdatingAudioObjects(&avail, &frames))) {
                    ISpatialAudioObject* dyn = nullptr;
                    if (avail > 0 && SUCCEEDED(stream->ActivateSpatialAudioObject(AudioObjectType_Dynamic, &dyn))) {
                        dyn->SetPosition(0.5f, 0.7f, -0.5f);
                        dyn->SetVolume(0.8f);
                        BYTE* buf = nullptr; UINT32 bytes = 0;
                        if (SUCCEEDED(dyn->GetBuffer(&buf, &bytes))) {
                            float* f = reinterpret_cast<float*>(buf);
                            for (UINT32 i = 0; i < frames; ++i) f[i] = 0.0f;
                        }
                        dyn->SetEndOfStream(0);
                        dyn->Release();
                    }
                    stream->EndUpdatingAudioObjects();
                }
            }
            stream->Stop();
            stream->Release();
        }
        CloseHandle(ev);
        sac->Release();
    }
    dev->Release();
    enm->Release();
    CoUninitialize();
    return 0;
}
