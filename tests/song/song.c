// song PLUGIN   What a music program says of the song, and what it leaves out or gets wrong.
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../abi.h"
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#define CHECK(x,...) do{if(!(x)){printf("FAIL ");printf(__VA_ARGS__);puts("");return 1;}}while(0)
enum {N=256,PLAYS=1<<1,RECORDS=1<<3,BEAT=1<<9,TEMPO=1<<10,BAR=1<<11,METER=1<<13,ALL=PLAYS|BEAT|TEMPO|BAR|METER};
enum {SAY_BEAT,SAY_TEMPO,SAY_BAR,SAY_METER,SAY_PLAYS};
GUID(requirementsID,0x2a654303,0xef764e3d,0x95b5fe83,0x730ef6d0);
static double sent;
static I no_query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U one(void *p){(void)p;return 1;}
static U which(void *p){(void)p;return 100;}
static I count(void *p){(void)p;return 1;}
static I point(void *p,I i,I *at,double *v){(void)p;if(i)return INVALID;*at=0;*v=sent;return OK;}
static const Queue queue_table={no_query,one,one,which,count,point,NULL};
static struct {const void *vt;} queue={&queue_table};
static void *lane(void *p,I i){(void)p;return i?NULL:(void *)&queue;}
static const Changes changes_table={no_query,one,one,count,lane,NULL};
static struct {const void *vt;} changes={&changes_table};
static float out[2][N];
static void *plug;
static I ask(int what,int n,Context *song){
    static float quiet[N];float *i[2]={quiet,quiet},*o[2]={out[0],out[1]};
    Audio in={.channels=2,.f=i},to={.channels=2,.f=o};
    // The knob glides to a new value in the kit, so the first block after a turn is thrown away.
    Block d={.n=N,.ni=1,.no=1,.in=&in,.out=&to,.changes=&changes,.context=song};
    sent=what/4.;if(VT(Processor,plug)->process(plug,&d)!=OK)return NO;
    d.changes=NULL;d.n=n;
    return VT(Processor,plug)->process(plug,&d);
}
static int says(int n,double value,int said){for(int i=0;i<n;i++)if(out[0][i]!=(float)value||out[1][i]!=said)return 0;return 1;}
int main(int count_args,char **args){
    if(count_args!=2)return 2;
    void *lib=dlopen(args[1],RTLD_NOW|RTLD_LOCAL);if(!lib){fprintf(stderr,"%s\n",dlerror());return 2;}
    void *(*make)(void)=(void *(*)(void))dlsym(lib,"GetPluginFactory");Class a;void *f=make?make():NULL,*c;
    if(!f)return 2;
    EXPECT(VT(Factory,f)->get(f,0,&a)==OK && VT(Factory,f)->create(f,a.cid,componentID,&c)==OK && VT(Component,c)->init(c,NULL)==OK && VT(Component,c)->query(c,processorID,&plug)==OK);
    // A host may leave out whatever nobody asked for.
    struct {UNKNOWN;U (*wanted)(void *);} **needs;
    EXPECT(VT(Component,c)->query(c,requirementsID,(void **)&needs)==OK);
    U wanted=(*needs)->wanted(needs);(*needs)->release(needs);
    CHECK((wanted&(1<<2|1<<3|1<<6|1<<7|1<<10))==(1<<2|1<<3|1<<6|1<<7|1<<10),"it asks the host only for %x",wanted);
    VT(Component,c)->activate(c,0,0,0,1);VT(Component,c)->activate(c,0,1,0,1);
    for(int mode=0;mode<=2;mode+=2){ // playing, and an export
        Setup s={.mode=mode,.max=N,.rate=48000};
        EXPECT(VT(Processor,plug)->setup(plug,&s)==OK && VT(Component,c)->active(c,1)==OK && VT(Processor,plug)->start(plug,1)==OK);
        Context x={.flags=ALL,.rate=48000,.frame=4800,.quarter=1.5,.bar=-4,.bpm=90,.beats=7,.denominator=8};
        // The beat moves on with every sample, from the number of this very block.
        for(int k=0;k<4;k++){
            x.quarter=1.5+k*3;x.bpm=k==2?180:90; // another tempo, and each block is a jump, as in a loop
            EXPECT(ask(SAY_BEAT,N,&x)==OK);
            for(int i=0;i<N;i++)CHECK(out[0][i]==(float)(x.quarter+i*x.bpm/(60*48000.)) && out[1][i]==1,"block %d, sample %d: beat %.9g",k,i,out[0][i]);
        }
        x.quarter=2;x.bpm=90;
        EXPECT(ask(SAY_TEMPO,N,&x)==OK);CHECK(says(N,90,1),"the tempo is %g",out[0][0]);
        EXPECT(ask(SAY_BAR,N,&x)==OK);CHECK(says(N,-4,1),"the bar began at %g",out[0][0]);
        EXPECT(ask(SAY_METER,N,&x)==OK);CHECK(says(N,708,1),"the meter is %g",out[0][0]);
        EXPECT(ask(SAY_PLAYS,N,&x)==OK);CHECK(says(N,0,1),"it does not play");
        // The song stands while sound goes on: the place stays, and is still told.
        x.flags=ALL&~PLAYS;
        EXPECT(ask(SAY_BEAT,N,&x)==OK);CHECK(says(N,2,1),"a song that stands moves on: %g at the end",out[0][N-1]);
        EXPECT(ask(SAY_PLAYS,N,&x)==OK);CHECK(says(N,0,0),"a song that stands plays");
        // Only what was said. The numbers in the other fields may be anything.
        x.flags=PLAYS|TEMPO;
        CHECK(ask(SAY_BEAT,N,&x)==OK&&says(N,0,0),"a beat nobody told: %g",out[0][0]);
        CHECK(ask(SAY_BAR,N,&x)==OK&&says(N,0,0),"a bar nobody told");
        CHECK(ask(SAY_METER,N,&x)==OK&&says(N,0,0),"a meter nobody told");
        x.flags=PLAYS|BEAT;
        CHECK(ask(SAY_TEMPO,N,&x)==OK&&says(N,0,0),"a tempo nobody told: %g",out[0][0]);
        EXPECT(ask(SAY_BEAT,N,&x)==OK);CHECK(says(N,2,1),"without a tempo the beat moves");
        // Nothing at all.
        for(int what=0;what<5;what++){EXPECT(ask(what,N,NULL)==OK);CHECK(says(N,0,0),"no song, and number %d says %g",what,out[0][0]);}
        // What cannot be is as if it had not been said, and never a refusal.
        const double bad[]={0,-120,NAN,INFINITY,1e9};
        for(int k=0;k<5;k++){
            x.flags=ALL;x.bpm=bad[k];x.quarter=k<2?2:bad[k]*1e9;x.bar=x.quarter;x.beats=k?1<<20:0;x.denominator=4;
            CHECK(ask(SAY_TEMPO,N,&x)==OK&&says(N,0,0),"a tempo of %g is believed",bad[k]);
            EXPECT(ask(SAY_BEAT,N,&x)==OK);CHECK(k<2?says(N,2,1):says(N,0,0),"a beat of %g is believed",x.quarter);
            EXPECT(ask(SAY_METER,N,&x)==OK);CHECK(says(N,0,0),"a meter of %d/4 is believed",x.beats);
        }
        VT(Processor,plug)->start(plug,0);VT(Component,c)->active(c,0);
    }
    EXPECT(VT(Component,c)->term(c)==OK);VT(Processor,plug)->release(plug);VT(Component,c)->release(c);VT(Factory,f)->release(f);
    puts("ok tempo, beat, bar and meter arrive, the beat for every sample, playing and in an export");
    puts("ok a song that stands, a jump, another tempo, half of it told, nothing told, nonsense: nothing made up, no refusal");
    return 0;
}
