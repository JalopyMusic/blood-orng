// Bundle loading and the VST3 COM-style ABI. All audio storage belongs to one
// prepared instance. Only trusted native modules can share this address space.
#include "abi.h"
#include <stdbool.h>
#ifdef __linux__
#include <dlfcn.h>
#include <stdio.h>
#elif !defined(_WIN32)
#include <CoreFoundation/CoreFoundation.h>
#endif
#include <stdlib.h>
#include <math.h>

typedef uint64_t Token;
typedef struct {const EditHandler *vt; U changed;} Listener;
typedef struct {UNKNOWN; I (*name)(void *,W *); I (*create)(void *,ID,ID,void **);} Application;
typedef struct {I offset; double value;} Change;
typedef struct {const Queue *vt; U id; I n,capacity; Change *values;} NativePoint;
typedef struct {const Changes *vt; I n; NativePoint data[64];} List;
typedef struct {
    void *bundle;
    Listener listener;
    bool (*exit)(void);
    void *factory,*unit,*audio,*edit,*units;
    Byte controller_id[16];
    int has_controller_id;
    int initialized,controller,active,started,synth,wide,inputs,channels,key,key_width;
    U maximum;
    void *planes;
    List edits;
    Context context;
    bool cued;
} Host;
static Host *host(Token token){return (Host *)(uintptr_t)token;}
static U fixed(void *p){(void)p;return 1;}
static I query(void *p,ID wanted,ID actual,void **out){
    if(!out)return INVALID;
    *out=eq(wanted,actual)||eq(wanted,unknownID)?p:NULL;return *out?OK:NO_INTERFACE;
}
static I app_query(void *p,ID id,void **out){return query(p,id,applicationID,out);}
static I app_name(void *p,W *name){(void)p;ov3_wide(name,"ORNG");return OK;}
static I app_create(void *p,ID cid,ID id,void **out){
    (void)p;(void)cid;(void)id;if(out)*out=NULL;return NO_INTERFACE;
}
static const Application application={app_query,fixed,fixed,app_name,app_create};
static const Application *app=&application;
// The offline host creates no view. During program selection the controller
// can invalidate cached values. Defer the read until its setter has returned.
static I edit_query(void *p,ID id,void **out){return query(p,id,handlerID,out);}
static I no_gesture(void *p,U id){(void)p;(void)id;return UNIMPL;}
static I no_perform(void *p,U id,double value){(void)p;(void)id;(void)value;return UNIMPL;}
static I invalidate(void *p,I flags){
    Listener *l=p;l->changed|=(U)flags;
    return (flags&~(4|16|32))?UNIMPL:OK;
}
static const EditHandler handler={edit_query,fixed,fixed,no_gesture,no_perform,no_gesture,invalidate};
static I point_query(void *p,ID id,void **out){return query(p,id,queueID,out);}
static U point_id(void *p){return ((NativePoint *)p)->id;}
static I point_count(void *p){return ((NativePoint *)p)->n;}
static I point_get(void *p,I i,I *at,double *value){
    NativePoint *q=p;
    if(i<0 || i>=q->n || !at || !value)return INVALID;
    *at=q->values[i].offset;*value=q->values[i].value;return OK;
}
static I point_add(void *p,I i,double value,I *idx){
    (void)p;(void)i;(void)value;(void)idx;return NO;
}
static const Queue point={point_query,fixed,fixed,point_id,point_count,point_get,point_add};
static I list_query(void *p,ID id,void **out){return query(p,id,changesID,out);}
static I list_count(void *p){return ((List *)p)->n;}
static void *list_get(void *p,I i){
    List *l=p;return i>=0 && i<l->n ? &l->data[i]:NULL;
}
static void *list_add(void *p,const U *id,I *i){(void)p;(void)id;(void)i;return NULL;}
static const Changes list={list_query,fixed,fixed,list_count,list_get,list_add};
typedef struct {
    I offset,id;
    int16_t channel,pitch;
    float tuning,velocity;
    U release;
} Key;
_Static_assert(sizeof(Key)==24,"Blood Note");
typedef struct {const Events *vt;const Key *keys;I count;const Context *clock;} Keys;
static I key_query(void *p,ID id,void **out){return query(p,id,eventsID,out);}
static I key_count(void *p){return ((Keys *)p)->count;}
static I key_get(void *p,I index,Event *e){
    Keys *s=p;
    if(!e || index<0 || index>=s->count)return INVALID;
    const Key *k=&s->keys[index];
    // Write individual fields, since the SDK's Event union is smaller than
    // the forward-compatible storage reserved by our local C view.
    e->bus=0;e->offset=k->offset;e->ppq=0;e->flags=0;e->type=(W)k->release;
    if(s->clock){
        e->ppq=s->clock->quarter;
        if(s->clock->flags&2)e->ppq+=k->offset*s->clock->bpm/(60*s->clock->rate);
    }
    if(k->release){
        e->off.channel=k->channel;e->off.pitch=k->pitch;e->off.velocity=k->velocity;
        e->off.id=k->id;e->off.tuning=k->tuning;
    }else{
        e->on.channel=k->channel;e->on.pitch=k->pitch;e->on.velocity=k->velocity;
        e->on.id=k->id;e->on.tuning=k->tuning;e->on.length=0;
    }
    return OK;
}
static I key_add(void *p,Event *e){(void)p;(void)e;return NO;}
static const Events key_list={key_query,fixed,fixed,key_count,key_get,key_add};

