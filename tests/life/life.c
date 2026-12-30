// life LIBRARY   What a plug-in hears of its host: once when a processor begins, with the
// host's name, and once when it ends, however the host goes about it. And that numbers too
// small to hear are zero inside a block, while the host's thread keeps its own way.
#ifndef _WIN32
#include <dlfcn.h>
#define PROBE
#else
#define PROBE __declspec(dllexport)
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../abi.h"
#include "../way.h"
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int made,gone,alive;
static uint64_t last_gone;
static char *told; // exactly as long as the name, so that address checks see one byte too many
static size_t told_n;
PROBE uint64_t probe_made(const char *host,uint64_t n){
    free(told);told=malloc(n?n:1);told_n=n;memcpy(told,host,n);
    alive++;return (uint64_t)(100+ ++made);
}
PROBE void probe_gone(uint64_t which){gone++;alive--;last_gone=which;}

static struct {const void *vt; int refs,refuse,stranger; const W *name; int letters;} app;
static I a_query(void *p,ID id,void **out){
    if(app.stranger || !(eq(id,applicationID)||eq(id,unknownID))){*out=NULL;return NO_INTERFACE;}
    *out=p;app.refs++;return OK;
}
static U a_hold(void *p){(void)p;return (U)++app.refs;}
static U a_drop(void *p){(void)p;return (U)--app.refs;}
static I a_name(void *p,W *to){(void)p;if(app.refuse)return NO;memcpy(to,app.name,(size_t)app.letters*sizeof(W));return OK;}
static I a_make(void *p,ID a,ID b,void **out){(void)p;(void)a;(void)b;*out=NULL;return NO;}
static const struct {UNKNOWN; I (*name)(void *,W *); I (*make)(void *,ID,ID,void **);} app_table={a_query,a_hold,a_drop,a_name,a_make};

