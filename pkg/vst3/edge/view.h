// 64-bit IPlugView dispatch and the host edits an editor makes. Main thread
// only. Never infer editor input from a host setter.
#ifdef _WIN32
#include <commctrl.h>
#define PLATFORM "HWND"
static bool on_ui(Unit *u){return GetCurrentThreadId()==u->ui_thread;}
// A host may make the controller on a loading thread. The editor belongs to the
// thread that asks for it, while none is open.
static void claim_ui(Unit *u){if(!u->panel)u->ui_thread=GetCurrentThreadId();}
#else
#include <CoreFoundation/CoreFoundation.h>
#define PLATFORM "NSView"
static bool on_ui(Unit *u){(void)u;return pthread_main_np();}
static void claim_ui(Unit *u){(void)u;}
#endif
#include "child.h"
GUID(viewID,0x5bc32507,0xd06049ea,0xa6151b52,0x2b755b29);
typedef struct { I left,top,right,bottom; } ViewRect;
typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *); I (*attach)(void *,void *,const char *);
    I (*remove)(void *); I (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t); I (*up)(void *,W,int16_t,int16_t);
    I (*size)(void *,ViewRect *); I (*resize)(void *,ViewRect *);
    I (*focus)(void *,Byte); I (*frame)(void *,void *);
    I (*can_resize)(void *); I (*constrain)(void *,ViewRect *);
} PlugView;

// Host calls requested by orng_gesture. STOPPED consumes without a call.
enum { BEGIN=1,PERFORM=2,END=4,STOPPED=8 };
typedef enum { IGNORED,DENIED,DONE } Outcome;
// Until terminate a view belongs to the main thread (OURS). If its last release
// comes from another thread it is PARKED for the main thread's next turn.
// Terminate leaves nothing but memory in it, and any thread may free that (LOOSE).
enum { OURS,PARKED,LOOSE };
enum { KEYS=64 }; // IPlugView virtual keys are smaller
typedef struct Panel {
    const PlugView *vt;
    _Atomic U refs;
    _Atomic int fate;
#ifdef _WIN32
    _Atomic(HWND) wake;
    const void *scale_vt;
    float scale;
#else
    CFRunLoopSourceRef wake; // runs `turn` on the main thread when signalled
#endif
    Unit *owner;         // holds one controller reference
    void *frame,*child;  // host's IPlugFrame, our native child
    orng_vst3_Dial dial;
    bool open;           // the host accepted begin and still waits for end
    bool stop;           // end as soon as the running host call returns
    bool closed;         // after removed, until attached again
    bool attaching;      // the host's container is taking the child
    struct {bool seen,native; double time; Outcome outcome;} keys[KEYS]; // last report of each
} Panel;
static U view_add(void *p){return atomic_fetch_add(&((Panel *)p)->refs,1)+1;}
static U view_drop(void *p);
static bool extent(I size[2]);
#ifdef _WIN32
static void orng_child_close(void *child);
static void orng_child_redraw(void *child);
static double orng_child_key_time(void);
#endif

// Hand over to the latest handler the host gave us, once no edit uses the old.
static void settle(Unit *u){
    if(u->calling || !u->swap)return;
    void *old=u->handler;
    u->handler=u->next;u->next=NULL;u->swap=false;
    if(old)VT(Unknown,old)->release(old);
}

