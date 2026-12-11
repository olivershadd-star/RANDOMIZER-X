#pragma once
// Modular adapter, GPL-3.0-or-later. See third_party/surge/README.md.
#ifndef FMT_HEADER_ONLY
#define FMT_HEADER_ONLY 1
#endif
#ifndef SIMDE_UNAVAILABLE
#define SIMDE_UNAVAILABLE 1
#endif
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <algorithm>
#include "RackTypes.h"
#include "sst/effects/ConcreteConfig.h"
#include "sst/effects/TreeMonster.h"
#include "sst/effects/RotarySpeaker.h"
namespace anks {
inline bool isSurge(int type){return type>=16&&type<=19;}
inline int surgeLatency(int type){return type==17||type==18?16:0;}
namespace surge_adapter {
struct Config:sst::effects::core::ConcreteConfig{static constexpr bool widthIsLinear=true;};
using Tree=sst::effects::treemonster::TreeMonster<Config>;
using Rotary=sst::effects::rotaryspeaker::RotarySpeaker<Config>;
using WS=sst::waveshapers::WaveshaperType;
inline constexpr WS shapes[]={WS::wst_soft,WS::wst_hard,WS::wst_asym,WS::wst_sine,WS::wst_softfold,WS::wst_fwrectify,WS::wst_fuzzsoft,WS::wst_cheby3};
// Reduced scalar adaptation of Surge's three parallel tuned combs, followed noise,
// sqrt feedback law, pan law and output soft clipping. Not a bit-identical port:
// fractional linear reads replace its oversampled SIMD sinc comb implementation.
struct Combulator {
 static constexpr int capacity=16384;
 float history[6][capacity];int write[6]{},valid[6]{};double noiseLevel=0,pan[3][2]{{1,1},{1,1},{1,1}},feedback=0,delayed[3]{100,70,50},envelope[2]{},low[2]{},noise[2]{};uint32_t random[2]{0x61323ab1u,0xf5c72801u};
 void reset(){noiseLevel=0;for(auto&row:pan)for(auto&v:row)v=1;feedback=0;std::fill_n(write,6,0);std::fill_n(valid,6,0);std::fill_n(envelope,2,0);std::fill_n(low,2,0);std::fill_n(noise,2,0);random[0]=0x61323ab1u;random[1]=0xf5c72801u;}
 float read(int lane,double delay){double pos=write[lane]-delay;if(pos<0)pos+=capacity;int a=int(pos),b=(a+1)&(capacity-1);double av=(valid[lane]==capacity||a<valid[lane])?history[lane][a]:0,bv=(valid[lane]==capacity||b<valid[lane])?history[lane][b]:0;return float(av+(bv-av)*(pos-a));}
 Stereo next(Stereo x,const RackParameters&p,const double*target,double controlSlew,double fbTarget,const double gains[3][2]){feedback+=controlSlew*(fbTarget-feedback);noiseLevel+=controlSlew*(p.sgNoise-noiseLevel);for(int b=0;b<3;++b){delayed[b]+=controlSlew*(target[b]-delayed[b]);for(int c=0;c<2;++c)pan[b][c]+=controlSlew*(gains[b][c]-pan[b][c]);}Stereo y;for(int c=0;c<2;++c){double in=c?x.right:x.left;envelope[c]+=.005*(std::abs(in)-envelope[c]);random[c]^=random[c]<<13;random[c]^=random[c]>>17;random[c]^=random[c]<<5;noise[c]+=.15*((double(random[c])/4294967295.*2-1)-noise[c]);double exc=in+noiseLevel*3*envelope[c]*noise[c],sum=0;for(int b=0;b<3;++b){int lane=c*3+b;double out=read(lane,delayed[b]);double fb=feedback;history[lane][write[lane]]=float(std::clamp(exc+std::tanh(out)*fb,-8.,8.));write[lane]=(write[lane]+1)&(capacity-1);valid[lane]=std::min(capacity,valid[lane]+1);sum+=out*pan[b][c];}double out=std::tanh(sum/2);if(c)y.right=out;else y.left=out;}return y;}
};
}
class SurgeEffects {
 using Tree=surge_adapter::Tree;using Rotary=surge_adapter::Rotary;using Comb=surge_adapter::Combulator;
 static constexpr size_t bytes=std::max({sizeof(Tree),sizeof(Rotary),sizeof(Comb)});
 alignas(64) std::byte storage[bytes];
 surge_adapter::Config::GS global{48000};surge_adapter::Config::ES settings;float*values=nullptr;
 Stereo lastWet{},modelFrom{};int modelFade=0,modelFadeLength=1;int kind=0,shape=0,position=0;bool constructed=false,sleeping=false;RackParameters params;
 alignas(16)float inL[16]{},inR[16]{},outL[16]{},outR[16]{};
 double rate=48000,slew=.002,mix=.8,level=1,levelTarget=1,wet=1,gain=1,gainTarget=1,bias=0,asym=0,lowCoefficient=.01,highCoefficient=.8,hp[2]{},lp[2]{},dcIn[2]{},dcOut[2]{},targetDelay[3]{100,70,50},feedbackTarget=0,panGains[3][2]{{1,1},{1,1},{1,1}};
 sst::waveshapers::QuadWaveshaperState ws{};sst::waveshapers::QuadWaveshaperPtr shaper=nullptr;
 template<class T>T&object(){return *std::launder(reinterpret_cast<T*>(storage));}
 void destroy(){if(!constructed)return;if(kind==17)object<Tree>().~Tree();else if(kind==18)object<Rotary>().~Rotary();else if(kind==19)object<Comb>().~Comb();constructed=false;}
 void initialize(){modelFade=0;lastWet=modelFrom={};position=0;std::fill_n(inL,16,0);std::fill_n(inR,16,0);std::fill_n(outL,16,0);std::fill_n(outR,16,0);std::fill_n(hp,2,0);std::fill_n(lp,2,0);std::fill_n(dcIn,2,0);std::fill_n(dcOut,2,0);memset(&ws,0,sizeof(ws));ws.init=SIMD_MM(castsi128_ps)(SIMD_MM(set1_epi32)(-1));if(kind==17)object<Tree>().initialize();if(kind==18)object<Rotary>().initialize();if(kind==19){object<Comb>().reset();for(int b=0;b<3;++b)object<Comb>().delayed[b]=targetDelay[b];}}
 void configureValues(){if(kind==17){auto&t=object<Tree>();t.paramStorage[0]=float(params.sgThreshold);t.paramStorage[1]=float(params.sgSpeed);t.paramStorage[2]=float(12*std::log2(params.sgLow/440));t.paramStorage[3]=float(12*std::log2(std::min(params.sgHigh,rate*.43)/440));t.paramStorage[4]=float(params.sgPitch);t.paramStorage[5]=float(params.sgRing);t.paramStorage[6]=1;t.paramStorage[7]=1;}if(kind==18){auto&r=object<Rotary>();r.paramStorage[0]=float(std::log2(params.sgRate));r.paramStorage[1]=float(params.sgDoppler);r.paramStorage[2]=float(params.sgTremolo);r.paramStorage[3]=float(params.sgRotor);r.paramStorage[4]=float(params.sgDrive/24);r.paramStorage[5]=0;r.paramStorage[6]=float(params.sgWidth);r.paramStorage[7]=1;}}
public:
 SurgeEffects()=default;SurgeEffects(const SurgeEffects&)=delete;SurgeEffects&operator=(const SurgeEffects&)=delete;~SurgeEffects(){destroy();}
 void prepare(double sr){rate=sr;global.sampleRate=sr;slew=1-std::exp(-1/(sr*.01));alignas(16)float test[4];sst::waveshapers::QuadWaveshaperState state{};for(auto type:surge_adapter::shapes){memset(&state,0,sizeof(state));state.init=SIMD_MM(castsi128_ps)(SIMD_MM(set1_epi32)(-1));auto fn=sst::waveshapers::GetQuadWaveshaper(type);SIMD_MM(store_ps)(test,fn(&state,SIMD_MM(setzero_ps)(),SIMD_MM(set1_ps)(1)));}reset();}
 void reset(){if(constructed)initialize();sleeping=false;}
 void configure(const RackParameters&p,bool first){
  bool resume=sleeping&&p.on;std::array<float,16>savedL{},savedR{};int savedPosition=position;
  if(resume){std::copy_n(inL,16,savedL.begin());std::copy_n(inR,16,savedR.begin());}
  bool changed=kind!=p.type;
  if(changed){destroy();kind=p.type;if(kind==17)new(storage)Tree(&global,&settings,&values);if(kind==18)new(storage)Rotary(&global,&settings,&values);if(kind==19)new(storage)Comb;constructed=kind>=17&&kind<=19;first=true;}
  if(!first&&sleeping&&!p.on){params=p;return;}
  if(resume){first=true;sleeping=false;}
  if(first||p.level!=params.level)levelTarget=std::pow(10.,p.level/20);
  if(kind==16){
   if(first||p.sgDrive!=params.sgDrive)gainTarget=std::pow(10.,p.sgDrive/20);
   if(first||p.sgLow!=params.sgLow)lowCoefficient=1-std::exp(-6.283185307179586*std::min(p.sgLow,rate*.4)/rate);
   if(first||p.sgHigh!=params.sgHigh)highCoefficient=1-std::exp(-6.283185307179586*std::min(p.sgHigh,rate*.43)/rate);
   int nextShape=std::clamp(p.sgShape,0,7);
   if(first||nextShape!=shape){if(!first){modelFrom=lastWet;modelFadeLength=std::max(1,int(rate*.003));modelFade=modelFadeLength;}shape=nextShape;shaper=sst::waveshapers::GetQuadWaveshaper(surge_adapter::shapes[shape]);memset(&ws,0,sizeof(ws));ws.init=SIMD_MM(castsi128_ps)(SIMD_MM(set1_epi32)(-1));}
  }
  if(kind==19){
   if(first||p.sgFrequency!=params.sgFrequency||p.sgOffset2!=params.sgOffset2||p.sgOffset3!=params.sgOffset3)for(int b=0;b<3;++b){double offset=b==0?0:b==1?p.sgOffset2:p.sgOffset3;targetDelay[b]=std::clamp(rate/(p.sgFrequency*std::exp2(offset/12)),2.,double(Comb::capacity-2));}
   if(first||p.sgFeedback!=params.sgFeedback)feedbackTarget=std::copysign(std::sqrt(std::abs(p.sgFeedback)),p.sgFeedback);
   if(first||p.sgSpread!=params.sgSpread)for(int b=0;b<3;++b){double pan=b==0?0:b==1?-p.sgSpread:p.sgSpread,angle=(pan+1)*.7853981633974483;panGains[b][0]=std::sqrt(std::max(0.,(1.5707963267948966-angle)*std::cos(angle)/1.5707963267948966))/.5946035575;panGains[b][1]=std::sqrt(std::max(0.,angle*std::sin(angle)/1.5707963267948966))/.5946035575;}
  }
  bool nativeDirty=first||(kind==17&&(p.sgThreshold!=params.sgThreshold||p.sgSpeed!=params.sgSpeed||p.sgPitch!=params.sgPitch||p.sgRing!=params.sgRing||p.sgLow!=params.sgLow||p.sgHigh!=params.sgHigh))||(kind==18&&(p.sgRate!=params.sgRate||p.sgDoppler!=params.sgDoppler||p.sgTremolo!=params.sgTremolo||p.sgRotor!=params.sgRotor||p.sgDrive!=params.sgDrive||p.sgWidth!=params.sgWidth));
  params=p;if(nativeDirty)configureValues();
  if(first){mix=p.mix;level=levelTarget;gain=gainTarget;bias=p.sgBias;asym=p.sgAsym;wet=p.on?1:0;initialize();if(resume){wet=0;if(surgeLatency(kind)){std::copy_n(savedL.begin(),16,inL);std::copy_n(savedR.begin(),16,inR);position=savedPosition;}}}
  if(!p.on&&first)sleeping=true;
 }