static void drop(void *p){if(p)VT(Unknown,p)->release(p);}
void ov3_close(Token handle){
    Host *h=host(handle);if(!h)return;
    if(h->started)VT(Processor,h->audio)->start(h->audio,0);
    if(h->active)VT(Component,h->unit)->active(h->unit,0);
    if(h->listener.vt)VT(Controller,h->edit)->handler(h->edit,NULL);
    drop(h->units);
    if(h->controller)VT(Controller,h->edit)->term(h->edit);
    drop(h->edit);drop(h->audio);
    if(h->initialized)VT(Component,h->unit)->term(h->unit);
    drop(h->unit);drop(h->factory);
    if(h->exit)h->exit();
#ifdef _WIN32
    if(h->bundle)FreeLibrary(h->bundle);
#elif defined(__linux__)
    if(h->bundle)dlclose(h->bundle);
#else
    if(h->bundle)CFRelease(h->bundle);
#endif
    for(int i=0;i<64;i++)free(h->edits.data[i].values);
    free(h->planes);free(h);
}
I ov3_windows(void){
#ifdef _WIN32
    return 1;
#else
    return 0;
#endif
}
#ifdef _WIN32
// A local drive path names either a single VST3 module or a complete
// SDK bundle. Resolve only its x64 architecture. No directory search.
static HMODULE win_bundle(const Byte *path,size_t len){
    if(len<9 || len>4095 || path[1]!=':' || (path[2]!='/' && path[2]!='\\'))return NULL;
    WCHAR file[4096];
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(LPCCH)path,(int)len,file,4095);
    if(n<9)return NULL;
    file[n]=0;
    for(int i=0;i<n;i++){
        if(!file[i] || (i>1 && file[i]==L':'))return NULL;
        if(file[i]==L'/')file[i]=L'\\';
    }
    if(_wcsicmp(file+n-5,L".vst3"))return NULL;
    int base=n;
    while(base && file[base-1]!=L'\\')base--;
    if(!base || base+5>=n)return NULL;
    DWORD attrs=GetFileAttributesW(file);
    if(attrs==INVALID_FILE_ATTRIBUTES)return NULL;
    if(attrs&FILE_ATTRIBUTE_DIRECTORY){
        static const WCHAR child[]=L"\\Contents\\x86_64-win\\";
        size_t m=sizeof child/sizeof *child-1;
        if((size_t)n+m+(n-base)>=4096)return NULL;
        memcpy(file+n,child,m*sizeof *file);
        memcpy(file+n+m,file+base,(n-base)*sizeof *file);
        file[n+m+n-base]=0;
    }
    return LoadLibraryExW(file,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
}
#endif
Token ov3_open(const Byte *path,size_t len){
#ifdef _WIN32
    Host *h=calloc(1,sizeof *h);
    if(!h)return 0;
    h->bundle=win_bundle(path,len);
    if(!h->bundle)goto fail;
    bool (*entry)(void)=(bool (*)(void))GetProcAddress(h->bundle,"InitDll");
    bool (*leave)(void)=(bool (*)(void))GetProcAddress(h->bundle,"ExitDll");
    void *(*get)(void)=(void *(*)(void))GetProcAddress(h->bundle,"GetPluginFactory");
#elif defined(__linux__)
    if(len<7 || len>=4096 || memcmp(path+len-5,".vst3",5))return 0;
    size_t start=len-5;
    while(start && path[start-1]!='/')start--;
    if(start==len-5)return 0;
    char name[4096];
    int n=snprintf(name,sizeof name,"%.*s/Contents/x86_64-linux/%.*s.so",
                   (int)len,(const char *)path,(int)(len-5-start),(const char *)path+start);
    if(n<0 || (size_t)n>=sizeof name)return 0;
    Host *h=calloc(1,sizeof *h);
    if(!h)return 0;
    h->bundle=dlopen(name,RTLD_NOW|RTLD_LOCAL);
    if(!h->bundle)goto fail;
    bool (*entry)(void *)=dlsym(h->bundle,"ModuleEntry");
    bool (*leave)(void)=dlsym(h->bundle,"ModuleExit");
    void *(*get)(void)=dlsym(h->bundle,"GetPluginFactory");
#else
    CFURLRef url=CFURLCreateFromFileSystemRepresentation(NULL,path,(CFIndex)len,true);
    if(!url)return 0;
    Host *h=calloc(1,sizeof *h);
    if(h)h->bundle=CFBundleCreate(NULL,url);
    CFRelease(url);
    if(!h)return 0;
    if(!h->bundle || !CFBundleLoadExecutable(h->bundle))goto fail;
    bool (*entry)(CFBundleRef)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("bundleEntry"));
    bool (*leave)(void)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("bundleExit"));
    void *(*get)(void)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("GetPluginFactory"));
