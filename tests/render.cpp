// Renders a 4-bar demo at 140 BPM to demo.wav
#include "../src/Engine.h"
#include <cstdio>
#include <cstdint>
#include <cmath>
int main(){
    const int sr=44100; const double spb=60.0/140.0; dubbass::Engine e; e.prepare(sr);
    std::vector<int16_t> pcm; std::vector<float> l(1),r(1);
    const int notes[]={29,29,32,29,36,29,27,34}; const double len[]={1,0.5,0.5,1,0.5,0.5,1,1,0};
    double beat=0; int i=0;
    auto render=[&](double beats){ int n=int(beats*spb*sr); for(int k=0;k<n;++k){ e.process(l.data(),r.data(),1,140,beat); beat+=1.0/(spb*sr);
        pcm.push_back(int16_t(l[0]*30000)); pcm.push_back(int16_t(r[0]*30000)); } };
    while(beat<15.9){ int note=notes[i%8]; double d=len[i%8]; e.noteOn(note,1); render(d*0.92); e.noteOff(note); render(d*0.08); ++i; }
    FILE* f=fopen("demo.wav","wb"); uint32_t data=uint32_t(pcm.size()*2), v;
    auto w32=[&](uint32_t x){fwrite(&x,4,1,f);}; auto w16=[&](uint16_t x){fwrite(&x,2,1,f);};
    fputs("RIFF",f); w32(36+data); fputs("WAVEfmt ",f); w32(16); w16(1); w16(2); w32(sr); w32(sr*4); w16(4); w16(16); fputs("data",f); w32(data);
    fwrite(pcm.data(),2,pcm.size(),f); fclose(f); (void)v;
}
