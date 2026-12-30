// The VST3 names, layouts and IDs follow Steinberg's VST 3.8 pluginterfaces. Keep STEINBERG-LICENSE.txt with this file.
// VST3 factory for multi-parameter processors. Blood supplies the class pair, packet and sound.
#include "abi.h"
#include <stdbool.h>
#include "native.h"
#ifndef _WIN32
#include <pthread.h>
#endif
#include <stdatomic.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

typedef struct {Byte cid[2][16]; char name[64],control[64]; Byte kind;} Description;
static Description desc;
#ifndef _WIN32
static pthread_once_t once=PTHREAD_ONCE_INIT;
#endif
static int ready;
enum { MAX_CONTROLS=32, PRIVATE_WORDS=256, MIN_POINTS=4096, WORDS=259 };
static Param controls[MAX_CONTROLS];
static I control_count,bypass_slot;
#if ORNG_GESTURE
static I knob,knobs; // the editor needs exactly one continuous control
#endif

static void describe(void){
    if(!orng_describe((Byte *)&desc,sizeof desc) || desc.kind==2)return;
#ifdef _WIN32
    ov3_swap_uid(desc.cid[0]);ov3_swap_uid(desc.cid[1]);
#endif
    control_count=orng_controls((Byte *)controls,sizeof controls);
    if(control_count<2 || control_count>MAX_CONTROLS)return;
    bypass_slot=-1;
#if ORNG_GESTURE
    knobs=0;
    for(I i=0;i<control_count;i++)if(!controls[i].steps){knob=i;knobs++;}
#endif
    for(I i=0;i<control_count;i++){
        if(controls[i].flags&65536){
            if(bypass_slot>=0)return;
            bypass_slot=i;
        }
        for(I j=0;j<i;j++)if(controls[i].id==controls[j].id)return;
    }
    ready=bypass_slot>=0;
}
static I slot(U id){
    for(I i=0;i<control_count;i++)if(controls[i].id==id)return i;
    return -1;
}
static const Factory factory;
GUID(contextID,0x2a654303,0xef764e3d,0x95b5fe83,0x730ef6d0);
typedef struct {UNKNOWN; U (*requirements)(void *);} Requirements;
static const Requirements requirements;
static const Processor processor;
static const Component component;
static const Controller controller;
typedef struct Unit Unit;
typedef struct {const void *vt; Unit *unit;} Face;
typedef struct { uint64_t serial; double values[MAX_CONTROLS]; } Preset;
typedef struct { Preset slots[3]; I front,back; _Atomic I middle; } Mailbox;
struct Unit {
    Face main,audio,context,mapping;
#if ORNG_GESTURE
#ifdef _WIN32
    _Atomic DWORD ui_thread;
#endif
    void *handler;
    void *next;          // replaces handler once the running edit has ended
    struct Panel *panel; // borrowed; the view owns a controller reference
    bool swap,calling;   // next is waiting; a host edit call is running
#endif
#if ORNG_MEMORY
    uint64_t memory;     // the plug-in's own Blood value, alive while active
#endif
    _Atomic U refs;
    int initialized,rendered,enabled[2][2],keyed;
    Layout layout,key_layout;
    Setup setup;
    double *io,*key;
    double state[MAX_CONTROLS+1+PRIVATE_WORDS];
    Mailbox snapshot,pending;
    Preset restored;
    _Atomic uint64_t applied;
    I capacity,slots,note_capacity;
    double *points,*notes;
};

