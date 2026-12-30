// A badly behaved VST3 for testing the offline host. It asks the host every
// awkward question it can think of, prints the answers, and breaks one promise
// at a time, chosen by the environment variable RUDE. Test only.
#include "abi.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#define SHOW __declspec(dllexport)
#else
#define SHOW __attribute__((visibility("default")))
#endif
#define SAY(...) (printf(__VA_ARGS__),fflush(stdout))
static int rude(const char *what){const char *s=getenv("RUDE");return s && !strcmp(s,what);}
static int synth(void){const char *s=getenv("RUDE");return s && !strncmp(s,"notes",5);}
static const char *answer(I r){
    return r==OK?"ok":r==NO?"no":r==INVALID?"invalid":r==UNIMPL?"unimplemented":r==NO_INTERFACE?"no interface":"other";
}
#define ASK(what,call) SAY("  %s: %s\n",what,answer(call))

static const Byte cid[16]={'R','u','d','e','G','u','e','s','t','T','e','s','t','0','0','1'};
static const Factory factory_table; static const Component unit_table;
static const Processor audio_table; static const Controller edit_table;
static struct {const void *vt;} factory={&factory_table},unit={&unit_table},audio={&audio_table},edit={&edit_table};
static double value=0.5; static void *card,*handler; static I frames; static int wide;

// "apart": two halves that show no knobs before they have met, and a reader that
// asks for more than there is. Good plug-ins from other kits do both.
GUID(linkID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
static int apart(void){const char *s=getenv("RUDE");return s && !strncmp(s,"apart",5);}
typedef struct {UNKNOWN; I (*meet)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *);} Link;
static const Link link_table;
static struct {const void *vt;} unit_end={&link_table},edit_end={&link_table};
static void *met[2];
static const char *half(int k){return k?"controller":"processor";}
static I meet(void *p,void *other){
    int k=p==&edit_end; SAY("%s meets %s\n",half(k),other==&edit_end || other==&unit_end?"the other half":"somebody");
    if(k && rude("apart-half"))return NO;
    met[k]=other;return OK;
}
static I part(void *p,void *other){
    int k=p==&edit_end; SAY("%s parts from %s\n",half(k),other && met[k]==other?"it":"nobody");
    met[k]=NULL;return OK;
}
static I query(void *p,ID id,void **out){
    *out=NULL;
    if(apart() && p==&unit && eq(id,controllerID))return NO_INTERFACE;
    if(apart() && eq(id,linkID)){*out=p==&edit?&edit_end:&unit_end;return OK;}
    if(eq(id,componentID))*out=&unit;
    else if(eq(id,processorID) && !rude("no-processor"))*out=&audio;
    else if(eq(id,controllerID))*out=&edit;
    else if(eq(id,factoryID))*out=&factory;
    return *out?OK:NO_INTERFACE;
}
static U one(void *p){(void)p;return 1;}
static I end(void *p){if(apart())SAY("%s ends\n",half(p==&edit));return OK;}
static I pass(void *p,void *m){(void)p;(void)m;return OK;}
static const Link link_table={query,one,one,meet,part,pass};
static I greedy(const char *who,void *s){
    Byte b[64]; I n=-1,r=VT(Stream,s)->read(s,b,64,&n); SAY("%s, met %d, reads 64: %s, got %d\n",who,met[0]!=NULL && met[1]!=NULL,answer(r),n);
    if(r || n!=8)return ERROR;
    memcpy(&value,b,8);return OK;
}

