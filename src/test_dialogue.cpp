#include "audio_logger.cpp"
#include <cassert>
// Standalone offline test. No game code or Wwise instance required.
int main(int argc,char** argv){
    using namespace diag;
    g_startTick=GetTickCount64();
    enabled=true;
    float tone[12000];
    for(int hz:{300,3200}){
        SpeechMeter m{};
        for(int i=0;i<12000;i++) tone[i]=float(sin(6.283185307*hz*i/48000));
        m.read("PRE",tone,12000,0,2,0,0,0,false);
        Row r=queue[used-1];
        assert(fabs(r.a+3.0103)<0.01);
        assert(hz==300 ? r.b < -20 : fabs(r.a-r.b)<0.05);
    }
    // Exercise the same absolute jump and original return path as a live hook.
    BYTE* b=(BYTE*)VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(b);
    constexpr char prefix[]="\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x50\xf3\x0f\x11\x54\x24\x70";
    assert(!attach(b,0,prefix,obs,obstruction));
    memcpy(b,prefix,sizeof(prefix)-1);
    const BYTE tail[]={0x48,0x83,0xc4,0x50,0x5f,0xb8,42,0,0,0,0xc3};
    memcpy(b+sizeof(prefix)-1,tail,sizeof(tail));
    DWORD old;
    assert(VirtualProtect(b,4096,PAGE_EXECUTE_READ,&old));
    assert(attach(b,0,prefix,obs,obstruction));
    assert(reinterpret_cast<decltype(obs)>(b)(72,55,0.4f,0.8f)==42);
    assert(used==3 && queue[2].object==72 && queue[2].key==55 && queue[2].b==0.8f);
    static U calls=0, returned=975;
    post=[](U,Id,U,Id,Id,Id,U){return returned;};
    rtpc=[](U id,float value,Id obj,U playing,U ms,U curve,BYTE bypass)->U{
        assert(id==1872139212u && value==0 && obj==555 && playing==975 && !ms && curve==4 && bypass);
        ++calls;return 1;
    };
    nearDb=4.5f;
    for(U ev:{3505937220u,1099074219u,3933461422u,3967016692u}){
        assert(event(ev,555,0,0,0,0,0)==975);
        assert(strcmp(queue[used-2].kind,"FREYA_LINE")==0);
    }
    assert(calls==0);
    for(U ev:{3831734643u,2125461425u,0u}) event(ev,555,0,0,0,0,0);
    event(3505937220u,555,0,0,0,0,975);
    returned=0;event(3505937220u,555,0,0,0,0,0);
    returned=975;nearDb=0;event(3505937220u,555,0,0,0,0,0);
    assert(calls==0);
    nearDb=4.5f;
    float scene[20]{},target[12]{},adjusted[12]{};
    scene[1]=-.6f;scene[2]=.8f;scene[12]=-2;
    captureListener(scene,true);
    assert(listener.valid && listener.atten.x==2);
    target[8]=1;
    trackEvent(77,100,1,0);
    assert(!correctPose(88,target,adjusted,1));
    assert(!correctPose(77,target,adjusted,2));
    assert(correctPose(77,target,adjusted,1));
    assert(adjusted[7]<0 && adjusted[8]>0 && fabs(std::hypot(adjusted[7],adjusted[8])-1)<.001);
    target[8]=-1;
    assert(correctPose(77,target,adjusted,1) && adjusted[8]<0);
    target[8]=4;
    assert(!correctPose(77,target,adjusted,1));
    target[8]=1;
    trackEvent(77,0,1,-1);
    assert(!correctPose(77,target,adjusted,1));
    player=true;trackEvent(78,atreusEvents[0],1,1);
    assert(!correctPose(78,target,adjusted,1));
    player=false;trackEvent(78,atreusEvents[0],1,1);
    assert(correctPose(78,target,adjusted,1));
    nearField=false;assert(!correctPose(78,target,adjusted,1));nearField=true;
    for(auto e:companionEvents){
        assert(lookupVoice(e.id) && e.role>=2 && e.role<8);
    }
    for(int role=2;role<8;role++){
        trackEvent(80+role,100,1,role);
        assert(correctPose(80+role,target,adjusted,1));
    }
    puts("PASS: camera, attenuation, pitch, rear direction, scope and role checks");
    for(int i=1;i<argc;i++){
        FILE* f=nullptr;assert(!fopen_s(&f,argv[i],"rb"));
        auto buf=(BYTE*)VirtualAlloc(nullptr,400000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        assert(buf);
        U size=U(fread(buf,1,400000,f));fclose(f);
        auto bnk=identify(buf,size);assert(bnk);
        assert(!adjustBank(buf,size-1,*bnk,400000));
        assert(!adjustBank(buf,size,*bnk,size));
        buf[50]^=1;assert(!adjustBank(buf,size,*bnk,400000));buf[50]^=1;
        for(bool flag:{false,true}) for(float boost:{0.f,4.5f}){
            nearField=flag; nearDb=boyDb=companionDb=boost;
            BYTE* test=(BYTE*)malloc(size+curveBytes(*bnk));
            memcpy(test,buf,size);
            assert(adjustBank(test,size,*bnk,size+curveBytes(*bnk)));
            assert(readWord(test+36)+40==size+curveBytes(*bnk));
            free(test);
        }
        auto copy=translate(buf,bnk->id,size,bnk);
        assert(copy!=buf && translate(buf,bnk->id)==copy);
        assert(translate(buf,42)==buf && translate(nullptr,bnk->id)==nullptr);
        assert(fingerprint(buf,size)==bnk->checksum);
        if(bnk->role){
            U shift=curveBytes(*bnk);
            assert(readWord(copy+shift+bnk->maskOffset)==attenuationFor(*bnk));
            float blend; memcpy(&blend,copy+shift+bnk->blend,4);assert(blend==80.f);
        }else assert(copy[cloneBytes+(bnk->boy?dryExtra+51:0)+bnk->maskOffset]==0 && copy[cloneBytes+(bnk->boy?dryExtra+51:0)+bnk->maskOffset+40]==10);
        assert(readWord(copy+36)==size-40+curveBytes(*bnk));
        assert(readWord(copy+49)==attenuationFor(*bnk));
        char path[128];sprintf_s(path,"%s-test.bnk",bnk->name);
        assert(!fopen_s(&f,path,"wb"));assert(fwrite(copy,1,size+curveBytes(*bnk),f)==size+curveBytes(*bnk));fclose(f);
        VirtualFree(buf,0,MEM_RELEASE);
        puts(bnk->name);
    }
    unsigned allowed=0;
    for(const auto& v:voices){
        assert(lookupVoice(v.event)==&v);
        if(v.freya){++allowed;assert(strncmp(bankNames[v.bank],"vo_freya_",9)==0);}
    }
    assert(allowed==3189);
    puts("PASS: Freya scope, playing IDs, controls and sorted event map");
    file=CreateFileW(L"test_trace.tsv",GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    assert(file!=INVALID_HANDLE_VALUE);
    static View view{};
    Row cam{"POS",0,0};cam.pose=true;cam.fz=1;cam.ms=100;
    Row source{"POS",12,0};source.pose=true;source.c=3;source.fz=-1;source.ms=110;
    char suffix[192]{};
    view.describe(cam,suffix);
    view.describe(source,suffix);
    assert(strstr(suffix,"\t0.00\t0.00\t3.000\t0"));
    source.fz=1;
    view.describe(source,suffix);
    assert(strstr(suffix,"\t180.00\t0.00\t3.000\t1"));
    cam.fz=-1;
    view.describe(cam,suffix);
    view.describe(source,suffix);
    assert(strstr(suffix,"\t180.00\t180.00\t3.000\t2"));
    source.ms=400;
    view.describe(source,suffix);
    assert(strstr(suffix,"\t-1.00\t-1.00\t-1.000\t0"));
    assert(angle(cam,0,0,0)==-1);
    assert(angle(cam,1,0,0)==90);
    push(cam);push(source);
    HANDLE th=CreateThread(nullptr,0,writer,nullptr,0,nullptr);
    assert(th);
    Sleep(250);enabled=false;
    assert(WaitForSingleObject(th,2000)==WAIT_OBJECT_0);
    assert(GetFileSize(file,nullptr)>80);
    CloseHandle(file);CloseHandle(th);
    puts("PASS: filter, mismatch rejection, trampoline, trace writer");
}