static Unit *unit(void *p){return ((Face *)p)->unit;}
static U retain(void *p){return atomic_fetch_add(&unit(p)->refs,1)+1;}
#if ORNG_GESTURE
static void reap(Unit *);
#endif
static U release(void *p){
    Unit *u=unit(p);
#if ORNG_GESTURE
    reap(u); // a view waiting for the main thread may hold the other reference
#endif
    U n=atomic_fetch_sub(&u->refs,1)-1;
    if(!n){
#if ORNG_GESTURE
        if(u->handler)VT(Unknown,u->handler)->release(u->handler);
#endif
#if ORNG_MEMORY
        if(u->memory)orng_close(u->memory);
#endif
        free(u->io);free(u);
    }
    return n;
}
static I query(void *p,ID id,void **out){
    if(!out)return INVALID;
    Unit *u=unit(p);
    *out=NULL;
    bool edit=u->main.vt==&controller;
    if(eq(id,unknownID)||eq(id,baseID)||eq(id,edit?controllerID:componentID))*out=&u->main;
    else if(!edit && eq(id,processorID))*out=&u->audio;
    else if(!edit && eq(id,contextID))*out=&u->context;
    if(!*out)return NO_INTERFACE;
    retain(p);return OK;
}
static I init(void *p,void *host){
    (void)host;
    if(unit(p)->initialized)return NO;
#if defined(_WIN32) && ORNG_GESTURE
    unit(p)->ui_thread=GetCurrentThreadId();
#endif
    unit(p)->initialized=1;return OK;
}
#if ORNG_GESTURE
static I retire(Unit *);
static void redraw(Unit *);
#endif
static I term(void *p){
#if ORNG_GESTURE
    if(unit(p)->main.vt==&controller)return retire(unit(p));
#endif
    unit(p)->initialized=0;return OK;
}
static I controller_id(void *p,Byte *id){
    (void)p;if(!id)return INVALID;
    memcpy(id,desc.cid[1],16);return OK;
}
static I mode(void *p,I m){(void)p;return m>=0 && m<=2 ? OK:NO;}
static I count(void *p,I media,I dir){
    (void)p;
    if(media==0)return dir==1?1:dir==0 && desc.kind!=1?1:0;
    return media==1 && dir==0 && desc.kind==1;
}
static I bus(void *p,I media,I dir,I i,Bus *b){
    if(!b || i<0 || i>=count(p,media,dir))return INVALID;
    *b=(Bus){.media=media,.dir=dir,.channels=media?16:(unit(p)->layout==MONO?1:2),.flags=1};
    if(i==1){
        b->channels=unit(p)->key_layout==MONO?1:2;b->type=1;b->flags=0;
        ov3_wide(b->name,"Key");return OK;
    }
    ov3_wide(b->name,media?"Notes":(dir?"Out":"In"));return OK;
}
static I route(void *p,void *a,void *b){(void)p;(void)a;(void)b;return UNIMPL;}
static I activate(void *p,I media,I dir,I i,Byte on){
    if(i<0 || i>=count(p,media,dir))return INVALID;
    if(i==1){unit(p)->keyed=on;return OK;}
    unit(p)->enabled[media][dir]=on;return OK;
}
static void rest(Unit *u){
    u->rendered=0;
    memset(u->state+control_count+1,0,sizeof(double)*PRIVATE_WORDS);
    u->state[control_count]=u->state[bypass_slot]>=0.5;
}
// Main thread, between setup and processing. The only place that may allocate
// the plug-in's own memory.
static I active(void *p,Byte on){
    Unit *u=unit(p);
    if(!on)rest(u);
#if ORNG_MEMORY
    if(u->memory){orng_close(u->memory);u->memory=0;}
    if(on && !(u->memory=orng_open(u->setup.rate)))return NO;
#endif
    return OK;
}

