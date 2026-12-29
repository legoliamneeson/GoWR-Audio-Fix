#pragma once
// Exact v140 English banks only. EQ share set 2312470804 stays intact.
// Remap the actor mixer and its shared descendants only in these private views.
// The original IDs are also used by other banks (including Mimir).
struct SpatialBank {
    U id,size,checksum,maskOffset,parents,children;
    const char* name;
    bool boy=false;
    U source=44;
    // Additional roles use maskOffset for the attenuation ID.
    U role=0,blend=0,first=0,refs=0;
};
#include "companion_data.h"
constexpr SpatialBank spatialBanks[]={
#include "companion_banks.inc"
    {2416858307u,68716,1296437872u,40712,3,0,"vo_atreus_action_banter",true},
    {2272225985u,162941,2331208998u,112552,3,0,"vo_atreus_combat_banter",true},
    {4046695061u,5138,3027385609u,1073,3,0,"vo_atreus_epi_banter",true},
    {331752010u,85956,3542830686u,51880,4,0,"vo_atreus_global_banter",true},
    {21412131u,279201,383803758u,178785,5,0,"vo_atreus_level_banter",true,470},
    {3419123653u,140432,452731978u,96518,3,0,"vo_atreus_xpl_banter",true},
    {2373144998u,28001,4272431275u,15365,3,0,"vo_freya_action_banter"},
    {1226397880u,95209,502911321u,58264,3,0,"vo_freya_combat_banter"},
    {4077683826u,8898,230815994u,3584,4,0,"vo_freya_epi_banter"},
    {1246119747u,40071,1008933797u,22672,4,0,"vo_freya_global_banter"},
    {4281606216u,79712,2752831130u,53533,5,535,"vo_freya_level_banter"},
    {40014562u,115347,3385728749u,70776,4,0,"vo_freya_xpl_banter"}
};
float nearDb=2.5f, boyDb=2.0f;
using BankUnload=U(*)(U,const BYTE*,void*,void*);
BankUnload bankUnload=nullptr;
float companionDb=2.5f;
float gainFor(const SpatialBank& b){return b.role?companionDb:b.boy?boyDb:nearDb;}
U attenuationFor(const SpatialBank& b){return b.role?1001460300u+b.role:b.boy?1001460285u:1001460283u;}
bool nearField=true;
float pitchMix=0.45f;
constexpr U gainBytes=14+6*12, spreadBytes=3+5*12, cloneBytes=111+spreadBytes;
constexpr U dryExtra=13*12;
U curveBytes(const SpatialBank& b){
    if(b.boy || b.role) return 111+(nearField?spreadBytes:0)+(gainFor(b)>0?dryExtra+51:0);
    return gainBytes+(nearField?cloneBytes:0);
}
void putU(BYTE* p,U value){memcpy(p,&value,4);}
void putFloat(BYTE* p,float value){memcpy(p,&value,4);}
using BankLoad=U(*)(const BYTE*,U,void*,void*,U*);
BankLoad bankLoad=nullptr;

