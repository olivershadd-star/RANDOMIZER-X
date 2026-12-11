#pragma once
// RANDOMIZER : nombre de voix réglable (chaque voix occupe ~8,6 Mo). MODULAR d'origine : 16.
#ifndef ANKS_MAX_VOICES
#define ANKS_MAX_VOICES 16
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include "RackTypes.h"
#include "FmSource.h"
namespace anks {
constexpr double pi=3.14159265358979323846;
inline double midiHz(double n){return 440*std::exp2((n-69)/12);}
inline double dbGain(double d){return std::pow(10.0,d/20);}
// Keep the historical downmix for existing projects. Stereo files also retain
// their original channels; mono excitations need no duplicate channel storage.
struct Sample{std::vector<float>mono;double rate=48000;std::vector<float>left,right;};
struct BodyParameters{
 double decay=1.5,brightness=0.8,position=0.2,detune=0,levelDb=0;
 bool enabled=true,odd=false;
 bool operator==(const BodyParameters&p)const{return decay==p.decay&&brightness==p.brightness&&position==p.position&&detune==p.detune&&levelDb==p.levelDb&&enabled==p.enabled&&odd==p.odd;}
};
struct Parameters{
 std::array<BodyParameters,2> body{};
 double inputDb=0,outputDb=0,bodyMix=0.8,balance=0.5,cutoff=6000,driveDb=6;
 double attack=0,release=0.3,root=60;
 int polyphony=16;uint64_t spectralClock=0;
 double preparedTail=-1; // Derived by Engine::snapshot, never a saved parameter.
 bool filterOn=false,driveOn=false,bodiesOn=true,useSample=false,loop=false,stereoSource=false;
 int route=0;int waveform=0;RackConfig rack;FmParameters fm;bool noSource=false;
};
// Orders refer to real signal flow: filter, saturation, double resonator.
inline constexpr std::array<std::array<int,3>,6> routes{{{{0,1,2}},{{0,2,1}},{{1,0,2}},{{1,2,0}},{{2,0,1}},{{2,1,0}}}};
class Resonator{
public:
 static constexpr int capacity=16384;
 void prepare(double sr){(void)rackOrders();rate=sr;slew=1-std::exp(-1/(rate*0.015));reset();}
 void reset(){valid=0;write=0;low=0;first=true;}
 void tune(double hz,const BodyParameters&p){
  hz=std::clamp(hz,20.0,rate/8);targetBright=std::clamp(p.brightness,0.05,1.0);
  const double w=2*pi*hz/rate,q=1-targetBright;
  const double phase=std::atan2(q*std::sin(w),1-q*std::cos(w));
  // Solve the fractional-delay phase directly. The previous 36-step search
  // repeatedly evaluated atan2 while a knob was moving, for every voice.
  const double cycles=p.odd?pi:2*pi;
  const double integer=std::floor((cycles-phase)/w);
  const double residual=std::clamp(cycles-phase-integer*w,0.0,w);
  const double numerator=std::sin(residual);
  const double fraction=numerator/(numerator+std::sin(w-residual));
  targetDelay=std::clamp(integer+fraction,1.0,std::min(double(capacity-2),rate/hz+2));
  targetFeedback=std::pow(0.001,(p.odd?0.5:1)/(hz*std::clamp(p.decay,0.05,8.0)));
  targetPosition=std::clamp(p.position,0.02,0.48);polarity=p.odd?-1:1;
  if(first){delay=targetDelay;bright=targetBright;feedback=targetFeedback;position=targetPosition;first=false;}
 }
 void adoptTuning(const Resonator&source){targetBright=source.targetBright;targetDelay=source.targetDelay;targetFeedback=source.targetFeedback;targetPosition=source.targetPosition;polarity=source.polarity;if(first){delay=targetDelay;bright=targetBright;feedback=targetFeedback;position=targetPosition;first=false;}}
 double next(double x){
  delay+=slew*(targetDelay-delay);bright+=slew*(targetBright-bright);feedback+=slew*(targetFeedback-feedback);position+=slew*(targetPosition-position);
  double y=read(delay);low=(1-bright)*low+bright*y;data[write]=x+polarity*feedback*low;
  if(valid<capacity)++valid;
  double out=y-read(std::max(1.0,position*delay));write=(write+1)%capacity;return out;
 }
 double delaySamples()const{return targetDelay;}
private:
 double read(double d)const{double p=double(write)-d;if(p<0)p+=capacity;int a=int(p),b=(a+1)%capacity;if(valid==capacity)return data[a]+(data[b]-data[a])*(p-a);double av=a<valid?data[a]:0,bv=b<valid?data[b]:0;return av+(bv-av)*(p-a);}
 std::array<double,capacity>data{};int write=0,valid=0;bool first=true;
 double rate=48000,slew=0.001,low=0,polarity=1,delay=100,targetDelay=100,bright=0.8,targetBright=0.8,feedback=0.9,targetFeedback=0.9,position=0.2,targetPosition=0.2;
};
}
#include "RackDsp.h"
namespace anks {
struct Voice{
 bool active=false,held=false;int note=-1,channel=1,origin=0;uint64_t serial=0;double envelope=0;
 void prepare(double sr,int phase=0){spectralPhase=phase;rate=sr;fm.prepare(sr);slew=1-std::exp(-1/(rate*0.01));for(auto&r:bodies)r.prepare(sr);for(auto&r:rackModules)r.prepare(sr);active=false;}
 void start(int n,int ch,double vel,uint64_t order,const Parameters&p,const Sample*s,double pitch){
  note=n;channel=ch;velocity=vel;serial=order;sample=s;held=active=true;envelope=0;age=0;cursor=0;filterState=0;
  random=uint32_t(n+1)*747796405u+uint32_t(ch);for(auto&r:bodies)r.reset();bend=pitch;params=p;legacyPending=p.rack.enabled;legacyInitial=p.body;legacyNote=note+bend;
  input=dbGain(p.inputDb);mix=p.bodyMix;balance=p.balance;filterWet=p.filterOn?1:0;driveWet=p.driveOn?1:0;bodyWet=p.bodiesOn?1:0;drive=dbGain(p.driveDb);
  for(size_t i=0;i<2;++i){level[i]=dbGain(p.body[i].levelDb);enabled[i]=p.body[i].enabled?1:0;}
  const double hz=midiHz(note+bend);fm.reset();fm.configure(hz,p.fm,p.attack,p.release,velocity,true);tailAge=0;targets();filterCoefficient=filterTarget;refresh();oscPhase=0;for(size_t i=0;i<rackSlotCount;++i){rackModules[i].setSpectralPhase(int((p.spectralClock+uint64_t(spectralPhase)+i*37)&255));rackModules[i].reset();configureRack(p,i,hz,true);}
 }
 void apply(const Parameters&p){
  bool dirty=!(params.body[0]==p.body[0])||!(params.body[1]==p.body[1])||params.rack.enabled!=p.rack.enabled;params=p;targets();if(dirty)refresh();const double hz=(p.fm.enabled||p.rack.enabled)?midiHz(note+bend):0;if(p.fm.enabled)fm.configure(hz,p.fm,p.attack,p.release,velocity);
  step=(sample?sample->rate/rate:1)*std::exp2((note+bend-params.root)/12);
  if(p.rack.enabled)for(size_t i=0;i<rackSlotCount;++i){rackModules[i].setSpectralPhase(int((p.spectralClock+uint64_t(spectralPhase)+i*37)&255));configureRack(p,i,hz);}
 }
 void pitch(double semitones){bend=semitones;refresh();const double hz=(params.fm.enabled||params.rack.enabled)?midiHz(note+bend):0;if(params.fm.enabled)fm.configure(hz,params.fm,params.attack,params.release,velocity);if(params.rack.enabled)for(size_t i=0;i<rackSlotCount;++i)configureRack(params,i,hz,false,false);}
 void release(){held=false;}
 Stereo nextStereo(){
  if(!active)return {};
  if(held)envelope=std::min(1.0,envelope+attackStep);else envelope*=releaseFactor;
  if(envelope<0.00001&&!held){if(!params.rack.enabled||++tailAge>uint64_t(rate*tailSeconds)){active=false;return {};}}
  double x=0;Stereo source;bool stereoSample=false;
  if(params.noSource&&!params.fm.enabled)x=0;
  else if(params.fm.enabled)x=fm.next(held);
  else if(params.useSample&&sample&&!sample->mono.empty()){
   size_t len=sample->mono.size();if(cursor<double(len)){size_t i=size_t(cursor),j=i+1<len?i+1:(params.loop?size_t(0):i);x=sample->mono[i]+(sample->mono[j]-sample->mono[i])*(cursor-double(i));
    if(params.stereoSource&&params.rack.enabled&&sample->left.size()==len&&sample->right.size()==len){double fraction=cursor-double(i);source.left=sample->left[i]+(sample->left[j]-sample->left[i])*fraction;source.right=sample->right[i]+(sample->right[j]-sample->right[i])*fraction;stereoSample=true;}
    cursor+=step;if(params.loop&&cursor>=double(len))cursor=std::fmod(cursor,double(len));}
  }else if(params.waveform>0){x=.25*(params.waveform==1?std::sin(2*pi*oscPhase):params.waveform==2?4*std::abs(oscPhase-.5)-1:params.waveform==3?2*oscPhase-1:(oscPhase<.5?1:-1));oscPhase+=oscIncrement;oscPhase-=std::floor(oscPhase);}
  else{random^=random<<13;random^=random>>17;random^=random<<5;if(age<uint64_t(rate*0.008))x=(double(random)/4294967295.0*2-1)*std::exp(-double(age)/(rate*0.002))*0.5;}
  ++age;
  input+=slew*(inputTarget-input);mix+=slew*(params.bodyMix-mix);balance+=slew*(params.balance-balance);drive+=slew*(driveTarget-drive);
  filterWet+=slew*((params.filterOn?1.0:0.0)-filterWet);driveWet+=slew*((params.driveOn?1.0:0.0)-driveWet);bodyWet+=slew*((params.bodiesOn?1.0:0.0)-bodyWet);
  filterCoefficient+=slew*(filterTarget-filterCoefficient);
  x*=input*velocity;
  if(params.rack.enabled){double exciterEnvelope=params.fm.enabled?1.:(envelope>=.00001?envelope:0);Stereo signal{x*exciterEnvelope,x*exciterEnvelope};if(stereoSample){double sourceGain=input*velocity;signal={source.left*sourceGain*exciterEnvelope,source.right*sourceGain*exciterEnvelope};}for(int id:rackOrders()[size_t(std::clamp(params.rack.order,0,rackOrderCount-1))]){rackModules[size_t(id)].setGate(held);rackModules[size_t(id)].setSourceEnvelope(envelope*velocity*input);signal=rackModules[size_t(id)].next(signal);}if(tailAge){double remaining=rate*tailSeconds-double(tailAge);double fade=std::clamp(remaining/(rate*.02),0.,1.);signal.left*=fade;signal.right*=fade;}return signal;}
  else for(int module:routes[size_t(std::clamp(params.route,0,5))]){
   if(module==0){filterState+=filterCoefficient*(x-filterState);x+=filterWet*(filterState-x);}
   else if(module==1){double y=std::tanh(x*drive);x+=driveWet*(y-x);}
   else{
    double a=bodies[0].next(x),b=bodies[1].next(x);
    for(size_t i=0;i<2;++i){level[i]+=slew*(levelTarget[i]-level[i]);enabled[i]+=slew*((params.body[i].enabled?1.0:0.0)-enabled[i]);}
    double wa=enabled[0]*(1-balance*enabled[1]);
    double wb=enabled[1]*(1-(1-balance)*enabled[0]);
    double activeWeight=enabled[0]+enabled[1]-enabled[0]*enabled[1];
    double y=wa*a*level[0]+wb*b*level[1]+(1-activeWeight)*x;
    x+=bodyWet*mix*(y-x);
   }
  }
  return {x*(params.fm.enabled?1.:envelope),x*(params.fm.enabled?1.:envelope)};
 }
private:
 RackParameters routed(const Parameters&p,size_t id)const{auto m=p.rack.modules[id];m.inputConnected=generatorHasInput(p.rack,int(id),!p.noSource||p.fm.enabled);return m;}
 void configureRack(const Parameters&p,size_t id,double hz,bool first=false,bool clock=true){
  auto m=routed(p,id);const bool modernGrain=m.type==4&&m.grainMode>0;
  // A stopped host still supplies the tempo for Sync grains, but its fixed
  // PPQ is not a running clock. Legacy modules keep their historical inputs.
  const double bpm=(p.rack.clockRunning||modernGrain)?p.rack.bpm:0;
  const double ppq=modernGrain&&!p.rack.clockRunning?std::numeric_limits<double>::quiet_NaN():p.rack.ppq;
  rackModules[id].configure(m,hz,bpm,ppq,first,clock);
 }
 void targets(){
  const bool changedRate=targetRate!=rate;
  tailSeconds=params.preparedTail>=0?params.preparedTail:rackTailSeconds(params.rack);
  if(params.inputDb!=cachedInput)inputTarget=dbGain(params.inputDb);
  if(params.driveDb!=cachedDrive)driveTarget=dbGain(params.driveDb);
  for(size_t i=0;i<2;++i)if(params.body[i].levelDb!=cachedLevel[i]){levelTarget[i]=dbGain(params.body[i].levelDb);cachedLevel[i]=params.body[i].levelDb;}
  if(changedRate||params.attack!=cachedAttack)attackStep=params.attack<=0?1:1/(rate*params.attack);
  if(changedRate||params.release!=cachedRelease)releaseFactor=std::exp(std::log(0.00001)/(rate*std::max(0.01,params.release)));
  if(changedRate||params.cutoff!=cachedCutoff)filterTarget=1-std::exp(-2*pi*std::clamp(params.cutoff,30.0,rate*0.45)/rate);
  targetRate=rate;cachedInput=params.inputDb;cachedDrive=params.driveDb;cachedAttack=params.attack;cachedRelease=params.release;cachedCutoff=params.cutoff;
 }

