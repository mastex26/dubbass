#include "../src/Engine.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <set>
using namespace dubbass;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); ++fails; } }while(0)

static std::vector<float> run(Engine& e,int n,double ppq,int block=512,double sr=48000){
    std::vector<float> l(n),r(n);
    for(int i=0;i<n;i+=block){ int m=std::min(block,n-i); e.process(&l[i],&r[i],m,140.0,ppq<0?-1:ppq+i*140.0/60.0/sr); }
    return l;
}
static float peak(const std::vector<float>& v){ float p=0; for(float x:v){ if(!std::isfinite(x)) return 1e9f; p=std::max(p,std::fabs(x)); } return p; }

int main(){
    { Engine e; e.prepare(48000); CHECK(peak(run(e,4800,0))==0.0f); }
    for(double sr: {22050.0,44100.0,48000.0,96000.0,192000.0})
      for(int s=0;s<kNumSounds;++s){
        Engine e; e.prepare(sr); Params p; p.grit=1; p.speed=1; p.sub=1; p.volume=1; e.setParams(p);
        e.noteOn(12+s,1); e.noteOn(36,1); auto v=run(e,int(sr/2),0,512,sr);
        CHECK(e.currentSound()==s); CHECK(peak(v)>0.05f); CHECK(peak(v)<=1.0f);
        e.noteOff(36); run(e,int(sr),1,512,sr); CHECK(peak(run(e,512,3,512,sr))<1e-4f);
      }
    { Engine a,b; a.prepare(48000); b.prepare(48000); a.noteOn(40,1); b.noteOn(40,1);
      CHECK(run(a,24000,8.0,512)==run(b,24000,8.0,37)); }
    { Engine e; e.prepare(48000); int last=-1; std::set<int> seen;
      for(int i=0;i<16;++i){ e.noteOn(36,1); run(e,512,i*0.5); CHECK(e.currentSound()!=last); last=e.currentSound(); seen.insert(last); e.noteOff(36); run(e,512,i*0.5+0.4); }
      CHECK((int)seen.size()==kNumSounds); }
    { Engine e; e.prepare(48000); Params p; p.variety=1; e.setParams(p); std::set<int> seen;
      for(int i=0;i<8;++i){ e.noteOn(36,1); run(e,512,i); seen.insert(e.currentSound()); e.noteOff(36); } CHECK(seen.size()==1); }
    { Engine e; e.prepare(48000); std::set<int> a; for(int i=0;i<10;++i){ e.noteOn(36,1); run(e,512,-1); a.insert(e.currentSound()); e.noteOff(36); } CHECK(a.size()>1); }
    { Engine e; e.prepare(48000); e.noteOn(36,1); e.noteOn(15,1); run(e,512,0); CHECK(e.currentSound()==3); }
    { Engine e; e.prepare(48000); e.noteOn(36,1); e.noteOn(43,1); e.noteOff(43); CHECK(e.currentNote()==36); e.noteOff(36); CHECK(e.currentNote()==-1);
      e.noteOn(36,1); e.allNotesOff(); CHECK(e.currentNote()==-1); }
    printf(fails?"%d failures\n":"all tests passed\n",fails); return fails!=0;
}
