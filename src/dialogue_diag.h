#pragma once
// Included inside audio_logger.cpp's anonymous namespace. Diagnostic-only,
// for the verified GoWR retail image. Never format or write rows on audio threads.
namespace diag {
using Id = unsigned long long;
struct Row {
    const char* kind;
    Id object, key;
    float a{}, b{}, c{};
    DWORD aux{};
    char name[64]{};
    Id ms{};
    bool pose{};
    float fx{},fy{},fz{};
    unsigned index{};
};
constexpr unsigned capacity=16384;
Row queue[capacity], batch[capacity];
SRWLOCK lock=SRWLOCK_INIT;
unsigned used{};
std::atomic<unsigned> lost{};
std::atomic<bool> enabled{};
HANDLE file=INVALID_HANDLE_VALUE;
struct Stamp { Id obj,key,time; const char* kind; float a,b; };
Stamp stamps[32768]{};

void push(Row r, unsigned interval=0) {
    if(!enabled.load(std::memory_order_relaxed)) return;
    r.ms=GetTickCount64()-g_startTick;
    if(!TryAcquireSRWLockExclusive(&lock)){++lost;return;}
    bool keep=true;
    if(interval){
        Id k=r.key ^ (Id(r.aux)*5381) ^ (Id(r.index)*13331);
        auto& s=stamps[((r.object*2654435761ull)^(k*97ull)^Id(r.kind))%32768];
        if(s.kind==r.kind && s.obj==r.object && s.key==k && r.ms-s.time<interval &&
           (r.pose || (std::fabs(s.a-r.a)<0.10f && std::fabs(s.b-r.b)<0.10f))) keep=false;
        if(keep) s={r.object,k,r.ms,r.kind,r.a,r.b};
    }
    if(keep){ if(used<capacity) queue[used++]=r; else ++lost; }
    ReleaseSRWLockExclusive(&lock);
}

// Wwise transform is forward, up, position. Copy while the API owns the input.
void pose(Row r,const float* p,unsigned index=0){
    r.pose=true;r.index=index;
    r.fx=p[0];r.fy=p[1];r.fz=p[2];
    r.a=p[6];r.b=p[7];r.c=p[8];
    push(r,r.object==0?30:85);
}

float angle(const Row& r,double x,double y,double z){
    double norm=std::sqrt((x*x+y*y+z*z)*(r.fx*r.fx+r.fy*r.fy+r.fz*r.fz));
    if(!(norm>1e-6) || !std::isfinite(norm)) return -1;
    return float(57.295779513*std::acos(std::clamp((r.fx*x+r.fy*y+r.fz*z)/norm,-1.,1.)));
}
struct View {
    Row camera{};
    struct History { Id object,ms; unsigned index; int face,side; };
    History history[16384]{};
    static int zone(float degrees,int previous){
        if(degrees<0) return 0;
        return degrees<=75 ? 1 : degrees>=105 ? 2 : previous;
    }
    // A blank suffix means no transform. -1 indicates an unavailable angle.
    void describe(const Row& r,char (&suffix)[192]){
        if(!r.pose) return;
        float face=-1,side=-1,dist=-1;
        unsigned changes=0;
        if(r.object==0) camera=r;
        else if(camera.pose && r.ms>=camera.ms && r.ms-camera.ms<=200){
            double x=r.a-camera.a,y=r.b-camera.b,z=r.c-camera.c;
            dist=float(std::sqrt(x*x+y*y+z*z));
            face=angle(r,-x,-y,-z);
            side=angle(camera,x,y,z);
            auto& h=history[(r.object*13+r.index)%16384];
            if(h.object!=r.object || h.index!=r.index || r.ms-h.ms>500) h={};
            int f=zone(face,h.face),d=zone(side,h.side);
            if(h.face && f && f!=h.face) changes|=1;
            if(h.side && d && d!=h.side) changes|=2;
            h={r.object,r.ms,r.index,f,d};
        }
        sprintf_s(suffix,"\t%u\t%.5g\t%.5g\t%.5g\t%.2f\t%.2f\t%.3f\t%u",
            r.index,r.fx,r.fy,r.fz,face,side,dist,changes);
    }
};
DWORD WINAPI writer(void*) {
    static View view{};
    Id total=0,last=0;
    static char out[65536];
    while(enabled){
        Sleep(40);
        Id now=GetTickCount64()-g_startTick;
        if(now-last>=2000){push({"DROPPED",0,lost.exchange(0)});last=now;}
        AcquireSRWLockExclusive(&lock);
        unsigned n=used;
        memcpy(batch,queue,n*sizeof(Row));used=0;
        ReleaseSRWLockExclusive(&lock);
        unsigned len=0;
        for(unsigned i=0;i<n;i++){
            auto& r=batch[i];
            char suffix[192]="\t\t\t\t\t\t\t\t";
            view.describe(r,suffix);
            len+=sprintf_s(out+len,sizeof(out)-len,"%llu\t%s\t%llu\t%llu\t%.6g\t%.6g\t%.6g\t%u\t%s%s\r\n",
                r.ms,r.kind,r.object,r.key,r.a,r.b,r.c,r.aux,r.name,suffix);
            if(len>sizeof(out)-512 || i+1==n){
                DWORD written=0;
                if(!WriteFile(file,out,len,&written,nullptr)||written!=len || (total+=len)>=256ull*1024*1024){
                    enabled=false;CloseHandle(file);return 0;
                }
                len=0;
            }
        }
    }
    return 0;
}

using U=unsigned;
#include "freya_spatial.h"
#include "near_field.h"
U (*reg)(Id,const char*);
U registerObj(Id o,const char* name){
    trackEvent(o,0,0,-1);
    Row r{"REG",o,0};
    if(name) for(int i=0;i<63 && name[i];i++) r.name[i]=name[i]<' '?' ':name[i];
    push(r);return reg(o,name);
}
bool stabilizeFlameWave(Id o,const float* p,float* out,U count,U mode=0,BYTE flags=0,bool updateMode=false);
U (*pos)(Id,const float*,BYTE);
__declspec(noinline) U position(Id o,const float* p,BYTE flags){
    if(!o && p && (flags&3)) captureListener(p,_ReturnAddress()==listenerReturn);
    alignas(16) float adjusted[12]{};
    const float* useP=p;
    if((flags&1) && stabilizeFlameWave(o,p,adjusted,1)) useP=adjusted;
    else if((flags&1) && correctPose(o,p,adjusted,1)) useP=adjusted;
    if(useP && (flags&3)) pose({"POS",o,0,0,0,0,flags},useP);
    return pos(o,useP,flags);
}
#include "dialogue_events.h"

U (*rtpc)(U,float,Id,U,U,U,BYTE);
U (*post)(U,Id,U,Id,Id,Id,U);

const Voice* lookupVoice(U e){
    auto end=voices+_countof(voices);
    auto it=std::lower_bound(voices,end,e,[](const Voice& v,U id){return v.event<id;});
    return it!=end && it->event==e ? it : nullptr;
}

struct FlameTrack {
    Id obj, spawnMs, until;
    bool hasSpawn, locked, hasPred;
    float spawn[3];
    float predPose[9];
    float lockedPose[9];
};
FlameTrack flameTracks[16]{};

struct FlameWaveHistory {
    Id timeMs[2]{};
    float pose[2][9]{};
    int count = 0;
    U lastMode = 2;
    BYTE lastFlags = 3;
};
FlameWaveHistory flameHist{};

bool trackFlameWave(Id o,float* outPred,U* outMode,BYTE* outFlags){
    if(!o || o==~Id(0)) return false;
    Id now=GetTickCount64();
    bool hasPred=false;
    AcquireSRWLockExclusive(&poseLock);
    int slot=-1;
    for(int i=0;i<16;i++){
        if(flameTracks[i].obj==o){slot=i;break;}
        if(slot<0 && (!flameTracks[i].obj || now>flameTracks[i].until)) slot=i;
    }
    if(slot<0) slot=0;
    FlameTrack ft{o,now,now+1500,false,false,false,{},{},{}};
    if(flameHist.count==2 && now>=flameHist.timeMs[1] && (now-flameHist.timeMs[1])<450){
        float dx=flameHist.pose[1][6]-flameHist.pose[0][6];
        float dy=flameHist.pose[1][7]-flameHist.pose[0][7];
        float dz=flameHist.pose[1][8]-flameHist.pose[0][8];
        float step2=dx*dx+dy*dy+dz*dz;
        if(step2>=0.25f && step2<=20.25f){
            memcpy(ft.predPose,flameHist.pose[1],9*sizeof(float));
            ft.predPose[6]+=dx; ft.predPose[7]+=dy; ft.predPose[8]+=dz;
            ft.hasPred=true;
            hasPred=true;
            if(outPred) memcpy(outPred,ft.predPose,9*sizeof(float));
            if(outMode) *outMode=flameHist.lastMode;
            if(outFlags) *outFlags=flameHist.lastFlags;
        }
    }
    flameTracks[slot]=ft;
    ReleaseSRWLockExclusive(&poseLock);
    return hasPred;
}

bool stabilizeFlameWave(Id o,const float* p,float* out,U count,U mode,BYTE flags,bool updateMode){
    if(!o || !p || count!=1 || !TryAcquireSRWLockExclusive(&poseLock)) return false;
    Id now=GetTickCount64();
    bool changed=false;
    for(auto& f:flameTracks){
        if(f.obj!=o) continue;
        if(now>f.until){f.obj=0;break;}
        if(updateMode){
            flameHist.lastMode=mode;
            flameHist.lastFlags=flags;
        }
        if(!f.hasSpawn){
            f.spawn[0]=p[6]; f.spawn[1]=p[7]; f.spawn[2]=p[8];
            f.hasSpawn=true;
            if(f.hasPred){
                memcpy(out,f.predPose,9*sizeof(float));
                changed=true;
            }
        }else if(!f.locked){
            // Only lock true Flame Wave bursts that leap > 1.0m within 220ms of spawn;
            // never pin walking/attached blade-fire emitters that slowly drift with Kratos.
            if(now > f.spawnMs + 220){
                f.obj=0;
                break;
            }
            float dx=p[6]-f.spawn[0], dy=p[7]-f.spawn[1], dz=p[8]-f.spawn[2];
            if(dx*dx+dy*dy+dz*dz > 1.0f){
                memcpy(f.lockedPose,p,9*sizeof(float));
                f.locked=true;
                if(flameHist.count==0 || now<flameHist.timeMs[flameHist.count-1] ||
                   (now-flameHist.timeMs[flameHist.count-1])>450){
                    flameHist.timeMs[0]=now;
                    memcpy(flameHist.pose[0],p,9*sizeof(float));
                    flameHist.count=1;
                }else if(flameHist.count==1){
                    flameHist.timeMs[1]=now;
                    memcpy(flameHist.pose[1],p,9*sizeof(float));
                    flameHist.count=2;
                }else{
                    flameHist.timeMs[0]=flameHist.timeMs[1];
                    memcpy(flameHist.pose[0],flameHist.pose[1],9*sizeof(float));
                    flameHist.timeMs[1]=now;
                    memcpy(flameHist.pose[1],p,9*sizeof(float));
                }
            }else if(f.hasPred){
                memcpy(out,f.predPose,9*sizeof(float));
                changed=true;
            }
        }else{
            memcpy(out,f.lockedPose,9*sizeof(float));
            changed=true;
        }
        break;
    }
    ReleaseSRWLockExclusive(&poseLock);
    return changed;
}

using Positions=U(*)(Id,const float*,unsigned short,U,BYTE);
Positions positions;

U event(U e,Id o,U mask,Id cb,Id cookie,Id sources,U play){
    if(e==17441575u){
        alignas(16) float pred[12]{};
        U pMode=2; BYTE pFlags=3;
        if(trackFlameWave(o,pred,&pMode,&pFlags) && positions)
            positions(o,pred,1,pMode,pFlags);
    }
    const Voice* voice=lookupVoice(e);
    U id=post(e,o,mask,cb,cookie,sources,play);
    bool boy=voice && std::binary_search(atreusEvents,atreusEvents+_countof(atreusEvents),e);
    int role=voice && voice->freya?0:boy?1:-1;
    if(voice && role<0){
        auto end=companionEvents+_countof(companionEvents);
        auto it=std::lower_bound(companionEvents,end,e,[](const CompanionEvent& a,U key){return a.id<key;});
        if(it!=end && it->id==e) role=int(it->role);
    }
    trackEvent(o,e,id,role);
    Row row{"EVENT",o,e,0,0,0,id};
    if(voice){
        strcpy_s(row.name,bankNames[voice->bank]);
        if(role>=0){
            Row status=row;
            constexpr const char* labels[]={"FREYA_LINE","ATREUS_LINE","BROK_LINE","ANGRBODA_LINE","SINDRI_LINE","INGRID_LINE","THRUD_LINE","THOR_LINE"};
            status.kind=labels[role];
            push(status);
        }
    }
    push(row);return id;
}
U parameter(U id,float v,Id o,U playing,U ms,U curve,BYTE bypass){
    if(id==4271605448u && !playing){
        player=v>=0.5f;
        if(player){
            AcquireSRWLockExclusive(&poseLock);
            tracks[1]={};
            ReleaseSRWLockExclusive(&poseLock);
        }
    }
    push({"RTPC",o,id,v,0,0,playing},250);
    return rtpc(id,v,o,playing,ms,curve,bypass);
}
U (*obs)(Id,Id,float,float);
U obstruction(Id o,Id listener,float a,float b){
    push({"OBS",o,listener,a,b},120);return obs(o,listener,a,b);
}
U (*multi)(Id,Id,const float*,U);
U multiple(Id o,Id listener,const float* p,U n){
    // Each record is 28 bytes. First two floats are validated in the game.
    if(!n) push({"MULTI_CLEAR",o,listener});
    if(p) for(U i=0;i<(std::min)(n,8u);i++)
        push({"MULTI",o,listener,p[7*i],p[7*i+1],float(n),i},120);
    return multi(o,listener,p,n);
}
U manyPos(Id o,const float* p,unsigned short n,U mode,BYTE flags){
    alignas(16) float adjusted[12]{};
    const float* useP=p;
    if(stabilizeFlameWave(o,p,adjusted,n,mode,flags,true)){
        useP=adjusted;
    }else if(correctPose(o,p,adjusted,n)) useP=adjusted;
    if(useP && enabled) for(unsigned j=0;j<std::min<unsigned>(4,n);j++)
        pose({j?"POS_EXTRA":"POS_FIRST",o,mode,0,0,0,n},useP+9*j,j);
    return positions(o,useP,n,mode,flags);
}

// Only whole position-independent instructions from the inspected prologues.
// Absolute indirect jumps preserve all argument registers and flags.
void jump(BYTE* p,const void* to){
    memcpy(p,"\xff\x25\0\0\0\0",6);memcpy(p+6,&to,8);
}
template<class F,size_t N> bool attach(BYTE* base,U rva,const char (&sig)[N],F& orig,F hook){
    static_assert(N-1>=14);
    BYTE* site=base+rva;
    if(memcmp(site,sig,N-1)) return false;
    BYTE* stub=(BYTE*)VirtualAlloc(nullptr,64,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!stub) return false;
    memcpy(stub,site,N-1);jump(stub+N-1,site+N-1);
    DWORD old,tmp;
    if(!VirtualProtect(stub,64,PAGE_EXECUTE_READ,&tmp) ||
       !VirtualProtect(site,N-1,PAGE_EXECUTE_READWRITE,&old)){
        VirtualFree(stub,0,MEM_RELEASE);return false;
    }
    FlushInstructionCache(GetCurrentProcess(),stub,64);
    orig=reinterpret_cast<F>(stub);
    jump(site,reinterpret_cast<void*>(hook));
    VirtualProtect(site,N-1,old,&tmp);
    FlushInstructionCache(GetCurrentProcess(),site,N-1);
    return true;
}

void start(HMODULE module){
    bool traceOn = g_logEnabled && GetPrivateProfileIntW(L"Debug",L"DialogueDiagnostics",0,g_iniPath) != 0;
    nearField=GetPrivateProfileIntW(L"CompanionDialogue",L"NearField",1,g_iniPath)!=0;
    pitchMix=IniFloat(L"CompanionDialogue",L"PitchCompensation",.45f,0.f,1.f);
    companionDb=IniFloat(L"CompanionDialogue",L"OtherCompanionsNearGainDb",2.5f,0.f,6.f);
    boyDb=IniFloat(L"CompanionDialogue",L"AtreusNearGainDb",2.0f,0.f,6.f);
    nearDb=IniFloat(L"CompanionDialogue",L"FreyaNearGainDb",2.5f,0.f,6.f);
    bool compActive = nearField || nearDb>0 || boyDb>0 || companionDb>0;

    BYTE* base=(BYTE*)module;
    auto nt=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
    if(nt->FileHeader.TimeDateStamp!=0x6859ad47 || nt->OptionalHeader.SizeOfImage!=0x69d6000){
        LogLine("[Dialogue] Unsupported image, skipped Wwise companion/diagnostics hooks");return;
    }
    HMODULE pin;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&start),&pin)) return;

    if(traceOn){
        wchar_t path[MAX_PATH]{};
        wcscpy_s(path,g_logPath);
        auto tail=wcsrchr(path,L'\\');
        if(tail && tail-path<=MAX_PATH-48){
            SYSTEMTIME st;GetLocalTime(&st);
            swprintf_s(tail+1,MAX_PATH-(tail+1-path),L"GoWR-Dialogue-%04u%02u%02u-%02u%02u%02u-%lu.tsv",
                st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond,GetCurrentProcessId());
            file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE){
                LogLine("[Dialogue] Cannot create trace %lu",GetLastError());
            }else{
                const char header[]="ms\tkind\tobject\tkey\ta\tb\tc\taux\tname\tindex\tfx\tfy\tfz\tfacing_deg\tlistener_deg\tdistance\tchange\r\n";
                DWORD written;
                if(WriteFile(file,header,sizeof(header)-1,&written,nullptr)){
                    enabled=true;
                    HANDLE thread=CreateThread(nullptr,0,writer,nullptr,0,nullptr);
                    if(thread){
                        CloseHandle(thread);
                        LogLine("[Dialogue] Automatic orientation trace %ls",tail+1);
                    }else{
                        enabled=false;CloseHandle(file);file=INVALID_HANDLE_VALUE;
                    }
                }else{
                    CloseHandle(file);file=INVALID_HANDLE_VALUE;
                }
            }
        }
    }

