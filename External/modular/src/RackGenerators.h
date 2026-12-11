#pragma once
#include "FmSource.h"
#include "RackTypes.h"
namespace anks {
// Four native frames, octave-bandlimited Fourier tables. Built once outside audio.
class NativeWavetable {
 static constexpr int size=1024, bands=8, frames=4;
 std::array<std::array<std::array<float,size+1>,frames>,bands>data{};
public:
 NativeWavetable(){for(int b=0;b<bands;++b)for(int f=0;f<frames;++f){int limit=std::max(1,128>>b);for(int i=0;i<=size;++i){double phase=6.283185307179586*i/size,y=0;for(int h=1;h<=limit;++h){double a=f==0?(h==1?1.:0.):f==1?(h%2?((h%4==1?1.:-1.)/(h*double(h))):0.):f==2?((h%2?1.:-1.)/h):(h%2?1./h:0.);y+=a*std::sin(phase*h);}data[size_t(b)][size_t(f)][size_t(i)]=float(y*(f==0?1:f==1?.810569469:f==2?.636619772:1.273239545));}}}
 static const NativeWavetable&shared(){static const NativeWavetable table;return table;}
 double read(double phase,double position,double frequency,double rate)const{
  int band=0;while(band<bands-1&&frequency*(128>>band)>rate*.45)++band;
  double p=phase-std::floor(phase),x=p*size,pos=std::clamp(position,0.,1.)*3;int frame=std::min(2,int(pos)),i=int(x);double t=pos-frame;
  const auto&a=data[size_t(band)][size_t(frame)];const auto&b=data[size_t(band)][size_t(frame+1)];double ya=a[size_t(i)]+(a[size_t(i+1)]-a[size_t(i)])*(x-i),yb=b[size_t(i)]+(b[size_t(i+1)]-b[size_t(i)])*(x-i);return ya+t*(yb-ya);
 }
};
// A single processor design, two channel states. Input drives phase modulation;
// no input connection uses internal operators/tables. Silence is never a mode switch.
// FM retains the legacy decimator and undelayed amplitude follower/dry paths.
// These signal-dependent paths do not define a single fixed module latency.
class RackGenerator {
 struct Channel{FmSource fm;double phase=0,amplitude=0,low=0,fmInputLow=0;};
 std::array<Channel,2>channels;
 const NativeWavetable*table=nullptr;RackParameters params;
 double rate=48000,slew=.002,hz=220,index=2,morph=0,depth=0,lfo=0,increment=0,targetIncrement=0,color=.5,colorTarget=.5,mix=1,level=1,levelTarget=1,wet=1,envelope=0,fmInputGain=1,fmInputGainTarget=1,fmInputTone=.9,fmInputToneTarget=.9,fmInputToneWet=0;
public:
 void prepare(double sr){rate=sr;slew=1-std::exp(-1/(sr*.01));table=&NativeWavetable::shared();for(auto&c:channels)c.fm.prepare(sr);reset();}
 void reset(){for(auto&c:channels){c.fm.reset();c.phase=c.amplitude=c.low=c.fmInputLow=0;}lfo=0;envelope=0;}
 void setEnvelope(double value){envelope=value;}
 void configure(const RackParameters&p,double frequency,bool first){
  if(p.type!=params.type||p.inputConnected!=params.inputConnected||p.modernDsp!=params.modernDsp){reset();first=true;}
  const bool modernFm=p.modernDsp&&p.type==14;
  const bool modernInput=modernFm&&p.inputConnected;
  const bool gainChanged=first||p.fmInputGain!=params.fmInputGain;
  const bool toneChanged=first||p.fmInputTone!=params.fmInputTone;
  params=p;
  hz=std::clamp(frequency*std::exp2(p.genTune/12),1.,rate*.4);
  targetIncrement=hz/rate;
  if(!modernFm)colorTarget=1-std::exp(-6.283185307179586*std::clamp(p.wtColor,30.,rate*.45)/rate);
  levelTarget=std::pow(10.,p.level/20);
  if(modernInput){
   // Gain and tone shape the external phase modulator; the original amplitude
   // follower stays on the unmodified input so these remain timbre controls.
   if(gainChanged)fmInputGainTarget=std::pow(10.,std::clamp(p.fmInputGain,-48.,48.)/20);
   if(toneChanged)fmInputToneTarget=1-std::exp(-6.283185307179586*std::clamp(p.fmInputTone,30.,rate*.45)/rate);
  }
  if(p.type==14){FmParameters f;f.ratio=p.genRatio;f.index=p.genIndex;f.feedback=p.genFeedback;f.modDecay=p.genDecay;f.modSustain=p.genSustain;f.velocity=0;for(auto&c:channels)c.fm.configure(hz,f,0,.01,1,first,modernInput);}
  if(first){index=p.genIndex;morph=p.wtPosition;depth=p.wtDepth;increment=targetIncrement;color=colorTarget;mix=p.mix;level=levelTarget;wet=p.on?1:0;fmInputGain=fmInputGainTarget;fmInputTone=fmInputToneTarget;fmInputToneWet=modernInput&&p.fmInputTone<18000?1:0;}
 }