// One producer and one consumer per direction. The producer owns 'back',
// the consumer owns 'front'. Only the middle index passes between threads.
// Neither thread retries, blocks or reads a buffer the other is writing.
enum { DIRTY=4 };
static void initialize(Mailbox *box){
    box->front=0;box->back=1;atomic_init(&box->middle,2);
}
static void post(Mailbox *box,const double *values,uint64_t serial){
    Preset *dst=&box->slots[box->back];
    dst->serial=serial;
    for(I j=0;j<control_count;j++)
        dst->values[j]=controls[j].steps==1?(values[j]>=0.5):values[j];
    box->back=atomic_exchange(&box->middle,box->back|DIRTY)&~DIRTY;
}
static const Preset *latest(Mailbox *box){
    if(atomic_load(&box->middle)&DIRTY)
        box->front=atomic_exchange(&box->middle,box->front)&~DIRTY;
    return &box->slots[box->front];
}
static void publish(Unit *u){post(&u->snapshot,u->state,0);}
static void apply_pending(Unit *u){
    const Preset *next=latest(&u->pending);
    if(next->serial==atomic_load(&u->applied))return;
    // Reloading an identical preset must not cut an in-flight fade short.
    bool settle=!u->rendered;
    for(I i=0;i<control_count;i++){
        if(u->state[i]!=next->values[i])settle=true;
    }
    memcpy(u->state,next->values,control_count*sizeof(double));
    if(settle)u->state[control_count]=u->state[bypass_slot];
    publish(u);
    atomic_store(&u->applied,next->serial);
}
static I transfer(void *p,void *s,int save){
    if(!s)return INVALID;
    Unit *u=unit(p);
    Byte data[28+12*MAX_CONTROLS];
    I size=28+12*control_count;
    double values[MAX_CONTROLS];
    if(save){
        // Host state calls share the main thread. Preserve read-after-write
        // even while the audio thread is acquiring the new preset.
        const Preset *src=u->restored.serial!=atomic_load(&u->applied)
                          ?&u->restored:latest(&u->snapshot);
        memcpy(values,src->values,control_count*sizeof(double));
        if(!orng_packet(values,control_count,data,size,1))return NO;
    }
    for(I at=0;at<size;){
        I n=0;
        if((save?VT(Stream,s)->write:VT(Stream,s)->read)(s,data+at,size-at,&n)!=OK || n<=0 || n>size-at)return NO;
        at+=n;
    }
    if(!save){
        if(!orng_packet(values,control_count,data,size,0))return NO;
        memcpy(u->restored.values,values,control_count*sizeof(double));
        post(&u->pending,values,++u->restored.serial);
        if(u->main.vt==&controller)apply_pending(u);
#if ORNG_GESTURE
        redraw(u);
#endif
    }
    return OK;
}
static I save(void *p,void *s){return transfer(p,s,1);}
static I load(void *p,void *s){return transfer(p,s,0);}
static I layout(void *p,Layout *in,I ni,Layout *out,I no){
    if(ni!=count(p,0,0) || no!=1 || !out || (ni && (!in || *in!=*out)))return NO;
    if(*out!=MONO && *out!=STEREO)return NO;
    if(ni==2){
        if(in[1]!=MONO && in[1]!=STEREO)return NO;
        unit(p)->key_layout=in[1];
    }
    unit(p)->layout=*out;return OK;
}
static I arrangement(void *p,I dir,I i,Layout *out){
    if(i<0 || i>=count(p,0,dir) || !out)return INVALID;
    *out=i==1?unit(p)->key_layout:unit(p)->layout;return OK;
}
static I supports(void *p,I bits){(void)p;return bits==0 || bits==1 ? OK:NO;}
static U latency(void *p){
    (void)p;return 0;
}
static U tail(void *p){
#if ORNG_TAIL
    return orng_tail(unit(p)->setup.rate);
#else
    return desc.kind==1?(U)ceil(unit(p)->setup.rate*0.15):0;
#endif
}
static I setup(void *p,Setup *s){
    if(!s || supports(p,s->bits) || s->max<1 || s->max>1048576 ||
        !(s->rate>0 && s->rate<=10000000))return INVALID;
    I capacity=s->max>MIN_POINTS?s->max:MIN_POINTS;
    I slots=control_count*2*capacity;
    I notes=desc.kind==1?(capacity>65536?capacity:65536):0;
    double *io=calloc(2*(size_t)s->max+slots+6*(size_t)notes,sizeof(double));
    if(!io)return ERROR;
    Unit *u=unit(p);
    free(u->io);u->io=io;u->setup=*s;u->capacity=capacity;
    u->key=io+2*s->max;
    u->slots=slots;u->points=u->key;
    u->notes=u->points+slots;u->note_capacity=notes;
    return OK;
}
// The audio thread may call this. Forget the sound, keep the memory.
static I start(void *p,Byte on){
    Unit *u=unit(p);
    if(!on){
        rest(u);
#if ORNG_MEMORY
        if(u->memory)orng_clear(u->memory);
#endif
    }
    return OK;
}
static I process(void *p,Block *d){
    Unit *u=unit(p);
    if(!d || d->n<0 || d->n>u->setup.max || d->ni<0 || d->no<0)return INVALID;
    bool flush=d->n && ((!d->no && !d->ni) || (d->no && d->out && !d->out->channels));
    U lanes[3*MAX_CONTROLS]={0};
    I used=0,nn=0;
    for(I j=0;j<control_count;j++)lanes[3*j+2]=j==bypass_slot?2:controls[j].steps==1;
    void *c=d->changes;
    if(c){
        I queues=VT(Changes,c)->count(c);
        if(queues<0 || queues>MIN_POINTS)return INVALID;
        for(I i=0;i<queues;i++){
            void *q=VT(Changes,c)->get(c,i);
            if(!q)return INVALID;
            I k=slot(VT(Queue,q)->id(q));
            if(k<0)continue;
            I n=VT(Queue,q)->count(q);
            if(n<0 || n>u->capacity || n>(u->slots-used)/2 || lanes[3*k+1])return INVALID;
            lanes[3*k]=(U)used;
            lanes[3*k+1]=(U)(2*n);
            I last=0;
            for(I j=0;j<n;j++){
                I at;double v;
                if(VT(Queue,q)->get(q,j,&at,&v))return INVALID;
                if(flush && (at<last || at>=d->n))return INVALID;
                last=at;
                // No sample timeline exists in a stopped zero-frame block.
                u->points[used++]=(flush || !d->n)?0:at;
                u->points[used++]=v;
            }
        }
    }
    void *events=d->events;
    if(events && u->enabled[1][0] && d->n && !flush){
        I n=VT(Events,events)->count(events);
        if(n<0 || n>1048576)return INVALID;
        for(I i=0;i<n;i++){
            Event e;
            if(VT(Events,events)->get(events,i,&e))return INVALID;
            if(e.bus || e.type>1)continue;
            if(nn>=6*u->note_capacity)return INVALID;
            double *v=u->notes+nn;
            v[0]=e.offset;v[1]=e.type?-1:e.on.velocity;
            v[2]=e.type?e.off.pitch:e.on.pitch;v[3]=e.type?e.off.channel:e.on.channel;
            v[4]=e.type?e.off.id:e.on.id;v[5]=e.type?0:e.on.tuning;
            nn+=6;
        }
    }
    // A stopped flush may have no buses or channel arrays. Never dereference one.
    I n=d->n,channels=u->layout==MONO?1:2;
    if(n && (!u->io || d->bits!=u->setup.bits))return INVALID;
    Audio *in=n && d->ni && u->enabled[0][0]?d->in:NULL;
    Audio *out=n && d->no && u->enabled[0][1]?d->out:NULL;
    if(flush){n=0;out=NULL;nn=0;}
    if(n && ((out && (out->channels!=channels || !out->f)) ||
             (in && (in->channels!=channels || !in->f))))return INVALID;
    for(I k=0;k<channels && n;k++){
        if(out && !out->f[k])return INVALID;
        if(in && !in->f[k] && !(in->silent & (1u<<k)))return INVALID;
    }
    for(I i=0;i<n;i++)for(I k=0;k<2;k++){
        I ch=k%channels;
        u->io[2*i+k]=!in || (in->silent & (1u<<ch))?0:
            (d->bits?in->d[ch][i]:in->f[ch][i]);
    }
    apply_pending(u);
    double before=u->state[control_count];
#if ORNG_MEMORY
    if(!orng_process_held(u->memory,u->state+control_count,PRIVATE_WORDS+1,u->io,2*n,u->setup.rate,
                          u->state,control_count,lanes,3*control_count,u->points,used,u->notes,nn))return NO;
#else
    if(!orng_process_many(u->state+control_count,PRIVATE_WORDS+1,u->io,2*n,u->setup.rate,
                          u->state,control_count,lanes,3*control_count,u->points,used,u->notes,nn))return NO;
#endif
    publish(u);
    if(n)u->rendered=1;
    else if(u->rendered)u->state[control_count]=before;
    if(out){
        out->silent=(1u<<channels)-1;
        for(I k=0;k<channels;k++)for(I i=0;i<n;i++){
            double v=u->io[2*i+k];
            if(channels==1)v=0.5*v+0.5*u->io[2*i+1];
            if(d->bits)out->d[k][i]=v;else out->f[k][i]=(float)v;
            if(v!=0)out->silent&=~(1ULL<<k);
        }
    }
    return OK;
}