static int near_to(double a,double b){return a-b<1e-9 && b-a<1e-9;}
static int says(void *e,U id,double v,const char *want){
    W to[128]={0};size_t n=strlen(want);
    if(VT(Controller,e)->format(e,id,v,to)!=OK)return 0;
    for(size_t i=0;i<=n;i++)if(to[i]!=(W)want[i])return 0;
    return 1;
}
static double typed(void *e,U id,const char *text){
    W from[128]={0};double v=-1;
    for(size_t i=0;text[i];i++)from[i]=(W)text[i];
    return VT(Controller,e)->parse(e,id,from,&v)==OK?v:-1;
}
static struct {const void *vt; double value;} knob;
static struct {const void *vt;} moves;
static I k_query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U k_hold(void *p){(void)p;return 1;}
static U k_id(void *p){(void)p;return 700;}
static I k_one(void *p){(void)p;return 1;}
static I k_point(void *p,I i,I *at,double *v){(void)p;if(i)return INVALID;*at=0;*v=knob.value;return OK;}
static void *k_lane(void *p,I i){(void)p;return i?NULL:(void *)&knob;}
static const Queue knob_table={k_query,k_hold,k_hold,k_id,k_one,k_point,NULL};
static const Changes moves_table={k_query,k_hold,k_hold,k_one,k_lane,NULL};
// One block of eight equal frames. What comes out at the end of it, or -1.
static double block(void *p,int wide,double in,double gain,I frames){
    double d[2][8];float f[2][8];
    for(int k=0;k<2;k++)for(int i=0;i<8;i++){d[k][i]=in;f[k][i]=(float)in;}
    double *dp[2]={d[0],d[1]};float *fp[2]={f[0],f[1]};
    Audio a={.channels=2},b;if(wide)a.d=dp;else a.f=fp;
    b=a;knob.vt=&knob_table;knob.value=gain;moves.vt=&moves_table;
    Block x={.bits=wide,.n=frames,.ni=1,.no=1,.in=&a,.out=&b,.changes=&moves};
    if(VT(Processor,p)->process(p,&x)!=OK)return -1;
    return wide?d[1][7]:(double)f[1][7];
}
static int tiny(void *f,const Byte *cid){
    void *c,*p;Layout stereo=STEREO;
    EXPECT(VT(Factory,f)->create(f,cid,componentID,&c)==OK && VT(Component,c)->init(c,&app)==OK && VT(Component,c)->query(c,processorID,&p)==OK);
    uint64_t before=plain_way();
    for(int wide=0;wide<2;wide++){
        Setup s={.bits=wide,.max=8,.rate=48000};
        EXPECT(VT(Processor,p)->set(p,&stereo,1,&stereo,1)==OK && VT(Processor,p)->setup(p,&s)==OK);
        EXPECT(VT(Component,c)->activate(c,0,0,0,1)==OK && VT(Component,c)->activate(c,0,1,0,1)==OK);
        EXPECT(VT(Component,c)->active(c,1)==OK && VT(Processor,p)->start(p,1)==OK);
        double least=wide?2.2250738585072014e-308:1.1754943508222875e-38; // the smallest at full precision
        uint64_t ways[]={before,before|ROUND,before|ROUND|TINY};
        for(int i=0;i<3;i++){
            go(ways[i]);
            // A result that is too small, one that comes in too small, and two that are not.
            double low=block(p,wide,1.5*least,0.25,8),in=block(p,wide,0.75*least,1,8),up=block(p,wide,1.5*least,1,8),loud=block(p,wide,0.5,0.25,8);
            uint64_t after=way();
            double refused=block(p,wide,0.5,0.25,9);uint64_t then=way();
            go(before);
            if(low || in){printf("FAIL %d bits: a number too small to hear gives %g and %g inside a block\n",wide?64:32,low,in);return 1;}
            EXPECT(up>2.9*least && loud==0.25 && refused==-1);
            if(after!=ways[i] || then!=ways[i]){printf("FAIL the host's thread counted with %llx and now with %llx, after a refused block %llx\n",(unsigned long long)ways[i],(unsigned long long)after,(unsigned long long)then);return 1;}
        }
        EXPECT(VT(Processor,p)->start(p,0)==OK && VT(Component,c)->active(c,0)==OK);
    }
    VT(Processor,p)->release(p);
    EXPECT(VT(Component,c)->term(c)==OK && VT(Component,c)->release(c)==0);
    return 0;
}
static int is(const char *want,size_t n){return told_n==n && !memcmp(told,want,n);}
#ifdef _WIN32
int wmain(int n,wchar_t **v){
    EXPECT(n==2);
    HMODULE lib=LoadLibraryExW(v[1],NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    EXPECT(lib);
    unsigned char (*start)(void)=(unsigned char (*)(void))GetProcAddress(lib,"InitDll");
    unsigned char (*end)(void)=(unsigned char (*)(void))GetProcAddress(lib,"ExitDll");
    void *(*entry)(void)=(void *(*)(void))GetProcAddress(lib,"GetPluginFactory");
    EXPECT(start && end && entry && start());
    void *f=entry(),*c,*d,*e;
    EXPECT(f);
#else
int main(int n,char **v){
    void *lib=n==2?dlopen(v[1],RTLD_NOW|RTLD_LOCAL):NULL;
    if(!lib){puts(n==2?dlerror():"life LIBRARY");return 2;}
    void *(*entry)(void)=(void *(*)(void))dlsym(lib,"GetPluginFactory"),*f=entry(),*c,*d,*e;
#endif
    Class a,b;
    EXPECT(VT(Factory,f)->get(f,0,&a)==OK && VT(Factory,f)->get(f,1,&b)==OK);
    app.vt=&app_table;app.refs=1;
    #define NEW(p) EXPECT(VT(Factory,f)->create(f,a.cid,componentID,&p)==OK)
    #define HOST(...) do{static const W text[]={__VA_ARGS__};app.name=text;app.letters=sizeof text/sizeof *text;}while(0)

    // Making one is not yet beginning. A second begin is refused and says nothing.
    HOST('R','E','A',0);NEW(c);EXPECT(!made);
    EXPECT(VT(Component,c)->init(c,&app)==OK && made==1 && is("REA",3) && app.refs==1);
    EXPECT(VT(Component,c)->init(c,&app)!=OK && made==1);
    EXPECT(VT(Component,c)->term(c)==OK && gone==1 && last_gone==101);
    VT(Component,c)->term(c);EXPECT(gone==1);
    // The host may begin again with the same one.
    HOST('L',0xE9,0x4E2D,0xD83C,0xDFB9,0);
    EXPECT(VT(Component,c)->init(c,&app)==OK && made==2 && is("L\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x8E\xB9",10));
    EXPECT(VT(Component,c)->term(c)==OK && VT(Component,c)->release(c)==0 && gone==2 && last_gone==102);

    // Hosts without a name.
    NEW(c);EXPECT(VT(Component,c)->init(c,NULL)==OK && made==3 && !told_n);VT(Component,c)->term(c);VT(Component,c)->release(c);
    app.refuse=1;NEW(c);EXPECT(VT(Component,c)->init(c,&app)==OK && made==4 && !told_n && app.refs==1);VT(Component,c)->term(c);VT(Component,c)->release(c);
    app.refuse=0;app.stranger=1;NEW(c);EXPECT(VT(Component,c)->init(c,&app)==OK && made==5 && !told_n && app.refs==1);VT(Component,c)->term(c);VT(Component,c)->release(c);
    app.stranger=0;HOST(0);NEW(c);EXPECT(VT(Component,c)->init(c,&app)==OK && made==6 && !told_n);VT(Component,c)->term(c);VT(Component,c)->release(c);

    // Names that break the rules: too long and without an end, and halves of a pair.
    static W long_name[200];static char want[3*128];
    for(int i=0;i<200;i++)long_name[i]=0x4E2D;
    for(int i=0;i<128;i++)memcpy(want+3*i,"\xE4\xB8\xAD",3);
    app.name=long_name;app.letters=200;
    NEW(c);EXPECT(VT(Component,c)->init(c,&app)==OK && made==7 && is(want,sizeof want));VT(Component,c)->term(c);VT(Component,c)->release(c);
    HOST('a',0xDFB9,'b',0xD83C,'c',0xD83C,0);
    NEW(c);EXPECT(VT(Component,c)->init(c,&app)==OK && made==8 && is("abc",3));VT(Component,c)->term(c);VT(Component,c)->release(c);

    // Every knob speaks its own unit, as a text and as a number, both ways.
    EXPECT(VT(Factory,f)->create(f,b.cid,controllerID,&e)==OK && VT(Controller,e)->init(e,&app)==OK);
    EXPECT(says(e,700,0.5,"50") && says(e,702,0.7,"-18") && says(e,703,1/3.0,"200"));
    EXPECT(near_to(VT(Controller,e)->plain(e,700,0.5),50) && near_to(VT(Controller,e)->plain(e,702,0.7),-18) && near_to(VT(Controller,e)->plain(e,703,1/3.0),200));
    EXPECT(near_to(VT(Controller,e)->normalized(e,700,50),0.5) && near_to(VT(Controller,e)->normalized(e,702,-18),0.7) && near_to(VT(Controller,e)->normalized(e,703,200),1/3.0));
    EXPECT(near_to(typed(e,700,"50 %"),0.5) && near_to(typed(e,702,"-18 dB"),0.7) && near_to(typed(e,703,"200 Hz"),1/3.0));
    EXPECT(typed(e,702,"-18 Hz")==-1 && typed(e,702,"3")==-1 && typed(e,704,"1")==-1 && !says(e,702,1.5,"0"));
    EXPECT(VT(Controller,e)->plain(e,701,0.6)==1 && VT(Controller,e)->normalized(e,701,0.4)==0 && says(e,701,1,"1") && typed(e,701,"1")==1);
    EXPECT(VT(Controller,e)->normalized(e,702,99)==1 && VT(Controller,e)->plain(e,704,0.5)==0 && VT(Controller,e)->plain(e,702,NAN)==0);
    EXPECT(VT(Controller,e)->term(e)==OK && VT(Controller,e)->release(e)==0);

    // Let go without an end, two at a time, and an editor alone.
    NEW(c);NEW(d);
    EXPECT(VT(Component,c)->init(c,&app)==OK && VT(Component,d)->init(d,&app)==OK && made==10 && gone==8);
    EXPECT(VT(Component,c)->release(c)==0 && gone==9 && last_gone==109);
    EXPECT(VT(Component,d)->release(d)==0 && gone==10 && last_gone==110);
    NEW(c);EXPECT(VT(Component,c)->release(c)==0 && made==10 && gone==10); // never began
    EXPECT(VT(Factory,f)->create(f,b.cid,controllerID,&e)==OK && VT(Controller,e)->init(e,&app)==OK);
    EXPECT(VT(Controller,e)->term(e)==OK && VT(Controller,e)->release(e)==0 && made==10 && gone==10 && !alive);
    if(tiny(f,a.cid))return 1;
    EXPECT(app.refs==1);
    VT(Factory,f)->release(f);
#ifdef _WIN32
    EXPECT(end() && FreeLibrary(lib));
#endif
    free(told);
    puts("life: one beginning and one end for each processor, with the host's name. Each knob speaks its own unit");
    puts("life: numbers too small to hear are zero inside a block, and the host's thread is left as it was");
    return 0;
}
