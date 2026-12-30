// Test only: the part of a VST3 host that caller.c needs on a Mac. It opens a
// bundle, makes the first class and its controller, and closes. Kept in C and
// apart from pkg/vst3/host, so that two hosts written differently try the edge.
#include "../../pkg/vst3/edge/abi.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdlib.h>

typedef uint64_t Token;
typedef struct {const EditHandler *vt;} Listener;
typedef struct {UNKNOWN; I (*name)(void *,W *); I (*create)(void *,ID,ID,void **);} Application;
typedef struct {
    CFBundleRef bundle; bool (*exit)(void);
    Listener listener;
    void *factory,*unit,*audio,*edit;
    bool ready,own_controller;
} Host;
static Host *host(Token token){return (Host *)(uintptr_t)token;}
static U fixed(void *p){(void)p;return 1;}
static I query(void *p,ID wanted,ID actual,void **out){
    if(!out)return INVALID;
    *out=eq(wanted,actual)||eq(wanted,unknownID)?p:NULL;return *out?OK:NO_INTERFACE;
}
static I app_query(void *p,ID id,void **out){return query(p,id,applicationID,out);}
static I app_name(void *p,W *name){(void)p;ov3_wide(name,"ORNG");return OK;}
static I app_create(void *p,ID cid,ID id,void **out){(void)p;(void)cid;(void)id;if(out)*out=NULL;return NO_INTERFACE;}
static const Application application={app_query,fixed,fixed,app_name,app_create};
static const Application *app=&application;
static I edit_query(void *p,ID id,void **out){return query(p,id,handlerID,out);}
static I no_gesture(void *p,U id){(void)p;(void)id;return UNIMPL;}
static I no_perform(void *p,U id,double value){(void)p;(void)id;(void)value;return UNIMPL;}
static I invalidate(void *p,I flags){(void)p;return (flags&~(4|16|32))?UNIMPL:OK;}
static const EditHandler handler={edit_query,fixed,fixed,no_gesture,no_perform,no_gesture,invalidate};

// A stream over one block of memory, for a saved state.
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

static void drop(void *p){if(p)VT(Unknown,p)->release(p);}
static void ov3_close(Token token){
    Host *h=host(token);
    if(h->listener.vt)VT(Controller,h->edit)->handler(h->edit,NULL);
    if(h->own_controller)VT(Controller,h->edit)->term(h->edit);
    drop(h->edit);drop(h->audio);
    if(h->ready)VT(Component,h->unit)->term(h->unit);
    drop(h->unit);drop(h->factory);
    if(h->exit)h->exit();
    if(h->bundle)CFRelease(h->bundle);
    free(h);
}
static Token ov3_open(const Byte *path,size_t len){
    CFURLRef url=CFURLCreateFromFileSystemRepresentation(NULL,path,(CFIndex)len,true);
    if(!url)return 0;
    Host *h=calloc(1,sizeof *h);
    if(h)h->bundle=CFBundleCreate(NULL,url);
    CFRelease(url);
    if(!h)return 0;
    if(h->bundle && CFBundleLoadExecutable(h->bundle)){
        bool (*entry)(CFBundleRef)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("bundleEntry"));
        bool (*leave)(void)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("bundleExit"));
        void *(*get)(void)=CFBundleGetFunctionPointerForName(h->bundle,CFSTR("GetPluginFactory"));
        if(get && entry && leave && entry(h->bundle)){
            h->exit=leave;
            h->factory=get();
            if(h->factory)return (Token)h;
        }
    }
    ov3_close((Token)h);return 0;
}
// The class ID leads the record.
static I ov3_class(Token t,I index,Byte *dst,size_t n){
    Class info={0}; void *f=host(t)->factory;
    if(n<16 || VT(Factory,f)->get(f,index,&info))return NO;
    memcpy(dst,info.cid,16);
    return OK;
}
static I ov3_create(Token t,const Byte *cid,size_t n){
    Host *h=host(t); void *f=h->factory;
    if(n!=16 || h->unit || VT(Factory,f)->create(f,cid,componentID,&h->unit) || !h->unit)return NO;
    if(VT(Component,h->unit)->init(h->unit,&app))return NO;
    h->ready=true;
    return VT(Component,h->unit)->query(h->unit,processorID,&h->audio)==OK && h->audio?OK:NO;
}
static I ov3_controller(Token t){
    Host *h=host(t); void *u=h->unit,*f=h->factory; Byte id[16];
    if(VT(Component,u)->query(u,controllerID,&h->edit)!=OK && VT(Component,u)->controller(u,id)==OK){
        if(VT(Factory,f)->create(f,id,controllerID,&h->edit) || !h->edit)return NO;
        if(VT(Controller,h->edit)->init(h->edit,&app))return NO;
        h->own_controller=true;
    }
    if(!h->edit)return NO;
    h->listener.vt=&handler;
    VT(Controller,h->edit)->handler(h->edit,&h->listener);
    return OK;
}