// Host objects.
static void identity(const char *name,void *p,ID own){
    void *out=(void *)1;
    ASK(name,VT(Unknown,p)->query(p,own,&out)); SAY("  itself: %d\n",out==p);
    ASK("as unknown",VT(Unknown,p)->query(p,unknownID,&out)); SAY("  itself: %d\n",out==p);
    out=(void *)1; ASK("as a stranger",VT(Unknown,p)->query(p,cid,&out)); SAY("  cleared: %d\n",out==NULL);
    ASK("no ID",VT(Unknown,p)->query(p,NULL,&out)); ASK("nowhere to put it",VT(Unknown,p)->query(p,own,NULL));
    U up=VT(Unknown,p)->retain(p),down=VT(Unknown,p)->release(p); SAY("  held %u %u\n",up,down);
}
typedef struct {UNKNOWN; I (*name)(void *,W *); I (*create)(void *,ID,ID,void **);} Application;
static I begin(void *p,void *host){
    (void)p;
    if(host && !card && rude("ask")){
        SAY("host name card\n"); identity("name card",host,applicationID);
        W name[128]={0}; ASK("name",VT(Application,host)->name(host,name));
        for(int i=0;name[i];i++)SAY("%c",(char)name[i]);
        void *made=(void *)1; ASK("\n  create",VT(Application,host)->create(host,cid,cid,&made)); SAY("  cleared: %d\n",made==NULL);
        ASK("create nowhere",VT(Application,host)->create(host,cid,cid,NULL));
    }
    if(card && host!=card)SAY("ANOTHER name card\n");
    card=host;
    return rude("init")?ERROR:OK;
}
static I set_handler(void *p,void *h){
    (void)p;handler=h;
    if(h && rude("ask")){
        SAY("edit handler\n"); identity("handler",h,handlerID);
        const EditHandler *t=VT(EditHandler,h);
        ASK("begin",t->begin(h,1)); ASK("perform",t->perform(h,1,0.5)); ASK("end",t->end(h,1));
        I flags[]={0,4,16,32,52,1,2,8,-1}; for(int i=0;i<9;i++){SAY("  restart %d",flags[i]);ASK("",t->restart(h,flags[i]));}
    }
    return OK;
}
static void ask_changes(void *c){
    const Changes *t=VT(Changes,c); I n=t->count(c),index=77; U id=1;
    SAY("changes: %d lanes\n",n); identity("changes",c,changesID);
    SAY("  before the first %d, after the last %d, added %d\n",t->get(c,-1)!=NULL,t->get(c,n)!=NULL,t->add(c,&id,&index)!=NULL);
    for(I i=0;i<n;i++){
        void *q=t->get(c,i); const Queue *u=VT(Queue,q); I m=u->count(q),at=-5; double v=-5;
        SAY("  lane %d is control %u with %d points\n",i,u->id(q),m); identity("lane",q,queueID);
        ASK("point -1",u->get(q,-1,&at,&v)); ASK("point too far",u->get(q,m,&at,&v)); SAY("  left alone %d %g\n",at,v);
        ASK("no place",u->get(q,0,NULL,&v)); ASK("no value",u->get(q,0,&at,NULL)); ASK("add",u->add(q,0,0.5,&index));
    }
}
static void ask_events(void *e){
    const Events *t=VT(Events,e); I n=t->count(e); struct {Event e; Byte after[16];} x; memset(&x,0xAA,sizeof x);
    SAY("events: %d\n",n); identity("events",e,eventsID);
    ASK("event -1",t->get(e,-1,&x.e)); ASK("event too far",t->get(e,n,&x.e)); ASK("no event",t->get(e,0,NULL)); ASK("add",t->add(e,&x.e));
}
static void ask_stream(void *s,int writing){
    const Stream *t=VT(Stream,s); int64_t at=-9; I n=-9; Byte b[8]={1,2,3,4,5,6,7,8};
    SAY("stream to %s\n",writing?"write":"read"); identity("stream",s,streamID);
    ASK("tell nowhere",t->tell(s,NULL)); ASK("tell",t->tell(s,&at)); SAY("  at %lld\n",(long long)at);
    ASK("seek mode 3",t->seek(s,0,3,&at)); ASK("seek mode -1",t->seek(s,0,-1,&at)); ASK("before the start",t->seek(s,-1,0,&at));
    ASK("far away",t->seek(s,INT64_MAX,0,&at)); ASK("far back",t->seek(s,INT64_MIN,2,&at)); SAY("  at %lld\n",(long long)at);
    if(writing){
        ASK("read",t->read(s,b,4,&n)); SAY("  got %d\n",n);
        ASK("write nothing",t->write(s,NULL,0,&n)); SAY("  wrote %d\n",n);
        ASK("write",t->write(s,b,8,NULL)); ASK("leave a gap",t->seek(s,5,1,&at)); SAY("  at %lld\n",(long long)at);
        ASK("write after it",t->write(s,b,3,&n)); SAY("  wrote %d\n",n); ASK("back from the end",t->seek(s,-1,2,&at)); SAY("  at %lld\n",(long long)at);
        ASK("write over",t->write(s,b,1,&n)); SAY("  wrote %d\n",n);
    }else{
        Byte all[64]={0};
        ASK("read minus",t->read(s,all,-1,&n)); SAY("  got %d\n",n); ASK("read nowhere",t->read(s,NULL,4,&n)); ASK("read nothing",t->read(s,NULL,0,&n));
        ASK("read 6",t->read(s,all,6,&n)); SAY("  got %d\n",n); ASK("read too much",t->read(s,all+6,58,&n)); SAY("  got %d:",n);
        for(I i=0;i<6+n;i++)SAY(" %d",all[i]);
        ASK("\n  read at the end",t->read(s,all,1,NULL)); ASK("to the start",t->seek(s,0,0,NULL));
    }
}

