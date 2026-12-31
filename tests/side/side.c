// side LISTENER DUCKER   The second input as music programs really send it: connected, not
// connected, fewer inputs than named, no channels, one channel, silent, damaged.
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../abi.h"
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#define CHECK(x,...) do{if(!(x)){printf("FAIL ");printf(__VA_ARGS__);puts("");return 1;}}while(0)
enum {MOST=512};
typedef struct {void *f,*c,*p;} Plug;
static int open_it(const char *path,Plug *g){
    void *lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);
    if(!lib){fprintf(stderr,"%s\n",dlerror());return 1;}
    void *(*make)(void)=(void *(*)(void))dlsym(lib,"GetPluginFactory");Class a;
    if(!make||!(g->f=make()))return 1;
    EXPECT(VT(Factory,g->f)->get(g->f,0,&a)==OK && VT(Factory,g->f)->create(g->f,a.cid,componentID,&g->c)==OK);
    EXPECT(VT(Component,g->c)->init(g->c,NULL)==OK && VT(Component,g->c)->query(g->c,processorID,&g->p)==OK);
    return 0;
}
static void close_it(Plug *g){VT(Component,g->c)->term(g->c);VT(Processor,g->p)->release(g->p);VT(Component,g->c)->release(g->c);VT(Factory,g->f)->release(g->f);}
static int start(Plug *g,int bits,Byte side){
    Setup s={.bits=bits,.max=MOST,.rate=48000};
    VT(Component,g->c)->activate(g->c,0,0,0,1);VT(Component,g->c)->activate(g->c,0,1,0,1);
    EXPECT(VT(Component,g->c)->activate(g->c,0,0,1,side)==OK);
    EXPECT(VT(Processor,g->p)->setup(g->p,&s)==OK && VT(Component,g->c)->active(g->c,1)==OK && VT(Processor,g->p)->start(g->p,1)==OK);
    return 0;
}
static void stop(Plug *g){VT(Processor,g->p)->start(g->p,0);VT(Component,g->c)->active(g->c,0);}
static float main_in[2][MOST],other[2][MOST],out[2][MOST];
static double wide_main[2][MOST],wide_other[2][MOST],wide_out[2][MOST];
static void noise(float (*to)[MOST]){static U x=1;for(int k=0;k<2;k++)for(int i=0;i<MOST;i++){x^=x<<13;x^=x>>17;x^=x<<5;to[k][i]=(float)(x>>8)/(1<<24)-.5f;}}
// One block. ni inputs, the second with so many channels.
static I send(Plug *g,int n,int ni,int channels,uint64_t silent,int no_list,int own){
    float *m[2]={main_in[0],main_in[1]},*s[2]={other[0],channels<2?NULL:other[1]},*o[2]={out[0],out[1]};
    Audio in[2]={{.channels=own,.f=m},{.channels=channels,.silent=silent,.f=no_list?NULL:s}},to={.channels=own,.f=o};
    Block d={.n=n,.ni=ni,.no=1,.in=in,.out=&to};
    memset(out,0,sizeof out);
    return VT(Processor,g->p)->process(g->p,&d);
}
static int is(int n,int own,float l,float r){for(int i=0;i<n;i++)if(out[0][i]!=l||(own==2&&out[1][i]!=r))return 0;return 1;}
static int hears(int n,int right){for(int i=0;i<n;i++)if(out[0][i]!=other[0][i]||out[1][i]!=other[right][i])return 0;return 1;}
static int listener(const char *path){
    Plug g;if(open_it(path,&g))return 1;
    const Component *c=VT(Component,g.c);const Processor *p=VT(Processor,g.p);
    // Two inputs. The first is on from the start, the second only when the host wants it.
    CHECK(c->count(g.c,0,0)==2 && c->count(g.c,0,1)==1,"it has %d inputs and %d outputs, not 2 and 1",c->count(g.c,0,0),c->count(g.c,0,1));
    Bus b;W want[128]={0};ov3_wide(want,"Sidechain");
    EXPECT(c->bus(g.c,0,0,0,&b)==OK && b.type==0 && b.flags==1 && b.channels==2);
    EXPECT(c->bus(g.c,0,0,1,&b)==OK && b.type==1 && b.flags==0 && b.channels==2);
    CHECK(!memcmp(b.name,want,20),"the second input is not called Sidechain");
    EXPECT(c->bus(g.c,0,0,2,&b)!=OK && c->activate(g.c,0,0,2,1)!=OK);
    noise(main_in);noise(other);
    if(start(&g,0,0))return 1;
    EXPECT(send(&g,64,2,2,0,0,2)==OK);CHECK(is(64,2,7,-7),"it hears an input that the host has not turned on");
    stop(&g);if(start(&g,0,1))return 1;
    static const int sizes[]={64,1,512,17,333};
    for(int k=0;k<20;k++){
        noise(other);int n=sizes[k%5];
        EXPECT(send(&g,n,2,2,0,0,2)==OK);CHECK(hears(n,1),"it does not hear the second input, block %d",k);
        noise(other);EXPECT(send(&g,n,2,1,0,0,2)==OK);CHECK(hears(n,0),"one channel is not given on both sides");
        // Connected and silent is something else than not connected. The buffers may hold anything then.
        EXPECT(send(&g,n,2,2,3,0,2)==OK);CHECK(is(n,2,0,0),"a silent input is not silence");
        EXPECT(send(&g,n,1,0,0,0,2)==OK);CHECK(is(n,2,7,-7),"a host that sends one input only: it hears something old");
        EXPECT(send(&g,n,2,0,0,0,2)==OK);CHECK(is(n,2,7,-7),"no channels: it hears something old");
        EXPECT(send(&g,n,2,2,0,1,2)==OK);CHECK(is(n,2,7,-7),"no buffers: it hears something old");
    }
    // What is no number, or far too loud to be a sound, does not get in.
    noise(other);other[0][3]=NAN;other[1][5]=INFINITY;other[0][7]=1e9f;
    EXPECT(send(&g,64,2,2,0,0,2)==OK);CHECK(out[0][3]==0 && out[1][5]==0 && out[0][7]==0 && out[0][4]==other[0][4],"what is no number, or no possible level, gets in");
    // Values sent while nothing sounds, and a block of no frames.
    Block none={0};EXPECT(p->process(g.p,&none)==OK);
    stop(&g);
    // A plug-in on one channel with the second input on two, and the other way round; and a host that names the first input only.
    Layout in[2]={MONO,STEREO},o=MONO,got;
    EXPECT(p->set(g.p,in,2,&o,1)==OK && p->get(g.p,0,0,&got)==OK && got==MONO && p->get(g.p,0,1,&got)==OK && got==STEREO);
    noise(other);if(start(&g,0,1))return 1;
    EXPECT(send(&g,64,2,2,0,0,1)==OK);
    for(int i=0;i<64;i++)CHECK(fabsf(out[0][i]-(other[0][i]+other[1][i])/2)<1e-6f,"one channel out: sample %d is %g",i,out[0][i]);
    stop(&g);
    in[0]=STEREO;in[1]=MONO;o=STEREO;
    EXPECT(p->set(g.p,in,2,&o,1)==OK && p->get(g.p,0,1,&got)==OK && got==MONO);
    EXPECT(p->set(g.p,in,1,&o,1)==OK && p->get(g.p,0,1,&got)==OK && got==MONO);
    EXPECT(p->set(g.p,in,0,&o,1)!=OK && p->set(g.p,in,3,&o,1)!=OK);
    in[1]=STEREO|1<<2;EXPECT(p->set(g.p,in,2,&o,1)!=OK && p->get(g.p,0,1,&got)==OK && got==MONO);
    // 64-bit samples.
    if(start(&g,1,1))return 1;
    double *m[2]={wide_main[0],wide_main[1]},*s[2]={wide_other[0],wide_other[1]},*w[2]={wide_out[0],wide_out[1]};
    for(int i=0;i<MOST;i++){wide_other[0][i]=i/1024.0;wide_other[1][i]=-i/2048.0;}
    Audio both[2]={{.channels=2,.d=m},{.channels=2,.d=s}},to={.channels=2,.d=w};
    Block d={.bits=1,.n=100,.ni=2,.no=1,.in=both,.out=&to};
    EXPECT(p->process(g.p,&d)==OK);
    for(int i=0;i<100;i++)CHECK(wide_out[0][i]==i/1024.0 && wide_out[1][i]==-i/2048.0,"64 bit: sample %d",i);
    stop(&g);close_it(&g);
    puts("ok the second input arrives sample for sample, 32 and 64 bit, one channel and two");
    puts("ok not turned on, not sent, without channels or buffers, silent, damaged: nothing old, no refusal");
    return 0;
}
static float level(int n){float most=0;for(int i=n/2;i<n;i++)most=fmaxf(most,fabsf(out[0][i]));return most;}
static int ducker(const char *path){
    Plug g;if(open_it(path,&g)||start(&g,0,1))return 1;
    for(int i=0;i<MOST;i++)main_in[0][i]=main_in[1][i]=.5f;
    memset(other,0,sizeof other);
    EXPECT(send(&g,MOST,1,0,0,0,2)==OK);CHECK(is(MOST,2,.5f,.5f),"with nothing connected the ducker changes the sound");
    EXPECT(send(&g,MOST,2,2,0,0,2)==OK);CHECK(is(MOST,2,.5f,.5f),"with silence connected the ducker changes the sound");
    for(int i=0;i<MOST;i++)other[0][i]=other[1][i]=i%2?.9f:-.9f;
    for(int k=0;k<8;k++)EXPECT(send(&g,MOST,2,2,0,0,2)==OK);
    float quiet=level(MOST);CHECK(quiet>.09f && quiet<.11f,"beside a loud track the ducker leaves %g of 0.5, not a fifth",quiet);
    for(int k=0;k<200;k++)EXPECT(send(&g,MOST,2,2,3,0,2)==OK);
    CHECK(level(MOST)>.499f,"after the loud track the ducker does not come back: %g",level(MOST));
    stop(&g);close_it(&g);
    puts("ok the ducker goes down to a fifth beside a loud track, comes back, and without one changes nothing");
    return 0;
}
int main(int n,char **args){return n!=3?2:listener(args[1])||ducker(args[2]);}