 void refresh(){oscIncrement=std::min(.45,midiHz(note+bend)/rate);
  if(!params.rack.enabled){if(legacyPending){for(size_t i=0;i<2;++i)bodies[i].tune(midiHz(legacyNote+legacyInitial[i].detune/100),legacyInitial[i]);legacyPending=false;}for(size_t i=0;i<2;++i)bodies[i].tune(midiHz(note+bend+params.body[i].detune/100),params.body[i]);}step=(sample?sample->rate/rate:1)*std::exp2((note+bend-params.root)/12);}
 int spectralPhase=0;
 std::array<BodyParameters,2>legacyInitial{};bool legacyPending=false;double legacyNote=60,oscIncrement=0;
 std::array<StereoRackModule,rackSlotCount>rackModules;double oscPhase=0,tailSeconds=0;uint64_t tailAge=0;
 double targetRate=-1,cachedInput=-1000,cachedDrive=-1000,cachedAttack=-1000,cachedRelease=-1000,cachedCutoff=-1000;std::array<double,2>cachedLevel{{-1000,-1000}};
 FmSource fm;Parameters params;const Sample*sample=nullptr;std::array<Resonator,2>bodies;
 double rate=48000,slew=0.001,velocity=0,step=1,cursor=0,bend=0,filterState=0;
 double input=1,mix=0.8,balance=0.5,drive=1,filterWet=0,driveWet=0,bodyWet=1;
 double inputTarget=1,driveTarget=1,filterCoefficient=0.5,filterTarget=0.5,attackStep=1,releaseFactor=0.99;
 std::array<double,2>level{{1,1}},levelTarget{{1,1}},enabled{{1,1}};uint64_t age=0;uint32_t random=1;
};
class Engine{
public:
 Parameters parameters;const Sample*sample=nullptr;bool clipped=false;double peak=0;
 void prepare(double sr){(void)rackOrders();rate=sr;slew=1-std::exp(-1/(rate*0.01));for(size_t i=0;i<voices.size();++i){unsigned k=unsigned(i),phase=0;for(int b=0;b<4;++b){phase=(phase<<1)|(k&1);k>>=1;}voices[i].prepare(sr,int(phase*16));}fadeSamples=std::max(1,int(sr*.003));panic();gain=dbGain(parameters.outputDb);outputTarget=gain;currentRoute=std::clamp(parameters.route,0,5);pendingRoute=currentRoute;currentRack=pendingRack=parameters.rack;currentNoSource=pendingNoSource=parameters.noSource;routeFade=1;routeStage=0;}
 void beginBlock(){blockOffset=0;peak=0;clipped=false;outputTarget=dbGain(parameters.outputDb);int requested=parameters.rack.enabled?currentRoute:std::clamp(parameters.route,0,5);if(requested!=pendingRoute||parameters.noSource!=pendingNoSource||topologyDiff(parameters.rack,pendingRack)){pendingRoute=requested;pendingRack=parameters.rack;pendingNoSource=parameters.noSource;routeStage=1;}reconcilePolyphony();auto p=snapshot();for(auto&v:voices)if(v.active)v.apply(p);}
 void panic(){spectralClock=0;fadeRemaining.fill(0);fadeFrom.fill({});lastContribution.fill({});for(auto&v:voices)v.active=false;sustain.fill(false);keyUp.fill(false);bend.fill(0);expression.fill(1);volume.fill(1);}
 void noteOn(int note,int channel,double vel,int origin=0){
  channel=std::clamp(channel,1,16);reconcilePolyphony();size_t id=0;
  if(activeVoices()<voiceLimit()){for(size_t i=0;i<voices.size();++i)if(!voices[i].active){id=i;break;}}
  else{id=stealCandidate();beginReplacement(id);}
  if(fadeRemaining[id]>0){fadeFrom[id]=lastContribution[id];fadeRemaining[id]=fadeSamples;}
  keyUp[id]=false;voices[id].origin=origin;auto p=snapshot();voices[id].start(note,channel,vel,++counter,p,sample,bend[size_t(channel-1)]);
 }