#endif
    if(!get || !entry || !leave)goto fail;
#ifdef _WIN32
    if(!entry())goto fail;
#else
    if(!entry(h->bundle))goto fail;
#endif
    h->exit=leave;
    h->factory=get();
    if(!h->factory)goto fail;
    h->edits.vt=&list;
    return (Token)h;
fail:
    ov3_close((Token)h);return 0;
}
I ov3_count(Token t){
    void *f=host(t)->factory;
    return VT(Factory,f)->count(f);
}
typedef struct {
    Byte cid[16]; I many; char category[32]; W name[64]; U flags;
    char tags[128]; W vendor[64],version[64],sdk[64];
} WideClass;
typedef struct {Factory base; I (*wide)(void *,I,WideClass *);} Factory3;
_Static_assert(sizeof(WideClass)==696,"PClassInfoW");

static void copy_class_id(Byte *out,ID in){
    memcpy(out,in,16);
#ifdef _WIN32
    ov3_swap_uid(out);
#endif
}
I ov3_class(Token t,I index,Byte *dst,size_t n){
    void *f=host(t)->factory,*more=NULL;
    if(n!=372)return NO;
    memset(dst,0,n);
    // A Unicode-only factory can reject the old 8-bit getClassInfo call.
    if(!VT(Factory,f)->query(f,factory3ID,&more) && more){
        WideClass w={0};
        I result=VT(Factory3,more)->wide(more,index,&w);
        drop(more);
        if(!result){
            copy_class_id(dst,w.cid);memcpy(dst+16,w.category,32);
            memcpy(dst+112,w.name,128);memcpy(dst+240,w.tags,128);
            memcpy(dst+368,&w.flags,4);
            return OK;
        }
    }
    Class2 info={0};
    more=NULL;
    I result=NO;
    if(!VT(Factory,f)->query(f,factory2ID,&more) && more){
        result=VT(Factory,more)->get2(more,index,&info);
        drop(more);
    }
    if(result){
        memset(&info,0,sizeof info);
        if(VT(Factory,f)->get(f,index,&info.base))return NO;
    }
    copy_class_id(dst,info.base.cid);memcpy(dst+16,info.base.category,32);
    memcpy(dst+48,info.base.name,64);memcpy(dst+240,info.tags,128);
    memcpy(dst+368,&info.flags,4);
    return OK;
}
I ov3_buses(Token t,I medium,I direction){
    void *u=host(t)->unit;
    return VT(Component,u)->count(u,medium,direction);
}
I ov3_bus(Token t,I medium,I direction,I index,Byte *out,size_t n){
    void *u=host(t)->unit;
    Bus b={0};
    if(n!=sizeof b+8 || VT(Component,u)->bus(u,medium,direction,index,&b))return NO;
    memcpy(out,&b,sizeof b);
    memset(out+sizeof b,0,8);
    if(!medium){
        void *a=host(t)->audio;
        Layout speakers=0;
        if(VT(Processor,a)->get(a,direction,index,&speakers))return NO;
        memcpy(out+sizeof b,&speakers,8);
    }
    return OK;
}
I ov3_details(Token t,Byte *out,size_t n){
    Host *h=host(t);
    void *a=h->audio;
    if(n!=18)return NO;
    if(h->has_controller_id)copy_class_id(out,h->controller_id);
    else memset(out,0,16);
    out[16]=VT(Processor,a)->supports(a,0)==OK;
    out[17]=VT(Processor,a)->supports(a,1)==OK;
    return OK;
}
I ov3_create(Token t,const Byte *cid,size_t n){
    Host *h=host(t);
    void *f=h->factory;
    if(n!=16 || h->unit)return NO;
    Byte native[16];
    copy_class_id(native,cid);
    if(VT(Factory,f)->create(f,native,componentID,&h->unit) || !h->unit)return NO;
    void *u=h->unit;
    const Component *c=VT(Component,u);
    h->has_controller_id=c->controller(u,h->controller_id)==OK;
    if(c->init(u,&app))return NO;
    h->initialized=1;
    if(c->query(u,processorID,&h->audio) || !h->audio)return NO;
    return OK;
}
I ov3_controller(Token t){
    Host *h=host(t);
    void *u=h->unit,*f=h->factory;
    const Component *c=VT(Component,u);
    if(c->query(u,controllerID,&h->edit)!=OK){
        Byte *controller=h->controller_id;
        if(h->has_controller_id){
            if(VT(Factory,f)->create(f,controller,controllerID,&h->edit) || !h->edit)return NO;
            if(VT(Controller,h->edit)->init(h->edit,&app))return NO;
            h->controller=1;
        }
    }
    if(h->edit){
        h->listener.vt=&handler;
        VT(Controller,h->edit)->handler(h->edit,&h->listener);
    }
    if(h->edit && VT(Controller,h->edit)->query(h->edit,unitsID,&h->units))h->units=NULL;
    return OK;
}
// Some SDK processors implement audio but return kNotImplemented for this
// notification. Keep calling it in both directions. Refuse actual errors.
static I notify(const Processor *p,void *a,Byte on){
    I result=p->start(a,on);
    return result==UNIMPL?OK:result;
}
I ov3_prepare(Token t,U rate,U frames,U synth,U wide,U main,U key){
    Host *h=host(t);
    void *u=h->unit,*a=h->audio;
    const Component *c=VT(Component,u);
    const Processor *p=VT(Processor,a);
    if(wide>1 || synth>1 || !main || main>2 || key>2 || (synth && key))return INVALID;
    Setup setup={.mode=2,.bits=(I)wide,.max=(I)frames,.rate=rate};
    Layout wanted=main==1?MONO:STEREO,aux=key==1?MONO:STEREO;
    Layout in[]={wanted,aux},out=wanted;
    I ni=c->count(u,0,0);
    if(h->planes || (synth?ni!=0:(ni!=1 && ni!=2)) || (key && ni!=2) ||
       c->count(u,0,1)!=1 || p->supports(a,(I)wide))return NO;
    if(ni==2 && !key && p->get(a,0,1,&in[1]))return NO;
    if(p->set(a,synth?NULL:in,ni,&out,1) || p->setup(a,&setup))return NO;
    h->synth=synth;h->wide=(I)wide;
    if(synth && (c->count(u,1,0)!=1 || c->activate(u,1,0,0,1)))return NO;
    for(int dir=synth?1:0;dir<2;dir++){
        Layout actual=0;
        Bus b;
        if(p->get(a,dir,0,&actual) || actual!=wanted || c->bus(u,0,dir,0,&b) ||
           b.type!=0 || b.channels!=(I)main || c->activate(u,0,dir,0,1))return NO;
    }
    if(ni==2){
        Bus b;
        Layout actual=0;
        if(c->bus(u,0,0,1,&b) || b.type!=1 || (b.flags&2) ||
           p->get(a,0,1,&actual) || (actual!=MONO && actual!=STEREO) ||
           b.channels!=(actual==MONO?1:2) || (key && actual!=aux) ||
           c->activate(u,0,0,1,key!=0))return NO;
        h->key_width=b.channels;
    }
    h->inputs=ni;h->channels=(I)main;h->key=(I)key;
    h->maximum=frames;
    h->planes=calloc(6*(size_t)frames,wide?sizeof(double):sizeof(float));
    if(!h->planes || c->active(u,1))return NO;
    h->active=1;
    if(notify(p,a,1))return NO;
    h->started=1;
    return OK;
}
U ov3_latency(Token t){
    void *a=host(t)->audio;return VT(Processor,a)->latency(a);
}
U ov3_required(Token t){
    List *l=&host(t)->edits;
    U n=0;
    for(I i=0;i<l->n;i++){
        NativePoint *q=&l->data[i];
        U end=(U)q->values[q->n-1].offset+1;
        if(end>n)n=end;
    }
    return n;
}
static I enqueue(Token t,U id,const Change *items,size_t count,bool notify){
    if(!count || count>65536)return INVALID;
    Host *h=host(t);
    void *e=h->edit;
    if(!e || !h->started)return NO;
    const Controller *c=VT(Controller,e);
    I n=c->count(e);
    if(n<0 || n>65536)return NO;
    for(I i=0;i<n;i++){
        Param param;
        if(c->info(e,i,&param) || param.id!=id)continue;
        if(param.flags & 2)return NO;
        List *l=&h->edits;
        I j=0;
        while(j<l->n && l->data[j].id!=id)j++;
        if(j>=64)return NO;
        NativePoint *q=&l->data[j];
        if(count>(size_t)q->capacity){
            Change *space=realloc(q->values,count*sizeof *space);
            if(!space)return ERROR;
            q->values=space;q->capacity=(I)count;
        }
        if(notify){
            h->listener.changed=0;
            if(c->set(e,id,items[count-1].value))return NO;
        }
        q->vt=&point;q->id=id;q->n=(I)count;
        memcpy(q->values,items,count*sizeof *items);
        if(j==l->n)l->n++;
        return OK;
    }
    return NO;
}
I ov3_cue(Token t,const uint64_t *words,size_t n){
    Host *h=host(t);
    if(!h->started || n!=sizeof(Context)/8)return INVALID;
    memcpy(&h->context,words,sizeof(Context));
    h->cued=true;return OK;
}
void ov3_uncue(Token t){host(t)->cued=false;}
static I process(Token t,const void *src,size_t count,void *dst,size_t out_count,Keys *notes,
                 I wide,const void *key,size_t nkey){
    Host *h=host(t);
    I channels=h->channels;
    if(!h->started || h->wide!=wide || h->synth!=(notes!=NULL) ||
       count!=out_count || count%channels || count/channels>h->maximum ||
       nkey!=count/channels*h->key || (nkey && !key))return INVALID;
    I n=(I)(count/channels);
    Audio in[2]={{.channels=channels},{.channels=h->key_width}},out={.channels=channels};
    float *single[6];
    double *dual[6];
    if(wide){
        for(int k=0;k<6;k++)dual[k]=(double *)h->planes+k*h->maximum;
        in[0].d=dual;in[1].d=dual+2;out.d=dual+4;
    }else{
        for(int k=0;k<6;k++)single[k]=(float *)h->planes+k*h->maximum;
        in[0].f=single;in[1].f=single+2;out.f=single+4;
    }
    for(I b=0;b<h->inputs;b++){
        I width=in[b].channels;
        const void *samples=b?key:src;
        in[b].silent=(1u<<width)-1;
        for(I i=0;i<n;i++)for(I k=0;k<width;k++){
            I j=width*i+k;
            double x=!samples?0:wide?((const double *)samples)[j]:((const float *)samples)[j];
            if(x!=0)in[b].silent&=~(1ULL<<k);
            if(wide)in[b].d[k][i]=x;else in[b].f[k][i]=(float)x;
        }
    }
    for(I i=0;i<n;i++)for(I k=0;k<channels;k++){
        if(wide)out.d[k][i]=NAN;else out.f[k][i]=NAN;
    }
    Block d={.mode=2,.bits=wide,.n=n,.ni=h->inputs,.no=1,.in=notes?NULL:in,
             .out=&out,.changes=&h->edits,.events=notes};
    if(h->cued){
        d.context=&h->context;
        if(notes)notes->clock=d.context;
    }
    I result=VT(Processor,h->audio)->process(h->audio,&d);
    if(result)return NO;
    h->edits.n=0;
    for(I i=0;i<n;i++)for(I k=0;k<channels;k++){
        bool silent=(out.silent&(1ULL<<k))!=0;
        if(wide)((double *)dst)[channels*i+k]=silent?0:out.d[k][i];
        else ((float *)dst)[channels*i+k]=silent?0:out.f[k][i];
    }
    return OK;
}
I ov3_param_count(Token t){
    void *e=host(t)->edit;
    return e?VT(Controller,e)->count(e):0;
}
I ov3_param(Token t,I i,Byte *out,size_t n){
    void *e=host(t)->edit;
    Param p={0};
    if(n!=792 || !e || VT(Controller,e)->info(e,i,&p))return NO;
    memcpy(out,&p.id,4);memcpy(out+4,&p.flags,4);memcpy(out+8,&p.steps,4);
    memcpy(out+12,&p.value,8);memcpy(out+20,p.title,256);
    memcpy(out+276,p.label,256);memcpy(out+532,p.unit,256);memcpy(out+788,&p.group,4);
    return OK;
}

