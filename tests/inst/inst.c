// inst LIBRARY   An instrument that hears everything, with tests/inst/witness as the
// plug-in: it writes down each message it gets, and this host reads them in its output.
// On a Mac also what its window asks of the sound. Nothing on the screen, no sound.
#ifdef __APPLE__
#import <AppKit/AppKit.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include <pthread.h>
#endif
#include <stdatomic.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <float.h>
#include "../abi.h"
#include "../way.h"
#ifdef _WIN32
static void *open_library(const char *path){
    HMODULE lib=LoadLibraryExA(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    unsigned char (*start)(void)=lib?(unsigned char (*)(void))(void *)GetProcAddress(lib,"InitDll"):NULL;
    return start && start()?lib:NULL;
}
static void *entry_of(void *lib){return (void *)GetProcAddress(lib,"GetPluginFactory");}
#else
#include <dlfcn.h>
static void *open_library(const char *path){return dlopen(path,RTLD_NOW|RTLD_LOCAL);}
static void *entry_of(void *lib){return dlsym(lib,"GetPluginFactory");}
#endif
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
enum { N=4096, MANY=200, FIRST=1000, SONG=24+12*199+4 };

static I none(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U one(void *p){(void)p;return 1;}
typedef struct {const Stream *vt; Byte data[8192]; I at,size;} Tape;
static I t_read(void *p,void *to,I n,I *got){Tape *t=p;I m=t->size-t->at;if(m>n)m=n;memcpy(to,t->data+t->at,(size_t)m);t->at+=m;if(got)*got=m;return OK;}
static I t_write(void *p,void *from,I n,I *got){Tape *t=p;if(t->size+n>(I)sizeof t->data)return NO;memcpy(t->data+t->size,from,(size_t)n);t->size+=n;if(got)*got=n;return OK;}
static I t_seek(void *p,int64_t a,I b,int64_t *c){(void)p;(void)a;(void)b;(void)c;return NO;}
static I t_tell(void *p,int64_t *a){*a=((Tape *)p)->at;return OK;}
static const Stream tape={none,one,one,t_read,t_write,t_seek,t_tell};

typedef struct {const Queue *vt; U id; I n; I at[4]; double v[4];} Curve;
static U c_id(void *p){return ((Curve *)p)->id;}
static I c_count(void *p){return ((Curve *)p)->n;}
static I c_get(void *p,I i,I *at,double *v){Curve *c=p;*at=c->at[i];*v=c->v[i];return OK;}
static I c_add(void *p,I a,double v,I *i){(void)p;(void)a;(void)v;(void)i;return NO;}
static const Queue curve={none,one,one,c_id,c_count,c_get,c_add};
typedef struct {const Changes *vt; I n; Curve *all;} Moves;
static I m_count(void *p){return ((Moves *)p)->n;}
static void *m_get(void *p,I i){return ((Moves *)p)->all+i;}
static void *m_add(void *p,const U *id,I *i){(void)p;(void)id;(void)i;return NULL;}
static const Changes moves={none,one,one,m_count,m_get,m_add};
typedef struct {const Events *vt; I n; Event *all;} Notes;
static I n_count(void *p){return ((Notes *)p)->n;}
static I n_get(void *p,I i,Event *e){*e=((Notes *)p)->all[i];return OK;}
static I n_add(void *p,Event *e){(void)p;(void)e;return NO;}
static const Events notes={none,one,one,n_count,n_get,n_add};
static I n_refuse(void *p,I i,Event *e){(void)p;(void)i;(void)e;return NO;}
static const Events refusing={none,one,one,n_count,n_refuse,n_add};

GUID(expressionID,0xb7f8f859,0x41234872,0x91169581,0x4f3721a3);
// The four numbers of a value are a record of their own, so four bytes behind them are empty.
typedef struct {U id; W title[128],shorter[128],unit[128]; I part; struct {double start,low,high; I steps;} value; U control; I flags;} Expression;
_Static_assert(sizeof(Expression)==816 && offsetof(Expression,control)==808 && offsetof(Expression,flags)==812,"NoteExpressionTypeInfo");
typedef struct {
    UNKNOWN; I (*count)(void *,I,int16_t); I (*info)(void *,I,int16_t,I,Expression *);
    I (*format)(void *,I,int16_t,U,double,W *); I (*parse)(void *,I,int16_t,U,const W *,double *);
} Expressions;

static void *factory;
typedef struct {void *c,*e,*p; double out[2][N],in[2][N];} Plug;
static Plug g;
#define C VT(Component,g.c)
#define E VT(Controller,g.e)
#define P VT(Processor,g.p)
static int plug_open(void){
    Class a,b;
    EXPECT(VT(Factory,factory)->get(factory,0,&a)==OK && VT(Factory,factory)->get(factory,1,&b)==OK);
    EXPECT(VT(Factory,factory)->create(factory,a.cid,componentID,&g.c)==OK && C->init(g.c,NULL)==OK);
    EXPECT(VT(Factory,factory)->create(factory,b.cid,controllerID,&g.e)==OK && E->init(g.e,NULL)==OK);
    EXPECT(C->query(g.c,processorID,(void **)&g.p)==OK);
    return 0;
}
static int plug_on(I bits,int input){
    Setup s={0,bits,N,48000};
    EXPECT(P->setup(g.p,&s)==OK);
    EXPECT(C->activate(g.c,0,1,0,1)==OK && C->activate(g.c,1,0,0,1)==OK && C->activate(g.c,0,0,0,(Byte)input)==OK);
    EXPECT(C->active(g.c,1)==OK && P->start(g.p,1)==OK);
    return 0;
}
static int plug_off(void){EXPECT(P->start(g.p,0)==OK && C->active(g.c,0)==OK);return 0;}
static int plug_close(void){
    P->release(g.p);
    EXPECT(C->term(g.c)==OK && E->term(g.e)==OK && C->release(g.c)==0 && E->release(g.e)==0);
    return 0;
}
// One block of 64-bit samples. What the witness wrote is then in `said`.
static int records;
static double said[(N-8)/8][8];
static I run(I n,Notes *e,Moves *m,Context *x,int input){
    double *to[2]={g.out[0],g.out[1]},*from[2]={g.in[0],g.in[1]};
    Audio out={2,0,{.d=to}},in={2,0,{.d=from}};
    Block b={0,1,n,input?1:0,1,input?&in:NULL,&out,m,NULL,e,NULL,x};
    memset(g.out,1,sizeof g.out);
    I rc=P->process(g.p,&b);
    records=rc==OK && n>=8?(int)g.out[0][0]:-1;
    memcpy(said,g.out[0]+8,sizeof said);
    return rc;
}
static int is(int i,double a,double b,double c,double d,double e,double f,double h){
    return i>=0 && i<records && said[i][0]==a && said[i][1]==b && said[i][2]==c && said[i][3]==d && said[i][4]==e && said[i][5]==f && said[i][6]==h;
}
// How many records came from the window. They stand in front.
static int rows(void){int n=0;while(n<records && said[n][0]==100)n++;return n;}
static double start_of(int j){return j?j/256.0:0;}

static int face(void){
    Bus b;Param p;Class2 k;FactoryInfo f;
    EXPECT(VT(Factory,factory)->get2(factory,0,&k)==OK && strstr(k.tags,"Instrument") && VT(Factory,factory)->info(factory,&f)==OK);
    EXPECT(C->count(g.c,0,0)==1 && C->count(g.c,0,1)==1 && C->count(g.c,1,0)==1 && C->count(g.c,1,1)==0);
    EXPECT(C->bus(g.c,0,0,0,&b)==OK && b.type==1 && b.flags==0 && b.channels==2);
    EXPECT(C->bus(g.c,0,1,0,&b)==OK && b.type==0 && b.flags==1 && b.channels==2);
    Layout s=STEREO,m=MONO;
    EXPECT(P->set(g.p,&s,1,&s,1)==OK && P->set(g.p,NULL,0,&s,1)==OK && P->set(g.p,&m,1,&s,1)!=OK && P->set(g.p,NULL,0,&m,1)!=OK);
    EXPECT(E->count(g.e)==MANY);
    for(int j=0;j<MANY;j++){
        EXPECT(E->info(g.e,j,&p)==OK && p.id==(U)(FIRST+j) && p.value==start_of(j) && E->get(g.e,p.id)==start_of(j));
        EXPECT(p.flags==(j==0?9:j==MANY-1?16:1) && p.steps==(j==0?3:0));
    }
    W text[128];double v;
    EXPECT(E->format(g.e,FIRST+150,0.42,text)==OK && text[0]=='v' && text[1]=='0' && text[2]=='4' && text[3]=='2' && !text[4]);
    ov3_wide(text,"37");EXPECT(E->parse(g.e,FIRST+150,text,&v)==OK && v==0.37);
    ov3_wide(text,"no");EXPECT(E->parse(g.e,FIRST+150,text,&v)!=OK);
    EXPECT(E->plain(g.e,FIRST+1,0.5)==50 && E->normalized(g.e,FIRST+1,50)==0.5);
    // The list keeps what the host gives: its own words round it.
    EXPECT(E->set(g.e,FIRST,0.4)==OK && E->get(g.e,FIRST)==0.4 && E->set(g.e,FIRST,0)==OK);
    void *q;U id=0;
    EXPECT(E->query(g.e,midiID,&q)==OK);
    EXPECT(VT(Midi,q)->assign(q,0,3,1,&id)==OK && id==FIRST+MANY-1);
    EXPECT(VT(Midi,q)->assign(q,0,2,1,&id)!=OK && VT(Midi,q)->assign(q,0,3,2,&id)!=OK && VT(Midi,q)->assign(q,1,3,1,&id)!=OK);
    VT(Midi,q)->release(q);
    EXPECT(E->query(g.e,expressionID,&q)==OK);
    Expression e;const Expressions *x=VT(Expressions,q);U kinds[4]={0,1,2,5};
    EXPECT(sizeof e==816 && x->count(q,0,0)==4 && x->count(q,1,0)==0 && x->count(q,0,16)==0);
    for(int i=0;i<4;i++)EXPECT(x->info(q,0,0,i,&e)==OK && e.id==kinds[i] && e.value.high==1 && e.part==-1 && e.control==0xffffffff && e.flags==(i==1 || i==2));
    EXPECT(x->info(q,0,0,4,&e)!=OK);
    EXPECT(x->format(q,0,0,2,0.55,text)==OK && text[0]=='1' && text[1]=='2' && text[2]=='.' && text[3]=='0' && x->parse(q,0,0,2,text,&v)==OK && fabs(v-0.55)<1e-9);
    EXPECT(x->format(q,0,0,0,0,text)==OK && text[0]=='-' && text[1]=='i' && x->parse(q,0,0,0,text,&v)==OK && v==0);
    x->release(q);
    return 0;
}
static int everything_at_first(void){
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && records==MANY+1);
    EXPECT(is(0,0,7,0,0,0,0,0)); // no sound comes in
    for(int j=0;j<MANY;j++)EXPECT(is(1+j,0,4,j,start_of(j),1,0,0));
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && records==1); // and then only what is new
    EXPECT(P->tail(g.p)==1001 && P->latency(g.p)==0);
    return 0;
}
static Event note(I at,int off,int key,float velocity,I id,float tuning){
    Event e={0};e.offset=at;e.type=(W)off;
    if(off){e.off.channel=2;e.off.pitch=(int16_t)key;e.off.velocity=velocity;e.off.id=id;}
    else{e.on.channel=2;e.on.pitch=(int16_t)key;e.on.velocity=velocity;e.on.id=id;e.on.tuning=tuning;}
    return e;
}
static int each_message(void){
    Event e[6]={note(300,0,60,0.5f,7,25),note(300,1,60,0.25f,7,0),note(-5,0,61,1,-1,0),note(9999,0,62,1,8,0)};
    e[4].offset=200;e[4].type=3;{struct {int16_t channel,pitch;float value;I id;} v={2,60,0.75f,7};memcpy(&e[4].storage,&v,sizeof v);}
    e[5].offset=250;e[5].type=4;{struct {U type;I id;double value;} v={2,7,0.625};memcpy(&e[5].storage,&v,sizeof v);}
    Notes list={&notes,6,e};
    Curve c[4]={{&curve,FIRST+3,3,{10,300,400},{0.5,0.25,2}},{&curve,77,1,{0},{0.5}},{&curve,FIRST+MANY-1,1,{20},{0.125}},{&curve,FIRST,1,{30},{0.4}}};
    Moves m={&moves,4,c};
    EXPECT(run(N,&list,&m,NULL,0)==OK && records==11);
    // In the order of their samples; at one sample as the host gave them, controls before notes.
    EXPECT(is(0,0,7,0,0,0,0,0) && is(1,0,0,2,61,1,-1,0) && is(2,10,4,3,0.5,0,0,0) && is(3,20,4,MANY-1,0.125,0,0,0) && is(4,30,4,0,0.4,0,0,0));
    EXPECT(is(5,200,2,2,60,0.75,7,0) && is(6,250,3,7,2,0.625,0,0) && is(7,300,4,3,0.25,0,0,0));
    EXPECT(is(8,300,0,2,60,0.5,7,25) && is(9,300,1,2,60,0.25,7,0) && is(10,N-1,0,2,62,1,8,0));
    // A bus that is switched off is not heard.
    EXPECT(C->activate(g.c,1,0,0,0)==OK && run(N,&list,NULL,NULL,0)==OK && records==1 && C->activate(g.c,1,0,0,1)==OK);
    // Many, all turned round: none is lost and the order is right.
    static Event many[400];
    for(int i=0;i<400;i++)many[i]=note((399-i)/2,0,i%128,1,i,0);
    list=(Notes){&notes,400,many};
    EXPECT(run(N,&list,NULL,NULL,0)==OK && records==401);
    for(int i=1;i<400;i++)EXPECT(said[i][0]==(i-1)/2 && (i%2 || said[i][5]==said[i-1][5]+1));
    // More than there is room for: no fault, half of the room is theirs.
    static Event crowd[20000];
    for(int i=0;i<20000;i++)crowd[i]=note(0,0,60,1,i,0);
    list=(Notes){&notes,20000,crowd};
    EXPECT(run(N,&list,NULL,NULL,0)==OK && records==8193);
    return 0;
}
static int place_and_input(void){
    Context x={0};x.flags=2|1<<9|1<<10|1<<13;x.frame=4800;x.quarter=1.5;x.bpm=123;x.beats=7;x.denominator=8;x.bar=99;
    for(int i=0;i<N;i++){g.in[0][i]=0.25;g.in[1][i]=i==5?NAN:i==6?1e30:i/(double)N;}
    EXPECT(run(N,NULL,NULL,&x,1)==OK && records==2 && is(0,0,7,0,0,0,0,0)); // its input is still off
    EXPECT(is(1,0,5,1|4|8|16|64,4800,123,1.5,99) && said[1][7]==1024*7+8);
    for(int i=0;i<N;i++)EXPECT(g.out[1][i]==0);
    EXPECT(C->activate(g.c,0,0,0,1)==OK && run(N,NULL,NULL,NULL,1)==OK && records==1 && is(0,0,7,1,0,0,0,0));
    for(int i=0;i<N;i++)EXPECT(g.out[1][i]==(i==5 || i==6?0:0.25*i/N));
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && is(0,0,7,0,0,0,0,0)); // on, but nothing comes
    for(int i=0;i<N;i++)EXPECT(g.out[1][i]==0);
    // What the host calls silent is silence, whatever lies there.
    double *from[2]={g.in[0],g.in[1]},*to[2]={g.out[0],g.out[1]};
    for(U flags=1;flags<4;flags++){
        Audio out={2,0,{.d=to}},in={2,flags,{.d=from}};
        Block s={0,1,N,1,1,&in,&out,NULL,NULL,NULL,NULL,NULL};
        EXPECT(P->process(g.p,&s)==OK && g.out[0][8+2]==(flags!=3));
        for(int i=7;i<N;i++)EXPECT(g.out[1][i]==(flags&2?0:0.25*i/N));
    }
    // One memory for in and out.
    double *both[2]={g.out[0],g.out[1]};Audio io={2,0,{.d=both}};
    for(int i=0;i<N;i++)g.out[1][i]=i/(double)N;
    Block b={0,1,N,1,1,&io,&io,NULL,NULL,NULL,NULL,NULL};
    EXPECT(P->process(g.p,&b)==OK);
    for(int i=0;i<N;i++)EXPECT(g.out[1][i]==0.25*i/N);
    // No output, and no samples: a control lands all the same and time does not move.
    Curve c={&curve,FIRST+9,1,{0},{0.75}};Moves m={&moves,1,&c};
    Block none_={0,1,0,0,0,NULL,NULL,&m,NULL,NULL,NULL,NULL};
    EXPECT(P->process(g.p,&none_)==OK);
    b=(Block){0,1,N+1,0,1,NULL,&io,NULL,NULL,NULL,NULL,NULL};EXPECT(P->process(g.p,&b)!=OK); // longer than promised
    return 0;
}
// The end of a held key is in a block that is refused. The next good block is then a new beginning, once: the sound
// is told to rest, a window's keys are let go, the wheel is back, and every control comes again.
static int refused(void){
    Event on=note(3,0,60,1,7,0),off=note(3,1,60,0,7,0);Notes begins={&notes,1,&on},ends={&notes,1,&off};
    Curve w={&curve,FIRST+MANY-1,1,{0},{0.125}};Moves m={&moves,1,&w};
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && run(N,&begins,&m,NULL,0)==OK && records==3);
    double rests=g.out[0][1];
    EXPECT(run(N+1,&ends,NULL,NULL,0)!=OK && run(N+1,NULL,NULL,NULL,0)!=OK && run(N,NULL,NULL,NULL,0)==OK);
    if(g.out[0][1]!=rests+1){printf("FAIL after a refused block the sound was told to rest %g times, not once\n",g.out[0][1]-rests);return 1;}
    EXPECT(rows()==1 && said[0][1]==9 && records==MANY+2 && is(MANY+1,0,4,MANY-1,start_of(MANY-1),1,0,0));
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && records==1 && g.out[0][1]==rests+1);
    // Only paused after a refused block, not switched off: the mark stays until the sound has been told.
    EXPECT(run(N+1,&ends,NULL,NULL,0)!=OK && P->start(g.p,0)==OK && P->start(g.p,1)==OK && run(N,NULL,NULL,NULL,0)==OK);
    if(g.out[0][1]!=rests+2){printf("FAIL a refused block and then a pause: the sound was told to rest %g times, not once\n",g.out[0][1]-rests-1);return 1;}
    EXPECT(rows()==1 && run(N,NULL,NULL,NULL,0)==OK && records==1 && g.out[0][1]==rests+2);
    // Switched off after a refused block: that is one rest too, and not a second in the next block.
    EXPECT(run(N+1,NULL,NULL,NULL,0)!=OK && !plug_off() && C->active(g.c,1)==OK && P->start(g.p,1)==OK);
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && g.out[0][1]==rests+3 && run(N,&begins,&m,NULL,0)==OK && records==3 && g.out[0][1]==rests+3);
    return 0;
}
static uint32_t crc(const Byte *p,I n){uint32_t c=~0u;while(n--){c^=*p++;for(int k=0;k<8;k++)c=c>>1^(0x82F63B78u&(0u-(c&1)));}return ~c;}
static double in_song(Tape *t,int j){double v;memcpy(&v,t->data+28+12*j,8);return v;}
static void seal(Tape *t){uint32_t c=crc(t->data,t->size-4);memcpy(t->data+t->size-4,&c,4);}
static int song(void){
    static Tape a,b;a.vt=b.vt=&tape;
    EXPECT(C->save(g.c,&a)==OK && a.size==SONG && in_song(&a,9)==0.75 && in_song(&a,3)==0.25 && in_song(&a,4)==4/256.0);
    b=a;double v=0.5;memcpy(b.data+28+12*150,&v,8);seal(&b);
    EXPECT(C->restore(g.c,&b)==OK && P->tail(g.p)==1001);
    b.at=0;EXPECT(E->sync(g.e,&b)==OK && E->get(g.e,FIRST+150)==0.5 && E->get(g.e,FIRST+9)==0.75);
    EXPECT(E->set(g.e,FIRST+MANY-1,0.3)==OK && !(b.at=0) && E->sync(g.e,&b)==OK && E->get(g.e,FIRST+MANY-1)==0.3);
    // Told all of them again, as a jump. The one that is not saved stays where the player has it.
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && records==MANY+1 && is(151,0,4,150,0.5,1,0,0) && is(MANY,0,4,MANY-1,0.125,1,0,0));
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && records==1);
    b.at=0;EXPECT(C->restore(g.c,&b)==OK && run(N,NULL,NULL,NULL,0)==OK && records==1); // the same song: nothing jumps
    // Its first block is one that the host spoils: the next one brings the song all the same.
    Tape other=b;double x=0.625;memcpy(other.data+28+12*150,&x,8);seal(&other);other.at=0;
    Event nothing;Notes bad={&refusing,1,&nothing};Curve c={&curve,FIRST+8,1,{0},{0.25}};Moves m={&moves,1,&c};
    EXPECT(C->restore(g.c,&other)==OK && run(N,&bad,&m,NULL,0)!=OK && run(N,NULL,NULL,NULL,0)==OK);
    EXPECT(rows()==1 && records==MANY+2 && is(152,0,4,150,0.625,1,0,0) && is(10,0,4,8,0.25,1,0,0));
    Curve w={&curve,FIRST+MANY-1,1,{0},{0.125}};m.all=&w;EXPECT(run(N,NULL,&m,NULL,0)==OK); // the wheel, where it was
    b.at=0;EXPECT(C->restore(g.c,&b)==OK && run(N,NULL,NULL,NULL,0)==OK && run(N,NULL,NULL,NULL,0)==OK && records==1);
    // Damaged, cut short, with a tail or impossible: refused, and all stays as it was.
    Tape was=b;
    for(int i=0;i<4;i++){
        b=was;b.at=0;
        if(i==0)b.data[40]^=1;
        if(i==1)b.size-=5;
        if(i==2)b.size+=1;
        if(i==3){U n=0xffffffff;memcpy(b.data+20,&n,4);}
        EXPECT(C->restore(g.c,&b)!=OK && run(N,NULL,NULL,NULL,0)==OK && records==1);
    }
    // An older song with one control: the rest takes its start.
    b=was;b.at=0;U n=1;memcpy(b.data+20,&n,4);memcpy(b.data+28,&v,8);b.size=24+12+4;seal(&b);
    EXPECT(C->restore(g.c,&b)==OK && run(N,NULL,NULL,NULL,0)==OK && records==MANY+1);
    EXPECT(is(1,0,4,0,0.5,1,0,0) && is(151,0,4,150,150/256.0,1,0,0) && is(MANY,0,4,MANY-1,0.125,1,0,0));
    // How long it rings on is known with the song, not with the first block.
    b=was;b.at=0;memcpy(b.data+28,&v,8);memcpy(b.data+28+12*1,&v,8);seal(&b);
    EXPECT(C->restore(g.c,&b)==OK && P->tail(g.p)==1128 && run(N,NULL,NULL,NULL,0)==OK && P->tail(g.p)==1128);
    return 0;
}
static int off_and_on(void){
    double rests=g.out[0][1];
    // Off and on, the same sound: told to rest once, to let go of everything that a window
    // held, the wheel is back, and it hears every control again.
    EXPECT(!plug_off() && C->active(g.c,1)==OK && P->start(g.p,1)==OK && run(N,NULL,NULL,NULL,0)==OK && g.out[0][1]==rests+1);
    EXPECT(rows()==1 && said[0][1]==9 && records==MANY+2 && is(MANY+1,0,4,MANY-1,start_of(MANY-1),1,0,0) && is(2,0,4,0,0.5,1,0,0));
    // A new rate opens a new sound, which hears them too.
    EXPECT(!plug_off() && !plug_on(1,0) && run(N,NULL,NULL,NULL,0)==OK && rows()==1 && records==MANY+2 && g.out[0][1]==0);
    // 32 bits and an output that nobody wants.
    EXPECT(!plug_off() && !plug_on(0,1));
    static float l[N],r[N],il[N],ir[N];float *to[2]={l,r},*from[2]={il,ir};
    for(int i=0;i<N;i++)ir[i]=(float)i/N;
    Audio out={2,0,{.f=to}},in={2,0,{.f=from}};
    Block b={0,0,N,1,1,&in,&out,NULL,NULL,NULL,NULL,NULL};
    EXPECT(P->process(g.p,&b)==OK && l[0]==MANY+2);
    for(int i=0;i<N;i++)EXPECT(r[i]==0.25f*ir[i]);
    EXPECT(out.silent==0);
    b.bits=1;EXPECT(P->process(g.p,&b)!=OK); // not what was agreed
    EXPECT(!plug_off() && !plug_on(1,0) && run(N,NULL,NULL,NULL,0)==OK);
    return 0;
}