 void noteOff(int note,int channel,int origin=0){for(size_t i=0;i<voices.size();++i){auto&v=voices[i];if(v.active&&v.note==note&&v.channel==channel&&v.origin==origin){keyUp[i]=true;if(origin!=0||!sustain[size_t(channel-1)])v.release();}}}
 void pitchBend(int channel,double s){bend[size_t(channel-1)]=s;for(auto&v:voices)if(v.active&&v.channel==channel)v.pitch(s);}
 void setSustain(int channel,bool on){sustain[size_t(channel-1)]=on;if(!on)for(size_t i=0;i<voices.size();++i)if(voices[i].channel==channel&&keyUp[i])voices[i].release();}
 void control(int ch,int cc,int val){if(ch<1||ch>16)return;size_t c=size_t(ch-1);if(cc==64)setSustain(ch,val>=64);else if(cc==7)volume[c]=val/127.0;else if(cc==11)expression[c]=val/127.0;else if(cc==120){for(size_t i=0;i<voices.size();++i)if(voices[i].channel==ch){voices[i].active=false;fadeRemaining[i]=0;lastContribution[i]={};}}else if(cc==123){for(size_t i=0;i<voices.size();++i)if(voices[i].channel==ch){keyUp[i]=true;if(!sustain[c])voices[i].release();}}else if(cc==121){setSustain(ch,false);pitchBend(ch,0);expression[c]=volume[c]=1;}}
 Stereo nextStereo(){
  ++blockOffset;++spectralClock;if(routeStage==1){routeFade=std::max(0.0,routeFade-1/(rate*0.004));if(routeFade==0){currentRoute=pendingRoute;currentRack=pendingRack;currentNoSource=pendingNoSource;auto p=snapshot();for(auto&v:voices)if(v.active)v.apply(p);routeStage=2;}}else if(routeStage==2){routeFade=std::min(1.0,routeFade+1/(rate*0.004));if(routeFade==1)routeStage=0;}
  Stereo out;for(size_t i=0;i<voices.size();++i){auto&v=voices[i];if(!v.active&&fadeRemaining[i]==0)continue;Stereo s;
   if(v.active){s=v.nextStereo();double scale=expression[size_t(v.channel-1)]*volume[size_t(v.channel-1)];s.left*=scale;s.right*=scale;}
   if(fadeRemaining[i]>0){double old=double(fadeRemaining[i])/fadeSamples;s.left=old*fadeFrom[i].left+(1-old)*s.left;s.right=old*fadeFrom[i].right+(1-old)*s.right;--fadeRemaining[i];}
   lastContribution[i]=s;out.left+=s.left;out.right+=s.right;
  }
  gain+=slew*(outputTarget-gain);out.left*=gain*routeFade;out.right*=gain*routeFade;double pk=std::max(std::abs(out.left),std::abs(out.right));peak=std::max(peak,pk);if(pk>.98)clipped=true;out.left=std::clamp(out.left,-.98,.98);out.right=std::clamp(out.right,-.98,.98);return out;
 }
 double next(){return nextStereo().mono();}