 Stereo next(Stereo input){
  if(!params.on&&wet<1e-7){wet=0;return input;}
  const bool modernFm=params.modernDsp&&params.type==14;
  const bool modernInput=modernFm&&params.inputConnected;
  wet+=slew*((params.on?1.:0.)-wet);
  double position=0;
  if(!modernFm){
   // This is the unchanged 1.7 order for classic FM and wavetable sessions.
   index+=slew*(params.genIndex-index);morph+=slew*(params.wtPosition-morph);depth+=slew*(params.wtDepth-depth);increment+=slew*(targetIncrement-increment);color+=slew*(colorTarget-color);
  }
  mix+=slew*(params.mix-mix);level+=slew*(levelTarget-level);
  if(!modernFm){lfo+=params.wtRate/rate;lfo-=std::floor(lfo);position=std::clamp(morph+depth*.5*std::sin(6.283185307179586*lfo),0.,1.);}
  if(modernInput){fmInputGain+=slew*(fmInputGainTarget-fmInputGain);fmInputTone+=slew*(fmInputToneTarget-fmInputTone);fmInputToneWet+=slew*((params.fmInputTone<18000?1.:0.)-fmInputToneWet);if(params.fmInputTone>=18000&&fmInputToneWet<1e-7)fmInputToneWet=0;}
  Stereo out;double monoSource=0;

  for(size_t i=0;i<2;++i){auto&c=channels[i];double x=i?input.right:input.left;double amplitude;
   if(params.inputConnected){double a=std::min(4.,std::abs(x));c.amplitude+=(a>c.amplitude?.05:.002)*(a-c.amplitude);if(a==0&&c.amplitude<1e-10)c.amplitude=0;amplitude=c.amplitude*1.41421356237;}else amplitude=envelope;
   double y;if(!params.inputConnected&&i==1)y=monoSource;else if(params.type==14){double modulator=x;if(modernInput){modulator*=fmInputGain;if(fmInputToneWet==0)c.fmInputLow=modulator;else{c.fmInputLow+=fmInputTone*(modulator-c.fmInputLow);modulator+=fmInputToneWet*(c.fmInputLow-modulator);}}y=c.fm.next(true,std::clamp(modulator,-4.,4.),params.inputConnected)*4;}else{double phase=c.phase+(params.inputConnected?std::clamp(x,-4.,4.)*index/6.283185307179586:.03*index*std::sin(6.283185307179586*c.phase));y=table->read(phase,position,hz,rate);c.phase+=increment;c.phase-=std::floor(c.phase);c.low+=color*(y-c.low);y=c.low;}if(!params.inputConnected&&i==0)monoSource=y;
   y*=amplitude*(params.inputConnected?1.:.25);double result=std::clamp(x+wet*(level*(x+mix*(y-x))-x),-16.,16.);if(i)out.right=result;else out.left=result;
  }return out;
 }
};
}
