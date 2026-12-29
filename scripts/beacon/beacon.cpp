// Original, silent 3D lighting study. Unit = metre. World event time in seconds.
// C++17; render START STOP [WIDTH=1280] [no-reply] to raw rgb24 stdout.
// Compile and pipe commands are in make.py. No textures, external assets or fonts.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
using namespace std;
using F=float;
constexpr F PI=3.14159265f, TAU=2*PI;
F sat(F x){return clamp(x,0.f,1.f);}
F sq(F x){return x*x;}
F ease(F a,F b,F x){F t=sat((x-a)/(b-a));return t*t*(3-2*t);}
F frac(F x){return x-floorf(x);}
F hash32(uint32_t x){x^=x>>16;x*=0x7feb352d;x^=x>>15;x*=0x846ca68b;x^=x>>16;return (x>>8)/16777216.f;}
F rnd(int x,int y,int k=0){return hash32(x*374761393u+y*668265263u+k*747796405u);}
F mix(F a,F b,F u){return a+(b-a)*u;}
F noise(F x,F y){
 int i=floorf(x),j=floorf(y);F u=ease(0,1,x-i),v=ease(0,1,y-j);
 return mix(mix(rnd(i,j),rnd(i+1,j),u),mix(rnd(i,j+1),rnd(i+1,j+1),u),v);
}
struct V{
 F x=0,y=0,z=0;
 V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
 V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
 V operator*(F s)const{return {x*s,y*s,z*s};}
 V operator/(F s)const{return *this*(1.f/s);}
 V& operator+=(V b){return *this=*this+b;}
};
F dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
F len(V v){return sqrtf(dot(v,v));}
V unit(V v){return v/max(1e-7f,len(v));}
V mix(V a,V b,F u){return a+(b-a)*u;}
const V up{0,1,0}, ice{.62,.80,1}, pearl{.82,.91,1}, amber{1,.53,.14}, blue{.43,.65,.98};
const V lamp{0,12.35,0};
V pol(F r,F a,F y){return {r*cosf(a),y,r*sinf(a)};}
struct Pix{V c;F z=1e6;};
struct P{F x,y,d;};
struct Line{V a,b,col;F width;};
struct Face{V a,b,c,col;};
struct Dot{V p,c;F size;};
int W,H; F scale,focus,t,light,answer;
V eye,fw,rt,ut,boat,windowPos,beam,side;
vector<Pix> img;
vector<Face> faces;
vector<Line> lines;
vector<Dot> dots;
uint32_t rng;
F random01(){return hash32(++rng);}
P project(V p){
 V q=p-eye;F z=dot(q,fw);F d=1/max(.05f,z);
 return {W*.5f+focus*d*dot(q,rt),H*.5f-focus*d*dot(q,ut),d};
}
V trans(V c,F z){F f=expf(-.0065f*max(0.f,z-4));return c*f+ice*(.109f*(1-f));}
void line(V a,V b,V c,F w=.85f){lines.push_back({a,b,c,w});}
void tri(V a,V b,V c,V color,F grain){
 V n=cross(b-a,c-a);F area=.5f*len(n);n=unit(n);
 F key=abs(dot(n,V{-.84f,.46f,-.29f}));V col=color*(.22f+.78f*key);
 faces.push_back({a,b,c,col});
 // Fixed barycentric samples. The seed and geometry order are stable frame to frame.
 int count=int(area*grain);
 for(int i=0;i<count;i++){
  F u=sqrtf(random01()),v=random01();
  V p=a*(1-u)+b*(u*(1-v))+c*(u*v);
  dots.push_back({p,col+ice*((.08f+.48f*sq(random01()))*(.32f+.68f*key)),.38f+random01()*.48f});
 }
}
void panel(V a,V b,V c,V d,V color,F grain=0){
 tri(a,b,c,color,grain);tri(a,c,d,color,grain);
}
void hoop(F y,F r,V color,F width=1,int N=64){
 for(int i=0;i<N;i++)line(pol(r,TAU*i/N,y),pol(r,TAU*(i+1)/N,y),color,width);
}
void drum(F base,F top,F r,F s,V c,F grain=0,int N=48){
 for(int i=0;i<N;i++){
  F a=TAU*i/N,b=TAU*(i+1)/N;
  panel(pol(r,a,base),pol(r,b,base),pol(s,b,top),pol(s,a,top),c,grain);
 }
}
void box(V a,V b,V col,F grain=0,F outline=.13f){
 V p[8];for(int i=0;i<8;i++)p[i]={i&1?b.x:a.x,i&2?b.y:a.y,i&4?b.z:a.z};
 for(int i=1;i<8;i*=2){
  int j=i==4?1:i*2,k=7-i-j;
  for(int n:{0,i})panel(p[n],p[n+j],p[n+j+k],p[n+k],col,grain);
  for(int n=0;n<8;n++)if(!(n&i)&&outline>0)line(p[n],p[n+i],ice*outline,.83f);
 }
}
// Perspective-correct reciprocal depth for surfaces. Clip geometry to the near plane.
F depth(V p){return dot(p-eye,fw);}
void raster(V a,V b,V c,V color){
 P A=project(a),B=project(b),C=project(c);
 int x0=max(0,(int)floorf(min({A.x,B.x,C.x}))),x1=min(W-1,(int)ceilf(max({A.x,B.x,C.x})));
 int y0=max(0,(int)floorf(min({A.y,B.y,C.y}))),y1=min(H-1,(int)ceilf(max({A.y,B.y,C.y})));
 if(x0>x1||y0>y1)return;
 F den=(B.y-C.y)*(A.x-C.x)+(C.x-B.x)*(A.y-C.y);
 if(fabsf(den)<1e-6f)return;
 F inv=1/den;
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
  F u=((B.y-C.y)*(x-C.x)+(C.x-B.x)*(y-C.y))*inv;
  F v=((C.y-A.y)*(x-C.x)+(A.x-C.x)*(y-C.y))*inv;
  F w=1-u-v;if(min({u,v,w})<-.00001f)continue;
  F z=1/(u*A.d+v*B.d+w*C.d);
  auto &q=img[y*W+x];if(z<q.z){q.z=z;q.c=trans(color,z);}
 }
}
void fill(Face f){
 V p[3]={f.a,f.b,f.c},o[5];int count=0;
 for(int i=0;i<3;i++){
  V a=p[i],b=p[(i+1)%3];F da=depth(a)-.15f,db=depth(b)-.15f;
  if(da>=0)o[count++]=a;
  if((da>=0)!=(db>=0))o[count++]=mix(a,b,da/(da-db));
 }
 for(int i=1;i<count-1;i++)raster(o[0],o[i],o[i+1],f.col);
}
void ink(Line l){
 F da=depth(l.a)-.15f,db=depth(l.b)-.15f;
 if(da<0&&db<0)return;
 if(da<0)l.a=mix(l.a,l.b,da/(da-db));
 if(db<0)l.b=mix(l.b,l.a,db/(db-da));
 P a=project(l.a),b=project(l.b);
 F dx=b.x-a.x,dy=b.y-a.y;
 F steps=ceilf(max(fabsf(dx),fabsf(dy))*1.13f)+1;
 F r=l.width*scale*.5f+.55f;
 if(max(a.x,b.x)<-r||min(a.x,b.x)>W+r||max(a.y,b.y)<-r||min(a.y,b.y)>H+r)return;
 for(int j=0;j<=int(steps);j++){
  F k=j/steps,px=a.x+dx*k,py=a.y+dy*k,z=1/mix(a.d,b.d,k);
  if(px<-r||px>=W+r||py<-r||py>=H+r)continue;
  V col=trans(l.col,z);
  for(int y=max(0,int(py-r));y<=min(H-1,int(py+r));y++)
  for(int x=max(0,int(px-r));x<=min(W-1,int(px+r));x++){
   F u=sat(r-sqrtf(sq(x-px)+sq(y-py)));if(u<=0)continue;
   auto &q=img[y*W+x];if(z>q.z+max(.007f,z*.004f))continue;
   q.c=mix(q.c,col,u);if(u>.84f)q.z=min(q.z,z);
  }
 }
}
void speck(Dot d){
 if(depth(d.p)<.16f)return;
 P p=project(d.p);F rad=scale*d.size+.34f,z=1/p.d;
 if(p.x<-rad||p.x>W+rad||p.y<-rad||p.y>H+rad)return;
 for(int y=max(0,int(p.y-rad));y<=min(H-1,int(p.y+rad));y++)
 for(int x=max(0,int(p.x-rad));x<=min(W-1,int(p.x+rad));x++){
  auto &q=img[y*W+x];if(z>q.z+z*.0032f)continue;
  F a=sat(rad-sqrtf(sq(x-p.x)+sq(y-p.y)));
  q.c+=d.c*(a*expf(-.012f*z));
 }
}

