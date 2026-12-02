// reference render with the native DSP: same notes and params as wasm/test.mjs; prints a checksum of every second block
#include "../engine/Source/Core.h"
#include <cstdio>
int main(){
  ls::Synth s; s.prepare(48000); ls::P p;
  le::setSynthParam(p,"a_table",2); le::setSynthParam(p,"a_pos",.4f); le::setSynthParam(p,"cut",3000); le::setSynthParam(p,"res",.3f);
  le::setSynthParam(p,"fx1_type",4); le::setSynthParam(p,"l1_rate",3); le::setSynthParam(p,"m1_src",1); le::setSynthParam(p,"m1_dst",1); le::setSynthParam(p,"m1_amt",.5f);
  s.noteOn(48,.9f,p); s.noteOn(55,.8f,p);
  std::vector<float> L(128),R(128); double sum=0,sq=0; 
  for(int b=0;b<400;b++){ if(b==200){s.noteOff(48);s.noteOff(55);} std::fill(L.begin(),L.end(),0.f);std::fill(R.begin(),R.end(),0.f); s.render(L.data(),R.data(),128,p); for(int i=0;i<128;i++){sum+=L[i]+R[i];sq+=L[i]*L[i]+R[i]*R[i];} }
  printf("%.6f %.6f\n",sum,sq); }