 Stereo next(Stereo x){const bool buffered=surgeLatency(kind)!=0;Stereo dry=buffered?Stereo{inL[position],inR[position]}:x; // inL is overwritten only after its old block has been consumed.
  if(buffered){dry={double(inL[position]),double(inR[position])};inL[position]=float(x.left);inR[position]=float(x.right);}
  if(!params.on&&wet<1e-7){wet=0;sleeping=true;}
  wet+=slew*((params.on?1.:0.)-wet);mix+=slew*(params.mix-mix);level+=slew*(levelTarget-level);Stereo y=dry;
  if(!sleeping){if(kind==16){gain+=slew*(gainTarget-gain);bias+=slew*(params.sgBias-bias);asym+=slew*(params.sgAsym-asym);alignas(16)float samples[4]{};double a[2]={x.left,x.right};for(int c=0;c<2;++c){hp[c]+=lowCoefficient*(a[c]-hp[c]);a[c]-=hp[c];a[c]=std::clamp(a[c]*(1+(a[c]>=0?asym:-asym))+bias,-8.,8.);}auto v=shaper(&ws,SIMD_MM(set_ps)(0,0,float(a[1]),float(a[0])),SIMD_MM(set1_ps)(float(gain)));SIMD_MM(store_ps)(samples,v);for(int c=0;c<2;++c){double dc=samples[c]-dcIn[c]+.9987*dcOut[c];dcIn[c]=samples[c];dcOut[c]=dc;lp[c]+=highCoefficient*(dc-lp[c]);if(c)y.right=lp[c];else y.left=lp[c];}}
   else if(kind==19)y=object<Comb>().next(x,params,targetDelay,slew,feedbackTarget,panGains);
   else y={outL[position],outR[position]};}
  if(modelFade>0){double amount=1-double(modelFade--)/modelFadeLength;y.left=modelFrom.left+amount*(y.left-modelFrom.left);y.right=modelFrom.right+amount*(y.right-modelFrom.right);}lastWet=y;
  if(buffered&&++position==16){position=0;if(!sleeping){std::copy_n(inL,16,outL);std::copy_n(inR,16,outR);if(kind==17)object<Tree>().processBlock(outL,outR);else object<Rotary>().processBlock(outL,outR);}else{std::fill_n(outL,16,0);std::fill_n(outR,16,0);}}
  return {std::clamp(dry.left+wet*(level*(dry.left+mix*(y.left-dry.left))-dry.left),-16.,16.),std::clamp(dry.right+wet*(level*(dry.right+mix*(y.right-dry.right))-dry.right),-16.,16.)};
 }
};
}
