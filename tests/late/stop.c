// stop LIBRARY [long]   With `long` only that a stop forgets all of a delay of any length.
// A late plug-in, switched off, in a host that stops, loses its input and
// changes the rate. Nothing old may come out, and the number told is the one that holds.
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../abi.h"
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
enum {N=64,MOST=512};
static double sent;static U control=102;static I offset;static int size=N;
static I no_query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U one(void *p){(void)p;return 1;}
static U which(void *p){(void)p;return control;}
static I count(void *p){(void)p;return 1;}
static I point(void *p,I i,I *at,double *v){(void)p;if(i)return INVALID;*at=offset;*v=sent;return OK;}
static const Queue queue_table={no_query,one,one,which,count,point,NULL};
static struct {const void *vt;} queue={&queue_table};
static void *lane(void *p,I i){(void)p;return i?NULL:(void *)&queue;}
static const Changes changes_table={no_query,one,one,count,lane,NULL};
static struct {const void *vt;} changes={&changes_table};
static float left[MOST],right[MOST],from[2][MOST];
// One block of equal frames, or none coming in at all. Bypass changes with it if `bypass` is not -1.
static int send(void *p,int fed,int changed){
    float *to[2]={left,right},*in[2]={from[0],from[1]};
    for(int i=0;i<size;i++)left[i]=right[i]=9;
    Audio a={.channels=2,.f=in},b={.channels=2,.f=to};
    Block d={.bits=0,.n=size,.ni=fed,.no=1,.in=fed?&a:NULL,.out=&b};
    if(changed)d.changes=&changes;
    return VT(Processor,p)->process(p,&d)==OK;
}
static int block(void *p,int fed,float x,int bypass){
    for(int i=0;i<size;i++)from[0][i]=from[1][i]=x;
    control=102;offset=0;sent=bypass;
    return send(p,fed,bypass>=0);
}
static void noise(void){static U x=1;for(int k=0;k<2;k++)for(int i=0;i<size;i++){x^=x<<13;x^=x>>17;x^=x<<5;from[k][i]=(float)(x>>9)/(1<<25);}}
// A host that breaks a rule gets a refusal, and nothing of that block is heard or kept: a twin
// that never saw it sounds the same from then on. Switched on, in the middle of the fade, switched off.
static int refusals(void *f,ID cid){
    static const struct {U id;I at;double value;} bad[]={{100,0,2},{102,-1,1},{102,-1,0},{102,1<<20,1},{102,0,2},{102,0,-1},{102,0,NAN},{102,0,INFINITY}};
    void *c[2],*p[2];Setup s={.max=MOST,.rate=48000};
    for(int k=0;k<2;k++){
        EXPECT(VT(Factory,f)->create(f,cid,componentID,&c[k])==OK && VT(Component,c[k])->init(c[k],NULL)==OK && VT(Component,c[k])->query(c[k],processorID,&p[k])==OK);
        VT(Component,c[k])->activate(c[k],0,0,0,1);VT(Component,c[k])->activate(c[k],0,1,0,1);
        EXPECT(VT(Processor,p[k])->setup(p[k],&s)==OK && VT(Component,c[k])->active(c[k],1)==OK && VT(Processor,p[k])->start(p[k],1)==OK);
    }
    static const int sizes[]={64,300,156,1,512,17};
    for(int turn=0;turn<96;turn++){
        size=sizes[turn%6];
        noise();float keep[2][MOST];memcpy(keep,from,sizeof keep);
        int b=turn%8;
        control=bad[b].id;offset=bad[b].at==1<<20?size:bad[b].at;sent=bad[b].value;
        if(send(p[0],1,1)){printf("FAIL a change of control %u at %d of %d to %g is taken\n",control,offset,size,sent);return 1;}
        noise();
        // Every third block throws the switch, so that some refusals fall into a fade.
        int changed=turn%3==0;control=102;offset=size/2;sent=turn%2;
        EXPECT(send(p[0],1,changed));float one[2][MOST];memcpy(one[0],left,sizeof left);memcpy(one[1],right,sizeof right);
        EXPECT(send(p[1],1,changed));
        for(int i=0;i<size;i++)if(one[0][i]!=left[i]||one[1][i]!=right[i]){printf("FAIL a refused block is heard later: block %d, sample %d, %g and not %g\n",turn,i,one[0][i],left[i]);return 1;}
    }
    for(int k=0;k<2;k++){VT(Processor,p[k])->start(p[k],0);VT(Component,c[k])->active(c[k],0);EXPECT(VT(Component,c[k])->term(c[k])==OK);VT(Processor,p[k])->release(p[k]);VT(Component,c[k])->release(c[k]);}
    size=N;
    return 0;
}
static int all(float x){for(int i=0;i<N;i++)if(left[i]!=x||right[i]!=x)return 0;return 1;}
// Sound for longer than the delay, a stop, and then silence for longer than the delay: nothing old.
static int forgets(void *f,ID cid){
    static const double rates[]={44100,48000,96000};
    for(int k=0;k<3;k++){
        void *c,*p;Setup s={.max=N,.rate=rates[k]};
        EXPECT(VT(Factory,f)->create(f,cid,componentID,&c)==OK && VT(Component,c)->init(c,NULL)==OK && VT(Component,c)->query(c,processorID,&p)==OK);
        VT(Component,c)->activate(c,0,0,0,1);VT(Component,c)->activate(c,0,1,0,1);
        EXPECT(VT(Processor,p)->setup(p,&s)==OK && VT(Component,c)->active(c,1)==OK && VT(Processor,p)->start(p,1)==OK);
        int blocks=(int)VT(Processor,p)->latency(p)/N+4;
        // Switched off and switched on: the kit's own memory, then the plug-in's.
        for(int off=1;off>=0;off--){
            for(int i=0;i<blocks;i++)EXPECT(block(p,1,0.5f,i?-1:off));
            EXPECT(left[N-1]>0.4f);
            EXPECT(VT(Processor,p)->start(p,0)==OK && VT(Processor,p)->start(p,1)==OK);
            for(int i=0;i<blocks;i++){EXPECT(block(p,1,0,-1));for(int j=0;j<N;j++)if(left[j]!=0||right[j]!=0){printf("FAIL old sound after a stop: %g Hz, sample %d is %g\n",rates[k],i*N+j,left[j]);return 1;}}
        }
        VT(Processor,p)->start(p,0);VT(Component,c)->active(c,0);EXPECT(VT(Component,c)->term(c)==OK);
        VT(Processor,p)->release(p);VT(Component,c)->release(c);
    }
    puts("ok a stop forgets the whole delay, however long it is");
    return 0;
}
int main(int n,char **args){
    if(n!=2&&n!=3)return 2;
    void *lib=dlopen(args[1],RTLD_NOW|RTLD_LOCAL);
    if(!lib){fprintf(stderr,"%s\n",dlerror());return 2;}
    void *(*make)(void)=(void *(*)(void))dlsym(lib,"GetPluginFactory");
    if(!make)return 2;
    void *f=make(),*c=NULL,*p=NULL;Class a;
    if(!f||VT(Factory,f)->get(f,0,&a)!=OK||VT(Factory,f)->create(f,a.cid,componentID,&c)!=OK)return 2;
    if(forgets(f,a.cid))return 1;
    if(n==3)return 0;
    EXPECT(VT(Component,c)->init(c,NULL)==OK && VT(Component,c)->query(c,processorID,&p)==OK);
    VT(Component,c)->activate(c,0,0,0,1);VT(Component,c)->activate(c,0,1,0,1);
    Setup s={.max=N,.rate=48000};
    EXPECT(VT(Processor,p)->setup(p,&s)==OK && VT(Processor,p)->latency(p)==156);
    EXPECT(VT(Component,c)->active(c,1)==OK && VT(Processor,p)->start(p,1)==OK);
    // Switched off while it stands still, then sound.
    EXPECT(block(p,1,0.5f,1) && all(0));
    for(int i=0;i<4;i++)EXPECT(block(p,1,0.5f,-1));
    EXPECT(all(0.5f));
    // The input goes away: what is on its way still comes, then silence and nothing old.
    for(int i=0;i<3;i++)EXPECT(block(p,0,0,-1));
    EXPECT(left[156-128-1]==0.5f && left[156-128]==0 && left[N-1]==0);
    EXPECT(block(p,0,0,-1) && all(0));
    // Stopped and started with sound under way: it is forgotten, and Bypass is still on.
    for(int i=0;i<4;i++)EXPECT(block(p,1,0.5f,-1));
    EXPECT(VT(Processor,p)->start(p,0)==OK && VT(Processor,p)->start(p,1)==OK);
    for(int i=0;i<4;i++)EXPECT(block(p,1,0,-1) && all(0));
    for(int i=0;i<4;i++)EXPECT(block(p,1,0.25f,-1));
    EXPECT(all(0.25f));
    // Another rate, another number, and nothing of the old rate.
    EXPECT(VT(Processor,p)->start(p,0)==OK && VT(Component,c)->active(c,0)==OK);
    s.rate=96000;
    EXPECT(VT(Processor,p)->setup(p,&s)==OK && VT(Processor,p)->latency(p)==204);
    EXPECT(VT(Component,c)->active(c,1)==OK && VT(Processor,p)->start(p,1)==OK && VT(Processor,p)->latency(p)==204);
    for(int i=0;i<3;i++)EXPECT(block(p,1,0.5f,-1) && all(0));
    EXPECT(block(p,1,0.5f,-1) && left[204-192-1]==0 && left[204-192]==0.5f);
    VT(Processor,p)->start(p,0);VT(Component,c)->active(c,0);
    EXPECT(VT(Component,c)->term(c)==OK);
    VT(Processor,p)->release(p);VT(Component,c)->release(c);
    if(refusals(f,a.cid))return 1;
    VT(Factory,f)->release(f);
    puts("ok a refused block leaves nothing behind: 96 of them, a twin without them sounds the same");
    puts("ok stopped, without input and at another rate: nothing old comes out");
    return 0;
}