// IBStream for synchronous component state only. The caller owns the storage.
typedef struct {
    const Stream *vt;
    const Byte *input;
    Byte *output;
    int64_t at,size,limit;
    int failed;
} Memory;
static I stream_query(void *p,ID id,void **out){return query(p,id,streamID,out);}
static I read_bytes(void *p,void *dst,I n,I *got){
    Memory *s=p;
    if(got)*got=0;
    if(n<0 || (!dst && n) || !s->input)return INVALID;
    I k=s->size-s->at<n?(I)(s->size-s->at):n;
    if(k)memcpy(dst,s->input+s->at,(size_t)k);
    s->at+=k;
    if(got)*got=k;
    return k==n?OK:NO;
}
static I write_bytes(void *p,void *src,I n,I *wrote){
    Memory *s=p;
    if(wrote)*wrote=0;
    if(n<0 || (!src && n) || !s->output || n>s->limit-s->at){
        s->failed=1;return NO;
    }
    if(s->at>s->size)memset(s->output+s->size,0,(size_t)(s->at-s->size));
    if(n)memcpy(s->output+s->at,src,(size_t)n);
    s->at+=n;
    if(s->at>s->size)s->size=s->at;
    if(wrote)*wrote=n;
    return OK;
}
static I seek_bytes(void *p,int64_t delta,I mode,int64_t *pos){
    Memory *s=p;
    if(mode<0 || mode>2)return INVALID;
    int64_t base=mode==0?0:mode==1?s->at:s->size;
    if(delta < -base || delta>s->limit-base)return NO;
    s->at=base+delta;
    if(pos)*pos=s->at;
    return OK;
}
static I tell_bytes(void *p,int64_t *pos){
    if(!pos)return INVALID;
    *pos=((Memory *)p)->at;return OK;
}
static const Stream stream={stream_query,fixed,fixed,read_bytes,write_bytes,seek_bytes,tell_bytes};

