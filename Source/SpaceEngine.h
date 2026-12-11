#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace space {
enum Param { Size, Decay, EarlyLate, Density, Modulation, PreDelay, Damping, Width, Distance, Freeze, Mix, Bypass, Count };
struct Parameter { const char* id; const char* label; float min, max, initial; const char* unit; };
inline constexpr std::array<Parameter, Count> specs{{
 {"size","SIZE",0,100,65,"%"}, {"decay","DECAY",.2f,30,6,"s"}, {"early_late","EARLY/LATE",0,100,65,"%"},
 {"density","DENSITY",0,100,75,"%"}, {"modulation","MODULATION",0,100,25,"%"}, {"pre_delay","PRE-DELAY",0,250,30,"ms"},
 {"damping","DAMPING",0,100,50,"%"}, {"width","WIDTH",0,100,80,"%"}, {"distance","DISTANCE",0,100,40,"%"},
 {"freeze","FREEZE",0,1,0,""}, {"mix","MIX",0,100,40,"%"}, {"bypass","BYPASS",0,1,0,""}
}};
using Values = std::array<float, Count>;
inline Values defaults() {
 Values v{};
 for (size_t i=0; i<v.size(); ++i) v[i]=specs[i].initial;
 return v;
}

class Delay {
 std::vector<float> samples;
 size_t head=0;
public:
 void prepare(size_t n) { samples.assign(n,0); head=0; }
 void push(float value) { samples[head]=value; if(++head==samples.size())head=0; }
 float read(float delay) const {
   float index=float(head)-std::clamp(delay,1.f,float(samples.size()-2));
   if(index<0)index+=float(samples.size());
   auto a=size_t(index);
   return samples[a]+(samples[(a+1)%samples.size()]-samples[a])*(index-float(a));
 }
};

struct Frame { float left, right, wetLeft, wetRight, lowLeft, lowRight; };
class Engine {
 static constexpr float pi=3.14159265f;
 static constexpr std::array<float,8> times{{.0311f,.0367f,.0437f,.0521f,.0589f,.0677f,.0799f,.0911f}};
 std::array<Delay,2> pre,reflection;
 std::array<Delay,8> late;
 std::array<float,8> phase{},highState{},lowState{},highGain{},lowGain{};
 std::array<float,2> meterLow{};
 Values current=defaults(),target=defaults();
 float rate=48000, smooth=.001f, tone=.2f, bass=.02f, meterBass=.02f;
 unsigned tick=0;
 float filter(float hz) const { return 1-std::exp(-2*pi*hz/rate); }
 static float clean(float x) { return std::isfinite(x)?x:0.f; }
 void updateGains() {
   const float scale=.65f+1.55f*current[Size]/100.f;
   const float damp=current[Damping]/100.f;
   tone=filter(14000.f-12900.f*damp); bass=filter(220.f);
   for(size_t i=0;i<late.size();++i) {
     highGain[i]=std::pow(10.f,-3.f*times[i]*scale/(current[Decay]*(1-.65f*damp)));
     lowGain[i]=std::pow(10.f,-3.f*times[i]*scale/(current[Decay]*(.85f+.35f*damp)));
   }
 }
public:
 void prepare(double sampleRate, Values state) {
   rate=float(std::clamp(sampleRate,8000.,384000.));
   smooth=filter(7.f); meterBass=filter(120.f);
   for(auto& d:pre)d.prepare(size_t(rate*.27f)+8);
   for(auto& d:reflection)d.prepare(size_t(rate*.22f)+8);
   for(auto& d:late)d.prepare(size_t(rate*.22f)+8);
   for(size_t i=0;i<phase.size();++i)phase[i]=float(i)*.78f;
   highState={};lowState={};meterLow={};tick=0;
   current=target=state;updateGains();
 }
 void set(Values state) { target=state; }
 Frame process(float left,float right) {
   const std::array<float,2> dry{{clean(left),clean(right)}};
   for(size_t i=0;i<current.size();++i)current[i]+=smooth*(target[i]-current[i]);
   if((tick++&31u)==0)updateGains();
   const float scale=.65f+1.55f*current[Size]/100.f;
   const float freeze=current[Freeze], density=current[Density]/100.f;
   const float distance=current[Distance]/100.f;
   std::array<float,2> input{},early{},wet{};
   for(size_t c=0;c<2;++c) {
     pre[c].push(dry[c]);
     input[c]=pre[c].read(1+rate*current[PreDelay]*.001f);
     reflection[c].push(input[c]*(1-freeze));
     for(int k=0;k<8;++k) {
       float weight=(k<3?1.f:density)*(.182f-.017f*float(k));
       float delay=scale*(.006f+.008f*float(k)+.0023f*float(c));
       early[c]+=weight*reflection[(c+size_t(k))%2].read(rate*delay);
     }
   }
   std::array<float,8> feedback{};
   for(size_t i=0;i<late.size();++i) {
     phase[i]+=2*pi*(.09f+.026f*float(i))/rate;
     if(phase[i]>2*pi)phase[i]-=2*pi;
     float movement=.0019f*current[Modulation]/100.f*std::sin(phase[i]);
     float sample=late[i].read(rate*(times[i]*scale+movement));
     highState[i]+=tone*(sample-highState[i]);
     lowState[i]+=bass*(highState[i]-lowState[i]);
     float filtered=(highState[i]-lowState[i])*highGain[i]+lowState[i]*lowGain[i];
     feedback[i]=filtered*(1-freeze)+sample*(.99985f*freeze);
     wet[0]+=sample*((i&1)?-.25f:.25f);
     wet[1]+=sample*((i&2)?-.25f:.25f);
   }
   // Normalized Hadamard matrix preserves loop energy before damping.
   for(size_t stride=1;stride<8;stride*=2)
     for(size_t base=0;base<8;base+=2*stride)
       for(size_t k=0;k<stride;++k) {
         auto a=base+k,b=a+stride;
         float x=feedback[a],y=feedback[b];
         feedback[a]=x+y;feedback[b]=x-y;
       }
   for(size_t i=0;i<late.size();++i) {
     float l=(i&1)?-input[0]:input[0],r=(i&2)?-input[1]:input[1];
     float spread=i<4?1.f:(.2f+.8f*density);
     late[i].push(std::clamp(feedback[i]*.35355339f+(l+r)*.12f*spread*(1-freeze),-8.f,8.f));
   }
   float balance=current[EarlyLate]/100.f;
   for(size_t c=0;c<2;++c)
     wet[c]=early[c]*(1-balance)*(1-.65f*distance)+wet[c]*balance;
   float mid=(wet[0]+wet[1])*.5f, side=(wet[0]-wet[1])*.5f*current[Width]/100.f;
   wet={mid+side,mid-side};
   float blend=current[Mix]/100.f*(1-current[Bypass]);
   for(size_t c=0;c<2;++c)meterLow[c]+=meterBass*(wet[c]-meterLow[c]);
   return {dry[0]+blend*(wet[0]-dry[0]),dry[1]+blend*(wet[1]-dry[1]),wet[0],wet[1],meterLow[0],meterLow[1]};
 }
};
}
