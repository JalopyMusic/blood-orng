// doc LIBRARY [ROUNDS [BIG_MIB]]   A plug-in's own data beside its controls: saved,
// loaded, handed to the sound and taken from it, with tests/doc/tape as the plug-in.
// doc LIBRARY write FILE, doc LIBRARY open FILE: a song from one process in another.
// The song's bytes are made and checked here by hand, from the frame's description
// in pkg/vst3/edge/saved.blood and from the published XXH64 and CRC-32C.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "../abi.h"
#ifdef _WIN32
#include <process.h>
#pragma comment(lib,"user32")
// The thread's messages for so long: a host's main loop.
static void turn_loop(double seconds){
    ULONGLONG end=GetTickCount64()+(ULONGLONG)(1000*seconds);
    MSG m;
    do{
        while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
        Sleep(5);
    }while(GetTickCount64()<end);
}
#define HAS_LOOP 1
static void *open_library(const char *path){
    HMODULE lib=LoadLibraryExA(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    unsigned char (*start)(void)=lib?(unsigned char (*)(void))(void *)GetProcAddress(lib,"InitDll"):NULL;
    return start && start()?lib:NULL;
}
static void *entry_of(void *lib){return (void *)GetProcAddress(lib,"GetPluginFactory");}
typedef HANDLE Thread;
static Thread begin(unsigned (__stdcall *run)(void *)){return (HANDLE)_beginthreadex(NULL,0,run,NULL,0,NULL);}
static void join(Thread t){WaitForSingleObject(t,INFINITE);CloseHandle(t);}
#define PLAY unsigned __stdcall
#define SHOWN __declspec(dllexport)
#else
#include <dlfcn.h>
#include <pthread.h>
static void *open_library(const char *path){return dlopen(path,RTLD_NOW|RTLD_LOCAL);}
static void *entry_of(void *lib){return dlsym(lib,"GetPluginFactory");}
typedef pthread_t Thread;
static Thread begin(void *(*run)(void *)){Thread t;return pthread_create(&t,NULL,run,NULL)?0:t;}
static void join(Thread t){pthread_join(t,NULL);}
#define PLAY void *
#define SHOWN __attribute__((visibility("default")))
#include <unistd.h>
#ifdef __APPLE__
#ifndef __OBJC__
// The Mac's main loop, by name: its headers have a Point of their own.
extern const void *const kCFRunLoopDefaultMode;
extern int CFRunLoopRunInMode(const void *mode,double seconds,unsigned char once);
extern double CFAbsoluteTimeGetCurrent(void);
#endif
// The main loop for so long, as a host turns it. 1: it had nothing to wait for.
static void turn_loop(double seconds){
    double end=CFAbsoluteTimeGetCurrent()+seconds;
    for(double left=seconds;left>0;left=end-CFAbsoluteTimeGetCurrent())
        if(CFRunLoopRunInMode(kCFRunLoopDefaultMode,left,0)==1)usleep(2000);
}
#define HAS_LOOP 1
#else
// Linux: a host has a loop, but nothing of the plug-in is in it without a window.
static void turn_loop(double seconds){(void)seconds;}
#define HAS_LOOP 0
#endif
#endif
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)

// Which step runs now, so that a line can say where the test ended.
static const char *volatile step="opening the plug-in";
#define STEP(name) (step=(name))
#define PASSED() printf("ok      %s\n",step)

// A planted fault may end the test at a bad address, or with the
// allocator giving up or a trap. That is the test
// catching it, and it has to say so in a line of its own, with the step:
// a program that never started ends the same way and proves nothing, and
// a crash in another step is another fault. Only write and _exit are used,
// nothing that may wait for memory. The address and thread checks report
// such an end themselves and keep their report. Windows has no such line:
// windows.py plants no faults.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__) || defined(_WIN32)
#define OWN_REPORT 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define OWN_REPORT 1
#endif
#endif
#ifndef OWN_REPORT
#include <signal.h>
#include <unistd.h>
static void crashed(int which){
    static const char said[]="FAIL crashed in: ";
    const char *name=step;
    size_t n=0;
    while(name[n])n++;
    if(write(1,said,sizeof said-1)<0 || write(1,name,n)<0 || write(1,"\n",1)<0){}
    _exit(128+which);
}
#endif

// The plug-in tells us each piece of memory it asks for and gives back.
static _Atomic long long living;
SHOWN void probe_alive(long long by){atomic_fetch_add(&living,by);}
// How often the tape recorder was asked for one more holder of a document.
static atomic_int k_holds;
// And each time a document is offered to its sound.
static _Atomic long long offers;
SHOWN void probe_offered(long long by){atomic_fetch_add(&offers,by);}
static _Atomic long long unowned; // offered before orng_join_sound
SHOWN void probe_unowned(long long by){atomic_fetch_add(&unowned,by);}

// XXH64 with seed 0 and CRC-32C, from their published descriptions.
#define P1 11400714785074694791ULL
#define P2 14029467366897019727ULL
#define P3 1609587929392839161ULL
#define P4 9650029242287828579ULL
#define P5 2870177450012600261ULL
static uint64_t rotl(uint64_t x,int r){return x<<r|x>>(64-r);}
static uint64_t w64(const Byte *p){uint64_t v;memcpy(&v,p,8);return v;}
static uint64_t turn(uint64_t acc,uint64_t in){return rotl(acc+in*P2,31)*P1;}
static uint64_t merge(uint64_t h,uint64_t v){return (h^turn(0,v))*P1+P4;}
static uint64_t xxh64(const Byte *p,size_t n){
    const Byte *e=p+n;
    uint64_t h=P5;
    if(n>=32){
        uint64_t a=P1+P2,b=P2,c=0,d=0-P1;
        do{a=turn(a,w64(p));b=turn(b,w64(p+8));c=turn(c,w64(p+16));d=turn(d,w64(p+24));p+=32;}while(p+32<=e);
        h=rotl(a,1)+rotl(b,7)+rotl(c,12)+rotl(d,18);
        h=merge(merge(merge(merge(h,a),b),c),d);
    }
    h+=n;
    for(;p+8<=e;p+=8)h=rotl(h^turn(0,w64(p)),27)*P1+P4;
    if(p+4<=e){uint32_t v;memcpy(&v,p,4);h=rotl(h^v*P1,23)*P2+P3;p+=4;}
    for(;p<e;p++)h=rotl(h^*p*P5,11)*P1;
    h^=h>>33;h*=P2;h^=h>>29;h*=P3;return h^h>>32;
}
static uint32_t crc32c(const Byte *p,size_t n){
    uint32_t c=~0u;
    while(n--){c^=*p++;for(int k=0;k<8;k++)c=c>>1^(0x82F63B78u&(0u-(c&1)));}
    return ~c;
}