I ov3_flush(Token t){
    Host *h=host(t);
    void *a=h->audio;
    if(!h->started)return NO;
    if(!h->edits.n)return OK;
    const Processor *p=VT(Processor,a);
    if(notify(p,a,0))return NO;
    h->started=0;
    Block d={.mode=2,.bits=h->wide,.changes=&h->edits};
    I result=p->process(a,&d);
    if(!result)h->edits.n=0;
    if(notify(p,a,1))return NO;
    h->started=1;
    return result;
}
I ov3_save(Token t,Byte *dst,size_t n){
    Host *h=host(t);
    if(h->edits.n)return -2;
    if(!h->started || n>INT32_MAX)return -1;
    Memory s={.vt=&stream,.output=dst,.limit=(int64_t)n};
    if(VT(Component,h->unit)->save(h->unit,&s) || s.failed)return -1;
    return (I)s.size;
}
I ov3_restore(Token t,const Byte *src,size_t n){
    Host *h=host(t);
    if(h->active || n>INT32_MAX)return INVALID;
    Memory s={.vt=&stream,.input=src,.size=(int64_t)n,.limit=(int64_t)n};
    if(VT(Component,h->unit)->restore(h->unit,&s))return NO;
    s.at=0;
    if(h->controller && VT(Controller,h->edit)->sync(h->edit,&s))return NO;
    return OK;
}
I ov3_block(Token t,const float *src,size_t count,float *dst,size_t n){
    return process(t,src,count,dst,n,NULL,0,NULL,0);
}
I ov3_play(Token t,const Key *keys,size_t count,float *dst,size_t n){
    if(count>65536)return INVALID;
    Keys notes={&key_list,keys,(I)count,NULL};
    return process(t,NULL,n,dst,n,&notes,0,NULL,0);
}
I ov3_block64(Token t,const double *src,size_t count,double *dst,size_t n){
    return process(t,src,count,dst,n,NULL,1,NULL,0);
}
I ov3_play64(Token t,const Key *keys,size_t count,double *dst,size_t n){
    if(count>65536)return INVALID;
    Keys notes={&key_list,keys,(I)count,NULL};
    return process(t,NULL,n,dst,n,&notes,1,NULL,0);
}
I ov3_key(Token t,const float *src,size_t count,const float *aux,size_t m,float *dst,size_t n){
    return process(t,src,count,dst,n,NULL,0,aux,m);
}
I ov3_key64(Token t,const double *src,size_t count,const double *aux,size_t m,double *dst,size_t n){
    return process(t,src,count,dst,n,NULL,1,aux,m);
}