void tower(){
 // Raised breakwater and riveted cast iron pedestal.
 drum(-1,2.65f,4.45f,3.88f,ice*.065f,62,24);
 drum(2.65f,3.05f,4,4,ice*.12f,55,24);
 drum(3.05f,3.18f,4,.01f,ice*.15f,74);
 drum(3.18f,10.15f,2.32f,1.61f,ice*.16f,220);
 for(int i=0;i<14;i++){
  F r=2.32f-i*.0507f;
  hoop(3.18f+i*.498f,r+.008f,ice*(i%4?.19f:.51f),i%4?.7f:1.35f);
 }
 for(int i=0;i<24;i++){
  F a=TAU*i/24;
  line(pol(2.33f,a,3.18f),pol(1.623f,a,10.15f),ice*.26f,.9f);
  line(pol(1.74f,a,8.9f),pol(2.83f,a,10.48f),ice*.53f,2.15f);
  line(pol(1.74f,a,8.9f),pol(2.83f,a+TAU/24,10.48f),ice*.28f,1);
  line(pol(2.74f,a,10.82f),pol(2.74f,a,11.86f),pearl*.52f,1.5f);
 }
 drum(10.04f,10.48f,1.60f,2.86f,ice*.09f,84);
 drum(10.48f,10.82f,2.85f,2.85f,ice*.15f,235);
 drum(10.82f,10.84f,2.85f,.01f,ice*.14f,135);
 for(F y:{10.48f,10.63f,10.81f})hoop(y,2.87f,ice*.62f,1.18f);
 for(F y:{11.04f,11.41f,11.86f})hoop(y,2.74f,pearl*.67f,y>11.8?1.56f:.85f,96);
 drum(10.82f,11.33f,1.97f,1.97f,ice*.12f,140,16);
 drum(11.33f,11.35f,1.9f,0,ice*.19f+amber*(light*.6f));
 drum(13.61f,13.83f,2.17f,2.15f,ice*.1f,148);
 drum(13.83f,14.95f,2.14f,.30f,ice*.095f,169,16);
 drum(14.95f,15.2f,.31f,.16f,ice*.35f,66);
 line({0,15.16f,0},{0,16.25f,0},pearl*.73f,1.6f);
 line({-.48f,15.66f,0},{.48f,15.66f,0},ice*.6f,1.2f);
 for(int i=0;i<16;i++){
  F a=TAU*i/16;
  V c=ice*.38f+amber*(.18f*light);
  line(pol(2.15f,a,13.83f),pol(.3f,a,14.95f),ice*.42f,1.14f);
  panel(pol(1.92f,a-.018f,11.32f),pol(1.92f,a+.018f,11.32f),
        pol(1.92f,a+.018f,13.68f),pol(1.92f,a-.018f,13.68f),ice*.075f,50);
  line(pol(1.94f,a,11.32f),pol(1.94f,a,13.63f),c,1.45f);
  line(pol(1.94f,a-.018f,11.32f),pol(1.94f,a-.018f,13.63f),c*.68f,.8f);
  line(pol(1.91f,a,12.85f),pol(1.91f,a+TAU/16,13.59f),c*.72f,.92f);
  line(pol(1.96f,a,10.84f),pol(1.96f,a,11.33f),ice*.46f,1);
 }
 for(F y:{11.10f,11.34f,12.85f,13.58f})hoop(y,1.98f,ice*.41f+amber*(light*.34f),1.42f,16);
 hoop(13.79f,2.19f,pearl*.8f,1.46f);
 // Fresnel housing, prismatic bands and a darker base under the lens.
 drum(11.36f,11.72f,.87f,.65f,ice*.17f,80);
 for(int i=0;i<26;i++){
  F y=11.73f+.052f*i,u=(y-12.36f)/.73f;
  F radius=.55f+.32f*sqrtf(max(0.f,1-u*u));
  V c=ice*(.31f+.27f*sq(cosf(29*y)))+amber*(light*(.9f+2.8f*expf(-6*u*u)));
  hoop(y,radius,c,1.3f);
  drum(y,y+.035f,radius,radius-.036f,c*.72f,35);
 }
 for(int i=0;i<8;i++){
  F a=TAU*i/8;
  line(pol(.88f,a,11.62f),pol(.88f,a,13.10f),ice*.52f+amber*light,1.23f);
 }
 for(F y:{11.66f,11.71f,13.1f,13.13f})hoop(y,.91f,pearl*.48f+amber*light*.43f,1.25f);
 // West stairs, door and vertical conduits.
 box({-.61f,3.22f,-2.39f},{.60f,5.48f,-1.97f},ice*.032f,18,.38f);
 for(int i=0;i<11;i++)line({-.4f,4.4f+i*.062f,-2.407f},{.4f,4.4f+i*.062f,-2.407f},ice*.4f,.7f);
 for(int i=0;i<4;i++){
  F y=3.3f+i*1.53f;
  line({-1.9f,y,-3.14f},{-2.72f,y+.3f,-1.7f},ice*.3f,1.2f);
 }
 for(int i=0;i<2;i++){
  F a=-.73f+i*.19f;
  line(pol(2.55f,a,3.27f),pol(2.04f,a,10.32f),ice*.67f,1.52f);
 }
 for(int j=0;j<24;j++){
  F y=3.57f+j*.278f,r=2.55f-.51f*(y-3.27f)/7.05f;
  line(pol(r,-.73f,y),pol(r,-.54f,y),ice*.45f,.98f);
 }
}
void pier(){
 for(int i=0;i<65;i++){
  F z=-3.1f-i*.51f;
  box({-1.31f,3.02f,z-.5f},{1.31f,3.2f,z},ice*(.069f+.056f*rnd(i,17)),95,.16f);
  for(int s:{-1,1}){
   if(i%4==0){
    box({s*1.25f-.05f,-.3f,z-.065f},{s*1.25f+.05f,4.32f,z+.065f},ice*.09f,62,.37f);
    line({s*1.28f,1.75f,z},{s*1.28f,3.08f,z+1.85f},ice*.29f,1.7f);
    for(F y:{3.58f,3.94f,4.31f}){
     V start={s*1.25f,y,z};
     for(int j=1;j<=10;j++){
      F u=j*.1f;V end={s*1.25f,y-(y>4.2f?0.f:.12f)*sinf(u*PI),z-u*2.04f};
      line(start,end,ice*(y>4.2f?.63f:.32f),y>4.2f?1.76f:1);start=end;
     }
    }
   }
   line({s*1.14f,3.21f,z},{s*1.14f,3.21f,z-.51f},pearl*.37f,.79f);
  }
 }
 for(int k=0;k<3;k++){
  V begin={-1.45f+(k-1)*.4f,6.29f,-7.f},end={-1.05f+.22f*k,6.75f,-1.86f};
  V prev=begin;
  for(int i=1;i<=24;i++){
   F f=i/24.f;V next=mix(begin,end,f)-up*(sinf(PI*f)*(.58f+.11f*k));
   line(prev,next,ice*.5f,1);prev=next;
  }
 }
 for(int j=0;j<3;j++){
  F x=-1.45f,z=-7.f-j*10;
  box({x-.055f,2.64f,z-.07f},{x+.055f,6.58f,z+.07f},ice*.07f,36,.3f);
  line({x-.46f,6.27f,z},{x+.5f,6.27f,z},ice*.6f,1.7f);
  for(int k=0;k<3;k++){
   V start={x+(k-1)*.4f,6.29f,z};
   for(int i=1;i<=30;i++){
    F u=i/30.f;V end={start.x,6.29f-4*u*(1-u)*(.58f+.12f*k),z-10*u};
    line(start,end,ice*.32f,.89f);start=end;
   }
  }
 }
}
V local(F x,F y,F z=0){
 F pitch=.018f*sinf(t*1.37f), roll=.041f*sinf(t*.92f+.37f);
 F a=x*cosf(pitch)-y*sinf(pitch),b=y*cosf(pitch)+x*sinf(pitch);
 return boat+side*a+up*(b*cosf(roll)-z*sinf(roll))+cross(side,up)*(z*cosf(roll)+b*sinf(roll));
}
void ship(){
 // Hull axis runs across the viewing direction. Window and reflected light share a clock.
 V c=ice*.69f;
 // Stations: longitudinal position, half-beam, sheer height.
 F shell[][3]={{-7.35f,.025f,2.02f},{-6.5f,.91f,1.84f},{-4.3f,1.65f,1.62f},
               {-1.76f,1.85f,1.46f},{2.1f,1.82f,1.46f},{4.93f,1.64f,1.47f},{6.45f,1.21f,1.51f}};
 for(int i=0;i<6;i++){
  auto a=shell[i],b=shell[i+1];
  panel(local(a[0],a[2],-a[1]),local(b[0],b[2],-b[1]),local(b[0],b[2],b[1]),
        local(a[0],a[2],a[1]),ice*.22f+amber*(answer*.06f),31);
  for(int s:{-1,1}){
   V p=local(a[0],a[2],a[1]*s),q=local(b[0],b[2],b[1]*s);
   V l=local(a[0]*.88f,-.52f,a[1]*s*.79f),m=local(b[0]*.88f,-.52f,b[1]*s*.79f);
   panel(p,q,m,l,ice*.085f,96);line(p,q,c,1.36f);
   line(mix(p,l,.25f),mix(q,m,.25f),ice*.33f,1.1f);
   line(q,m,ice*.26f,.8f);
   line(p+up*.47f,q+up*.47f,ice*.55f,.82f);line(p,p+up*.47f,ice*.57f,.82f);
  }
 }
 panel(local(6.45f,1.51f,-1.21f),local(6.45f,1.51f,1.21f),local(5.67f,-.52f,.96f),
       local(5.67f,-.52f,-.96f),ice*.12f,48);
 auto roof=[](F a,F b,F y,F r){
  panel(local(a,y,-r),local(b,y,-r),local(b,y,r),local(a,y,r),ice*.25f+amber*(answer*.05f),23);
  line(local(a,y,r),local(b,y,r),ice*.67f,1.24f);
  for(F x:{a,b})line(local(x,y,-r),local(x,y,r),ice*.64f);
 };
 roof(-2.78f,3.19f,2.52f,1.38f);roof(-1.94f,1.92f,3.81f,1.19f);
 for(F x:{-1.61f,1.61f})panel(local(x,2.51f,-1.04f),local(x,3.79f,-1.04f),
  local(x,3.79f,1.04f),local(x,2.51f,1.04f),ice*.23f,16);
 auto rect=[](F a,F b,F y,F top,F z,V col,F edge){
  V p=local(a,y,z),q=local(b,y,z),r=local(b,top,z),s=local(a,top,z);
  panel(p,q,r,s,col,60);line(p,q,ice*edge);line(q,r,ice*edge);line(r,s,ice*edge,1.24f);line(s,p,ice*edge);
 };
 rect(-2.7f,3.1f,1.47f,2.53f,-1.29f,ice*.185f+amber*(answer*.20f),.45f);
 rect(-1.62f,1.64f,2.53f,3.78f,-1.04f,ice*.22f+amber*(answer*.38f),.55f);
 for(int i=0;i<4;i++){
  F x=-1.45f+i*.752f;
  rect(x,x+.62f,2.84f,3.52f,-1.08f,ice*.04f+amber*(answer*(i==1?5.1f:2.52f)),.29f);
 }
 line(local(-2,3.8f,-1.2f),local(2.01f,3.8f,-1.2f),pearl*.74f,1.65f);
 for(int i=0;i<4;i++){
  F x=3.52f+i*.65f;
  rect(x,x+.48f,1.51f,2.16f,-.96f,ice*.095f,.32f);
 }
 for(F x:{-5.36f,2.42f}){
  F h=x<0?4.68f:6.61f;
  line(local(x,1.55f),local(x,h),ice*.65f,1.73f);
  line(local(x-.81f,h-.84f),local(x+.75f,h-.84f),ice*.72f,1);
  line(local(x,h-.5f),local(x+2,1.72f),ice*.41f,.88f);
  line(local(x,h-.2f),local(x-1.82f,1.74f),ice*.33f,.86f);
 }
 line(local(-5.36f,4.59f),local(2.42f,6.48f),ice*.43f,.76f);
 line(local(2.42f,6.48f),local(5.78f,1.7f),ice*.4f,.78f);
 for(int j=0;j<8;j++)line(local(-4.2f+j*1.29f,1,-1.79f),local(-3.93f+j*1.29f,1,-1.79f),ice*.39f,1.15f);
}

