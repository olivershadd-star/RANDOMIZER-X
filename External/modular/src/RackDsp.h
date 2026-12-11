#include "RackGenerators.h"
#include "SurgeEffects.h"
#include "GranularV2.h"
#pragma once
#include "RackTypes.h"
#include "CreativeDsp.h"
namespace anks {
// A bypassed native module retains its delay; old sessions remain uncompensated.
inline int nativeLatency(const RackParameters&p){return p.modernDsp?(p.type==7?63:p.type==8?1024:0):0;}
// Storage is allocated by prepare; reset invalidates history without clearing large rings.
class History {
public:
 void prepare(size_t size){data.assign(size,0);reset();}
 void reset(){total=0;write=0;}
 void push(double x){data[write]=float(x);if(++write==data.size())write=0;++total;}
 double absolute(double pos)const{
  if(pos<0||pos>=double(total-std::min<uint64_t>(total,1))||pos<double(total>data.size()?total-data.size():0))return 0;
  auto i=uint64_t(pos);double f=pos-double(i);
  // Valid history is at most one ring behind the write position.
  auto a=int64_t(write)-int64_t(total-i);if(a<0)a+=int64_t(data.size());
  auto b=size_t(a)+1;if(b==data.size())b=0;
  return data[size_t(a)]*(1-f)+data[b]*f;
 }
 double behind(double samples)const{return absolute(double(total)-std::clamp(samples,2.0,double(data.size()-2)));}
 uint64_t count()const{return total;}
private:std::vector<float>data;uint64_t total=0;size_t write=0;
};
struct PeakEq {
 double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
 void reset(){z1=z2=0;}
 void configure(double sr,double frequency,double gain,double q){
  double w=2*pi*std::clamp(frequency,20.0,sr*.45)/sr,A=std::pow(10.,gain/40),alpha=std::sin(w)/(2*q),a0=1+alpha/A;
  b0=(1+alpha*A)/a0;b1=-2*std::cos(w)/a0;b2=(1-alpha*A)/a0;a1=b1;a2=(1-alpha/A)/a0;
 }
 double next(double x){double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
};
class RackModule {
 struct Grain {double softness=1,read=0,start=0,end=1,step=1,attackDenom=1,releaseDenom=1,span=1,seam=0,period=1;int age=0,length=1;bool active=false;};
public:
 void setSpectralPhase(int phase){freeze.setHopPhase(phase);}
 bool isSuspended()const{return sleeping;}
 uint64_t spectralFrameCount()const{return freeze.processedFrames();}
 void setGate(bool gate){semi.setGate(gate);}
 void prepare(double sr,bool right=false){tangent=&TangentTable::shared();shifter.prepare(sr);freeze.prepare();semi.prepare(sr);rightChannel=right;rate=sr;slew=1-std::exp(-1/(sr*.01));grainSlew=1-std::exp(-16/(sr*.01));dcCoefficient=1-std::exp(-2*pi*10/sr);neutralColor=1-std::exp(-2*pi*std::min(18000.,sr*.45)/sr);neutralHp=1-std::exp(-2*pi*20/sr);for(auto&r:body)r.prepare(sr);history.prepare(size_t(sr*2.1)+8);reset();}
 void reset(bool preserveLatency=false){if(!preserveLatency){modernDryWrite=modernDryFilled=latencyWarmup=0;}sleeping=false;shifter.reset();if(params.type==8)freeze.reset();semi.reset();if(params.type==1)for(auto&r:body)r.reset();for(auto&e:eq)e.reset();history.reset();for(auto&g:grains)g.active=false;grainCount=0;dryHistoryRemaining=0;bodySleeping.fill(false);colorState=hpState=dcState=0;colorWet=hpWet=0;captureBlend=0;motionSin=0;motionCos=1;motionCounter=0;motionRenorm=0;fxPhase=0;fxCoefficients.fill(0);bias=asym=ringOffset=ringShape=0;morph=0;filterFollowState=0;filterModeFade=0;lastFilterOut=0;sv1=sv2=toneState=0;phase=0;fxSin=0;fxCos=1;fxState.fill(0);fxFeedbackState=fxHeld=0;fxCounter=0;fxRenorm=0;spawn=0;grainControlCounter=0;firstGrain=true;random=0x9182ab31u;}
 void configure(const RackParameters&p,double hz,double bpm,double ppq,bool first=false,bool updateClock=true,const RackModule*tuningReference=nullptr){
  const bool resume=sleeping&&p.on&&p.type!=0;
  if(resume){reset(p.modernDsp&&p.type==params.type&&p.modernDsp==params.modernDsp);first=true;latencyWarmup=nativeLatency(p);}
  if(p.type!=params.type||p.modernDsp!=params.modernDsp){reset();if(p.type==8)freeze.reset();if(p.type==1)for(auto&r:body)r.reset();first=true;}
  freeze.setModernDsp(p.modernDsp);
  if(p.type==0||(!p.on&&(first||sleeping))){params=p;wet=target=0;sleeping=true;return;}
  if(!first&&p.type==2&&params.type==2&&p.filterMode!=params.filterMode){filterModeFade=std::max(1,int(rate*.003));filterModeFadeLength=filterModeFade;filterModeFrom=lastFilterOut;if(params.filterMode==4)sv1=sv2=0;}
  std::array<bool,2>tuneBody{};
  if(p.type==1)for(size_t i=0;i<2;++i){const auto&a=p.body[i];const auto&b=params.body[i];const bool waking=p.body[i].on&&bodySleeping[i];if(waking){body[i].reset();bodySleeping[i]=false;}tuneBody[i]=waking||first||hz!=frequency||a.decay!=b.decay||a.brightness!=b.brightness||a.position!=b.position||a.detune!=b.detune||a.odd!=b.odd;}
  const bool updateEq=p.type==2&&p.filterMode==4&&(first||p.type!=params.type||p.filterMode!=params.filterMode||p.eqFrequency!=params.eqFrequency||p.eqGain!=params.eqGain||p.eqQ!=params.eqQ||p.eqShift!=params.eqShift||p.eqWidth!=params.eqWidth);
  if((p.type==6||p.type==10||p.type==12)&&(first||p.fxFrequency!=params.fxFrequency||p.fineHz!=params.fineHz||p.motionDepth!=params.motionDepth||p.rate!=params.rate||p.type!=params.type)){double f=(p.type==12||p.type==6)?p.rate:p.fxFrequency+p.fineHz;fxStep=f/rate;double a=2*pi*std::min(f,rate*.45)/rate;fxRotateSin=std::sin(a);fxRotateCos=std::cos(a);}
  if((p.type==7||p.type==10||p.type==13)&&p.motionDepth!=0&&(first||params.motionDepth==0||p.motionRate!=params.motionRate)){double a=2*pi*p.motionRate/rate;motionRotateSin=std::sin(a);motionRotateCos=std::cos(a);}
  if((p.type==7||p.type==8||p.type==10||p.type==11||p.type==13)&&(first||p.color!=params.color))colorTarget=p.color>=18000?neutralColor:1-std::exp(-2*pi*std::clamp(p.color,30.,rate*.45)/rate);
  const double hp=p.type==8?p.freezeHighpass:p.inputHighpass,oldHp=params.type==8?params.freezeHighpass:params.inputHighpass;
  if((p.type==3||p.type==5||p.type==8)&&(first||hp!=oldHp))hpTarget=hp<=20?neutralHp:1-std::exp(-2*pi*std::clamp(hp,20.,rate*.4)/rate);
  if(p.type==11&&(first||p.crushDrive!=params.crushDrive))crushDriveTarget=p.crushDrive==0?1:dbGain(p.crushDrive);
  if(p.type==8&&(first||p.freezeAttack!=params.freezeAttack))captureAttack=p.freezeAttack<=0?1:1-std::exp(-1/(rate*p.freezeAttack));
  if(p.type==8&&(first||p.freezeRelease!=params.freezeRelease))captureRelease=p.freezeRelease<=0?1:1-std::exp(-1/(rate*p.freezeRelease));
  if(p.type==6&&(first||p.chorusWidth!=params.chorusWidth)){double a=rightChannel?p.chorusWidth*pi*.5:0;chorusSin=std::sin(a);chorusCos=std::cos(a);}
  if(p.type==12&&(first||p.phaserStereo!=params.phaserStereo)){double a=rightChannel?p.phaserStereo*pi:0;phaserSin=std::sin(a);phaserCos=std::cos(a);}
  if(p.type==13&&(first||p.fxFrequency!=params.fxFrequency||p.fineHz!=params.fineHz))combTarget=rate/std::clamp(p.fxFrequency+p.fineHz,20.,4000.);
  if(p.type==10&&p.ringShape!=params.ringShape&&p.ringShape!=0){fxPhase=std::atan2(fxSin,fxCos)/(2*pi);fxPhase-=std::floor(fxPhase);}
  frequency=hz;
  if(p.type==11&&(first||p.fxBits!=params.fxBits))fxScale=std::exp2(p.fxBits-1);
  if(p.type==3&&(first||p.drive!=params.drive))driveTarget=dbGain(p.drive);
  if(first||p.level!=params.level)levelTarget=p.level==0?1:dbGain(p.level);
  if((p.type==3||p.type==5)&&(first||p.tone!=params.tone))toneTarget=1-std::exp(-2*pi*std::clamp(p.tone,30.,rate*.45)/rate);
  if(p.type==1)for(size_t i=0;i<2;++i)if(first||p.body[i].level!=params.body[i].level)bodyLevelTarget[i]=p.body[i].level==0?1:dbGain(p.body[i].level);
  params=p;if(p.type==9)semi.configure(p);
  if(p.type==1)for(size_t i=0;i<2;++i)if(tuneBody[i]){if(tuningReference){body[i].adoptTuning(tuningReference->body[i]);continue;}const auto&b=p.body[i];BodyParameters bp;bp.decay=b.decay;bp.brightness=b.brightness;bp.position=b.position;bp.detune=b.detune;bp.odd=b.odd;body[i].tune(hz*std::exp2(b.detune/1200),bp);}
  if(updateEq&&p.type==2&&p.filterMode==4)for(size_t i=0;i<4;++i)eq[i].configure(rate,p.eqFrequency[i]*std::exp2(p.eqShift/12),p.eqGain[i],p.eqQ[i]/p.eqWidth);
  if(p.type==1)for(size_t i=0;i<2;++i){bodyEnabledTarget[i]=p.body[i].on?1:0;if(first){bodyLevel[i]=bodyLevelTarget[i];bodyEnabled[i]=bodyEnabledTarget[i];}}
  if(p.type==2){speed=p.lfoSync?bpm/(60*p.lfoBeats):p.lfoRate;if(p.lfoSync&&updateClock)phase=ppq/p.lfoBeats-std::floor(ppq/p.lfoBeats);}
  target=p.on&&p.type!=0?1:0;if(first){wet=target;toneCoefficient=toneTarget;colorCoefficient=colorTarget;hpCoefficient=hpTarget;colorWet=p.color<18000?1:0;hpWet=hp>20?1:0;bias=p.distoBias;asym=p.distoAsym;ringOffset=p.ringOffset;ringShape=p.ringShape;morph=p.filterMorph;crushDrive=crushDriveTarget;grainSize=p.grainSize;grainDensity=p.density;grainPosition=p.position;grainScatter=p.scatter;mix=p.mix;balance=p.balance;cutoff=p.cutoff;drive=driveTarget;level=levelTarget;delay=p.type==13?combTarget:p.time*rate;sleeping=target==0;if(resume)wet=0;}
 }
 double next(double x){
  const int latency=nativeLatency(params);
  const double bypassDry=latency?delayedDry(x,latency):x;
  if(params.type==0||sleeping)return bypassDry;
  if(target==0&&wet<1e-7){wet=0;sleeping=true;return bypassDry;}
  wet+=slew*(target-wet);mix+=slew*(params.mix-mix);level+=slew*(levelTarget-level);
  double y=x,alignedDry=x;
  switch(static_cast<ModuleType>(params.type)){
   case ModuleType::Empty:case ModuleType::Fm:case ModuleType::Wavetable:case ModuleType::SurgeWaveshaper:case ModuleType::SurgeTreemonster:case ModuleType::SurgeRotary:case ModuleType::SurgeCombulator:break;
   case ModuleType::Resonator:{balance+=slew*(params.balance-balance);for(size_t i=0;i<2;++i){bodyLevel[i]+=slew*(bodyLevelTarget[i]-bodyLevel[i]);bodyEnabled[i]+=slew*(bodyEnabledTarget[i]-bodyEnabled[i]);}double a=0,b=0;for(size_t i=0;i<2;++i){if(!params.body[i].on&&bodyEnabled[i]<1e-7){bodyEnabled[i]=0;bodySleeping[i]=true;}else{double v=body[i].next(x)*bodyLevel[i];if(i==0)a=v;else b=v;}}double wa=bodyEnabled[0]*(1-balance*bodyEnabled[1]),wb=bodyEnabled[1]*(1-(1-balance)*bodyEnabled[0]);double active=bodyEnabled[0]+bodyEnabled[1]-bodyEnabled[0]*bodyEnabled[1];y=wa*a+wb*b+(1-active)*x;break;}
   case ModuleType::Filter:{
    const double oldPhase=phase;phase+=speed/rate;phase-=std::floor(phase);
    if(params.filterMode==4){y=x;for(auto&e:eq)y=e.next(y);break;}
    cutoff+=slew*(params.cutoff-cutoff);
    double modulation=0;if(params.lfoDepth!=0){double lfo=params.lfoShape==1?1-4*std::abs(oldPhase-.5):std::sin(2*pi*oldPhase);modulation=params.lfoDepth*lfo;}
    if(params.filterFollow!=0){filterFollowState+=slew*(std::min(1.,std::abs(x))-filterFollowState);modulation+=params.filterFollow*filterFollowState;}
    double fc=std::clamp(modulation==0?cutoff:cutoff*std::exp2(modulation),20.,rate*.45),g=tangent->at(fc/rate),k=1/std::max(.5,params.q),a1=1/(1+g*(g+k));
    double v1=a1*(sv1+g*(x-sv2)),v2=sv2+g*v1;sv1=2*v1-sv1;sv2=2*v2-sv2;
    const double responses[]={v2,x-k*v1-v2,v1,x-k*v1};int mode=std::clamp(params.filterMode,0,3);y=responses[mode];
    morph+=slew*(params.filterMorph-morph);if(std::abs(morph)>1e-7){int alternate=(mode+(morph>0?1:2))%3;y+=std::abs(morph)*(responses[alternate]-y);}break;}
   case ModuleType::Saturation:{drive+=slew*(driveTarget-drive);double z;
    if(params.distoBias==0&&params.distoAsym==0&&bias==0&&asym==0&&params.inputHighpass<=20&&hpWet==0){z=shape(x*drive);dcState=0;}
    else{bias+=slew*(params.distoBias-bias);asym+=slew*(params.distoAsym-asym);if(params.distoBias==0&&std::abs(bias)<1e-7)bias=0;if(params.distoAsym==0&&std::abs(asym)<1e-7)asym=0;double driven=highpass(x)*drive;driven*=driven>=0?1+asym:1-asym;z=shape(driven+bias);if(bias!=0)z-=shape(bias);if(std::abs(bias)+std::abs(asym)>1e-7){dcState+=dcCoefficient*(z-dcState);z-=dcState;}else dcState=0;}
    if(toneCoefficient!=toneTarget)toneCoefficient+=slew*(toneTarget-toneCoefficient);toneState+=toneCoefficient*(z-toneState);y=toneState;break;}
   case ModuleType::Delay:{double seconds=params.time;if(params.delaySpread!=0)seconds=std::clamp(seconds*(1+(rightChannel?params.delaySpread:-params.delaySpread)),.002,2.);delay+=slew*(seconds*rate-delay);y=history.behind(delay);if(toneCoefficient!=toneTarget)toneCoefficient+=slew*(toneTarget-toneCoefficient);toneState+=toneCoefficient*(y-toneState);double fb=toneState;if(params.inputHighpass>20||hpWet>0)fb=highpass(fb);if(params.delaySaturation==1)fb=std::tanh(fb);else if(params.delaySaturation>0)fb+=params.delaySaturation*(std::tanh(fb)-fb);history.push(x+fb*params.feedback);break;}
   case ModuleType::Chorus:{
    advanceFx();history.push(x+(params.chorusFeedback==0?0:std::tanh(fxFeedbackState)*params.chorusFeedback));y=0;
    double sine=fxSin*chorusCos+fxCos*chorusSin,cosine=fxCos*chorusCos-fxSin*chorusSin;
    const double modulation[]={sine,-.5*sine+.8660254037844386*cosine,-.5*sine-.8660254037844386*cosine};
    const double weights[]={1-params.chorusBalance,1.,1+params.chorusBalance};
    for(int tap=0;tap<3;++tap){double seconds=params.chorusDelay+tap*.004+std::min(.001+.010*params.depth,params.chorusDelay*.8)*modulation[tap];y+=history.behind(rate*seconds)*weights[tap]/3;}
    fxFeedbackState=y;break;}
   case ModuleType::FrequencyShifter:{bool historyNeeded=params.shiftFeedback!=0||dryHistoryRemaining>0;if(historyNeeded){history.push(x);if(params.shiftFeedback!=0)dryHistoryRemaining=64;else --dryHistoryRemaining;}else if(history.count()!=0)history.reset();y=shifter.next(x+(params.shiftFeedback==0?0:std::tanh(fxFeedbackState)*params.shiftFeedback),params.shiftHz+params.fineHz+1000*params.motionDepth*motion());fxFeedbackState=y;alignedDry=historyNeeded&&history.count()>=64?history.behind(64):shifter.dry();break;}
   case ModuleType::SpectralFreeze:{if(params.freezeAttack==0&&params.freezeRelease==0){y=freeze.next(x,params.freezeHold);captureBlend=params.freezeHold?1:0;alignedDry=freeze.dry();}else{captureBlend+=(params.freezeHold?captureAttack:captureRelease)*((params.freezeHold?1.:0.)-captureBlend);if(!params.freezeHold&&captureBlend<1e-7)captureBlend=0;y=freeze.next(x,params.freezeHold||captureBlend>0);alignedDry=freeze.dry();y=alignedDry+captureBlend*(y-alignedDry);}if(params.freezeHighpass>20||hpWet>0)y=highpass(y);break;}
   case ModuleType::SemiModular:y=semi.next(x,params);break;
   case ModuleType::RingMod:{if(params.motionDepth>0){double wave=motion();if((motionCounter++&15)==0){double f=std::clamp(params.fxFrequency+params.fineHz+200*params.motionDepth*wave,-4000.,4000.);double a=2*pi*f/rate;fxRotateSin=std::sin(a);fxRotateCos=std::cos(a);fxStep=f/rate;}}advanceFx();if(params.ringShape==0&&ringShape==0&&params.ringOffset==0&&ringOffset==0){y=x*fxSin;break;}ringOffset+=slew*(params.ringOffset-ringOffset);ringShape+=slew*(params.ringShape-ringShape);if(params.ringShape==0&&ringShape<1e-7)ringShape=0;if(params.ringOffset==0&&ringOffset<1e-7)ringOffset=0;double carrier=fxSin;if(ringShape>1e-7){fxPhase+=fxStep;fxPhase-=std::floor(fxPhase);double p=fxPhase+.25;p-=std::floor(p);double triangle=1-4*std::abs(p-.5);carrier+=std::min(1.,ringShape)*(triangle-carrier);carrier+=std::clamp(ringShape-1,0.,1.)*((fxSin>=0?1.:-1.)-carrier);}y=x*(carrier*(1-.5*ringOffset)+.5*ringOffset);break;}
   case ModuleType::BitCrusher:{if(params.crushDrive==0&&crushDrive==1&&params.crushJitter==0&&params.crushDither==0){if(--fxCounter<=0){fxCounter=std::max(1,int(params.fxHold));fxHeld=std::round(std::clamp(x,-1.,1.)*fxScale)/fxScale;}y=fxHeld;break;}crushDrive+=slew*(crushDriveTarget-crushDrive);if(params.crushDrive==0&&std::abs(crushDrive-1)<1e-7)crushDrive=1;if(--fxCounter<=0){double jitter=params.crushJitter==0?0:(rand01()*2-1)*params.crushJitter*.5;fxCounter=params.crushJitter==0?std::max(1,int(params.fxHold)):std::max(1,int(std::round(params.fxHold*(1+jitter))));double dither=params.crushDither==0?0:(rand01()-rand01())*params.crushDither;fxHeld=std::round(std::clamp(x*crushDrive,-1.,1.)*fxScale+dither)/fxScale;}y=fxHeld;break;}
   case ModuleType::Phaser:{
    advanceFx();if((fxCounter++&31)==0){double wave=fxSin*phaserCos+fxCos*phaserSin;double f=std::clamp(params.fxFrequency*std::exp2(params.depth*3*wave),20.,rate*.4);double k=std::tan(pi*f/rate);fxCoefficient=(1-k)/(1+k);for(size_t i=0;i<fxCoefficients.size();++i){double c=fxCoefficient;if(params.phaserSpread>0){double frequency=std::clamp(f*std::exp2(params.phaserSpread*(double(i)-2.5)*.4),20.,rate*.4);double g=std::tan(pi*frequency/rate);c=(1-g)/(1+g);}fxCoefficients[i]=c;}}
    double v=x+std::tanh(fxFeedbackState)*params.fxFeedback;for(size_t i=0;i<fxState.size();++i){auto&z=fxState[i];double c=fxCoefficients[i],out=-c*v+z;z=v+c*out;v=out;}fxFeedbackState=v;y=(x+v)*.5;break;}
   case ModuleType::Comb:{double requested=combTarget*(1+.03*params.motionDepth*motion());delay+=slew*(requested-delay);y=history.behind(delay);history.push(x+std::tanh(colorize(y))*params.fxFeedback);break;}
   case ModuleType::Granular:{
    if(--grainControlCounter<=0){grainControlCounter=16;grainSize+=grainSlew*(params.grainSize-grainSize);grainDensity+=grainSlew*(params.density-grainDensity);grainPosition+=grainSlew*(params.position-grainPosition);grainScatter+=grainSlew*(params.scatter-grainScatter);}
    history.push(x);
    // Capture real recorded fragments. Never start a grain in negative/unwritten history.
    // A 5 ms capture gives an impact an audible wet onset without a dry bypass.
    const double recorded=double(history.count());
    if(recorded>=rate*.005&&(--spawn<=0||firstGrain)){
     spawn=rate/std::max(1.,grainDensity);firstGrain=false;
     if(grainCount<int(grains.size())){auto&g=grains[size_t(grainCount++)];
      g.active=true;g.age=0;g.length=std::max(2,int(grainSize*rate));g.step=std::exp2(params.pitch/12);
      double oldest=std::max(0.,recorded-rate*2.0),latest=recorded-1;
      double jitter=(rand01()*2-1)*grainScatter*.25*rate;
      double desired=latest-grainPosition*rate+jitter;
      // At startup the requested lookback is clamped to the material actually available.
      double minimum=std::max(2.,std::min({rate*.005,g.length*g.step,latest-oldest}));
      g.start=std::clamp(desired-g.length*g.step,oldest,std::max(oldest,latest-minimum));
      g.end=std::min(latest,g.start+g.length*g.step);g.read=g.start;g.span=std::max(1.,g.end-g.start);g.seam=std::min(rate*.002,g.span*.25);g.period=g.span-g.seam;g.attackDenom=std::max(1.,std::min(rate*(.001+.004*params.grainSoftness),g.length*.25));g.releaseDenom=std::max(1.,g.length*.25);g.softness=params.grainSoftness;
     }
    }
    y=0;double weight=0;
    for(int i=0;i<grainCount;){auto&g=grains[size_t(i)];
     double w=std::min(1.,double(g.age+1)/g.attackDenom)*std::min(1.,double(g.length-g.age)/g.releaseDenom);
     w+=g.softness*(w*w*(3-2*w)-w); // Smooth endpoints reduce the hard edge of short grains.
     double sample=history.absolute(g.read);
     if(g.read>g.end-g.seam){double progress=(g.read-(g.end-g.seam))/g.seam;double head=history.absolute(g.start+g.read-(g.end-g.seam));sample+=progress*(head-sample);}
     y+=sample*w;weight+=w;
     g.read+=g.step;if(g.read>=g.end)g.read=g.start+g.seam+std::fmod(g.read-g.end,g.period);
     if(++g.age>=g.length){for(int j=i;j<grainCount-1;++j)grains[size_t(j)]=grains[size_t(j+1)];--grainCount;}else ++i;
    }
    y/=std::max(1.,weight);break;}

  }
  if(params.type==2){if(filterModeFade>0){double blend=1-double(filterModeFade--)/filterModeFadeLength;y=filterModeFrom+blend*(y-filterModeFrom);}lastFilterOut=y;}
  if((params.type==7||params.type==8||params.type==10||params.type==11)&&(params.color<18000||colorWet>0))y=colorize(y);
  if(params.type==7||params.type==8){
   if(latency){
    // Refill a resumed processor while the continuously delayed dry path plays.
    if(latencyWarmup>0){--latencyWarmup;wet=0;return bypassDry;}
    return std::clamp(bypassDry+wet*(level*(bypassDry+mix*(y-bypassDry))-bypassDry),-16.,16.);
   }
   return std::clamp(x+wet*(level*(alignedDry+mix*(y-alignedDry))-x),-16.,16.);
  }
  // Bound interstage extremes before the next module, never a feedback network.
  return std::clamp(x+wet*(mix*(y-x)+(level-1)*(x+mix*(y-x))),-16.,16.);
 }
private:
 // Invalidating the ring is O(1), including voice stealing and note retriggers.
 std::array<double,1024>modernDry{};int modernDryWrite=0,modernDryFilled=0,latencyWarmup=0;
 double delayedDry(double x,int latency){double y=modernDryFilled>=latency?modernDry[size_t(modernDryWrite)]:0;modernDry[size_t(modernDryWrite)]=x;if(++modernDryWrite==latency)modernDryWrite=0;if(modernDryFilled<latency)++modernDryFilled;return y;}
 const TangentTable*tangent=nullptr;
 double shape(double x)const{if(params.distoMode==1)return std::clamp(x,-1.,1.);if(params.distoMode==2){double p=(x+1)*.25;p-=std::floor(p);return 1-std::abs(4*p-2);}return std::tanh(x);}
 double highpass(double x){double hp=params.type==8?params.freezeHighpass:params.inputHighpass;if(hp<=20&&hpWet==0){hpState=x;return x;}hpWet+=slew*((hp>20?1.:0.)-hpWet);if(hpWet<1e-7){hpWet=0;hpState=x;return x;}hpCoefficient+=slew*(hpTarget-hpCoefficient);hpState+=hpCoefficient*(x-hpState);return x-hpWet*hpState;}
 double colorize(double x){if(params.color>=18000&&colorWet==0){colorState=x;return x;}colorWet+=slew*((params.color<18000?1.:0.)-colorWet);if(colorWet<1e-7){colorWet=0;colorState=x;return x;}colorCoefficient+=slew*(colorTarget-colorCoefficient);colorState+=colorCoefficient*(x-colorState);return x+colorWet*(colorState-x);}
 double motion(){if(params.motionDepth==0)return 0;double sine=motionSin*motionRotateCos+motionCos*motionRotateSin;motionCos=motionCos*motionRotateCos-motionSin*motionRotateSin;motionSin=sine;if((++motionRenorm&4095)==0){double inv=1/std::sqrt(std::max(1e-20,motionSin*motionSin+motionCos*motionCos));motionSin*=inv;motionCos*=inv;}return motionSin;}
 void advanceFx(){double s=fxSin*fxRotateCos+fxCos*fxRotateSin;fxCos=fxCos*fxRotateCos-fxSin*fxRotateSin;fxSin=s;if((++fxRenorm&4095)==0){double inv=1/std::sqrt(std::max(1e-20,fxSin*fxSin+fxCos*fxCos));fxSin*=inv;fxCos*=inv;}}
 std::array<double,6>fxCoefficients{},fxState{};std::array<bool,2>bodySleeping{};int dryHistoryRemaining=0,grainCount=0,motionCounter=0,filterModeFade=0,filterModeFadeLength=1;double filterModeFrom=0,lastFilterOut=0;unsigned motionRenorm=0;
 double combTarget=100,fxStep=0,fxPhase=0,motionSin=0,motionCos=1,motionRotateSin=0,motionRotateCos=1,chorusSin=0,chorusCos=1,phaserSin=0,phaserCos=1;
 double neutralColor=1,neutralHp=0,dcCoefficient=.001,colorState=0,colorWet=0,colorCoefficient=1,colorTarget=1,hpState=0,hpWet=0,hpCoefficient=0,hpTarget=0,dcState=0,bias=0,asym=0,ringOffset=0,ringShape=0,morph=0,filterFollowState=0,crushDrive=1,crushDriveTarget=1,captureBlend=0,captureAttack=1,captureRelease=1;
 double fxSin=0,fxCos=1,fxRotateSin=0,fxRotateCos=1,fxCoefficient=0,fxFeedbackState=0,fxHeld=0,fxScale=512;int fxCounter=0;unsigned fxRenorm=0;
 double rand01(){random^=random<<13;random^=random>>17;random^=random<<5;return random/4294967295.;}
 double driveTarget=2,levelTarget=1,toneCoefficient=.5,toneTarget=.5;std::array<double,2>bodyLevel{{1,1}},bodyLevelTarget{{1,1}},bodyEnabled{{1,1}},bodyEnabledTarget{{1,1}};
 bool rightChannel=false,firstGrain=true,sleeping=false;
 FrequencyShift shifter;SpectralHold freeze;SemiModular semi;
 RackParameters params;std::array<Resonator,2>body;std::array<PeakEq,4>eq;History history;std::array<Grain,16>grains{};
 int grainControlCounter=0;double grainSlew=.03,grainSize=.08,grainDensity=20,grainPosition=.3,grainScatter=.1;
 double rate=48000,slew=.001,frequency=0,wet=1,target=1,mix=.8,balance=.5,cutoff=6000,drive=2,level=1,delay=12000,sv1=0,sv2=0,toneState=0,phase=0,speed=.5,spawn=0;uint32_t random=0x9182ab31u;
};
}

namespace anks {
// Independent channel states preserve stereo from a chorus through the later blocks.
class StereoRackModule {
public:
 void setSpectralPhase(int phase){left.setSpectralPhase(phase);right.setSpectralPhase(phase);}
 void setGate(bool held){gate=held;left.setGate(held);right.setGate(held);granular.setGate(held);}
 void prepare(double sr){left.prepare(sr);right.prepare(sr,true);generator.prepare(sr);surge.prepare(sr);granular.prepare(sr);slew=1-std::exp(-1/(sr*.01));}
 void reset(){left.reset();right.reset();generator.reset();surge.reset();granular.reset();grainSleeping=false;grainWet=0;}
 void setSourceEnvelope(double value){generator.setEnvelope(value);}
 void configure(const RackParameters&p,double hz,double bpm,double ppq,bool first=false,bool clock=true){
  const bool useGrains=p.type==4&&p.grainMode>0;
  const bool changed=type!=p.type||useGrains!=grainV2;
  type=p.type;grainV2=useGrains;
  if(isSurge(type)){surge.configure(p,first||changed);return;}
  if(isGenerator(type)){generator.configure(p,hz,first||changed);return;}
  if(grainV2){
   const bool waking=grainSleeping&&p.on;
   if(first||changed||waking){granular.reset();granular.setGate(gate);grainSleeping=!p.on;grainWet=waking?0:(p.on?1:0);grainMix=p.mix;grainLevel=p.level==0?1:dbGain(p.level);}
   grainOn=p.on;grainMixTarget=p.mix;grainLevelTarget=p.level==0?1:dbGain(p.level);
   granular.configure(p,bpm,ppq,first||changed||waking,clock);return;
  }
  if(changed){left.reset();right.reset();}
  left.configure(p,hz,bpm,ppq,first||changed,clock);right.configure(p,hz,bpm,ppq,first||changed,clock,&left);
 }
 Stereo next(Stereo x){
  if(isSurge(type))return surge.next(x);if(isGenerator(type))return generator.next(x);
  if(grainV2){
   if(grainSleeping)return x;
   if(!grainOn&&grainWet<1e-7){grainWet=0;grainSleeping=true;return x;}
   grainWet+=slew*((grainOn?1.:0.)-grainWet);grainMix+=slew*(grainMixTarget-grainMix);grainLevel+=slew*(grainLevelTarget-grainLevel);
   auto y=granular.next(x);
   auto blend=[&](double dry,double wet){return std::clamp(dry+grainWet*(grainLevel*(dry+grainMix*(wet-dry))-dry),-16.,16.);};
   return {blend(x.left,y.left),blend(x.right,y.right)};
  }
  return {left.next(x.left),right.next(x.right)};
 }
private:
 RackModule left,right;RackGenerator generator;SurgeEffects surge;GranularV2 granular;int type=0;
 bool grainV2=false,grainSleeping=false,grainOn=true,gate=true;
 double slew=.002,grainWet=0,grainMix=0,grainMixTarget=0,grainLevel=1,grainLevelTarget=1;
};
inline double rackTailSeconds(const RackConfig&r){
 double seconds=0;for(auto&p:r.modules)if(p.on){
  if(p.type==17||p.type==18)seconds+=1;
  if(p.type==19)seconds+=4;
  if((p.type==7||p.type==8||p.type==10||p.type==11)&&p.color<18000)seconds+=.1;
  if(p.type==5){double repeats=p.feedback<.001?1:1+std::log(1e-5)/std::log(std::min(.95,p.feedback));seconds+=std::min(30.,p.time*(1+std::abs(p.delaySpread))*repeats);}
  else if(p.type==4)seconds+=p.grainMode>0?GranularV2::maximumTailSeconds(p):p.position+p.grainSize+.05;
  else if(p.type==6){double repeats=1+std::log(1e-5)/std::log(std::max(.001,std::abs(p.chorusFeedback)));seconds+=p.chorusFeedback==0?.08:std::min(4.,(p.chorusDelay+.019)*repeats);}
  else if(p.type==13){double repeats=1+std::log(1e-5)/std::log(std::max(.001,std::abs(p.fxFeedback)));seconds+=std::min(4.,repeats*1.04/std::clamp(p.fxFrequency+p.fineHz,20.,4000.));}
  else if(p.type==7)seconds+=p.shiftFeedback==0?.01:.5;
  else if(p.type==8)seconds+=p.freezeHold?30.:std::max(.05,p.freezeRelease*17+.05);
  else if(p.type==9)seconds+=p.smRelease;
  else if(p.type==1)for(auto&b:p.body)if(b.on)seconds=std::max(seconds,b.decay);
 }return std::min(30.,seconds);
}
}
