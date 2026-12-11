#pragma once
#include <array>
#include <algorithm>
#include <vector>
namespace anks {
struct Stereo {double left=0,right=0;double mono()const{return (left+right)*.5;}};

enum class ModuleType:int {Empty,Resonator,Filter,Saturation,Granular,Delay,Chorus,FrequencyShifter,SpectralFreeze,SemiModular,RingMod,BitCrusher,Phaser,Comb,Fm,Wavetable,SurgeWaveshaper,SurgeTreemonster,SurgeRotary,SurgeCombulator};
struct RackBody {double decay=1.5,brightness=.8,position=.2,detune=0,level=0;bool on=true,odd=false;};
struct RackParameters {
 bool modernDsp=false,grainReverse=false,grainFreeze=false;
 int grainMode=0,grainWindow=0;double grainWidth=.6,grainScan=1,fmInputGain=0,fmInputTone=18000;

 double sgThreshold=-60,sgSpeed=.5,sgPitch=0,sgRing=1,sgLow=40,sgHigh=12000,sgDrive=0,sgBias=0,sgAsym=0,sgRate=.7,sgRotor=.6,sgDoppler=.5,sgTremolo=.3,sgWidth=1,sgFrequency=110,sgOffset2=7,sgOffset3=12,sgFeedback=.5,sgNoise=0,sgSpread=.7;int sgShape=0;
 bool inputConnected=true;
 double genTune=0,genRatio=2,genIndex=2,genFeedback=0,genDecay=.6,genSustain=.5,wtPosition=0,wtRate=.3,wtDepth=0,wtColor=12000;
 double shiftFeedback=0,fineHz=0,color=18000,motionRate=.5,motionDepth=0,ringOffset=0,crushJitter=0,crushDither=0,crushDrive=0;int ringShape=0;
 double filterMorph=0,filterFollow=0,eqShift=0,eqWidth=1,distoBias=0,distoAsym=0,inputHighpass=20,grainSoftness=1;
 double delaySpread=0,delaySaturation=1,chorusDelay=.014,chorusWidth=1,chorusBalance=0,chorusFeedback=0,phaserSpread=0,phaserStereo=0,freezeAttack=0,freezeRelease=0,freezeHighpass=20;
 double fxFrequency=220,fxFeedback=.3,fxBits=10,fxHold=4;
 int type=0,filterMode=0,lfoShape=0,distoMode=0;bool on=true,lfoSync=false;
 double mix=.8,balance=.5,cutoff=6000,q=.707,drive=6,tone=6000,level=0;
 double time=.25,feedback=.3,rate=.5,depth=.3;
 double grainSize=.08,density=20,position=.3,scatter=.1,pitch=0;
 double lfoRate=.5,lfoDepth=0,lfoBeats=4;
 double shiftHz=30;bool freezeHold=false;
 double smCutoff=2400,smResonance=.25,smDrive=0,smAttack=.01,smDecay=.3,smSustain=.7,smRelease=.5,smLfoRate=.5;
 bool smHighpass=false,smDrone=false,smLfoShape=false;
 std::array<int,2>smSource{{2,1}},smDestination{{0,0}};
 std::array<double,2>smAmount{{.4,.1}};
 std::array<RackBody,2>body{};
 std::array<double,4>eqFrequency{{150,650,2500,8000}},eqGain{},eqQ{{.707,.707,.707,.707}};
};
inline constexpr size_t rackSlotCount=8;
inline constexpr int rackOrderCount=40320;
// First 720 indices are the unchanged six-slot orders, extended by G/H.
inline const std::vector<std::array<int,8>>& rackOrders(){
 static const auto orders=[] {std::vector<std::array<int,8>>o(rackOrderCount);std::array<int,4>legacy{{0,1,2,3}};size_t n=0;
 do{o[n++]={legacy[0],legacy[1],legacy[2],legacy[3],4,5,6,7};}while(std::next_permutation(legacy.begin(),legacy.end()));
 std::array<int,6>a{{0,1,2,3,4,5}};do{if(a[4]==4&&a[5]==5)continue;o[n++]={a[0],a[1],a[2],a[3],a[4],a[5],6,7};}while(std::next_permutation(a.begin(),a.end()));
 std::array<int,8>b{{0,1,2,3,4,5,6,7}};do{if(b[6]==6&&b[7]==7)continue;o[n++]=b;}while(std::next_permutation(b.begin(),b.end()));return o;}();return orders;
}
inline bool isGenerator(int type){return type==14||type==15;}
// Connectivity is structural: silence and a bypassed processor never invent a source.
struct RackConfig {bool enabled=false,clockRunning=true;int order=0;double bpm=120,ppq=0;std::array<RackParameters,rackSlotCount>modules{};};
inline bool generatorHasInput(const RackConfig&r,int identity,bool external){bool connected=external;for(int id:rackOrders()[size_t(std::clamp(r.order,0,rackOrderCount-1))]){if(id==identity)return connected;const auto&p=r.modules[size_t(id)];if(p.on&&isGenerator(p.type))connected=true;}return connected;}
}
