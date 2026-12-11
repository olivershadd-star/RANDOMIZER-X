#pragma once
#include <array>
#include <algorithm>
#include <cmath>
namespace anks {
// High-accuracy small-signal path; retain the original function above unity.
inline double softClip(double x){if(std::abs(x)>1)return std::tanh(x);double q=x*x;return x*(135135+q*(17325+q*(378+q)))/(135135+q*(62370+q*(3150+28*q)));}

// Prepared once outside rendering. Cubic Hermite interpolation of tan(pi*f/fs).
// The supported domain covers the existing TPT filters up to 0.45 * sample rate.
class TangentTable {
 struct Entry {double value=0,slope=0;};
 static constexpr int cells=4096;
 static constexpr double extent=.45,angleStep=3.14159265358979323846*extent/cells;
 std::array<Entry,cells+1>data{};
public:
 TangentTable(){for(int i=0;i<=cells;++i){double v=std::tan(angleStep*i);data[size_t(i)]={v,angleStep*(1+v*v)};}}
 double at(double normalizedFrequency)const{
  if(!(normalizedFrequency>0))return 0;
  if(normalizedFrequency>=extent)return data.back().value;
  double position=normalizedFrequency*(cells/extent);int index=std::min(cells-1,int(position));double t=position-index;
  const auto&a=data[size_t(index)];const auto&b=data[size_t(index+1)];double delta=b.value-a.value;
  return a.value+t*(a.slope+t*(3*delta-2*a.slope-b.slope+t*(a.slope+b.slope-2*delta)));
 }
 static const TangentTable&shared(){static const TangentTable table;return table;}
};
}
