#pragma once
#include "atreus_events.h"
struct V3 {
    float x,y,z;
    V3 operator+(V3 b)const{return {x+b.x,y+b.y,z+b.z};}
    V3 operator-(V3 b)const{return {x-b.x,y-b.y,z-b.z};}
    V3 operator*(float s)const{return {x*s,y*s,z*s};}
    float dot(V3 b)const{return x*b.x+y*b.y+z*b.z;}
    float len()const{return std::sqrt(dot(*this));}
};
struct Tracking {Id obj,until,last; U event;V3 dir;};
Tracking tracks[8]{};
SRWLOCK poseLock=SRWLOCK_INIT;
struct Listener {V3 pos,front,atten;Id tick;bool valid;};
Listener listener{};
const BYTE* listenerReturn=nullptr;
std::atomic<bool> player{false};
void trackEvent(Id obj,U ev,U playing,int actor){
    if(!obj || obj==~Id(0)) return;
    AcquireSRWLockExclusive(&poseLock);
    for(auto& t:tracks) if(t.obj==obj)t={};
    if(playing && actor>=0 && actor<8 && !(actor==1 && player))
        tracks[actor]={obj,GetTickCount64()+8000,0,ev,{}};
    ReleaseSRWLockExclusive(&poseLock);
}
void captureListener(const float* p,bool verified){
    Listener next{{p[6],p[7],p[8]},{p[0],p[1],p[2]},{},GetTickCount64(),false};
    if(verified){
        // Verified game call at 642E6C passes manager+80. Attenuation and
        // panning are at +B0 and +C0. Game -> Wwise negates X.
        auto raw=reinterpret_cast<const BYTE*>(p);
        float a[7];memcpy(a,raw+0x30,sizeof(a));
        V3 pan{-a[4],a[5],a[6]};
        next.atten={-a[0],a[1],a[2]};
        next.valid=(next.pos-pan).len()<0.02f && (next.pos-next.atten).len()<100;
    }
    AcquireSRWLockExclusive(&poseLock);
    listener=next;
    ReleaseSRWLockExclusive(&poseLock);
    if(next.valid) push({"ATTEN_ORIGIN",0,0,next.atten.x,next.atten.y,next.atten.z},100);
}
float fadeNear(float d){
    float x=std::clamp((3.f-d)/2.5f,0.f,1.f);
    return x*x*(3-2*x);
}
bool correctPose(Id obj,const float* p,float* out,U count){
    if(!nearField || !obj || !p || !count || !TryAcquireSRWLockExclusive(&poseLock)) return false;
    Tracking* found=nullptr;
    for(auto& entry:tracks) if(entry.obj==obj){found=&entry;break;}
    if(!found){ReleaseSRWLockExclusive(&poseLock);return false;}
    auto& t=*found;
    Id now=GetTickCount64();
    const auto cam=listener;
    if(t.obj!=obj || now>t.until || !cam.tick || now-cam.tick>180 ||
       (&t==&tracks[1] && player)){
        ReleaseSRWLockExclusive(&poseLock);return false;
    }
    V3 pos={p[6],p[7],p[8]},d=pos-cam.pos;
    float r=d.len(),ad=cam.valid?(pos-cam.atten).len():-1.f;
    float pitch=std::asin(std::clamp(cam.front.y,-1.f,1.f));
    U ev=t.event;
    bool changed=false;
    if(count==1 && r>0.0001f && r<3 && std::isfinite(pitch)){
        float weight=fadeNear(r);
        V3 dir=d*(1/r);
        float h=std::hypot(cam.front.x,cam.front.z);
        if(h>.1f){
            // Partial vertical correction, preserving the lateral component.
            V3 forward={cam.front.x/h,0,cam.front.z/h};
            float theta=std::clamp(pitch,-.9f,.9f)*pitchMix*weight;
            float f=dir.dot(forward),y=dir.y;
            dir=dir+forward*(f*(std::cos(theta)-1)-y*std::sin(theta));
            dir.y=f*std::sin(theta)+y*std::cos(theta);
        }
        if(t.last && now-t.last<180 && t.dir.dot(dir)>-.85f){
            float retain=weight*std::exp(-float(now-t.last)/65.f);
            V3 smooth=dir*(1-retain)+t.dir*retain;
            if(smooth.len()>.01f) dir=smooth*(1/smooth.len());
        }
        t.last=now;t.dir=dir;
        V3 corrected=cam.pos+dir*r;
        memcpy(out,p,9*sizeof(float));
        out[6]=corrected.x;out[7]=corrected.y;out[8]=corrected.z;changed=true;
    }else t.last=0;
    ReleaseSRWLockExclusive(&poseLock);
    push({"NEAR_INPUT",obj,ev,r,ad,pitch*57.29578f,count},100);
    if(changed) pose({"NEAR_OUTPUT",obj,ev},out);
    return changed;
}
