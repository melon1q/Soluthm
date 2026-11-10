#include "GaugeCompatibility.h"
#include <stdexcept>
#define VERIFY(condition) do { if(!(condition)) throw std::runtime_error(#condition); } while(false)
#include <cmath>
#include <iostream>
using namespace sevenmania::gauge;
int main(){Bank b;VERIFY(!b.configure(Profile::SevenKeys,200,0));VERIFY(!b.configure(Profile::SevenKeys,-1,1000));VERIFY(b.configure(Profile::SevenKeys,300,1000));
 VERIFY(b.value(Kind::Normal)==20);b.apply(Event::PGreat);VERIFY(std::abs(b.value(Kind::Normal)-20.3f)<.00001f);
 b.apply(Event::EmptyPoor);VERIFY(std::abs(b.value(Kind::Normal)-18.3f)<.00001f);b.apply(Event::Poor);VERIFY(std::abs(b.value(Kind::Normal)-12.3f)<.00001f);
 for(int i=0;i<100;++i)b.apply(Event::Poor);VERIFY(b.value(Kind::Normal)==2);VERIFY(b.value(Kind::Hard)==0);b.apply(Event::PGreat);VERIFY(b.value(Kind::Hard)==0);
 VERIFY(b.configure(Profile::SevenKeys,300,1000));for(int i=0;i<1000;++i)b.apply(Event::PGreat);VERIFY(b.value(Kind::Normal)==100&&b.qualified(Kind::Normal));
 struct Boundary { float initial; float factor; };
 constexpr Boundary boundaries[] = {{9.99f,.4f},{10.f,.5f},{19.99f,.5f},{20.f,.6f},
   {29.99f,.6f},{30.f,.7f},{39.99f,.7f},{40.f,.8f},{49.99f,.8f},{50.f,1.f}};
 for(const auto& boundary : boundaries) {
  VERIFY(b.configure(Profile::SevenKeys,300,1000));
  b.setValue(Kind::Hard,boundary.initial);
  b.apply(Event::Bad);
  VERIFY(std::abs(b.value(Kind::Hard)-(boundary.initial-5.f*boundary.factor))<.00001f);
 }
 VERIFY(b.configure(Profile::BeatorajaLR2,300,1000));b.apply(Event::Bad);VERIFY(std::abs(b.value(Kind::Normal)-16)<.00001f);VERIFY(b.value(Kind::Hard)<100);
 std::cout<<"PASS: 7KEYS and beatoraja LR2 tables, empty poor, saturation, zero notes and reset\n";}