// One input event. Blood decides what it means and this makes the host calls,
// so that every accepted begin gets exactly one end. The host may call back
// into the controller or the view from any of them. Such a call takes effect
// at once if it can. If it would pull the edit apart it waits for `stop`.
static bool accepted(I rc){return rc==OK || rc==UNIMPL;} // no answer is no refusal
static Outcome edit(Panel *v,I event,I x,I y){
    Unit *u=v->owner;
    bool finish=event==RELEASE || event==CANCEL;
    bool held=v->open || event==PRESS; // a key closes the edit it opened
    if(u->calling){
        if(finish)v->stop=true;
        return IGNORED;
    }
    if(!u->initialized || u->panel!=v || !u->handler)return IGNORED;
    const U id=controls[knob].id;
    double before=get(&u->main,id);
    U actions=orng_gesture(&v->dial,event,x,y,before);
    if(v->open){
        actions=finish?actions|END:actions&~(U)BEGIN;
    }else if(actions!=STOPPED && actions!=(BEGIN|PERFORM|END) && !(actions==BEGIN && event==PRESS)){
        return IGNORED; // Only a press may leave an edit open.
    }
    if(!actions)return IGNORED;
    if(actions==STOPPED)return DONE;

    void *h=u->handler;
    const EditHandler *e=VT(EditHandler,h);
    I rc=OK;
    view_add(v);
    u->calling=true;v->stop=false;
    if(actions&BEGIN){
        rc=accepted(e->begin(h,id))?OK:NO;
        v->open=rc==OK;
        double now=get(&u->main,id);
        if(v->open && now!=before){
            // The host moved the value while opening the edit. Ask again from
            // there. The older reading must not overwrite it.
            orng_gesture(&v->dial,REFUSED,0,0,now);
            actions=orng_gesture(&v->dial,event,x,y,now);
            before=now;
        }
    }
    if(v->open && (actions&PERFORM)){
        double value=v->dial.value;
        rc=set(&u->main,id,value);
        if(rc==OK)rc=accepted(e->perform(h,id,value))?OK:NO;
        // A host correction during perform takes precedence over rollback.
        if(rc!=OK && get(&u->main,id)==value)set(&u->main,id,before);
    }
    if(rc!=OK || v->stop)orng_gesture(&v->dial,REFUSED,0,0,before);
    if(v->open && (rc!=OK || v->stop || !held || (actions&END))){
        v->open=false;
        // The hand has let go. Show what the host set meanwhile.
        if(get(&u->main,id)!=v->dial.value)redraw(u);
        // A successful perform consumed the key. A failed end cannot undo
        // that edit, and reporting the key unhandled can apply it twice.
        (void)e->end(h,id);
    }
    u->calling=false;
    settle(u);
    view_drop(v);
    return rc==OK?DONE:DENIED;
}
// The virtual key behind a Cocoa character. Blood knows, so ask on a copy.
static I virtual_key(const Panel *v,I character){
    orng_vst3_Dial asked=v->dial;
    asked.key=0;
    (void)orng_gesture(&asked,CHARACTER,character,0,0.5);
    return asked.key;
}
// The operating system and the host can both deliver one physical key. The first to arrive
// edits. The other gets the same answer: same key, same time, other way in.
static Outcome edit_key(Panel *v,I event,I character,double time,bool native){
    I key=event==CHARACTER?virtual_key(v,character):event;
    if(time<0 || key<=0 || key>=KEYS)return edit(v,event,character,0);
    if(v->keys[key].seen && time==v->keys[key].time && native!=v->keys[key].native){
        v->keys[key].seen=false; // both ways are used up, the next one is a new press
        return v->keys[key].outcome;
    }
    view_add(v);
    Outcome outcome=edit(v,event,character,0);
    v->keys[key].seen=true;v->keys[key].native=native;
    v->keys[key].time=time;v->keys[key].outcome=outcome;
    view_drop(v);
    return outcome;
}
static I handler(void *p,void *h){
    Unit *u=unit(p);
    claim_ui(u);
    if(!on_ui(u))return NO;
    if(h==(u->swap?u->next:u->handler))return OK;
    retain(p);
    if(h)VT(Unknown,h)->retain(h);
    void *unused=u->next;
    u->next=h;u->swap=true;
    if(unused)VT(Unknown,unused)->release(unused);
    // An open edit belongs to the old handler and ends there first.
    if(u->panel)edit(u->panel,CANCEL,0,0);
    settle(u);
    release(p);return OK;
}