 int activeVoices()const{int n=0;for(auto&v:voices)if(v.active)++n;return n;}
private:
 int voiceLimit()const{return std::clamp(parameters.polyphony,1,int(ANKS_MAX_VOICES));}
 size_t stealCandidate()const{size_t best=voices.size();for(size_t i=0;i<voices.size();++i)if(voices[i].active){if(best==voices.size()||(!voices[i].held&&voices[best].held)||(voices[i].held==voices[best].held&&voices[i].serial<voices[best].serial))best=i;}return best==voices.size()?0:best;}
 void beginReplacement(size_t i){fadeFrom[i]=lastContribution[i];fadeRemaining[i]=fadeSamples;}
 void reconcilePolyphony(){int excess=activeVoices()-voiceLimit();while(excess-->0){size_t i=stealCandidate();beginReplacement(i);voices[i].active=false;keyUp[i]=false;}}
 static bool topologyDiff(const RackConfig&a,const RackConfig&b){if(!a.enabled&&!b.enabled)return false;if(a.enabled!=b.enabled||a.order!=b.order)return true;for(size_t i=0;i<rackSlotCount;++i)if(a.modules[i].type!=b.modules[i].type||a.modules[i].modernDsp!=b.modules[i].modernDsp||a.modules[i].grainMode!=b.modules[i].grainMode||(isGenerator(a.modules[i].type)&&a.modules[i].on!=b.modules[i].on))return true;return false;}
 Parameters snapshot()const{auto p=parameters;p.spectralClock=spectralClock;if(p.rack.clockRunning)p.rack.ppq+=double(blockOffset)*p.rack.bpm/(60*rate);p.noSource=currentNoSource;p.route=currentRoute;p.rack.enabled=currentRack.enabled;p.rack.order=currentRack.order;for(size_t i=0;i<rackSlotCount;++i){p.rack.modules[i].type=currentRack.modules[i].type;p.rack.modules[i].modernDsp=currentRack.modules[i].modernDsp;p.rack.modules[i].grainMode=currentRack.modules[i].grainMode;if(isGenerator(p.rack.modules[i].type))p.rack.modules[i].on=currentRack.modules[i].on;}p.preparedTail=rackTailSeconds(p.rack);return p;}
 bool currentNoSource=false,pendingNoSource=false;RackConfig currentRack,pendingRack;std::array<Voice,ANKS_MAX_VOICES>voices;std::array<bool,16>sustain{},keyUp{};std::array<double,16>bend{},expression{},volume{};
 std::array<Stereo,16>fadeFrom{},lastContribution{};std::array<int,16>fadeRemaining{};int fadeSamples=144;
 uint64_t spectralClock=0,counter=0,blockOffset=0;double rate=48000,slew=0.001,gain=1,outputTarget=1,routeFade=1;int currentRoute=0,pendingRoute=0,routeStage=0;
};
}