#define TRACE_HOOK(addr,original,wrapper,bytes) LogLine("[Dialogue] %s %s",#wrapper,attach(base,addr,bytes,original,wrapper)?"OK":"SKIPPED")
    if(traceOn){
        TRACE_HOOK(0x1740bf0,reg,registerObj,"\x48\x89\x6c\x24\x18\x57\x48\x83\xec\x20\x48\x8b\xfa\x48\x8b\xe9");
        TRACE_HOOK(0x17453e0,obs,obstruction,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x50\xf3\x0f\x11\x54\x24\x70");
        TRACE_HOOK(0x1745520,multi,multiple,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x56\x57\x41\x56\x48\x83\xec\x30");
    }
    // Always attach position/manyPos/event on verified retail image so Flame Wave
    // emitter stabilization works even when NearField=0 and DialogueDiagnostics=0.
    TRACE_HOOK(0x1740d60,pos,position,"\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18\x57\x48\x83\xec\x40");
    TRACE_HOOK(0x1748d00,positions,manyPos,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x20\x57\x41\x56\x41\x57\x48\x81\xec\xd0\x00\x00\x00");
    if(traceOn || nearField || compActive){
        TRACE_HOOK(0x1748600,rtpc,parameter,"\x40\x55\x56\x41\x56\x48\x83\xec\x40\x0f\x29\x74\x24\x30\x41\x8b\xf1");
    }
    if(!memcmp(base+0x642e60,"\x41\xb0\x03\x48\x8d\x93\x80\x00\x00\x00\x33\xc9\xe8\xef\xde\x0f\x01",17))
        listenerReturn=base+0x642e71;
    LogLine("[NearField] active=%d pitch=%.2f AtreusGain=%.2f FreyaGain=%.2f OtherGain=%.2f originVerified=%d",
            int(nearField),pitchMix,boyDb,nearDb,companionDb,listenerReturn!=nullptr);
    if(compActive){
        TRACE_HOOK(0x17423e0,bankUnload,unloadVoiceBank,"\x4c\x8b\xdc\x48\x81\xec\xd8\x00\x00\x00\x33\xc0\x89\x4c\x24\x34");
    }
    if(bankUnload){
        TRACE_HOOK(0x1741ed0,bankLoad,loadVoiceBank,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20\x41\x56\x48\x81\xec\xd0\x00\x00\x00");
    }
    TRACE_HOOK(0x173d110,post,event,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20\x41\x54\x41\x56\x41\x57\x48\x83\xec\x50");
    LogLine("[Dialogue] CompanionReady=%d Trace=%d EQ=Game Seismix=Game Attenuation=Game catalogue=%u",
            (bankLoad && bankUnload)?1:0, enabled?1:0, unsigned(_countof(voices)));
#undef TRACE_HOOK
}
}