static I param_count(void *p){(void)p;return control_count;}
static I param_info(void *p,I i,Param *a){
    (void)p;if(!a || i<0 || i>=control_count)return INVALID;
    *a=controls[i];return OK;
}
static double plain(void *p,U id,double v){
    (void)p;I j=slot(id);
    return j<0?0:controls[j].steps?(v>=0.5):v*100;
}
static double norm(void *p,U id,double v){
    (void)p;I j=slot(id);
    return j<0?0:controls[j].steps?(v>=0.5):v/100;
}
static I format(void *p,U id,double v,W *dst){
    I j=slot(id);
    if(!dst || j<0 || !(v>=0 && v<=1))return INVALID;
    if(!controls[j].steps)return orng_text(dst,128,&v,1,0)?OK:NO;
    char text[64];snprintf(text,sizeof text,"%.12g",plain(p,id,v));
    ov3_wide(dst,text);return OK;
}
static I parse(void *p,U id,W *src,double *dst){
    I j=slot(id);
    if(!src || !dst || j<0)return INVALID;
    if(!controls[j].steps){
        double value=0;
        size_t n=0;
        while(n<128 && src[n])n++;
        if(n==128 || !orng_text(src,n+1,&value,1,1))return NO;
        *dst=value;return OK;
    }
    char text[128],*end;
    int i=0;
    for(;i<127 && src[i] && src[i]<128;i++)text[i]=(char)src[i];
    if(src[i])return NO;
    text[i]=0;
    double v=strtod(text,&end);
    if(end==text || *end || !(v>=0 && v<=(controls[j].steps?1:100)))return NO;
    *dst=norm(p,id,v);return OK;
}
static double get(void *p,U id){I j=slot(id);return j<0?0:unit(p)->state[j];}
static I set(void *p,U id,double v){
    I j=slot(id);
    if(j<0 || !(v>=0 && v<=1))return INVALID;
    unit(p)->state[j]=controls[j].steps?(v>=0.5):v;publish(unit(p));
#if ORNG_GESTURE
    redraw(unit(p));
#endif
    return OK;
}
#if ORNG_GESTURE
#include "view.h"
#else // The host draws the controls.
static I handler(void *p,void *h){(void)p;(void)h;return OK;}
static void *view(void *p,const char *name){(void)p;(void)name;return NULL;}
#endif
static I no_state(void *p,void *s){(void)p;(void)s;return UNIMPL;}
static const Component component={query,retain,release,init,term,controller_id,mode,count,bus,route,activate,active,load,save};
static const Processor processor={query,retain,release,layout,arrangement,supports,latency,setup,start,process,tail};
static U requested(void *p){
    (void)p;
    return 0;
}
static const Requirements requirements={query,retain,release,requested};
static const Controller controller={query,retain,release,init,term,load,no_state,no_state,param_count,param_info,format,parse,plain,norm,get,set,handler,view};