// Component.
static I controller(void *p,Byte *out){
    (void)p;if(!apart())return NO;
    memcpy(out,cid,16);out[15]='2';
#ifdef _WIN32
    ov3_swap_uid(out);
#endif
    return OK;
}
static I mode(void *p,I m){(void)p;(void)m;return OK;}
static I count(void *p,I media,I dir){(void)p;return media?(dir?0:synth()):(dir?1:!synth());}
static I bus(void *p,I media,I dir,I i,Bus *b){
    (void)p;if(i)return INVALID;
    memset(b,0,sizeof *b); b->media=media; b->dir=dir; b->channels=rude("channels")?1:2; ov3_wide(b->name,"Bus"); b->flags=1; return OK;
}
static I route(void *p,void *a,void *b){(void)p;(void)a;(void)b;return NO;}
static I activate(void *p,I m,I d,I i,Byte on){(void)p;(void)m;(void)d;(void)i;(void)on;return rude("activate")?ERROR:OK;}
static I active(void *p,Byte on){(void)p;SAY("active %d\n",on);return on && rude("active")?ERROR:OK;}
static I restore(void *p,void *s){
    (void)p;if(rude("ask"))ask_stream(s,0);
    if(apart())return greedy("processor",s);
    I n; double v; if(VT(Stream,s)->read(s,&v,8,&n))return rude("ask")?OK:ERROR;
    if(!rude("ask"))value=v;
    return OK;
}
static I save(void *p,void *s){
    (void)p;const Stream *t=VT(Stream,s);
    if(rude("save"))return ERROR;
    if(rude("save-empty"))return OK;
    if(rude("save-null")){t->write(s,NULL,4,NULL);t->write(s,&value,8,NULL);return OK;}
    if(rude("save-big")){static Byte big[4096];I n,r;int k=0;while(k<9999 && !(r=t->write(s,big,sizeof big,&n)))k++;SAY("stopped after %d: %s, wrote %d\n",k,answer(r),n);return OK;}
    if(rude("ask")){ask_stream(s,1);return OK;}
    return t->write(s,&value,8,NULL);
}
// Processor.
static I set(void *p,Layout *in,I ni,Layout *out,I no){
    (void)p;SAY("layout %d in %d out, %llx %llx\n",ni,no,in?(unsigned long long)*in:0,(unsigned long long)*out);return rude("layout")?NO:OK;
}
static I get(void *p,I dir,I i,Layout *out){(void)p;(void)dir;(void)i;*out=rude("mono-mask")?MONO:STEREO;return OK;}
static I supports(void *p,I bits){(void)p;return bits && rude("f32-only")?NO:OK;}
static U latency(void *p){(void)p;return 0xfffffff0;}
static I setup(void *p,Setup *s){(void)p;frames=s->max;wide=s->bits;SAY("setup %d %d %d %g\n",s->mode,s->bits,s->max,s->rate);return rude("setup")?ERROR:OK;}
static I start(void *p,Byte on){(void)p;SAY("start %d\n",on);return rude("start")?ERROR:rude("start-unimplemented")?UNIMPL:OK;}
static I process(void *p,Block *d){
    (void)p;
    SAY("block %d %d %d, %d in %d out\n",d->mode,d->bits,d->n,d->ni,d->no);
    if(d->changes){
        void *c=d->changes; if(rude("ask"))ask_changes(c);
        for(I i=0,n=VT(Changes,c)->count(c);i<n;i++){
            void *q=VT(Changes,c)->get(c,i); I m=VT(Queue,q)->count(q);
            for(I j=0;j<m;j++){I at;double v;VT(Queue,q)->get(q,j,&at,&v);if(j<3 || j==m-1)SAY("  control %u at %d is %g\n",VT(Queue,q)->id(q),at,v);value=v;}
        }
    }
    if(d->events){
        void *e=d->events; if(rude("notes-ask"))ask_events(e);
        for(I i=0,n=VT(Events,e)->count(e);i<n;i++){
            struct {Event e; Byte after[16];} x; memset(&x,0xAA,sizeof x);
            I r=VT(Events,e)->get(e,i,&x.e); const Byte *b=(const Byte *)&x; SAY("  event %d %s:",i,answer(r));
            // Bytes 20 to 23 are padding.
            for(unsigned k=0;k<sizeof x;k++)if(k/4!=5)SAY("%s%02x",k%8?"":" ",b[k]);
            SAY("\n");
        }
    }
    if(d->context){const Context *c=d->context;SAY("  clock %x %g %lld %g %g %g %d/%d\n",c->flags,c->rate,(long long)c->frame,c->quarter,c->bar,c->bpm,c->beats,c->denominator);}
    if(rude("process"))return ERROR;
    if(!d->no)return OK;
    for(I i=0;i<d->ni;i++)SAY("  in %d: %d channels, silent %llx\n",i,d->in[i].channels,(unsigned long long)d->in[i].silent);
    if(rude("silent"))d->out[0].silent=2;
    if(rude("silent-all")){d->out[0].silent=3;return OK;}
    for(int k=0;k<2;k++)for(I i=0;i<d->n;i++){
        double x=value*(d->ni?wide?d->in[0].d[k][i]:d->in[0].f[k][i]:k+1);
        if(rude("unwritten") && k && i==d->n-1)continue;
        if(rude("swap") && k)x/=2;
        if(rude("infinite") && k && i==d->n-1)x=INFINITY;
        if(wide)d->out[0].d[k][i]=x; else d->out[0].f[k][i]=(float)x;
    }
    // Leave the host's own lists of channels in disorder for the next block.
    for(I i=0;i<=d->ni;i++){
        Audio *a=i<d->ni?d->in+i:d->out;
        if(rude("swap"))SAY("  channels in order: %d\n",a->f[0]<a->f[1]);
        if(rude("swap")){float *x=a->f[0];a->f[0]=a->f[1];a->f[1]=x;}
        if(rude("clear"))a->f[0]=a->f[1]=NULL;
    }
    return OK;
}
static U tail(void *p){(void)p;return rude("tail")?0xffffffff:7;}
// Controller.
static I sync(void *p,void *s){(void)p;(void)s;return OK;}
static I tell(void *p,void *s){(void)p;return apart()?greedy("controller",s):OK;}
static I controls(void *p){(void)p;return rude("no-controls")?-1:apart() && !met[1]?0:3;}
static I info(void *p,I i,Param *x){
    (void)p;if(i<0 || i>2 || (rude("info") && i==1))return INVALID;
    memset(x,0,sizeof *x); x->id=rude("same-id")?1:1+(U)i; ov3_wide(x->title,"Level"); x->value=0.25*i; x->flags=i==2?2:1; x->steps=i; x->group=-i; return OK;
}
static I format(void *p,U id,double v,W *out){(void)p;(void)id;if(rude("text")){for(int i=0;i<128;i++)out[i]='x';return OK;}char s[32];snprintf(s,32,"%.3f",v);ov3_wide(out,s);return OK;}
static I parse(void *p,U id,W *s,double *out){(void)p;(void)id;*out=rude("text")?7:s[0]=='1';return OK;}
static double same(void *p,U id,double v){(void)p;(void)id;return rude("text")?NAN:v;}
static double shown(void *p,U id){(void)p;(void)id;return rude("text")?-1:value;}
static I take(void *p,U id,double v){(void)p;SAY("  shown %u %g\n",id,v);return rude("refuse") && v>0.9?NO:OK;}
static void *view(void *p,const char *name){(void)p;(void)name;return NULL;}
// Factory.
static I who(void *p,FactoryInfo *f){(void)p;memset(f,0,sizeof *f);return OK;}
static I classes(void *p){(void)p;return rude("many")?5000:rude("no-class")?0:rude("two")?2:1;}
static I class_at(void *p,I i,Class *c){
    (void)p;(void)i;if(rude("class"))return ERROR;
    memset(c,0,sizeof *c);memcpy(c->cid,cid,16);
#ifdef _WIN32
    ov3_swap_uid(c->cid);
#endif
    if(rude("full"))memset(c->category,'x',32+64);
    else {strcpy(c->category,"Audio Module Class");strcpy(c->name,"Rude");}
    return OK;
}
static I make(void *p,ID c,ID id,void **out){(void)p;(void)c;if(rude("create")){*out=NULL;return ERROR;}if(rude("create-nothing")){*out=NULL;return OK;}return query(NULL,id,out);}
static const Factory factory_table={query,one,one,who,classes,class_at,make,NULL};
static const Component unit_table={query,one,one,begin,end,controller,mode,count,bus,route,activate,active,restore,save};
static const Processor audio_table={query,one,one,set,get,supports,latency,setup,start,process,tail};
static const Controller edit_table={query,one,one,begin,end,tell,sync,sync,controls,info,format,parse,same,same,shown,take,set_handler,view};
SHOW void *GetPluginFactory(void){return rude("factory")?NULL:&factory;}
static int entered;
// A Mac may keep the code loaded between two openings, Linux does not.
static int enter(void){SAY("enter\n");entered++;value=0.5;card=NULL;met[0]=met[1]=NULL;return !rude("enter");}
static int leave(void){SAY("leave\n");entered--;return 1;}
#ifdef _WIN32
SHOW char InitDll(void){return (char)enter();}
SHOW char ExitDll(void){return (char)leave();}
#elif defined(__APPLE__)
SHOW _Bool bundleEntry(void *b){return b && enter();}
SHOW _Bool bundleExit(void){return leave();}
#else
SHOW _Bool ModuleEntry(void *b){return b && enter();}
SHOW _Bool ModuleExit(void){return leave();}
#endif