// These VST3 conversion calls do not all have a failure result. Require
// a declared, unambiguous parameter before consulting its controller.
static void *lookup_info(Token t,U id,Param *info){
    void *e=host(t)->edit;
    if(!e)return NULL;
    const Controller *c=VT(Controller,e);
    I n=c->count(e);
    if(n<1 || n>65536)return NULL;
    int found=0;
    for(I i=0;i<n;i++){
        Param p={0};
        if(c->info(e,i,&p))return NULL;
        if(p.id==id){
            if(++found>1)return NULL;
            if(info)*info=p;
        }
    }
    return found?e:NULL;
}
static void *lookup(Token t,U id){return lookup_info(t,id,NULL);}
I ov3_flags(Token t,U id){
    Param p;return lookup_info(t,id,&p)?p.flags:0;
}
I ov3_display(Token t,U id,double value,Byte *text,size_t n){
    void *e=lookup(t,id);
    W dst[128]={0};
    if(!e || n!=256 || VT(Controller,e)->format(e,id,value,dst))return NO;
    memcpy(text,dst,256);return OK;
}
I ov3_parse(Token t,U id,const W *text,size_t n,double *value,size_t count){
    void *e=lookup(t,id);
    W src[128]={0};
    if(!e || n!=128 || count!=1)return NO;
    memcpy(src,text,256);
    return VT(Controller,e)->parse(e,id,src,value);
}
I ov3_convert(Token t,U id,I op,double value,double *out,size_t count){
    void *e=lookup(t,id);
    if(!e || count!=1)return NO;
    const Controller *c=VT(Controller,e);
    if(op==0)*out=c->get(e,id);
    else if(op==1)*out=c->plain(e,id,value);
    else if(op==2)*out=c->normalized(e,id,value);
    else return INVALID;
    return OK;
}