U readWord(const BYTE* p){U v;memcpy(&v,p,4);return v;}
U fingerprint(const BYTE* p,U size){
    U h=2166136261u;
    for(U i=0;i<size;i++) h=(h^p[i])*16777619u;
    return h;
}
const SpatialBank* identify(const BYTE* p,U size){
    if(!p || size<40 || memcmp(p,"BKHD",4)) return nullptr;
    for(auto& b:spatialBanks) if(b.id==readWord(p+12)) return &b;
    return nullptr;
}
bool adjustBank(BYTE* p,U size,const SpatialBank& b,U capacity){
    const U extra=curveBytes(b);
    const U src=b.id==4281606216u?221:b.source;
    const U node=b.maskOffset-2;
    if(b.role){
        if(size!=b.size || capacity<size+extra || fingerprint(p,size)!=b.checksum ||
           readWord(p+8)!=140 || readWord(p+36)!=size-40 ||
           readWord(p+b.maskOffset)!=626536804 || readWord(p+b.blend-18)!=2790875959u ||
           p[b.blend-12]!=0x17 || readWord(p+b.blend)!=0 ||
           p[src]!=14 || readWord(p+src+1)!=106 || readWord(p+src+5)!=626536804) return false;
        for(U j=b.first;j<b.first+b.refs;j++){
            auto m=companionRefs[j];
            U seen=0;
            for(U i=44;i+4<=size;i++) if(readWord(p+i)==m.from){
                putU(p+i,m.to); ++seen; i+=3;
            }
            if(seen!=m.count) return false;
        }
    }else{
    const U actor=b.boy?481555471u:877664622u;
    if(size!=b.size || capacity<size+extra || b.maskOffset+41>b.size || p[b.maskOffset+39]!=3 || p[b.maskOffset+40]!=0x0A || fingerprint(p,b.size)!=b.checksum ||
       readWord(p+8)!=140 || readWord(p+36)!=b.size-40 ||
       readWord(p+b.maskOffset-6)!=actor || memcmp(p+b.maskOffset-2,"\x01\x02\x00\x00\x14\x81\xd5\x89\x01\x00\x01\xce\xef\x85\x4a\x01\x00",17)) return false;
    if(p[node+56]!=(b.boy?3:2) || p[node+57]!=0 || readWord(p+node+108)!=2790875959u ||
       readWord(p+node-8)<162 || node+158>size) return false;
    // One private copy of attenuation 626536804. Never edit the shared original.
    if((nearField || b.boy) && (p[src]!=14 || readWord(p+src+1)!=106 ||
        readWord(p+src+5)!=626536804 || p[src+16]!=255 || p[src+18]!=2 ||
        readWord(p+node+36)!=626536804 || p[node+114]!=0x17 ||
        p[node+120]!=3 || p[src+109] || p[src+110])) return false;
    // Other banks retain the original mixers. Kratos shares the global
    // branch and its nested mixer, Sindri and Thor share the level branch.
    const bool level=b.id==21412131u;
    struct Mapping { U from,to,expected,seen; };
    Mapping ids[]={
        {actor,b.boy?1001460284u:1001460281u,b.parents},
        {832204930u,1001460282u,b.children},
        {951958205u,1001460286u,level?10u:(b.id==331752010u?4u:0u)},
        {70132617u,1001460287u,level?2223u:0u},
        {370326698u,1001460288u,level?19u:0u}
    };
    // Check reference counts before writing to the fingerprinted copy.
    for(int pass=0;pass<2;pass++){
        for(U i=44;i+4<=size;i++){
            U v=readWord(p+i);
            for(auto& m:ids) if(v==m.from){
                if(pass) memcpy(p+i,&m.to,4);
                else ++m.seen;
                i+=3;
                break;
            }
        }
        for(auto& m:ids) if(m.seen!=m.expected) return false;
    }
    }
    // v140 RTPC: built-in distance, GameParameter, Additive, Volume,
    // unique curve ID, unscaled dB values and linear interpolation.
    putU(p+36,readWord(p+36)+extra);
    if(!b.boy && !b.role){
    const U at=node+158;
    memmove(p+at+gainBytes,p+at,size-at);
    p[node+56]=3;
    for(U offset:{node-8}){
        U len=readWord(p+offset)+(offset==36?extra:gainBytes);
        memcpy(p+offset,&len,4);
    }
    BYTE* curve=p+at;
    const BYTE header[]={0x37,0x63,0x59,0xa6,0,2,0,0x3b,0x12,0xb3,0x3b,0,6,0};
    memcpy(curve,header,sizeof(header));
    constexpr float range[]={0,2,3,5,8,12};
    constexpr float db[]={4.5f,4.5f,4,3,1.5f,0};
    for(U i=0;i<6;i++){
        BYTE* point=curve+14+i*12;
        float gain=db[i]*(nearDb/4.5f);
        U linear=4;
        memcpy(point,&range[i],4);memcpy(point+4,&gain,4);memcpy(point+8,&linear,4);
    }
    }
    if(nearField || b.boy || b.role){
        // Leave the player's Atreus switch, output buses and FX routing intact.
        // 80% 3D / 20% speaker-panning blend keeps close companions localized instead of collapsing to center.
        if(nearField) putFloat(p+(b.role?b.blend:node+126),80.f);
        putU(p+(b.role?b.maskOffset:node+36),attenuationFor(b));
        BYTE clone[cloneBytes+dryExtra+51]{};
        memcpy(clone,p+src,109);
        U grow=(b.boy || b.role) && gainFor(b)>0?dryExtra:0;
        U length=111+grow+(nearField?spreadBytes:0);
        putU(clone+1,length-5);
        putU(clone+5,attenuationFor(b));
        if(grow){
            // Is_Atreus_Player disables attenuation. Keep the gain on the
            // enabled dry curve alone and retain the original aux curve.
            memmove(clone+70+grow,clone+70,39);
            // Preserve table 0 for the user send by copying it after spread.
            clone[20]=17;
            constexpr float dist[]={0,2,3,5,8,12,16,20,24,28,32,36,40,44,48,50,300};
            constexpr float boosts[]={4.5f,4.5f,4,3,1.5f};
            for(U i=0;i<15;i++){
                float d=dist[i];
                float original=d<=3?0.f:-0.369042665f*std::sin((d-3)*1.570796327f/47);
                float boost=i<5?boosts[i]*gainFor(b)/4.5f:0.f;
                float value=(1+original)*std::pow(10.f,boost/20.f)-1;
                BYTE* point=clone+22+i*12;
                putFloat(point,d);putFloat(point+4,value);putU(point+8,4);
            }
            memcpy(clone+22+15*12,p+src+22+2*12,24);
        }
        if(nearField){
            clone[16]=2; // v140 curveToUse[5] = spread
            clone[18]=3;
            clone[110+grow]=5;
            constexpr float distances[]={0,.5f,1.5f,3,300};
            constexpr float spread[]={20,12,5,0,0};
            for(U j=0;j<5;j++){
                BYTE* point=clone+112+grow+j*12;
                putFloat(point,distances[j]);putFloat(point+4,spread[j]);putU(point+8,4);
            }
        }
        if(grow){
            clone[13]=clone[18]++;
            memcpy(clone+length-2,p+src+19,51);
            length+=51;
            putU(clone+1,length-5);
        }
        memmove(p+44+length,p+44,size+((b.boy || b.role)?0:gainBytes)-44);
        memcpy(p+44,clone,length);
        putU(p+40,readWord(p+40)+1);
    }
    return true;
}