// orng_made's number, on its way to the sound and to the window. The witness calls this for each thing it hears.
#ifdef _WIN32
#define SHOWN __declspec(dllexport)
static void rest_a_little(void){Sleep(1);}
#else
#include <unistd.h>
#define SHOWN __attribute__((visibility("default"),used))
static void rest_a_little(void){usleep(200);}
#endif
enum { LIVES=20000 };
static atomic_int lives,dead_joins,sound_joins,window_joins,frames;
static atomic_uchar living[LIVES+1];
static uint64_t opened,joined_sound,sound_number,window_number,window_handed; // the newest of each
static int unjoined;                                                          // sounds that closed without a number
static int slow;                                                              // a join takes its time, so that an end can come in between
SHOWN uint64_t probe_join(U what,uint64_t made,uint64_t other){
    if(what==1){int n=atomic_fetch_add(&lives,1)+1;if(n<=LIVES)atomic_store(&living[n],1);return (uint64_t)n;}
    if(what==2){if(made && made<=LIVES)atomic_store(&living[made],0);}
    if(what==3 || what==4){
        int well=made && made<=LIVES && atomic_load(&living[made]);
        if(slow){rest_a_little();well=well && atomic_load(&living[made]);}
        if(!well)atomic_fetch_add(&dead_joins,1);
    }
    if(what==3){atomic_fetch_add(&sound_joins,1);sound_number=made;joined_sound=other;}
    if(what==4){atomic_fetch_add(&window_joins,1);window_number=made;window_handed=other;}
    if(what==5)opened=other;
    if(what==6 && other!=joined_sound && other==opened)unjoined++;
    if(what==7)atomic_fetch_add(&frames,1);
    return 0;
}
static int joins(void){
    // One number for the sound at every rate, and it is there before the first block.
    int n=atomic_load(&lives),s=atomic_load(&sound_joins);
    EXPECT(n>0 && sound_number==(uint64_t)n && joined_sound==opened && !unjoined);
    for(int i=1;i<=2;i++){
        if(plug_off())return 1;
        Setup rate={0,1,N,i==1?96000:48000};
        EXPECT(P->setup(g.p,&rate)==OK && atomic_load(&sound_joins)==s+i && sound_number==(uint64_t)n && joined_sound==opened);
        EXPECT(C->active(g.c,1)==OK && P->start(g.p,1)==OK && run(N,NULL,NULL,NULL,0)==OK);
    }
    // The host ends the processor and begins it again: a new number, and the sound that lived on gets it.
    if(plug_off())return 1;
    uint64_t same=joined_sound;
    EXPECT(C->term(g.c)==OK && !atomic_load(&living[n]) && C->init(g.c,NULL)==OK);
    EXPECT(atomic_load(&lives)==n+1 && sound_number==(uint64_t)n+1 && joined_sound==same && atomic_load(&living[n+1]));
    EXPECT(!unjoined && !atomic_load(&dead_joins));
    return plug_on(1,0);
}