I ov3_unit_count(Token t,I banks){
    void *u=host(t)->units;
    return !u?0:banks?VT(Units,u)->lists(u):VT(Units,u)->count(u);
}
I ov3_unit(Token t,I index,Byte *out,size_t n){
    void *u=host(t)->units;
    UnitData d={0};
    if(!u || n!=sizeof d || VT(Units,u)->unit(u,index,&d))return NO;
    memcpy(out,&d,sizeof d);return OK;
}
I ov3_bank(Token t,I index,Byte *out,size_t n){
    void *u=host(t)->units;
    BankData d={0};
    if(!u || n!=sizeof d || VT(Units,u)->list(u,index,&d))return NO;
    memcpy(out,&d,sizeof d);return OK;
}
I ov3_name(Token t,I list,I index,Byte *out,size_t n){
    void *u=host(t)->units;
    W text[128]={0};
    if(!u || n!=sizeof text || VT(Units,u)->name(u,list,index,text))return NO;
    memcpy(out,text,sizeof text);return OK;
}
I ov3_curve(Token t,U id,const Change *items,size_t count){
    return enqueue(t,id,items,count,true);
}
U ov3_changed(Token t){return host(t)->listener.changed;}
I ov3_mirror(Token t,U id,double value){
    // Explicit future automation takes precedence in either call order.
    // Preserve its queue and restore its endpoint on the controller.
    Host *h=host(t);
    for(I i=0;i<h->edits.n;i++){
        NativePoint *q=h->edits.data+i;
        if(q->id==id && q->values[q->n-1].offset>0)
            return VT(Controller,h->edit)->set(h->edit,id,q->values[q->n-1].value);
    }
    Change change={0,value};
    return enqueue(t,id,&change,1,false);
}

