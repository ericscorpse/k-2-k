// play bank out.f32 roms... ; env A,N programs; NOTES "t note vel dur;..." LEN s; BPM
#include <cstdio>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include "app/rom_id.h"
#include "app/image.h"
#include "k2/machine.h"
#include "k2/buttons.h"
#include "k2/output.h"
#include "../mpc/tempo.h"
using namespace k2; using V=std::vector<uint8_t>; constexpr uint64_t MS=16000;
V rd(const std::string&p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
std::unique_ptr<Machine> m;Tempo T;bool bus=false;static double o[48][8];Output out;std::vector<float> all;
void ms1(bool keep){if(bus)T.run(*m,48);m->render(o,48);for(auto&f:o){float v[2];out.process(f,v);if(keep){all.push_back(v[0]);all.push_back(v[1]);}}}
void run(int ms){for(int i=0;i<ms;i++)m->run(MS);}
void press(Button b){m->scanner.button(uint8_t(b),true);run(100);m->scanner.button(uint8_t(b),false);run(400);}
int main(int c,char**a){Roms r;std::string e;std::string E=a[1];
 for(int i=3;i<c;i++){V v=rd(a[i]);const char*n=app::romName(v);if(n)if(auto*s=app::romSlot(r,n,"3.87C-6.0"))*s=v;}
 r.setupHi=rd(E+"_hi");r.setupLo=rd(E+"_lo");r.font=rd(getenv("FONT"));V p=rd(E+"_pcm");for(int i=0;i<8;i++){r.pcm[i].resize(0x100000);for(size_t w=0;w<0x100000;w++)r.pcm[i][w]=p[((i/2)*0x100000+w)*2+(i&1)];}
 m=Machine::create(r,e);if(!m){puts(e.c_str());return 1;}
 m->powerOn();run(3000);press(Button::Enter);for(int s=0;s<120;s++){run(1000);if(m->screen().find("ProgramMode")!=std::string::npos)break;}run(1000);
 int A=atoi(getenv("A")),N=atoi(getenv("N"));double L=atof(getenv("LEN"));T.rate=48000;T.set(*m,getenv("BPM")?atof(getenv("BPM")):120);
 struct Ev{double t;int n,v;};std::vector<Ev> ev;{std::stringstream s(getenv("NOTES"));std::string x;while(std::getline(s,x,';')){double t,d;int n,v;if(sscanf(x.c_str(),"%lf %d %d %lf",&t,&n,&v,&d)==4){ev.push_back({t,n,v});ev.push_back({t+d,n,0});}}}
 std::ofstream f(a[2],std::ios::binary);bus=true;
 for(int q=A;q<=N;q++){uint8_t pc[]={0xB0,0x20,uint8_t(q/100),0xC0,uint8_t(q%100)};m->midi(pc,5);for(int i=0;i<700;i++)ms1(false);all.clear();if(getenv("MW")){uint8_t k[]={0xB0,1,uint8_t(atoi(getenv("MW")))};m->midi(k,3);}
  std::string t=m->screen();printf("%d|%s\n",q,t.substr(3*41+20,20).c_str());
  for(int i=0;i<int(L*1000);i++){for(auto&x:ev)if(int(x.t*1000)==i){if(x.v)T.note(true);else T.note(false);uint8_t k[]={0x90,uint8_t(x.n),uint8_t(x.v)};m->midi(k,3);}ms1(true);}
  f.write((char*)all.data(),all.size()*4);uint8_t off[]={0xB0,120,0,0xB0,123,0};m->midi(off,6);T.silence();for(int i=0;i<250;i++)ms1(false);}
}