#ifdef __APPLE__
typedef struct {
    UNKNOWN; I (*supports)(void *,const char *), (*attach)(void *,void *,const char *), (*remove)(void *);
} View;
typedef struct { UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *); } Joint;
GUID(jointID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
@interface Fake : NSEvent { @public NSEventType what; NSPoint at; NSInteger which; } @end
@implementation Fake
- (NSEventType)type{return what;}
- (NSPoint)locationInWindow{return at;}
- (NSEventModifierFlags)modifierFlags{return 0;}
- (NSTimeInterval)timestamp{return 2.5;}
- (NSInteger)buttonNumber{return which;}
- (NSInteger)clickCount{return 1;}
- (NSWindow *)window{return nil;}
@end
static NSView *child;
static Fake *event(NSEventType type,int which){
    Fake *e=[[[Fake alloc] init] autorelease];e->what=type;e->which=which;e->at=[child convertPoint:NSMakePoint(20,20) toView:nil];return e;
}
static atomic_int over,heard;
static atomic_int torn,gaps,whole;
static void *blocks(void *p){
    int next=0,any=1;
    for(int last=0;!last;){
        last=atomic_load(&over);
        run(N,NULL,NULL,NULL,0);
        for(int i=0;i<rows();i++){
            if(said[i][1]==9){any=1;gaps++;continue;}
            int row=(int)said[i][2];
            if(said[i][1]!=4 || row<0 || row>63 || (!any && row!=next))torn++;
            next=(row+1)%64;any=0;whole++;
        }
        atomic_fetch_add(&heard,1);
    }
    return p;
}
static int window(void){
    void *ends[2],*view;
    EXPECT(C->query(g.c,jointID,&ends[0])==OK && E->query(g.e,jointID,&ends[1])==OK);
    EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
    NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,100,100) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=NO;
    view=E->view(g.e,"editor");
    EXPECT(view && VT(View,view)->attach(view,win.contentView,"NSView")==OK && win.contentView.subviews.count==1);
    child=win.contentView.subviews.firstObject;
    EXPECT(run(N,NULL,NULL,NULL,0)==OK);
    [child mouseDown:event(NSEventTypeLeftMouseDown,0)];
    // It waits for a block with samples, and comes once.
    Block empty={0,1,0,0,0,NULL,NULL,NULL,NULL,NULL,NULL,NULL};EXPECT(P->process(g.p,&empty)==OK);
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==1 && said[0][1]==4 && said[0][3]==MANY && run(N,NULL,NULL,NULL,0)==OK && rows()==0);
    // All 672 readings of the sound are there for the window.
    [child performSelector:@selector(tick:) withObject:nil];
    [child mouseDragged:event(NSEventTypeLeftMouseDragged,0)];
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==1 && said[0][1]==5 && said[0][2]==672 && said[0][3]==671 && said[0][4]==MANY);
    [child mouseUp:event(NSEventTypeLeftMouseUp,0)];
    // Four times 64 find room and stay in order, a fifth does not: then one row that lets go of everything.
    for(int i=0;i<4;i++)[child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==256);
    for(int i=0;i<256;i++)EXPECT(said[i][1]==4 && said[i][2]==i%64);
    for(int i=0;i<5;i++)[child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==1 && said[0][1]==9 && said[0][2]==0);
    [child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==64);
    // The sound stops: what still waits is given up in the same way, not played later.
    [child mouseDown:event(NSEventTypeLeftMouseDown,0)];
    EXPECT(!plug_off() && !plug_on(1,0) && run(N,NULL,NULL,NULL,0)==OK && rows()==1 && said[0][1]==9);
    // Pressed ten times while nothing runs: none of them sounds when it starts again.
    EXPECT(!plug_off());
    for(int i=0;i<10;i++)[child mouseDown:event(NSEventTypeLeftMouseDown,0)];
    EXPECT(!plug_on(1,0) && run(N,NULL,NULL,NULL,0)==OK && rows()==1 && said[0][1]==9);
    // Hands and blocks at the same time: what arrives is whole and in its order, and after
    // a gap comes the row with 9 before anything else.
    pthread_t sound;
    EXPECT(!pthread_create(&sound,NULL,blocks,NULL));
    for(int i=0;i<3000;i++){
        [child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
        if(i%50)continue;
        while(atomic_load(&heard)<i/50*8){} // now and then the sound catches up
        // Where both threads share one processor, 50 presses can always come at once: then
        // there is a gap each time and nothing else. So two blocks take what waits, and two
        // presses that now have room are heard whole.
        for(int was=atomic_load(&heard);atomic_load(&heard)-was<2;){}
        int before=atomic_load(&whole);
        for(int k=0;k<2;k++)[child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
        for(int was=atomic_load(&heard);atomic_load(&heard)-was<2;){}
        EXPECT(whole-before==128);
    }
    atomic_store(&over,1);pthread_join(sound,NULL);
    printf("        %d rows heard while hands and blocks ran together, %d times let go, %d out of order\n",whole,gaps,torn);
    EXPECT(!torn && gaps && whole);
    // The window closes under a hand.
    [child mouseDown:event(NSEventTypeLeftMouseDown,0)];
    EXPECT(VT(View,view)->remove(view)==OK && !VT(View,view)->release(view));
    EXPECT(run(N,NULL,NULL,NULL,0)==OK && rows()==2 && said[0][1]==4 && said[1][1]==9);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    return 0;
}
static void picture(void){[child performSelector:@selector(tick:) withObject:nil];}
static atomic_int ending;
static void *end_and_begin(void *p){ // a host that ends and begins a processor on a thread of its own
    int enough=atomic_load(&window_joins)+300;
    for(int i=0;i<15000 && atomic_load(&window_joins)<enough;i++){C->term(g.c);C->init(g.c,NULL);rest_a_little();}
    atomic_store(&ending,1);
    return p;
}
static int window_joined(void){
    if(plug_off())return 1;
    void *ends[2],*view;
    int w=atomic_load(&window_joins);
    EXPECT(C->query(g.c,jointID,&ends[0])==OK && E->query(g.e,jointID,&ends[1])==OK);
    NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,100,100) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=NO;
    view=E->view(g.e,"editor");
    EXPECT(view && VT(View,view)->attach(view,win.contentView,"NSView")==OK && win.contentView.subviews.count==1);
    child=win.contentView.subviews.firstObject;
    // Nobody has joined the halves yet: the window lives without a number.
    for(int i=0;i<20;i++)picture();
    EXPECT(atomic_load(&window_joins)==w);
    // Now they are: with the next picture it has the processor's number, once, and a picture comes for it.
    EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
    int f=atomic_load(&frames);
    picture();
    EXPECT(atomic_load(&window_joins)==w+1 && window_number==sound_number && window_handed==7 && atomic_load(&frames)==f+1);
    for(int i=0;i<20;i++)picture();
    EXPECT(atomic_load(&window_joins)==w+1 && atomic_load(&frames)==f+1);
    // The processor ends: no number that has gone. It begins again: the new one.
    EXPECT(C->term(g.c)==OK);
    for(int i=0;i<20;i++)picture();
    EXPECT(atomic_load(&window_joins)==w+1 && C->init(g.c,NULL)==OK);
    picture();
    EXPECT(atomic_load(&window_joins)==w+2 && window_number==(uint64_t)atomic_load(&lives) && window_number==sound_number);
    // Another processor under the same window, forty times: its desk may lie where the old one was.
    for(int i=0;i<40;i++){
        for(int k=0;k<2;k++)VT(Joint,ends[k])->part(ends[k],ends[1-k]);
        VT(Joint,ends[0])->release(ends[0]);
        P->release(g.p);
        EXPECT(C->term(g.c)==OK && C->release(g.c)==0);
        Class a;
        EXPECT(VT(Factory,factory)->get(factory,0,&a)==OK && VT(Factory,factory)->create(factory,a.cid,componentID,&g.c)==OK && C->init(g.c,NULL)==OK);
        EXPECT(C->query(g.c,processorID,(void **)&g.p)==OK && C->query(g.c,jointID,&ends[0])==OK);
        EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
        picture();
        EXPECT(atomic_load(&window_joins)==w+3+i && window_number==(uint64_t)atomic_load(&lives));
    }
    // It ends and begins on another thread while pictures come: a window is never handed a number that has gone.
    pthread_t other;int dead=atomic_load(&dead_joins),many=atomic_load(&window_joins);
    slow=1;
    EXPECT(!pthread_create(&other,NULL,end_and_begin,NULL));
    while(!atomic_load(&ending))picture();
    pthread_join(other,NULL);
    slow=0;picture();
    EXPECT(atomic_load(&dead_joins)==dead && atomic_load(&window_joins)>=many+300 && window_number==(uint64_t)atomic_load(&lives));
    printf("        %d numbers handed to a window while its processor ended and began\n",atomic_load(&window_joins)-many);
    EXPECT(VT(View,view)->remove(view)==OK && !VT(View,view)->release(view));
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    return plug_on(1,0);
}
#endif