// Synchronize a separate controller before activation. Some guests have
// no state, or do not implement controller synchronization.
I ov3_sync_initial(Token t){
    Host *h=host(t);
    if(!h->controller)return OK;
    if(h->active)return INVALID;
    const size_t limit=16*1024*1024;
    Byte *data=malloc(limit);
    if(!data)return ERROR;
    Memory s={.vt=&stream,.output=data,.limit=(int64_t)limit};
    I rc=VT(Component,h->unit)->save(h->unit,&s);
    if(rc==OK && s.size && !s.failed){
        s.input=data;s.output=NULL;s.at=0;s.limit=s.size;
        rc=VT(Controller,h->edit)->sync(h->edit,&s);
    }
    free(data);
    return s.failed?NO:rc==UNIMPL?OK:rc;
}

U ov3_assignment(Token t,I channel,I number){
    void *e=host(t)->edit,*mapping=NULL;
    if(!e || VT(Controller,e)->query(e,midiID,&mapping) || !mapping)return UINT32_MAX;
    U id=UINT32_MAX;
    I rc=VT(Midi,mapping)->assign(mapping,0,(int16_t)channel,(int16_t)number,&id);
    drop(mapping);
    return rc?UINT32_MAX:id;
}
I ov3_queued(Token t,U id){
    List *l=&host(t)->edits;
    for(I i=0;i<l->n;i++)if(l->data[i].id==id)return 1;
    return 0;
}
U ov3_tail(Token t){
    void *a=host(t)->audio;return VT(Processor,a)->tail(a);
}