F seaY(F x,F z){
 return .109f*sinf(.39f*x+.62f*z+t*1.13f)+.054f*sinf(1.17f*x-.57f*z-t*1.54f)
       +.027f*sinf(1.2f*x+2.1f*z-t*2.24f);
}
V sky(V r){
 F yaw=atan2f(r.x,r.z),alt=r.y;
 F haze=expf(-3.9f*max(0.f,alt));
 F cloud=noise(yaw*4+.046f*t,alt*10)+.56f*noise(yaw*14+.07f*t,alt*23)
        +.19f*noise(yaw*53+.08f*t,alt*80);
 F mist=expf(-11*fabsf(alt-.045f));
 F fire=sq(sat(1-fabsf(yaw-.50f)*.85f));
 V c=ice*((.012f+.19f*sq(haze))*(.27f+.68f*cloud)) + pearl*(mist*(.13f+.17f*fire));
 // Stable angular coordinates for ice crystals above the horizon.
 F sx=yaw*37,sy=alt*37;int ix=floorf(sx),iy=floorf(sy);
 F dist=sq(frac(sx)-rnd(ix,iy,5))+sq(frac(sy)-rnd(ix,iy,6));
 if(dist<.007f)c+=pearl*(sq(rnd(ix,iy,7))*expf(-dist*510)*ease(.045f,.18f,alt));
 for(int k=0;k<3;k++){
  F h=(.105f-.028f*k)*(.14f+noise(yaw*6.1f+k*14.3f,0)+.32f*noise(yaw*27,k)
         +.09f*noise(yaw*97,k)-.5f*fire);
  if(alt<h)c=ice*(.036f+.062f*(2-k)+.052f*noise(32*yaw,12*alt)+.04f*mist);
  c+=pearl*(expf(-fabsf(alt-h)*230.f)*(.026f+.045f*cloud));
 }
 F bank=noise(yaw*5+t*.038f,alt*79)+.44f*noise(yaw*37+t*.091f,alt*113);
 return c+pearl*(.102f*expf(-68*fabsf(alt))+.085f*bank*mist*fire);
}
V sea(V r,F &z){
 F dist=-eye.y/min(-.0001f,r.y);V p=eye+r*dist;
 if(dist<130){
  F h=seaY(p.x,p.z)*ease(130,72,dist);
  dist=(h-eye.y)/r.y;p=eye+r*dist;
 }
 z=dist*dot(r,fw);
 // Crossing swells modulate short ripples at different speeds and scales.
 F u=.39f*p.x+.62f*p.z+t*1.13f, v=1.17f*p.x-.57f*p.z-t*1.54f;
 F swell=noise(.29f*p.x+.37f*t,.32f*p.z-.16f*t);
 F drift=noise(.82f*p.x+.15f*t,.91f*p.z-.54f*t);
 F sx=p.x*1.32f+p.z*1.51f+drift*1.1f+swell*3.7f-t*.95f;
 F sy=p.z*2.04f-p.x*.6f+sinf(u)*.71f+t*.56f;
 F ripple=noise(sx*1.85f,sy*3.23f);
 F detail=noise(sx*3.33f+t*.62f,sy*7.56f+drift);
 F wave=.15f*cosf(u)+.14f*cosf(v)+.17f*cosf(sx*2.4f-1.14f*t)
        +.46f*(swell-.5f)+.62f*(drift-.5f)+.72f*(ripple-.5f)+.49f*(detail-.5f);
 F night=.088f+.11f*wave+.038f*sinf(v+swell*3.2f);
 F froth=ease(.34f,.74f,wave);
 F shoreline=ease(64,255,dist);
 F along=dot(p-windowPos,side);
 F stripe=expf(-sq((r.x-.365f+.05f*(ripple-.5f))/.155f));
 V c=ice*(max(.017f,night)*(.60f+.25f*shoreline)+.145f*froth);
 c+=pearl*stripe*(.035f+.25f*froth+.23f*ease(.67f,.81f,detail)*ease(.48f,.9f,drift));
 c+=ice*(sq(ease(.34f,.92f,wave))*.21f*ease(180,80,dist));
 F mirror=abs(dot(r,side)-dot(unit(windowPos-eye),side));
 if(t>=7.5f){
  F sep=dot(p-boat,cross(side,up));
  F refl=expf(-sq((mirror+.007f*wave)*43.f)-sq((sep+5)*.088f))*ease(.5f,-1,sep);
  c=c*mix(1,.37f,expf(-sq(along*.17f)-sq(sep*.33f)));
  c+=amber*(answer*refl*(.09f+2.3f*sq(ease(.04f,.58f,wave))));
  c+=ice*(ease(1.1f,0.f,fabsf(sep+.5f))*.42f*ease(7.8f,4.5f,fabsf(along))*ease(-.42f,.54f,wave));
 }
 F axis=dot(p-lamp,beam);
 if(light>0&&axis>0){
  F spread=2.8f+axis*.11f;
  F rr=len(p-lamp-beam*axis)/spread;
  c+=amber*(light*expf(-rr*rr-sq(axis*.011f))*(.023f+.2f*froth));
 }
 return mix(c,ice*.19f,shoreline);
}
void beamFog(V r,Pix &q){
 if(light<=0)return;
 // A closest-point estimate becomes singular looking along the beam.
 // Integrate over the visible segment of each camera ray in that shot.
 V orig=lamp-eye;F a=dot(r,beam),b=dot(r,orig),c=dot(beam,orig);
 F limit=min(98.f,q.z/max(.001f,dot(r,fw)));
 if(t>=7.5f){
  if(a<.77f)return;
  F total=0.f;
  for(int i=0;i<14;i++){
   F d=limit*(i+.5f)/14;
   F axial=d*a-c;
   F r2=max(.0f,d*(d-2*b)+dot(orig,orig)-sq(axial));
   F width=.39f+axial*.057f;
   F q2=r2/(width*width);
   if(q2<16.f)total+=expf(-q2*.58f-d*.028f)*ease(0,2,d);
  }
  q.c+=V{1,.74f,.41f}*(light*total*limit*(.021f/14)*ease(.77f,.92f,a));
 }else{
  F axis=clamp((a*b-c)/max(.0001f,1-a*a),.95f,98.f);
  F d=clamp(b+a*axis,.01f,limit);
  axis=clamp(a*d-c,.95f,98.f);
  V p=r*d-orig;
  F w=.48f+.054f*axis;
  F fall=dot(p-beam*axis,p-beam*axis)/(w*w);
  if(fall>12)return;
  F scatter=(expf(-fall*.5f)*.15f+expf(-fall*1.8f)*.35f)
             *ease(0.f,1.7f,d)*ease(.0f,1.55f,axis)*ease(0.f,.65f,limit-d+.05f);
  q.c+=V{1,.75f,.38f}*(scatter*light*expf(-axis*.018f)*(.66f+.36f*noise(p.x*.35f+.25f*t,p.z*.35f)));
 }
}
void draw(int frame,bool reply,vector<unsigned char>& bytes){
 t=(frame+.5f)/24.f;light=ease(4.94f,5.64f,t);
 answer=reply?ease(9.21f,9.53f,t):0;
 side=unit({.72f,0,-.68f});
 boat=V{36,.095f+.084f*sinf(1.43f*t),38}+side*(.34f*(9-t));
 windowPos=local(-.1f,3.18f,-1.09f);
 F az=mix(1.44f,.53f,ease(5.14f,9.81f,t));
 beam=unit({sinf(az),-.174f,cosf(az)});
 V target;
 if(t<4){
  eye={.43f-.16f*t,4.77f+.035f*t,-34+2.12f*t};
  target={1.94f,8.13f,0};focus=820*scale;
 }else if(t<7.5f){
  F a=-1.06f+.135f*(t-4);
  eye=pol(11.05f-.37f*(t-4),a,11.10f+.54f*(t-4));
  target={.77f,12.24f,.52f};focus=990*scale;
 }else{
  eye={2.09f,12.63f+.068f*(t-7.5f),.47f+.12f*(t-7.5f)};
  target=boat-side*(9.15f-1.32f*(t-7.5f))+up*5.42f;focus=1030*scale;
 }
 fw=unit(target-eye);rt=unit(cross(up,fw));ut=cross(fw,rt);
 faces.clear();lines.clear();dots.clear();rng=101;
 tower();pier();ship();
 #pragma omp parallel for schedule(static)
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  auto &p=img[y*W+x];V r=unit(fw+rt*((x-W*.5f)/focus)+ut*((H*.5f-y)/focus));
  p.z=1e6;p.c=r.y<-.001f?sea(r,p.z):sky(r);
 }
 for(const auto &f:faces)fill(f);
 for(const auto &s:dots)speck(s);
 for(const auto &l:lines)ink(l);
 P src=project(lamp),win=project(windowPos);
 #pragma omp parallel for schedule(static)
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  auto &p=img[y*W+x];F nx=(x-W*.5f)/focus,ny=(H*.5f-y)/focus;
  V r=unit(fw+rt*nx+ut*ny);beamFog(r,p);
  if(light>0&&depth(lamp)>0){
   F dx=(x-src.x)/scale,dy=(y-src.y)/scale;
   F rr=dx*dx+dy*dy,fall=expf(-sqrtf(rr)/90);
   F g=2.2f*expf(-rr/1860)+.62f*fall+.51f*expf(-sq(dy*.34f)-fabsf(dx)/168);
   F cover=p.z<depth(lamp)-1.21f?.14f:1;
   p.c+=amber*(light*g*cover);
  }
  if(answer>0&&depth(windowPos)>0){
   F dx=(x-win.x)/scale,dy=(y-win.y)/scale;F rr=dx*dx+dy*dy;
   p.c+=amber*(answer*(.17f*expf(-rr/1830)+.27f*expf(-sq(dx*.039f)-sq(dy*.115f))));
  }
  F vignette=1-.36f*sat(.87f*sq(nx*1.62f)+.68f*sq(ny*2.63f));
  F grit=(rnd(x,y,10)-.5f)*.018f;
  auto encode=[=](F val){
   F u=max(0.f,val*vignette*1.23f);
   u=(u*(1+.21f*u))/(1+.97f*u);
   return (unsigned char)clamp(int(255*(u+grit)+.5f),0,255);
  };
  int i=(y*W+x)*3;
  bytes[i]=encode(p.c.x);bytes[i+1]=encode(p.c.y);bytes[i+2]=encode(p.c.z);
 }
}
int main(int argc,char**argv){
 if(argc<3||argc>5)return 2;
 int start=atoi(argv[1]),stop=atoi(argv[2]);W=argc>=4?atoi(argv[3]):1280;
 if(start<0||start>=stop||stop>288||W<320||W>3840||W%32!=0)return 2;
 H=W*15/32;scale=W/1280.f;
 #ifdef _WIN32
 _setmode(_fileno(stdout),_O_BINARY);
 #endif
 img.resize(W*H);vector<unsigned char> bytes(W*H*3);
 for(int n=start;n<stop;n++){
  draw(n,argc<5||string(argv[4])!="no-reply",bytes);
  if(fwrite(bytes.data(),1,bytes.size(),stdout)!=bytes.size())return 1;
 }
 return 0;
}