#define STEP(f) do{if(f())return 1;printf("ok      %s\n",#f);}while(0)
// Numbers too small to hear are zero while a block runs, and the host's thread counts as before, also after a refused block.
static int tiny(void){
    const uint64_t before=plain_way(),ways[]={before,before|ROUND,before|ROUND|TINY};
    const double least=DBL_MIN,put[4]={1.5*least,0.75*least,8*least,0.5};
    EXPECT(!plug_off() && !plug_on(1,1));
    for(int k=0;k<3;k++){
        for(int i=0;i<N;i++){g.in[0][i]=0;g.in[1][i]=put[i%4];}
        go(ways[k]);I refused=run(N+1,NULL,NULL,NULL,1);uint64_t then=way();
        I rc=run(N,NULL,NULL,NULL,1);uint64_t after=way();go(before);
        EXPECT(refused!=OK && then==ways[k] && rc==OK && after==ways[k]);
        EXPECT(g.out[1][16]==0 && g.out[1][17]==0 && g.out[1][18]==2*least && g.out[1][19]==0.125);
    }
    EXPECT(!plug_off() && !plug_on(1,0));
    return 0;
}
static int all(void){
    if(plug_open())return 1;
    STEP(face);
    // Nothing was set up yet: no sound, but a control that a stopped host sends is kept.
    EXPECT(run(N,NULL,NULL,NULL,0)!=OK);
    static Tape t;double v=0;
    for(int i=0;i<2;i++){
        Curve c={&curve,FIRST+5,1,{0},{i?start_of(5):0.9}};Moves m={&moves,1,&c};
        Block b={0,1,0,0,0,NULL,NULL,&m,NULL,NULL,NULL,NULL};
        t=(Tape){.vt=&tape};
        EXPECT(P->process(g.p,&b)==OK && C->save(g.c,&t)==OK && (memcpy(&v,t.data+28+12*5,8),v)==(i?start_of(5):0.9));
    }
    if(plug_on(1,0))return 1;
    STEP(everything_at_first);STEP(each_message);STEP(place_and_input);STEP(refused);STEP(song);STEP(off_and_on);STEP(joins);
#ifdef __APPLE__
    STEP(window_joined);STEP(window); // in this order: once joined, a window's side keeps its way to a processor that lives
#endif
    STEP(tiny);
    if(plug_off() || plug_close())return 1;
    for(int i=1;i<=atomic_load(&lives);i++)EXPECT(!atomic_load(&living[i]));
    EXPECT(!unjoined && !atomic_load(&dead_joins));
    return 0;
}
int main(int argc,char **argv){
    void *lib=argc==2?open_library(argv[1]):NULL;
    if(!lib){fprintf(stderr,"Give the library of tests/inst/witness\n");return 2;}
    factory=((void *(*)(void))entry_of(lib))();
    if(!factory){printf("FAIL no factory\n");return 1;}
#ifdef __APPLE__
    int rc;@autoreleasepool{[NSApplication sharedApplication];rc=all();}
#else
    int rc=all();
#endif
    return rc;
}