// The host's stream: bytes that grow, and a reader that may give few at a time.
typedef struct {const void *vt; Byte *data; int64_t at,size,room; I most;} Tape;
static I q_none(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U q_one(void *p){(void)p;return 1;}
static I t_read(void *p,void *to,I n,I *got){
    Tape *t=p;
    int64_t left=t->size-t->at;
    I m=n<left?n:(I)left;
    if(t->most && m>t->most)m=t->most;
    memcpy(to,t->data+t->at,(size_t)m);t->at+=m;
    if(got)*got=m;
    return OK;
}
static I t_write(void *p,void *from,I n,I *got){
    Tape *t=p;
    if(t->size+n>t->room){
        int64_t room=t->room*2>t->size+n?t->room*2:t->size+n+4096;
        Byte *more=realloc(t->data,(size_t)room);
        if(!more)return NO;
        t->data=more;t->room=room;
    }
    memcpy(t->data+t->size,from,(size_t)n);t->size+=n;
    if(got)*got=n;
    return OK;
}
static I t_seek(void *p,int64_t at,I how,int64_t *now){(void)p;(void)at;(void)how;(void)now;return NO;}
static I t_tell(void *p,int64_t *now){*now=((Tape *)p)->at;return OK;}
static const Stream tape_table={q_none,q_one,q_one,t_read,t_write,t_seek,t_tell};
static void empty(Tape *t){t->vt=&tape_table;t->at=t->size=0;}

// One point for one control at the first sample of a block.
static I q_count(void *p){(void)p;return 1;}
typedef struct {const void *vt; double value; U id;} Point;
static U q_id(void *p){return ((Point *)p)->id;}
static I q_get(void *p,I i,I *at,double *v){(void)i;*at=0;*v=((Point *)p)->value;return OK;}
static I q_add(void *p,I at,double v,I *i){(void)p;(void)at;(void)v;(void)i;return NO;}
static const Queue queue={q_none,q_one,q_one,q_id,q_count,q_get,q_add};
typedef struct {const void *vt; Point *point;} Moves;
static void *c_get(void *p,I i){(void)i;return ((Moves *)p)->point;}
static void *c_add(void *p,const U *id,I *i){(void)p;(void)id;(void)i;return NULL;}
static const Changes changes={q_none,q_one,q_one,q_count,c_get,c_add};

enum { GAIN=900, RECORD=901, PACKET=64, HEAD=16, N=16 };
static const Byte tape_id[16]={0x5b,0x1e,0x0c,0x77,0x9a,0x42,0x4d,0x10,0x8e,0x3f,0x61,0xd2,0x07,0xb9,0x4c,0x01};
static void *factory;
static Class first,second;
typedef struct {void *c,*e,*sound; double out[N];} Plug;

static int plug_open(Plug *g,double rate,int on){
    Layout stereo=STEREO;
    Setup setup={0,1,N,rate};
    EXPECT(VT(Factory,factory)->create(factory,first.cid,componentID,&g->c)==OK && VT(Component,g->c)->init(g->c,NULL)==OK);
    EXPECT(VT(Factory,factory)->create(factory,second.cid,controllerID,&g->e)==OK && VT(Controller,g->e)->init(g->e,NULL)==OK);
    EXPECT(VT(Component,g->c)->query(g->c,processorID,&g->sound)==OK);
    EXPECT(VT(Processor,g->sound)->set(g->sound,&stereo,1,&stereo,1)==OK && VT(Processor,g->sound)->setup(g->sound,&setup)==OK);
    EXPECT(VT(Component,g->c)->activate(g->c,0,0,0,1)==OK && VT(Component,g->c)->activate(g->c,0,1,0,1)==OK);
    if(on)EXPECT(VT(Component,g->c)->active(g->c,1)==OK && VT(Processor,g->sound)->start(g->sound,1)==OK);
    return 0;
}
static int plug_close(Plug *g,int politely){
    if(politely)EXPECT(VT(Component,g->c)->term(g->c)==OK && VT(Controller,g->e)->term(g->e)==OK);
    VT(Processor,g->sound)->release(g->sound);
    EXPECT(VT(Component,g->c)->release(g->c)==0 && VT(Controller,g->e)->release(g->e)==0);
    return 0;
}
static int rate_to(Plug *g,double rate){
    Setup setup={0,1,N,rate};
    EXPECT(VT(Processor,g->sound)->setup(g->sound,&setup)==OK);
    EXPECT(VT(Component,g->c)->active(g->c,1)==OK && VT(Processor,g->sound)->start(g->sound,1)==OK);
    return 0;
}
// One block of N samples of `in` on both sides. With id, that control moves at its first sample.
static I block(Plug *g,double in,U id,double value){
    double left[N],right[N],to[N];
    double *ins[2]={left,right},*outs[2]={g->out,to};
    for(int i=0;i<N;i++)left[i]=right[i]=in;
    Audio a={2,0,{.d=ins}},b={2,0,{.d=outs}};
    Point point={&queue,value,id};
    Moves moves={&changes,&point};
    Block d={.bits=1,.n=N,.ni=1,.no=1,.in=&a,.out=&b,.changes=id?&moves:NULL};
    return VT(Processor,g->sound)->process(g->sound,&d);
}
static int plays(const Plug *g,double in,double gain,const double *doc,int count,int from){
    for(int i=0;i<N;i++)if(g->out[i]!=in*gain+(count?doc[(from+i)%count]:0.0))return 0;
    return 1;
}

// A song by hand: the controls, then the document in its frame.
static void word(Byte *to,uint64_t v,int n){memcpy(to,&v,(size_t)n);}
static void packet(Byte *to,double gain,double record){
    memcpy(to,tape_id,16);
    word(to+16,2,4);word(to+20,3,4);
    word(to+24,GAIN,4);memcpy(to+28,&gain,8);
    word(to+36,RECORD,4);memcpy(to+40,&record,8);
    word(to+48,902,4);memset(to+52,0,8);
    word(to+60,crc32c(to,60),4);
}
static int64_t song(Byte *to,double gain,const double *samples,int64_t count){
    packet(to,gain,0);
    Byte *frame=to+PACKET;
    memcpy(frame,"ODOC",4);word(frame+4,1,4);word(frame+8,(uint64_t)(8+8*count),8);
    memcpy(frame+HEAD,"TAPE0001",8);
    memcpy(frame+HEAD+8,samples,(size_t)(8*count));
    word(frame+HEAD+8+8*count,xxh64(frame+HEAD,(size_t)(8+8*count)),8);
    return PACKET+HEAD+8+8*count+8;
}
static void fix_sum(Byte *s,int64_t n){word(s+n-8,xxh64(s+PACKET+HEAD,(size_t)(n-PACKET-HEAD-8)),8);}
static I load(Plug *g,const Byte *s,int64_t n,I most){
    Tape t={&tape_table,(Byte *)s,0,n,n,most};
    return VT(Component,g->c)->restore(g->c,&t);
}
static Tape saved;
static I save(Plug *g){empty(&saved);return VT(Component,g->c)->save(g->c,&saved);}
static int saved_is(const Byte *s,int64_t n){return saved.size==n && !memcmp(saved.data,s,(size_t)n);}
// The document in the last save: how many samples, and where they are.
static int64_t saved_doc(const double **samples){
    Byte *frame=saved.data+PACKET;
    if(saved.size<PACKET+HEAD+8 || memcmp(frame,"ODOC",4) || (uint32_t)w64(frame+4)!=1)return -1;
    int64_t bytes=(int64_t)w64(frame+8);
    if(saved.size!=PACKET+HEAD+bytes+8 || w64(frame+HEAD+bytes)!=xxh64(frame+HEAD,(size_t)bytes))return -1;
    if(!bytes)return 0;
    if(bytes<8 || bytes%8 || memcmp(frame+HEAD,"TAPE0001",8))return -1;
    // The first of them, copied to where a double may lie: a song need not put them there.
    static double first[64];
    memcpy(first,frame+HEAD+8,(size_t)(bytes-8)<sizeof first?(size_t)(bytes-8):sizeof first);
    *samples=first;
    return bytes/8-1;
}

static int by_hand(void){
    Plug g;
    Byte a[4096],b[4096],bad[4096],was[4096];
    double one[100],two[7],take[33];
    const double *doc;
    for(int i=0;i<100;i++)one[i]=5+i/128.;
    for(int i=0;i<7;i++)two[i]=9+i/4.;
    int64_t an=song(a,0.25,one,100),bn=song(b,0.75,two,7);
    EXPECT(xxh64((const Byte *)"",0)==0xEF46DB3751D8E999ULL && crc32c((const Byte *)"123456789",9)==0xE3069283u);

    STEP("never played: the controls byte for byte as before, then the empty document");
    // Never played: the controls as before, then the empty document.
    if(plug_open(&g,48000,0))return 1;
    EXPECT(save(&g)==OK && saved.size==PACKET+HEAD+8);
    packet(was,0.5,0);
    EXPECT(!memcmp(saved.data,was,PACKET) && !memcmp(saved.data+PACKET,"ODOC\1\0\0\0\0\0\0\0\0\0\0\0",16));
    EXPECT(w64(saved.data+PACKET+HEAD)==0xEF46DB3751D8E999ULL && saved_doc(&doc)==0);
    PASSED();

    STEP("loaded with no block running: the next save has it, byte for byte");
    // A load while no block runs is in the next save, whole. So is one that came 7 bytes at a time.
    // The save holds the document while it writes it. Asked here, before anything
    // more happens to a document that was given up without a hold.
    EXPECT(load(&g,a,an,0)==OK);
    int held=atomic_load(&k_holds);
    EXPECT(save(&g)==OK);
    if(atomic_load(&k_holds)==held){puts("FAIL a save wrote a document that it did not hold");return 1;}
    EXPECT(saved_is(a,an));
    EXPECT(load(&g,b,bn,7)==OK && save(&g)==OK && saved_is(b,bn));
    EXPECT(load(&g,a,an,1)==OK && save(&g)==OK && saved_is(a,an));
    PASSED();

    STEP("the sound plays a loaded document from the first block, with that song's controls");
    // Switched on, the sound gets it with the controls of the same song, in its first block.
    EXPECT(VT(Component,g.c)->active(g.c,1)==OK && VT(Processor,g.sound)->start(g.sound,1)==OK);
    EXPECT(block(&g,1,0,0)==OK && plays(&g,1,0.25,one,100,0));
    EXPECT(load(&g,b,bn,0)==OK && block(&g,1,0,0)==OK && plays(&g,1,0.75,two,7,0));
    EXPECT(block(&g,2,0,0)==OK && plays(&g,2,0.75,two,7,N));
    PASSED();

    STEP("a take the sound made is in the next save, 33 samples as played in");
    // What the sound makes is saved: a take of two blocks, which begins with the first sample it played over.
    EXPECT(block(&g,0.5,RECORD,1)==OK && block(&g,-0.25,0,0)==OK && block(&g,1,RECORD,0)==OK);
    take[0]=two[0];
    for(int i=0;i<N;i++){take[1+i]=0.5;take[1+N+i]=-0.25;}
    EXPECT(plays(&g,1,0.75,take,33,0));
    EXPECT(save(&g)==OK);
    if(saved_doc(&doc)!=33){printf("FAIL the save has %lld samples after a take of 33\n",(long long)saved_doc(&doc));return 1;}
    EXPECT(!memcmp(doc,take,sizeof take));
    packet(was,0.75,0);
    EXPECT(!memcmp(saved.data,was,PACKET));
    int64_t taken=saved.size;
    memcpy(was,saved.data,(size_t)taken);
    PASSED();

    STEP("a take made before a load does not replace the loaded song");
    // A take that nobody has read yet does not come back over a song loaded after it.
    EXPECT(block(&g,0.125,RECORD,1)==OK && block(&g,1,RECORD,0)==OK);
    EXPECT(load(&g,a,an,0)==OK && save(&g)==OK && saved_is(a,an));
    EXPECT(block(&g,1,0,0)==OK && plays(&g,1,0.25,one,100,0) && save(&g)==OK && saved_is(a,an));
    PASSED();

    STEP("songs that do not fit are refused");
    // Whatever does not fit is refused whole: controls, document and sound stay.
    struct {const char *what; int64_t cut; int at,bit; uint64_t field; int where,resum;} wrong[]={
        {"one byte after the controls",PACKET+1,-1,0,0,0,0},{"half a frame head",PACKET+15,-1,0,0,0,0},
        {"a head and no bytes",PACKET+HEAD,-1,0,0,0,0},{"half the bytes",PACKET+HEAD+400,-1,0,0,0,0},
        {"no check sum",an-8,-1,0,0,0,0},{"half a check sum",an-3,-1,0,0,0,0},
        {"another tag",an,PACKET,1,0,0,0},{"a later version of the frame",an,PACKET+4,1,0,0,0},
        {"one bit of the bytes",an,PACKET+HEAD+300,4,0,0,0},{"one bit of the check sum",an,(int)an-2,0,0,0,0},
        {"a longer length than there is",an,-1,0,808+8,PACKET+8,0},{"a shorter length than there is",an,-1,0,800,PACKET+8,0},
        {"a size the plug-in does not take",PACKET+HEAD+12+8,-1,0,12,PACKET+8,1},
        {"bytes that are no tape",an,PACKET+HEAD+3,2,0,0,1},{"a sample that is no number",an,PACKET+HEAD+8+8*40+6,0,0x7ff8000000000000ULL,PACKET+HEAD+8+8*40,1},
        {"more than the plug-in holds",an,-1,0,8+8*16777216ULL+8,PACKET+8,0},{"a length of 2 to the 60th",an,-1,0,1ULL<<60,PACKET+8,0},{"damaged controls before a good document",an,30,3,0,0,0},
    };
    for(size_t k=0;k<sizeof wrong/sizeof *wrong;k++){
        memcpy(bad,b,(size_t)bn);memcpy(bad,a,(size_t)an); // song a, then left-overs
        if(wrong[k].where)word(bad+wrong[k].where,wrong[k].field,8);
        if(wrong[k].at>=0)bad[wrong[k].at]^=(Byte)(1<<wrong[k].bit);
        if(wrong[k].resum)fix_sum(bad,wrong[k].cut);
        if(load(&g,bad,wrong[k].cut,0)==OK){printf("FAIL a song with %s was taken\n",wrong[k].what);return 1;}
        if(save(&g)!=OK || !saved_is(a,an)){printf("FAIL a song with %s was refused and still changed the save\n",wrong[k].what);return 1;}
        if(block(&g,1,0,0)!=OK || !plays(&g,1,0.25,one,100,(int)(N*(1+k))%100)){printf("FAIL a song with %s was refused and still changed the sound\n",wrong[k].what);return 1;}
    }
    printf("ok      %d songs that do not fit are refused, and save and sound stay as they were\n",(int)(sizeof wrong/sizeof *wrong));

    STEP("a song that ends after the controls empties the document, in the save and in the sound");
    // A song from before there were documents: the empty one, for the save and for the sound.
    packet(bad,0.875,0);
    EXPECT(load(&g,bad,PACKET,0)==OK && save(&g)==OK && saved.size==PACKET+HEAD+8 && saved_doc(&doc)==0 && !memcmp(saved.data,bad,PACKET));
    EXPECT(block(&g,1,0,0)==OK && plays(&g,1,0.875,NULL,0,0));
    PASSED();

    STEP("a new rate: the new sound plays the kept document; a take cut off by switching off is saved");
    // A new rate is a new sound. It gets the kept document. A take that was running when it was switched off is kept too.
    EXPECT(load(&g,a,an,0)==OK && block(&g,1,0,0)==OK);
    EXPECT(VT(Processor,g.sound)->start(g.sound,0)==OK && VT(Component,g.c)->active(g.c,0)==OK);
    EXPECT(save(&g)==OK && saved_is(a,an));
    if(rate_to(&g,96000))return 1;
    EXPECT(block(&g,1,0,0)==OK && plays(&g,1,0.25,one,100,0) && save(&g)==OK && saved_is(a,an));
    EXPECT(block(&g,0.375,RECORD,1)==OK && VT(Component,g.c)->active(g.c,0)==OK); // no stop first, as some hosts do
    take[0]=one[0];
    for(int i=0;i<N;i++)take[1+i]=0.375;
    EXPECT(save(&g)==OK && saved_doc(&doc)==17 && !memcmp(doc,take,17*sizeof *take));
    if(rate_to(&g,44100))return 1;
    EXPECT(block(&g,1,RECORD,0)==OK && plays(&g,1,0.25,take,17,0));
    PASSED();

    STEP("a song loaded while switched off is offered to the new sound once");
    // A song loaded while switched off reaches the new sound once: when it is switched on, not again with the first block.
    EXPECT(VT(Processor,g.sound)->start(g.sound,0)==OK && VT(Component,g.c)->active(g.c,0)==OK);
    EXPECT(load(&g,a,an,0)==OK);
    long long before=atomic_load(&offers);
    if(rate_to(&g,48000))return 1;
    EXPECT(block(&g,1,0,0)==OK && plays(&g,1,0.25,one,100,0) && save(&g)==OK && saved_is(a,an));
    if(atomic_load(&offers)-before!=1){
        printf("FAIL a song loaded while switched off was offered to the new sound %lld times\n",(long long)(atomic_load(&offers)-before));
        return 1;
    }
    PASSED();

    STEP("the controller takes the same bytes and reads the controls");
    // The window's half reads the controls of the same bytes and leaves the document alone.
    Tape t={&tape_table,b,0,bn,bn,0};
    EXPECT(VT(Controller,g.e)->sync(g.e,&t)==OK && VT(Controller,g.e)->get(g.e,GAIN)==0.75);
    PASSED();
    if(plug_close(&g,1))return 1;

    STEP("forty songs in turn with takes between: each plays, each is saved, and none stays behind");
    // Song after song, with takes between: the sound gives each one back when the next has come.
    Plug h;
    if(plug_open(&h,48000,1))return 1;
    double id[41][4];
    Byte songs[41][256];
    int64_t size=0;
    for(int k=0;k<40;k++){
        for(int i=0;i<4;i++)id[k][i]=100+k+i/8.;
        size=song(songs[k],0.5,id[k],4);
        EXPECT(load(&h,songs[k],size,0)==OK && block(&h,1,0,0)==OK && plays(&h,1,0.5,id[k],4,0));
        EXPECT(save(&h)==OK && saved_is(songs[k],size));
        if(k%3==1)EXPECT(block(&h,0.0625,RECORD,1)==OK && block(&h,1,RECORD,0)==OK && save(&h)==OK && saved_doc(&doc)==17 && doc[0]==id[k][0]);
        if(atomic_load(&living)>18){printf("FAIL %lld pieces of memory alive after %d songs\n",(long long)atomic_load(&living),k+1);return 1;}
    }
    PASSED();
    STEP("a sound that keeps its own when a document is loaded: its next take is saved");
    // A sound that keeps its own when a document is loaded: the save has the loaded one, and the sound's next take after that.
    for(int i=0;i<4;i++)id[40][i]=-1;
    size=song(songs[40],0.5,id[40],4);
    EXPECT(load(&h,songs[40],size,0)==OK && block(&h,1,0,0)==OK && plays(&h,1,0.5,id[39],4,N%4));
    EXPECT(save(&h)==OK && saved_is(songs[40],size));
    EXPECT(block(&h,0.0625,RECORD,1)==OK && block(&h,1,RECORD,0)==OK);
    EXPECT(save(&h)==OK && saved_doc(&doc)==17 && doc[0]==id[39][0] && doc[1]==0.0625);
    PASSED();
    if(plug_close(&h,0))return 1; // a host that lets go without terminate

    STEP("takes that were overtaken unread, and everything left waiting at the end: all memory given back");
    // Three takes that nobody read: the two overtaken ones go back to the sound.
    if(plug_open(&h,48000,1))return 1;
    for(int k=0;k<3;k++)EXPECT(block(&h,k+1,RECORD,1)==OK && block(&h,0,RECORD,0)==OK);
    EXPECT(save(&h)==OK && saved_doc(&doc)==17 && doc[0]==0 && doc[1]==3 && doc[16]==3);
    // And gone with something waiting in every place: a load no block has seen, a take nobody has read.
    EXPECT(block(&h,7,RECORD,1)==OK && block(&h,0,RECORD,0)==OK && load(&h,a,an,0)==OK);
    if(plug_close(&h,1))return 1;
    EXPECT(atomic_load(&living)==0);
    PASSED();
    return 0;
}

// "The project changed", with no window anywhere. The controller of a
// plug-in with data of its own looks by itself: by a clock in the host's
// main loop on a Mac and on Windows. Linux has no such loop, there the host
// hears of a take when the sound stops. Nothing of the edge stands in the
// plug-in's list of controls. tests/doc/steps.m has the hard cases, on a Mac.
typedef struct { UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *); } Joint;
GUID(jointID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
GUID(handler2ID,0xf040b4b3,0xa36045ec,0xabcdc045,0xb4d5a2cc);
typedef struct { UNKNOWN; I (*dirty)(void *,Byte); I (*open)(void *,const char *); I (*start)(void *); I (*finish)(void *); } Handler2;
static int k_dirty,k_depth,k_deepest;
static int (*k_inside)(void); // what this host does inside its setDirty, once
static int k_went;
static I k_query(void *p,ID id,void **out);
static I k2_dirty(void *p,Byte on){
    (void)p;
    k_dirty+=on!=0;
    if(++k_depth>k_deepest)k_deepest=k_depth;
    if(k_inside){int (*f)(void)=k_inside;k_inside=NULL;k_went=f();}
    k_depth--;
    return OK;
}
static I k2_open(void *p,const char *name){(void)p;(void)name;return NO;}
static I k2_group(void *p){(void)p;return OK;}
static const Handler2 k_table2={k_query,q_one,q_one,k2_dirty,k2_open,k2_group,k2_group};
static const Handler2 *k_face2=&k_table2;
static I k_edit(void *p,U id){(void)p;(void)id;return OK;}
static I k_perform(void *p,U id,double v){(void)p;(void)id;(void)v;return OK;}
static I k_restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler k_table1={k_query,q_one,q_one,k_edit,k_perform,k_edit,k_restart};
static const EditHandler *k_face1=&k_table1;
static I k_query(void *p,ID id,void **out){
    (void)p;
    if(!memcmp(id,handler2ID,16)){*out=(void *)&k_face2;return OK;}
    *out=NULL;return NO_INTERFACE;
}
// The loop turns until the host has heard so often, `most` seconds at the longest.
static int k_told(int want,double most){
    for(double t=0;t<most && k_dirty<want;t+=0.05)turn_loop(0.05);
    return k_dirty==want;
}
static Plug k_plug;
static int k_take(double in){return block(&k_plug,in,RECORD,1)==OK && block(&k_plug,1,RECORD,0)==OK;}
static int k_stop(void){return VT(Processor,k_plug.sound)->start(k_plug.sound,0)==OK && VT(Component,k_plug.c)->active(k_plug.c,0)==OK;}
static int k_go(void){return VT(Component,k_plug.c)->active(k_plug.c,1)==OK && VT(Processor,k_plug.sound)->start(k_plug.sound,1)==OK;}
// The controller ended on another thread than the host's main one.
static atomic_int k_armed,k_stood,k_back;
static PLAY k_end(void *none){
    (void)none;
    (void)VT(Controller,k_plug.e)->term(k_plug.e);
    atomic_store(&k_back,1);
    return 0;
}
#ifndef OWN_BETWEEN
// A copy of the edge that a test has changed (tests/doc/stands.py) calls
// this through the tape recorder in the stop of the clock, when the
// controller is out of the clock's block and the stop has not read on.
// That thread stands here for a good half second: the clock comes by
// meanwhile, and on Windows it ends itself then.
// The tape recorder also calls it each time it is asked for one more holder.
SHOWN void probe_between(long long none){
    (void)none;
    atomic_fetch_add(&k_holds,1);
    if(!atomic_load(&k_armed))return;
    atomic_store(&k_stood,1);
    for(int i=0;i<120 && atomic_load(&k_armed);i++){
#ifdef _WIN32
        Sleep(5);
#else
        usleep(5000);
#endif
    }
}
#endif
// Inside setDirty: another take, and the loop turned as for a dialog.
static int k_nested(void){
    if(!k_take(0.6))return 0;
    turn_loop(0.7);
    return 1;
}
static int no_window(void){
    void *ends[2];
    Byte a[256];
    double one[4]={0.5,-0.25,0.125,0.0625};
    int64_t an=song(a,0.5,one,4);
    Param p;
    STEP("no window anywhere: the list of controls has the plug-in's three and nothing of the edge");
    EXPECT(!plug_open(&k_plug,48000,1));
    Controller const *e=VT(Controller,k_plug.e);
    EXPECT(e->count(k_plug.e)==3 && e->info(k_plug.e,3,&p)!=OK);
    for(I i=0;i<3;i++)EXPECT(e->info(k_plug.e,i,&p)==OK && p.id==GAIN+(U)i && !(p.flags&16));
    PASSED();

    STEP(HAS_LOOP?"no window anywhere: a take marks the project as changed within the second, once; a loaded song and controls set again do not"
                 :"no window anywhere, and no loop to keep a clock in: a take leaves the project unmarked while the sound runs on");
    EXPECT(VT(Joint,k_plug.c)->query(k_plug.c,jointID,&ends[0])==OK && VT(Joint,k_plug.e)->query(k_plug.e,jointID,&ends[1])==OK);
    EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
    EXPECT(e->handler(k_plug.e,(void *)&k_face1)==OK);
    k_dirty=0;
    EXPECT(load(&k_plug,a,an,0)==OK && block(&k_plug,0,0,0)==OK && block(&k_plug,0,0,0)==OK);
    turn_loop(0.7);
    EXPECT(!k_dirty && k_take(0.3));
    if(HAS_LOOP)EXPECT(k_told(1,5));
    turn_loop(0.7);
    for(I i=0;i<3;i++)EXPECT(e->info(k_plug.e,i,&p)==OK && e->set(k_plug.e,p.id,e->get(k_plug.e,p.id))==OK);
    turn_loop(0.3);
    EXPECT(k_dirty==HAS_LOOP);
    PASSED();

    STEP("the sound stops: the host hears there and then of a take that nobody has taken in, and of one that the stop ends");
    // Without a loop the take from before still waits. With one, a new take, and the loop does not turn before the stop.
    int had=k_dirty;
    if(HAS_LOOP)EXPECT(k_take(0.4));
    EXPECT(k_stop() && k_dirty==had+1 && k_go());
    EXPECT(block(&k_plug,0.8,RECORD,1)==OK && k_stop() && k_dirty==had+2);
    turn_loop(0.7);
    EXPECT(k_dirty==had+2 && k_go() && block(&k_plug,1,RECORD,0)==OK);
    PASSED();

    if(HAS_LOOP){
        STEP("a host that turns its loop inside setDirty, as for a dialog of its own: the clock does not come in again meanwhile, and tells afterwards");
        k_deepest=0;k_went=0;k_inside=k_nested;
        EXPECT(k_take(0.5) && k_told(had+3,5) && k_went==1 && k_deepest==1);
        EXPECT(k_told(had+4,5) && k_deepest==1);
        PASSED();
    }

    STEP("the plug-in ends with the handler still given, and the loop turns on: nothing comes after it");
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    int last=k_dirty;
    if(plug_close(&k_plug,1))return 1;
    turn_loop(0.7);
    EXPECT(k_dirty==last && atomic_load(&living)==0);
    PASSED();

    if(HAS_LOOP){
        STEP("terminate on another thread while the loop turns: the call comes back, the clock has gone, and its memory is not read after it is given back");
        EXPECT(!plug_open(&k_plug,48000,1));
        e=VT(Controller,k_plug.e);
        EXPECT(VT(Joint,k_plug.c)->query(k_plug.c,jointID,&ends[0])==OK && VT(Joint,k_plug.e)->query(k_plug.e,jointID,&ends[1])==OK);
        EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
        EXPECT(e->handler(k_plug.e,(void *)&k_face1)==OK);
        last=k_dirty;
        EXPECT(k_take(0.3) && k_told(last+1,5));
        atomic_store(&k_armed,1);
        Thread t=begin(k_end);
        EXPECT(t);
        // Three seconds at the longest: a stop that reads a block which the clock has freed may wait for ever.
        for(double s=0;s<3 && !atomic_load(&k_back);s+=0.05)turn_loop(0.05);
        atomic_store(&k_armed,0);
        EXPECT(atomic_load(&k_back)==1);
        join(t);
        // DOC_PAUSED: this is the copy of the edge in which that thread stands in the stop.
        if(getenv("DOC_PAUSED"))EXPECT(atomic_load(&k_stood)==1);
        EXPECT(k_take(0.7));
        turn_loop(0.7);
        EXPECT(k_dirty==last+1);
        for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
        for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
        if(plug_close(&k_plug,1))return 1;
        turn_loop(0.3);
        EXPECT(atomic_load(&living)==0);
        PASSED();
    }
    return 0;
}

// A big document: through in pieces, the same bytes back.
static int big(int mib){
    STEP("a big document: loaded, played and saved again");
    Plug g;
    int64_t count=(int64_t)mib*131072-1,n=PACKET+HEAD+8+8*count+8;
    Byte *s=malloc((size_t)n);
    EXPECT(s);
    double samples[1000];
    for(int i=0;i<1000;i++)samples[i]=i-500.0;
    for(int64_t i=0;i<count;i++)memcpy(s+PACKET+HEAD+8+8*i,&samples[i%1000],8);
    packet(s,0.5,0);
    memcpy(s+PACKET,"ODOC",4);word(s+PACKET+4,1,4);word(s+PACKET+8,(uint64_t)(8+8*count),8);
    memcpy(s+PACKET+HEAD,"TAPE0001",8);
    fix_sum(s,n);
    if(plug_open(&g,48000,1))return 1;
    EXPECT(load(&g,s,n,0)==OK && block(&g,1,0,0)==OK && plays(&g,1,0.5,samples,1000,0));
    EXPECT(save(&g)==OK && saved_is(s,n));
    if(plug_close(&g,1))return 1;
    free(s);
    EXPECT(atomic_load(&living)==0);
    printf("ok      %d MiB: loaded, played and saved again, the same %lld bytes\n",mib,(long long)n);
    return 0;
}

// Blocks on a second thread while this one loads and saves.
static Plug racer;
static _Atomic int stop,failed,recording,mixed,blocks;
static double mixed_block[N];
static PLAY play(void *none){
    (void)none;
    int on=0;
    while(!atomic_load(&stop)){
        I done;
        if(atomic_load(&recording)){on=!on;done=block(&racer,1,RECORD,on);}
        else{
            done=block(&racer,1,0,0);
            // One song or the other, or the plug-in as it was made. Never the controls of one with the document of the other.
            for(int i=0;i<N;i++){
                double x=racer.out[i];
                if(x!=0.5 && x!=0.25+3 && x!=0.75+7 && !atomic_exchange(&mixed,1))memcpy(mixed_block,racer.out,sizeof mixed_block);
            }
        }
        if(done!=OK){atomic_store(&failed,1);break;}
        atomic_fetch_add(&blocks,1);
    }
    return 0;
}
// A third thread that saves all the while, between two songs that the first thread loads in turn.
static Byte song_a[256],song_b[256];
static int64_t size_a,size_b;
static _Atomic int saves,crossed,neither;
static PLAY keep_saving(void *none){
    (void)none;
    Tape mine={0};
    while(!atomic_load(&stop)){
        empty(&mine);
        if(VT(Component,racer.c)->save(racer.c,&mine)!=OK){atomic_store(&failed,1);break;}
        int controls_a=mine.size>=PACKET && !memcmp(mine.data,song_a,PACKET);
        int controls_b=mine.size>=PACKET && !memcmp(mine.data,song_b,PACKET);
        int doc_a=mine.size==size_a && !memcmp(mine.data+PACKET,song_a+PACKET,(size_t)size_a-PACKET);
        int doc_b=mine.size==size_b && !memcmp(mine.data+PACKET,song_b+PACKET,(size_t)size_b-PACKET);
        atomic_fetch_add(&saves,1);
        if((controls_a && doc_a) || (controls_b && doc_b))continue;
        atomic_fetch_add((controls_a || controls_b) && (doc_a || doc_b)?&crossed:&neither,1);
    }
    free(mine.data);
    return 0;
}
static int race(int rounds){
    Byte s[256];
    double four[4];
    const double *doc;
    int takes=0,old=0,torn=0;
    STEP("loads against blocks that record");
    // Takes all the time. After a load, a save has that song or a take that began over it.
    if(plug_open(&racer,48000,1))return 1;
    atomic_store(&recording,1);
    Thread t=begin(play);
    EXPECT(t);
    for(int k=0;k<rounds && !atomic_load(&failed);k++){
        for(int i=0;i<4;i++)four[i]=1000+k;
        int64_t n=song(s,0.5,four,4);
        if(load(&racer,s,n,0)!=OK || save(&racer)!=OK){atomic_store(&failed,1);break;}
        int64_t count=saved_doc(&doc);
        if(count<1)torn++;
        else if(doc[0]!=1000+k)old++;
        else if(!saved_is(s,n))takes++;
        for(volatile int wait=k%211;wait;wait--){}
    }
    atomic_store(&stop,1);join(t);
    printf("race: %d loads against %d blocks that record: %d saves had a take of the loaded song, %d a song from before, %d were not whole\n",
           rounds,atomic_load(&blocks),takes,old,torn);
    EXPECT(!failed && !old && !torn);
    if(plug_close(&racer,1))return 1;
    EXPECT(atomic_load(&living)==0);
    STEP("loads of two songs in turn against blocks");

    // No takes. Two songs in turn: every block has the controls and the document of one song.
    Byte *a=song_a,*b=song_b;
    for(int i=0;i<4;i++)four[i]=3;
    int64_t an=size_a=song(a,0.25,four,4);
    for(int i=0;i<4;i++)four[i]=7;
    int64_t bn=size_b=song(b,0.75,four,4);
    atomic_store(&stop,0);atomic_store(&recording,0);atomic_store(&blocks,0);
    if(plug_open(&racer,48000,1))return 1;
    t=begin(play);
    EXPECT(t);
    for(int k=0;k<rounds && !atomic_load(&failed);k++){
        if(load(&racer,k%2?b:a,k%2?bn:an,0)!=OK || save(&racer)!=OK || !saved_is(k%2?b:a,k%2?bn:an)){atomic_store(&failed,1);break;}
        for(volatile int wait=k%211;wait;wait--){}
    }
    atomic_store(&stop,1);join(t);
    printf("race: %d loads of two songs in turn against %d blocks: %s\n",rounds,atomic_load(&blocks),
           atomic_load(&mixed)?"a block had the controls of one and the document of the other":"every block had one song");
    if(atomic_load(&mixed)){
        printf("FAIL that block:");
        for(int i=0;i<N;i++)printf(" %g",mixed_block[i]);
        puts("");
        return 1;
    }
    EXPECT(!failed);
    if(plug_close(&racer,1))return 1;
    EXPECT(atomic_load(&living)==0);
    STEP("loads against blocks and saves on a third thread");

    // The same, and a third thread saves all the while. A host should not do that, and some do.
    // Every save has the controls and the document of one song.
    atomic_store(&stop,0);atomic_store(&blocks,0);
    if(plug_open(&racer,48000,1))return 1;
    EXPECT(load(&racer,a,an,0)==OK);
    t=begin(play);
    Thread third=begin(keep_saving);
    EXPECT(t && third);
    for(int k=0;k<rounds && !atomic_load(&failed);k++){
        if(load(&racer,k%2?b:a,k%2?bn:an,0)!=OK)atomic_store(&failed,1);
        for(volatile int wait=k%211;wait;wait--){}
    }
    atomic_store(&stop,1);join(t);join(third);
    printf("race: %d loads against %d blocks and %d saves on a third thread: %d saves had the controls of one song and the document of the other, %d had neither song\n",
           rounds,atomic_load(&blocks),atomic_load(&saves),atomic_load(&crossed),atomic_load(&neither));
    EXPECT(!failed && !atomic_load(&mixed) && !atomic_load(&crossed) && !atomic_load(&neither));
    if(plug_close(&racer,1))return 1;
    EXPECT(atomic_load(&living)==0);
    return 0;
}

// One process writes a song with a take in it, another opens it.
static int across(const char *how,const char *path){
    STEP("a song written by one process and opened by another");
    Plug g;
    double one[5]={1,2,3,4,5};
    Byte s[256];
    if(plug_open(&g,48000,1))return 1;
    if(!strcmp(how,"write")){
        EXPECT(load(&g,s,song(s,0.375,one,5),0)==OK && block(&g,0.5,RECORD,1)==OK && block(&g,0.25,RECORD,0)==OK);
        EXPECT(save(&g)==OK);
        FILE *f=fopen(path,"wb");
        EXPECT(f && fwrite(saved.data,1,(size_t)saved.size,f)==(size_t)saved.size && !fclose(f));
        // The take plays on from where it is. Loaded, here as there, it begins again.
        EXPECT(load(&g,saved.data,saved.size,0)==OK);
    }else{
        FILE *f=fopen(path,"rb");
        EXPECT(f);
        int64_t n=(int64_t)fread(s,1,sizeof s,f);
        fclose(f);
        EXPECT(load(&g,s,n,0)==OK);
    }
    EXPECT(block(&g,1,0,0)==OK && block(&g,1,0,0)==OK);
    printf("%s: the sound of the song %016llx\n",how,(unsigned long long)xxh64((const Byte *)g.out,sizeof g.out));
    return plug_close(&g,1);
}

int main(int n,char **v){
    setvbuf(stdout,NULL,_IONBF,0); // Windows ends a program that asks for lines without a size
#ifndef OWN_REPORT
    signal(SIGSEGV,crashed);signal(SIGBUS,crashed);signal(SIGILL,crashed);signal(SIGABRT,crashed);signal(SIGTRAP,crashed);
#endif
    void *lib=n>=2?open_library(v[1]):NULL;
    if(!lib){puts(n>=2?"The library does not load.":"doc LIBRARY [ROUNDS [BIG_MIB]]");return 2;}
    void *(*entry)(void)=(void *(*)(void))entry_of(lib);
    EXPECT(entry);
    factory=entry();
    EXPECT(VT(Factory,factory)->get(factory,0,&first)==OK && VT(Factory,factory)->get(factory,1,&second)==OK);
    if(n==4 && (!strcmp(v[2],"write") || !strcmp(v[2],"open")))return across(v[2],v[3]);
    int rc=by_hand();
    if(!rc)rc=no_window();
    if(!rc)rc=big(n>3?atoi(v[3]):128);
    if(!rc)rc=race(n>2?atoi(v[2]):20000);
    if(!rc && atomic_load(&unowned)){printf("FAIL a sound was offered a document before orng_join_sound, %lld times\n",(long long)atomic_load(&unowned));rc=1;}
    if(!rc && atomic_load(&offers))puts("ok      every sound knew its processor before its first document");
    VT(Factory,factory)->release(factory);
    free(saved.data);
    return rc;
}