// Universal v140 NPC dialogue bank patcher: patches shared Attenuation 626536804
// in ANY loaded soundbank (all NPCs, story scenes, side quests, all languages)
// while keeping 0..0.8m neutral so Mimir on Kratos's belt never gets over-boosted.
bool findGenericAtten626(const BYTE* p,U size,U* outHircOff,U* outAttenOff){
    if(!p || size<64 || memcmp(p,"BKHD",4) || readWord(p+8)!=140) return false;
    U off=0;
    while(off+8<=size){
        U csz=readWord(p+off+4);
        if(off+8+csz>size) break;
        if(memcmp(p+off,"HIRC",4)==0 && csz>=12){
            U count=readWord(p+off+8);
            U cur=off+12, end=off+8+csz;
            for(U i=0;i<count && cur+5<=end;i++){
                BYTE type=p[cur];
                U olen=readWord(p+cur+1);
                if(cur+5+olen>end) break;
                if(type==14 && olen==106 && readWord(p+cur+5)==626536804u &&
                   p[cur+16]==255 && p[cur+18]==2 && p[cur+109]==0 && p[cur+110]==0){
                    *outHircOff=off;
                    *outAttenOff=cur;
                    return true;
                }
                cur+=5+olen;
            }
            break;
        }
        off+=8+csz;
    }
    return false;
}

U genericExtraBytes(){
    return (nearField?spreadBytes:0)+(companionDb>0?dryExtra+51:0);
}

bool patchGenericAtten626(BYTE* dst,const BYTE* src,U size,U hircOff,U attenOff,U extra){
    const BYTE* orig=src+attenOff;
    BYTE patched[cloneBytes+dryExtra+51]{};
    memcpy(patched,orig,109);
    U grow=companionDb>0?dryExtra:0;
    U length=111+grow+(nearField?spreadBytes:0);
    putU(patched+1,length-5);
    putU(patched+5,626536804u);
    if(grow){
        memmove(patched+70+grow,patched+70,39);
        patched[20]=17;
        // 0m stays +0 dB so Mimir at Kratos's belt stays natural; ramps up for 1.5..8m NPCs.
        constexpr float dist[]={0,0.8f,2,3,5,8,12,16,20,24,28,32,36,40,44};
        constexpr float boosts[]={0.0f,1.0f,4.5f,4.5f,4.0f,2.5f};
        for(U i=0;i<15;i++){
            float d=dist[i];
            float origVal=d<=3?0.f:-0.369042665f*std::sin((d-3)*1.570796327f/47);
            float boost=i<6?boosts[i]*companionDb/4.5f:0.f;
            float value=(1+origVal)*std::pow(10.f,boost/20.f)-1;
            BYTE* pt=patched+22+i*12;
            putFloat(pt,d);putFloat(pt+4,value);putU(pt+8,4);
        }
        memcpy(patched+22+15*12,orig+22+2*12,24);
    }
    if(nearField){
        patched[16]=2;
        patched[18]=3;
        patched[110+grow]=5;
        constexpr float distances[]={0,.5f,1.5f,3,300};
        constexpr float spread[]={20,12,5,0,0};
        for(U j=0;j<5;j++){
            BYTE* pt=patched+112+grow+j*12;
            putFloat(pt,distances[j]);putFloat(pt+4,spread[j]);putU(pt+8,4);
        }
    }
    if(grow){
        patched[13]=patched[18]++;
        memcpy(patched+length-2,orig+19,51);
        length+=51;
        putU(patched+1,length-5);
    }
    if(length-111!=extra) return false;
    memcpy(dst,src,attenOff);
    memcpy(dst+attenOff,patched,length);
    memcpy(dst+attenOff+length,src+attenOff+111,size-(attenOff+111));
    putU(dst+hircOff+4,readWord(src+hircOff+4)+extra);
    return true;
}

