// Does Tighten ever cut into words? Counts words that lose 20 ms or more.
#include "../Tune/Engine.h"
#include <cstdio>
#include <random>
using V=std::vector<float>; const double sr=48000;
struct W{double a,b,f;};
int main(){ int bad=0;
  std::mt19937 g(11); std::uniform_real_distribution<double> u(0,1); std::normal_distribution<double> nd;
  std::vector<W> w; double t=.5; while(t<58){ double d=.13+.35*u(g); w.push_back({t,t+d,150*pow(2,u(g)*.8)}); t+=d+(u(g)<.25?.25+.3*u(g):.02+.06*u(g)); }
  V x((size_t)(sr*60)); double ph=0; size_t k=0;
  for(size_t i=0;i<x.size();++i){ double q=i/sr; while(k<w.size()&&q>w[k].b)++k; double y=0; if(k<w.size()&&q>=w[k].a){ double p=q-w[k].a,l=w[k].b-w[k].a,f=w[k].f*(1+.05*p/l+.012*sin(q*35)); ph+=f/sr; double e=std::min(1.,p/.015)*std::min(1.,(l-p)/.035); if(p<.05) y=.25*nd(g)*e; else for(int h=1;h*f<7000;++h) y+=e/h*(1/(1+pow((h*f-600)/400,2))+.1)*sin(2*pt::kPi*h*ph);} x[i]=(float)(.2*y+2e-5*nd(g)); }
  auto run=[&](float ti,double grid,float ret){ V a=x; pt::Engine e; e.prepare(sr); pt::Settings s; s.key=2; s.scale=1; s.retuneMs=ret; s.tighten=ti; s.gridBeats=grid; for(size_t i=0;i<a.size();i+=256){ float*p[1]{&a[i]}; e.process(p,1,(int)std::min<size_t>(256,a.size()-i),s,{true,87,i/sr*87/60}); } return a; };
  // Energy of each word, found again within +-100 ms, compared with the original.
  auto env=[&](const V&v){ std::vector<double> o; for(size_t i=0;i+240<=v.size();i+=240){ double q=0; for(int j=0;j<240;++j) q+=v[i+j]*v[i+j]; o.push_back(sqrt(q/240)); } return o; };
  auto E=env(x);
  for(auto c: {std::array<double,3>{0,.5,20},{0,.5,0},{0,.5,120},{.3,.5,20},{.7,.5,20},{.7,.25,20},{1,.25,0}}){
    V y=run((float)c[0],c[1],(float)c[2]); auto O=env(y); int lat=(int)lround(pt::Engine::latencyFor(sr,c[0]>.001)/240.); double in=0,out=0; for(double v:E) in+=v>.008; for(double v:O) out+=v>.008;
    int hurt=0; double worst=0; for(auto&q:w){ int a=(int)(q.a*200),b=(int)(q.b*200); double best=1e9; for(int s=-22;s<=22;++s){ double miss=0; for(int i=a;i<b;++i) if(E[i]>.012&&O[i+lat+s]<E[i]*.3) miss+=5; best=std::min(best,miss);} hurt+=best>=20; worst=std::max(worst,best);}    
    bad+=hurt; printf("tighten %3.0f grid %.2f retune %3.0f: words damaged %d of %zu, worst gap %.0f ms, sounding time %.1f%%\n",c[0]*100,c[1],c[2],hurt,w.size(),worst,100*out/in); }
  printf("%d failed\n",bad); return bad;
}