static U fixed(void *p){(void)p;return 1;}
static I fq(void *p,ID id,void **out){
    if(!out)return INVALID;
    *out=eq(id,unknownID)||eq(id,factoryID)||eq(id,factory2ID)?p:NULL;
    return *out?OK:NO_INTERFACE;
}
static I info(void *p,FactoryInfo *a){
    (void)p;if(!a)return INVALID;
    *a=(FactoryInfo){.vendor="Jalopy Music",.url=""};return OK;
}
static I classes(void *p){(void)p;return 2;}
static I klass(void *p,I i,Class *a){
    (void)p;if(!a || i<0 || i>1)return INVALID;
    *a=(Class){.many=INT32_MAX};
    memcpy(a->cid,desc.cid[i],16);
    strcpy(a->category,i?"Component Controller Class":"Audio Module Class");
    strcpy(a->name,desc.name);return OK;
}
static I klass2(void *p,I i,Class2 *a){
    if(!a)return INVALID;
    *a=(Class2){.vendor="Jalopy Music",.version="0.1.0",.sdk="VST 3.8.0"};
    if(!i)strcpy(a->tags,desc.kind==1?"Instrument|Synth":"Fx|Tools");
    return klass(p,i,&a->base);
}
static I create(void *p,ID cid,ID iid,void **out){
    (void)p;if(!out)return INVALID;
    *out=NULL;
    int edit=eq(cid,desc.cid[1]);
    if(!edit && !eq(cid,desc.cid[0]))return NO_INTERFACE;
    Unit *u=calloc(1,sizeof *u);
    if(!u)return ERROR;
    u->main=(Face){edit?(const void *)&controller:(const void *)&component,u};
    u->audio=(Face){&processor,u};u->refs=1;
    u->context=(Face){&requirements,u};
    u->key_layout=STEREO;u->layout=STEREO;u->setup.rate=44100;
    if(!edit){
        // A stopped host can flush changes before setupProcessing.
        u->capacity=MIN_POINTS;u->slots=control_count*2*MIN_POINTS;
        u->points=u->io=calloc((size_t)u->slots,sizeof(double));
        if(!u->io){free(u);return ERROR;}
    }
    initialize(&u->snapshot);initialize(&u->pending);
    atomic_init(&u->applied,0);
    for(I j=0;j<control_count;j++)u->state[j]=controls[j].value;
    publish(u);
    I result=query(&u->main,iid,out);
    release(&u->main);
    return result;
}
static const Factory factory={fq,fixed,fixed,info,classes,klass,create,klass2};
static const Factory *handle=&factory;
#ifdef _WIN32
#include "windows-loader.h"
#else
#ifdef __linux__
bool ModuleEntry(void *handle_in){(void)handle_in;return true;}
bool ModuleExit(void){return true;}
#else
bool bundleEntry(void *bundle){(void)bundle;return true;}
bool bundleExit(void){return true;}
#endif
void *GetPluginFactory(void){pthread_once(&once,describe);return ready?&handle:NULL;}
#endif
