// keep LIBRARY   Who holds whom between a plug-in's two halves. A host that never parts
// them, one that keeps the message, and one that parts them while it is delivered.
// Then a save while blocks run on a second thread. It has to hold the last value.
#include <stdatomic.h>
#include <stdio.h>
#include "../abi.h"
#ifdef _WIN32
#include <process.h>
static void *open_library(const wchar_t *path){
    HMODULE lib=LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    unsigned char (*start)(void)=lib?(unsigned char (*)(void))(void *)GetProcAddress(lib,"InitDll"):NULL;
    return start && start()?lib:NULL;
}
static void *entry_of(void *lib){return (void *)GetProcAddress(lib,"GetPluginFactory");}
static unsigned __stdcall play(void *);
typedef HANDLE Thread;
static Thread begin(void){return (HANDLE)_beginthreadex(NULL,0,play,NULL,0,NULL);}
static void join(Thread t){WaitForSingleObject(t,INFINITE);CloseHandle(t);}
#define PLAY unsigned __stdcall
#else
#include <dlfcn.h>
#include <pthread.h>
static void *open_library(const char *path){return dlopen(path,RTLD_NOW|RTLD_LOCAL);}
static void *entry_of(void *lib){return dlsym(lib,"GetPluginFactory");}
static void *play(void *);
typedef pthread_t Thread;
static Thread begin(void){Thread t;return pthread_create(&t,NULL,play,NULL)?0:t;}
static void join(Thread t){pthread_join(t,NULL);}
#define PLAY void *
#endif
GUID(linkID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
typedef struct {UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *);} Link;
typedef struct {UNKNOWN; const char *(*name)(void *); void (*rename)(void *,const char *); void *(*list)(void *);} Message;
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static struct {const void *vt; int refs,told,parts; void *kept,*from;} middle;
static I m_query(void *p,ID id,void **out){(void)id;*out=p;middle.refs++;return OK;}
static U m_hold(void *p){(void)p;return (U)++middle.refs;}
static U m_drop(void *p){(void)p;return (U)--middle.refs;}
static I m_none(void *p,void *q){(void)p;(void)q;return OK;}
static I m_notify(void *p,void *message){
    middle.told++;
    if(!middle.kept){VT(Message,message)->retain(message);middle.kept=message;}
    if(middle.parts){middle.parts=0;return VT(Link,middle.from)->part(middle.from,p);}
    return OK;
}
static const Link middle_table={m_query,m_hold,m_drop,m_none,m_none,m_notify};