// Wwise unloads a memory view by its address. Keep immutable, aligned copies
// alive for asynchronous callbacks and translate the original pointer on unload.
// Cache only exact verified bank images. Bounded process lifetime storage.
struct BankView {const BYTE* original; U id; BYTE* copy; U outSize;};
BankView views[2048]{};
SRWLOCK viewLock=SRWLOCK_INIT;
const BYTE* translate(const BYTE* p,U id,U size=0,const SpatialBank* b=nullptr,U* outSize=nullptr,bool release=false){
    if(!p) return p;
    AcquireSRWLockExclusive(&viewLock);
    const BYTE* out=p;
    int freeIdx=-1;
    for(int i=0;i<int(_countof(views));i++){
        auto& v=views[i];
        if(v.original==p && v.id==id){
            if(!b || (size==b->size && fingerprint(p,size)==b->checksum)){
                out=v.copy;
                if(outSize) *outSize=v.outSize;
                if(release){
                    v={};
                }
            }
            ReleaseSRWLockExclusive(&viewLock);
            return out;
        }
        if(!v.original && freeIdx<0) freeIdx=i;
    }
    if(!release && freeIdx>=0){
        auto& v=views[freeIdx];
        if(b){
            if(size==b->size){
                U extra=curveBytes(*b);
                BYTE* copy=(BYTE*)VirtualAlloc(nullptr,size+extra,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
                if(copy){
                    memcpy(copy,p,size);
                    if(adjustBank(copy,size,*b,size+extra)){
                        v={p,id,copy,size+extra};out=copy;
                        if(outSize) *outSize=size+extra;
                    }else VirtualFree(copy,0,MEM_RELEASE);
                }
            }
        }else if(size>=64){
            U hircOff=0, attenOff=0;
            U extra=genericExtraBytes();
            if(extra>0 && findGenericAtten626(p,size,&hircOff,&attenOff)){
                BYTE* copy=(BYTE*)VirtualAlloc(nullptr,size+extra,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
                if(copy){
                    if(patchGenericAtten626(copy,p,size,hircOff,attenOff,extra)){
                        v={p,id,copy,size+extra};out=copy;
                        if(outSize) *outSize=size+extra;
                    }else VirtualFree(copy,0,MEM_RELEASE);
                }
            }
        }
    }
    ReleaseSRWLockExclusive(&viewLock);
    return out;
}
U unloadVoiceBank(U id,const BYTE* p,void* cb,void* cookie){
    // Only release and free immediately on synchronous unloads (cb == nullptr) so async
    // callbacks never observe freed memory; sync unload returns after Wwise is done with the view.
    bool syncUnload=(cb==nullptr);
    const BYTE* view=translate(p,id,0,nullptr,nullptr,syncUnload);
    U status=bankUnload(id,view,cb,cookie);
    if(view!=p){
        if(syncUnload && status==1) VirtualFree(const_cast<BYTE*>(view),0,MEM_RELEASE);
        push({"GAIN_UNLOAD",0,id,float(status)});
    }
    return status;
}
U loadVoiceBank(const BYTE* data,U size,void* callback,void* cookie,U* result){
    auto b=identify(data,size);
    if(b){
        if(!nearField && gainFor(*b)==0) return bankLoad(data,size,callback,cookie,result);
        U outSz=size;
        const BYTE* view=translate(data,b->id,size,b,&outSz);
        bool applied=view!=data;
        U status=bankLoad(view,applied?outSz:size,callback,cookie,result);
        Row r{applied?"VOICE_BANK_PATCH":"VOICE_BANK_SKIP",0,b->id,float(status),float(size),applied?gainFor(*b):0.f};
        strcpy_s(r.name,b->name);push(r);
        LogLine("[CompanionVoice] %s %s loadResult=%u peakBoost=%.2f dB",r.kind,b->name,status,r.c);
        return status;
    }
    if(data && size>=64 && (nearField || companionDb>0) && memcmp(data,"BKHD",4)==0){
        U bankId=readWord(data+12);
        U outSz=size;
        const BYTE* view=translate(data,bankId,size,nullptr,&outSz);
        if(view!=data){
            U status=bankLoad(view,outSz,callback,cookie,result);
            Row r{"NPC_BANK_PATCH",0,bankId,float(status),float(size),companionDb};
            push(r);
            LogLine("[NpcVoice] NPC_BANK_PATCH bankId=%u loadResult=%u peakBoost=%.2f dB",bankId,status,companionDb);
            return status;
        }
    }
    return bankLoad(data,size,callback,cookie,result);
}