// Take the child out of the host's window now, even inside a host call. The
// host may destroy the parent as soon as removed returns. Main thread, and the
// caller holds a reference.
static void close_view(Panel *v){
    void *child=v->child;
    v->child=NULL;v->closed=true;
    if(child)orng_child_close(child);
    edit(v,CANCEL,0,0);
}
// Leave the last reference to the main thread, unless terminate was first.
static bool park(Panel *v){
#ifdef _WIN32
    HWND wake=v->wake;
#else
    CFRunLoopSourceRef wake=(CFRunLoopSourceRef)CFRetain(v->wake);
#endif
    int ours=OURS;
    bool parked=atomic_compare_exchange_strong(&v->fate,&ours,PARKED);
    // From here the main thread can free the view. Use only our own `wake`.
#ifdef _WIN32
    if(parked)PostMessageW(wake,WM_APP,0,0);
#else
    if(parked){
        CFRunLoopSourceSignal(wake);
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
    CFRelease(wake);
#endif
    return parked;
}
static void stop_wake(Panel *v){
#ifdef _WIN32
    if(v->wake)DestroyWindow(v->wake);
    v->wake=NULL;
#else
    CFRunLoopSourceInvalidate(v->wake);
#endif
}
static U view_drop(void *p){
    Panel *v=p;
    bool here=on_ui(v->owner);
    U n=atomic_load(&v->refs);
    do{
        if(n==1 && !here && park(v))return 0;
    }while(!atomic_compare_exchange_weak(&v->refs,&n,n-1));
    if(n>1)return n-1;
    Unit *u=v->owner;
    if(here){
        atomic_store(&v->refs,1); // closing can pin the view around endEdit
        close_view(v);
        if(u->panel==v)u->panel=NULL;
        stop_wake(v); // our code leaves the host's run loop
        if(v->frame)VT(Unknown,v->frame)->release(v->frame);
    }
#ifndef _WIN32
    CFRelease(v->wake);
#endif
    free(v);release(&u->main);
    return 0;
}
// Finish a parked view. Whatever reaches the main thread first gets here: its
// next turn, an event, a new view or a controller release. Taking it back from
// PARKED claims it once, so host code that calls us from in here cannot repeat it.
static void reap(Unit *u){
    int parked=PARKED;
    if(!on_ui(u) || !u->panel)return;
    Panel *v=u->panel;
    if(!atomic_compare_exchange_strong(&v->fate,&parked,OURS))return;
    close_view(v);view_drop(v); // the reference the other thread left
}
#ifndef _WIN32
static void turn(void *p){reap(((Panel *)p)->owner);}
#endif
static void redraw(Unit *u){
    if(on_ui(u) && u->panel && u->panel->child)orng_child_redraw(u->panel->child);
}
static I set_frame(void *p,void *frame){
    Panel *v=p;
    if(!on_ui(v->owner))return NO;
    if(frame && v->owner->panel!=v)return NO; // terminated, hold nothing new
    if(frame)VT(Unknown,frame)->retain(frame);
    void *old=v->frame;
    v->frame=frame;
    if(old)VT(Unknown,old)->release(old);
    return OK;
}
// terminate. Let go of every host object now. A handler still inside one of
// our calls follows when that call has returned.
static I retire(Unit *u){
    claim_ui(u);
    if(!on_ui(u))return NO;
    retain(&u->main);
    Panel *v=u->panel;
    if(v){
        view_add(v);
        edit(v,CANCEL,0,0);
    }
    // The host's code runs in most of what follows. It gets no new view and
    // cannot attach this one again.
    u->initialized=0;
    if(v){
        close_view(v);
        u->panel=NULL; // A surviving view must stay retired after reinitialization.
        set_frame(v,NULL);
        stop_wake(v);
        // From here another thread frees the view itself. One that has parked
        // it left us its reference.
        if(atomic_exchange(&v->fate,LOOSE)==PARKED)view_drop(v);
        view_drop(v);
    }
    handler(&u->main,NULL);
    release(&u->main);return OK;
}

static I child_input(void *p,I event,I x,I y,double time){
    Panel *v=p;
    if(atomic_load(&v->fate)==PARKED){reap(v->owner);return 0;}
    return (event==CHARACTER || event>0?edit_key(v,event,x,time,true):edit(v,event,x,y))!=IGNORED;
}
static I child_paint(void *p,U *rgb,U width,U height){
    Panel *v=p;
    // While an edit is open the hand owns the knob, not a late echo.
    double value=v->open?v->dial.value:get(&v->owner->main,controls[knob].id);
    return orng_paint(rgb,(size_t)width*height,width,height,value);
}
#ifdef _WIN32
#include "windows-view.h"
#else
static const ChildEvents child_events={child_input,child_paint};
static bool pixels(Panel *v,I size[2]){(void)v;return extent(size);}
#endif

static I view_query(void *p,ID id,void **out){
    if(!out)return INVALID;
    *out=NULL;
#ifdef _WIN32
    if(eq(id,scaleID)){view_add(p);*out=&((Panel *)p)->scale_vt;return OK;}
#endif
    if(!eq(id,unknownID) && !eq(id,viewID))return NO_INTERFACE;
    view_add(p);*out=p;return OK;
}
static I supports_view(void *p,const char *name){
    (void)p;return name && !strcmp(name,PLATFORM)?OK:NO;
}
static bool extent(I size[2]){
    return orng_editor_size(size,2) && size[0]>0 && size[1]>0 && size[0]<=4096 && size[1]<=4096;
}
static I attach_view(void *p,void *parent,const char *name){
    Panel *v=p;
    Unit *u=v->owner;
    I size[2];
    if(!on_ui(u) || !parent || supports_view(p,name)!=OK || !pixels(v,size))return NO;
    if(!u->initialized || u->panel!=v || u->calling || v->child || v->attaching)return NO;
#ifdef _WIN32
    view_add(v);
    v->attaching=true;v->closed=false;
    bool placed=place_child(v,parent,size);
#else
    v->child=orng_child_open(size[0],size[1],v,&child_events);
    if(!v->child)return NO;
    view_add(v);
    v->attaching=true;
    bool placed=orng_child_place(v->child,parent);
#endif
    v->attaching=false;
    // Removed and terminate work in there too. Then the child has gone by now.
    if(placed)v->closed=false;
    else close_view(v);
    view_drop(v);
    return placed?OK:NO;
}
static I remove_view(void *p){
    if(!on_ui(((Panel *)p)->owner))return NO;
    view_add(p);close_view(p);view_drop(p);
    return OK;
}
static I wheel(void *p,float d){(void)p;(void)d;return NO;}
static I key_down(void *p,W ch,int16_t key,int16_t mods){
    Panel *v=p;
    (void)ch;
    if(!on_ui(v->owner) || v->closed || key<=0 || mods)return NO;
    return edit_key(v,key,0,orng_child_key_time(),false)==DONE?OK:NO;
}
static I key_up(void *p,W ch,int16_t key,int16_t mods){
    (void)p;(void)ch;(void)key;(void)mods;return NO;
}
static I view_size(void *p,ViewRect *r){
    I size[2];
    (void)p;
    if(!r)return INVALID;
    if(!pixels(p,size))return NO;
    *r=(ViewRect){0,0,size[0],size[1]};return OK;
}
// The size is fixed. A host may still place the view anywhere in its window.
static I constrain_view(void *p,ViewRect *r){
    I size[2];
    (void)p;
    if(!r)return INVALID;
    if(!pixels(p,size) || r->left>INT32_MAX-size[0] || r->top>INT32_MAX-size[1])return NO;
    r->right=r->left+size[0];r->bottom=r->top+size[1];return OK;
}
static I resize_view(void *p,ViewRect *r){
    ViewRect fixed;
    if(!r)return INVALID;
    fixed=*r;
    if(constrain_view(p,&fixed)!=OK || memcmp(&fixed,r,sizeof fixed))return NO;
#ifdef _WIN32
    Panel *v=p;
    if(!on_ui(v->owner))return NO;
    if(v->child && !SetWindowPos(v->child,NULL,0,0,r->right-r->left,r->bottom-r->top,
                                 SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER))return NO;
#endif
    return OK;
}
static I fixed_size(void *p){(void)p;return NO;}
static I focus_view(void *p,Byte on){
    if(!on_ui(((Panel *)p)->owner))return NO;
    if(!on)edit(p,CANCEL,0,0);
    return OK;
}
static const PlugView panel_vt={view_query,view_add,view_drop,supports_view,attach_view,remove_view,
    wheel,key_down,key_up,view_size,resize_view,focus_view,set_frame,fixed_size,constrain_view};
// Paint once off screen. A host opens an empty window for a view that cannot
// show itself. Without a view it shows its own controls.
static bool paintable(Unit *u){
    I size[2];
    if(knobs!=1 || !extent(size))return false;
    size_t count=(size_t)size[0]*(size_t)size[1];
    U *rgb=malloc(count*sizeof *rgb);
    bool ok=rgb && orng_paint(rgb,count,(U)size[0],(U)size[1],get(&u->main,controls[knob].id));
    free(rgb);
    return ok;
}
static void *view(void *p,const char *name){
    claim_ui(unit(p));
    if(!on_ui(unit(p)) || !name || strcmp(name,"editor"))return NULL;
    Unit *u=unit(p);
    reap(u);
    if(!u->initialized || u->panel || u->calling || !paintable(u))return NULL;
    Panel *v=calloc(1,sizeof *v);
    if(!v)return NULL;
#ifdef _WIN32
    v->scale_vt=&scale_table;v->scale=1;
    v->wake=make_wake(v);
    if(!v->wake){free(v);return NULL;}
#else
    CFRunLoopSourceContext next_turn={.info=v,.perform=turn};
    v->wake=CFRunLoopSourceCreate(NULL,0,&next_turn);
    if(!v->wake){free(v);return NULL;}
    CFRunLoopAddSource(CFRunLoopGetMain(),v->wake,kCFRunLoopCommonModes);
#endif
    v->vt=&panel_vt;v->refs=1;v->owner=u;
    retain(p);u->panel=v;
    return v;
}