// The host's side of a block: one queue with one point.
static struct {const void *vt; double value; U id;} point;
static I q_none(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U q_one(void *p){(void)p;return 1;}
static U q_id(void *p){(void)p;return point.id;}
static I q_count(void *p){(void)p;return 1;}
static I q_get(void *p,I i,I *at,double *v){(void)p;(void)i;*at=0;*v=point.value;return OK;}
static I q_add(void *p,I at,double v,I *i){(void)p;(void)at;(void)v;(void)i;return NO;}
static const Queue queue={q_none,q_one,q_one,q_id,q_count,q_get,q_add};
static void *c_get(void *p,I i){(void)p;(void)i;return &point;}
static void *c_add(void *p,const U *id,I *i){(void)p;(void)id;(void)i;return NULL;}
static const Changes changes={q_none,q_one,q_one,q_count,c_get,c_add};
static const void *changed=&changes;

static struct {const void *vt; Byte data[4096]; I at,size;} tape;
static I t_read(void *p,void *to,I n,I *got){
    (void)p;*got=n<tape.size-tape.at?n:tape.size-tape.at;memcpy(to,tape.data+tape.at,(size_t)*got);tape.at+=*got;return OK;
}
static I t_write(void *p,void *from,I n,I *got){
    (void)p;if(n>(I)sizeof tape.data-tape.size)return NO;
    memcpy(tape.data+tape.size,from,(size_t)n);tape.size+=n;*got=n;return OK;
}
static I t_seek(void *p,int64_t at,I how,int64_t *now){(void)p;(void)at;(void)how;(void)now;return NO;}
static I t_tell(void *p,int64_t *now){(void)p;*now=tape.at;return OK;}
static const Stream tape_table={q_none,q_one,q_one,t_read,t_write,t_seek,t_tell};

static void *sound;
static _Atomic int wanted,stop,failed; // the value on its way, in 1024ths, or 0
static PLAY play(void *none){
    static float in[2][16],out[2][16];
    float *ins[2]={in[0],in[1]},*outs[2]={out[0],out[1]};
    (void)none;
    while(!atomic_load(&stop)){
        Audio a={2,0,{ins}},b={2,0,{outs}};
        Block block={.n=16,.ni=1,.no=1,.in=&a,.out=&b};
        int now=atomic_exchange(&wanted,0);
        if(now){point.value=now/1024.;block.changes=&changed;}
        if(VT(Processor,sound)->process(sound,&block)!=OK){atomic_store(&failed,1);break;}
    }
    return 0;
}
static int race(void *f,ID cid,ID eid){
    void *c,*e,*fresh,*cl,*el;
    Param knob;
    Layout stereo=STEREO;
    EXPECT(VT(Factory,f)->create(f,cid,componentID,&c)==OK && VT(Factory,f)->create(f,eid,controllerID,&e)==OK);
    EXPECT(VT(Factory,f)->create(f,eid,controllerID,&fresh)==OK && VT(Controller,fresh)->init(fresh,NULL)==OK);
    EXPECT(VT(Component,c)->init(c,NULL)==OK && VT(Controller,e)->init(e,NULL)==OK);
    EXPECT(VT(Component,c)->query(c,linkID,&cl)==OK && VT(Controller,e)->query(e,linkID,&el)==OK);
    EXPECT(VT(Link,cl)->connect(cl,el)==OK && VT(Link,el)->connect(el,cl)==OK);
    EXPECT(VT(Component,c)->query(c,processorID,&sound)==OK && VT(Controller,e)->info(e,0,&knob)==OK);
    Setup setup={0,0,16,48000};
    EXPECT(VT(Processor,sound)->set(sound,&stereo,1,&stereo,1)==OK && VT(Processor,sound)->setup(sound,&setup)==OK);
    EXPECT(VT(Component,c)->activate(c,0,0,0,1)==OK && VT(Component,c)->activate(c,0,1,0,1)==OK);
    EXPECT(VT(Component,c)->active(c,1)==OK && VT(Processor,sound)->start(sound,1)==OK);
    point.vt=&queue;point.id=knob.id;tape.vt=&tape_table;
    Thread t=begin();
    EXPECT(t);
    int bad=0;
    enum { SAVES=200000 };
    for(int i=0;i<SAVES;i++){
        int k=1+i%1023;
        // One older value may still be in a block. With two, a save can hold the
        // one in the middle until the last has arrived, see link.blood.
        while(atomic_load(&wanted) && !atomic_load(&failed)){}
        if(VT(Controller,e)->set(e,knob.id,k/1024.)!=OK)atomic_store(&failed,1);
        atomic_store(&wanted,k);
        for(volatile int wait=i%97;wait;wait--){}
        tape.at=tape.size=0;
        if(VT(Component,c)->save(c,&tape)!=OK || VT(Controller,fresh)->sync(fresh,&tape)!=OK)atomic_store(&failed,1);
        bad+=VT(Controller,fresh)->get(fresh,knob.id)!=k/1024.;
    }
    atomic_store(&stop,1);join(t);
    printf("keep: %d saves while blocks run, %d without the last value\n",SAVES,bad);
    EXPECT(!bad && !failed);
    EXPECT(VT(Processor,sound)->start(sound,0)==OK && VT(Component,c)->active(c,0)==OK);
    EXPECT(VT(Component,c)->term(c)==OK && VT(Controller,e)->term(e)==OK && VT(Controller,fresh)->term(fresh)==OK);
    VT(Link,cl)->release(cl);VT(Link,el)->release(el);VT(Processor,sound)->release(sound);
    EXPECT(VT(Component,c)->release(c)==0 && VT(Controller,e)->release(e)==0 && VT(Controller,fresh)->release(fresh)==0);
    return 0;
}

#ifdef _WIN32
int wmain(int n,wchar_t **v){
#else
int main(int n,char **v){
#endif
    void *lib=n==2?open_library(v[1]):NULL;
    if(!lib){puts(n==2?"The library does not load.":"keep LIBRARY");return 2;}
    void *(*entry)(void)=(void *(*)(void))entry_of(lib);
    EXPECT(entry);
    for(int way=0;way<3;way++){
        void *f=entry(),*c,*e,*cl,*el;
        Class a,b;Param knob;
        EXPECT(VT(Factory,f)->get(f,0,&a)==OK && VT(Factory,f)->get(f,1,&b)==OK);
        EXPECT(VT(Factory,f)->create(f,a.cid,componentID,&c)==OK && VT(Factory,f)->create(f,b.cid,controllerID,&e)==OK);
        // The two halves have to live without the factory, however it counts.
        VT(Factory,f)->release(f);
        EXPECT(VT(Component,c)->init(c,NULL)==OK && VT(Controller,e)->init(e,NULL)==OK);
        EXPECT(VT(Component,c)->query(c,linkID,&cl)==OK && VT(Controller,e)->query(e,linkID,&el)==OK);
        EXPECT(VT(Controller,e)->info(e,0,&knob)==OK);
        middle.vt=&middle_table;middle.refs=1;middle.told=0;middle.kept=NULL;middle.from=el;middle.parts=way==2;
        void *to=way?(void *)&middle:cl;
        EXPECT(VT(Link,cl)->connect(cl,way?(void *)&middle:el)==OK && VT(Link,el)->connect(el,to)==OK);
        EXPECT(VT(Link,el)->connect(el,to)!=OK && VT(Link,el)->part(el,&n)!=OK);
        EXPECT(VT(Link,cl)->notify(cl,NULL)!=OK);
        for(int i=1;i<4;i++)EXPECT(VT(Controller,e)->set(e,knob.id,i/8.)==OK);
        if(way)EXPECT(middle.told==(way==2?1:3)); // parted during the first
        EXPECT(VT(Component,c)->term(c)==OK && VT(Controller,e)->term(e)==OK);
        if(way)EXPECT(middle.refs==1);
        VT(Link,cl)->release(cl);VT(Link,el)->release(el);
        EXPECT(VT(Component,c)->release(c)==0 && VT(Controller,e)->release(e)==0);
        if(middle.kept){ // longer than everything it came from
            void *again;
            EXPECT(!strcmp(VT(Message,middle.kept)->name(middle.kept),"OrngValueShown") && !VT(Message,middle.kept)->list(middle.kept));
            EXPECT(VT(Message,middle.kept)->query(middle.kept,unknownID,&again)==OK && again==middle.kept);
            EXPECT(VT(Message,middle.kept)->release(middle.kept)==1 && VT(Message,middle.kept)->release(middle.kept)==0);
        }
    }
    puts("keep: never parted, message kept, parted while told: nothing left behind");
    void *f=entry();Class a,b;
    EXPECT(VT(Factory,f)->get(f,0,&a)==OK && VT(Factory,f)->get(f,1,&b)==OK);
    int rc=race(f,a.cid,b.cid);
    VT(Factory,f)->release(f);
#ifdef _WIN32
    unsigned char (*end)(void)=(unsigned char (*)(void))(void *)GetProcAddress(lib,"ExitDll");
    EXPECT(end && end() && FreeLibrary(lib));
#endif
    return rc;
}
