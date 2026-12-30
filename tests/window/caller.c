// Test-only VST3 ABI caller. Load the real bundle with the stock offline host.
// Keep the observer and the IPlugView ABI out of the runtime.
#include <stdio.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include "host.c"
typedef struct { I left,top,right,bottom; } HostRect;
typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *);
    I (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t);
    I (*size)(void *,HostRect *), (*resize)(void *,HostRect *);
    I (*focus)(void *,Byte), (*frame)(void *,void *);
    I (*can_resize)(void *), (*constrain)(void *,HostRect *);
} PlugView;

typedef struct {
    const EditHandler *vt;
    U refs;
    void *edit;
    void *panel;
    U alone; // controller references before its first view
    char calls[16];
    unsigned n;
    double value;
    char reject;
    int bad, removing;
} Trace;

static U add_ref(void *p){return ++((Trace *)p)->refs;}
static U del_ref(void *p){return --((Trace *)p)->refs;}
static I trace_query(void *p,ID id,void **out){
    I rc=edit_query(p,id,out);
    if(rc==OK)add_ref(p);
    return rc;
}
static I event(Trace *t,U id,char what){
    if(!pthread_main_np() || id!=100 || t->n>=sizeof(t->calls)-1){t->bad=1;return NO;}
    t->calls[t->n++]=what;
    t->calls[t->n]=0;
    return t->reject==what?NO:OK;
}
static I begin(void *p,U id){return event(p,id,'B');}
static I perform(void *p,U id,double value){
    Trace *t=p;
    const Controller *c=VT(Controller,t->edit);
    t->value=value;
    if(c->get(t->edit,id)!=value)t->bad=1;
    // A synchronous echo must not open a second transaction.
    if(c->set(t->edit,id,value)!=OK)t->bad=1;
    if(t->n==1 && (!t->panel || VT(PlugView,t->panel)->down(t->panel,0,11,0)!=NO))t->bad=1;
    if(t->reject=='M'){
        I result=event(t,id,'P');
        t->removing=1;
        VT(PlugView,t->panel)->remove(t->panel);
        t->removing=0;
        return result;
    }
    if(t->reject=='C'){
        // Host closes the editor while cancelling. The edge must retain the
        // view until the matching end returns.
        drop(t->panel);
        t->panel=NULL;
        event(t,id,'P');
        return NO;
    }
    if(t->reject=='R'){
        if(c->set(t->edit,id,0.75)!=OK)t->bad=1;
        event(t,id,'P');
        return NO;
    }
    return event(t,id,'P');
}
static I end(void *p,U id){
    Trace *t=p;
    if(t->removing || !pthread_main_np())t->bad=1;
    I result=event(t,id,'E');
    if(t->reject=='H'){
        if(VT(Controller,t->edit)->set(t->edit,id,0.625)!=OK)t->bad=1;
        return NO;
    }
    return result;
}
static I restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler observe={trace_query,add_ref,del_ref,begin,perform,end,restart};
#define CHECK(condition) do{if(!(condition)){fprintf(stderr,"line %d: %s\n",__LINE__,#condition);return 1;}}while(0)
static U held(void *p){VT(Unknown,p)->retain(p);return VT(Unknown,p)->release(p);}
static U let_go(void *p){return VT(Unknown,p)->release(p);}
static void clear_trace(Trace *t,char reject){t->n=0;t->calls[0]=0;t->reject=reject;}

static void *worker_key(void *panel){
    return VT(PlugView,panel)->down(panel,0,13,0)==NO?NULL:panel;
}

void *new_parent(void), *capture_child(void *);
unsigned children(void *), additions(void *);
int shortcuts(void *), detached(void *);
uint64_t pixels(void *);
void mouse_input(void *,char,int,int), key_input(void *,char);
void discard(void *), pump_main(void);
void *swatch(void *,void *,double (*)(void *,U));
void remove_swatch(void *);
int swatch_events(void *);

static void *sample,*sample_edit;
static I sample_attach(void *v,void *parent,const char *name){
    (void)v;
    if(sample || !parent || !name || strcmp(name,"NSView"))return NO;
    sample=swatch(parent,sample_edit,VT(Controller,sample_edit)->get);
    return sample?OK:NO;
}
static I sample_remove(void *v){
    (void)v;
    remove_swatch(sample);
    sample=NULL;
    return OK;
}

typedef struct { void *panel,*parent; I rc; } Attach;
static void *worker_attach(void *data){
    Attach *job=data;
    job->rc=VT(PlugView,job->panel)->attach(job->panel,job->parent,"NSView");
    return NULL;
}
static void *worker_drop(void *panel){drop(panel);return NULL;}

typedef struct { UNKNOWN; I (*resize)(void *,void *,HostRect *); } FrameMethods;
typedef struct { const FrameMethods *vt; U refs; int bad; } Frame;
static U frame_add(void *p){return ++((Frame *)p)->refs;}
static U frame_drop(void *p){
    Frame *f=p;
    if(!pthread_main_np() || f->refs<2)f->bad=1;
    return --f->refs;
}
static I frame_query(void *p,ID id,void **out){
    I rc=query(p,id,unknownID,out);
    if(rc==OK)frame_add(p);
    return rc;
}
static I resize_request(void *p,void *v,HostRect *r){
    (void)v;(void)r;((Frame *)p)->bad=1;return NO;
}
static const FrameMethods frame_methods={frame_query,frame_add,frame_drop,resize_request};

static void drag(void *child,int x,int y){
    mouse_input(child,'D',160,152);
    mouse_input(child,'M',x,y);
}

// Each case starts with its own process and fresh bundle/controller pair.
// Exit 44 means an observed contract failure. Setup errors keep exit 1.
#define EXPECT(expr) do{if(!(expr)){ \
    fprintf(stderr,"FAIL %s line %d: %s (result=%d children=%u/%u calls=%s value=%.3f)\n", \
        name,__LINE__,#expr,rc,children(a),children(b),t->calls,c->get(edit,100)); \
    return 44; \
}}while(0)
#define CASE(label) (!strcmp(name,label))
static int native_case(Token token,Trace *t,const char *name){
    void *edit=t->edit,*v=t->panel;
    const Controller *c=VT(Controller,edit);
    const PlugView *view=VT(PlugView,v);
    void *a=new_parent(),*b=new_parent(),*child=NULL;
    CHECK(a && b && !children(a) && !children(b));
    Frame frame={.vt=&frame_methods,.refs=1};
    I rc=0;
    PlugView stub=*view;
    if(CASE("stub-C2")){
        sample_edit=edit;
        stub.attach=sample_attach;
        stub.remove=sample_remove;
        view=&stub;
    }
    // A host sets the frame before it attaches. Every case must give it back.
    EXPECT(view->frame(v,&frame)==OK && frame.refs==2);
    if(CASE("C1-support-size")){
        EXPECT(view->supports(v,"HWND")!=OK && view->supports(v,"NSViewX")!=OK);
        EXPECT(view->supports(v,NULL)!=OK);
        HostRect r={-1,-1,-1,-1};
        I size=view->size(v,&r);
        rc=view->supports(v,"NSView");
        printf("NSView=%d getSize=%d rect=(%d,%d,%d,%d)\n",rc,size,r.left,r.top,r.right,r.bottom);
        EXPECT(rc==OK && size==OK && !r.left && !r.top && r.right==320 && r.bottom==344);
    }else if(CASE("C2-attach-paint") || CASE("stub-C2")){
        EXPECT(view->attach(v,NULL,"NSView")!=OK && view->attach(v,a,"HWND")!=OK);
        EXPECT(!additions(a));
        rc=view->attach(v,a,"NSView");
        child=capture_child(a);
        EXPECT(rc==OK && child);
        EXPECT(view->attach(v,b,"NSView")!=OK);
        void *same=capture_child(a);
        EXPECT(same==child && additions(a)==1 && !children(b) && !additions(b));
        discard(same);
        if(CASE("stub-C2")){
            drag(child,305,112);
            mouse_input(child,'U',305,112);
            key_input(child,'K');
            CHECK(swatch_events(child) && shortcuts(a)==1);
        }
        uint64_t before=pixels(child);
        EXPECT(before && pixels(child)==before);
        EXPECT(c->set(edit,100,0.75)==OK && c->get(edit,100)==0.75);
        uint64_t after=pixels(child);
        printf("paint %llx -> %llx\n",(unsigned long long)before,(unsigned long long)after);
        EXPECT(after && before!=after && !t->n);
        EXPECT(c->set(edit,100,0.25)==OK && pixels(child)==before && !t->n);
        EXPECT(view->remove(v)==OK && !children(a) && detached(child));
    }else if(CASE("C7-fixed-size")){
        HostRect r={10,20,999,1000},wanted={10,20,330,364},wrong={10,20,331,364};
        HostRect overflow={INT32_MAX,0,0,0};
        rc=view->constrain(v,&r);
        I resize=view->resize(v,&wanted);
        printf("constrain=%d rect=(%d,%d,%d,%d) onSize=%d\n",rc,r.left,r.top,r.right,r.bottom,resize);
        EXPECT(rc==OK && r.left==10 && r.top==20 && r.right==330 && r.bottom==364);
        EXPECT(resize==OK && !memcmp(&r,&wanted,sizeof r));
        EXPECT(view->can_resize(v)==NO && view->resize(v,&wrong)!=OK);
        EXPECT(view->constrain(v,NULL)!=OK && view->constrain(v,&overflow)!=OK);
        EXPECT(view->attach(v,a,"NSView")==OK && view->resize(v,&r)==OK);
        EXPECT(view->resize(v,&wrong)!=OK);
        child=capture_child(a);
        EXPECT(child && view->remove(v)==OK && !t->n);
    }else{
        pthread_t thread;
        if(CASE("C3-worker-retry")){
            Attach job={v,a,OK};
            CHECK(!pthread_create(&thread,NULL,worker_attach,&job));
            CHECK(!pthread_join(thread,NULL));
            EXPECT(job.rc!=OK && !additions(a) && !children(a) && !t->n);
        }
        rc=view->attach(v,a,"NSView");
        child=capture_child(a);
        EXPECT(rc==OK && child);
        if(CASE("C3-worker-retry")){
            EXPECT(additions(a)==1 && !t->n);
        }else if(CASE("C4-remove-drag") || CASE("C4-remove-in-perform")){
            if(CASE("C4-remove-in-perform"))t->reject='M';
            drag(child,160,112);
            if(!t->reject){
                EXPECT(!strcmp(t->calls,"BP") && t->value!=0.25);
                EXPECT(view->remove(v)==OK);
            }
            pump_main();
            EXPECT(!strcmp(t->calls,"BPE") && !t->bad && t->value!=0.25);
            EXPECT(!children(a) && detached(child));
            mouse_input(child,'U',160,112);
            view->remove(v);
            EXPECT(!strcmp(t->calls,"BPE") && !children(a));
        }else if(CASE("C5-reopen-restore")){
            Byte data[256];
            Memory save={.vt=&stream,.output=data,.limit=sizeof data};
            void *unit=host(token)->unit;
            CHECK(VT(Component,unit)->save(unit,&save)==OK && !save.failed && save.size>0);
            Memory state={.vt=&stream,.input=data,.limit=save.size,.size=save.size};
            EXPECT(c->sync(edit,&state)==OK);
            double initial=c->get(edit,100);
            uint64_t original=pixels(child);
            double last=initial<0.5 ? 0.875 : 0.125;
            EXPECT(original && c->set(edit,100,last)==OK);
            uint64_t changed=pixels(child);
            EXPECT(changed && original!=changed && !t->n);
            EXPECT(view->remove(v)==OK && !children(a) && detached(child));
            discard(child);
            EXPECT(let_go(v)==0 && frame.refs==1);
            t->panel=v=c->view(edit,"editor");
            EXPECT(v);
            view=VT(PlugView,v);
            EXPECT(view->frame(v,&frame)==OK && view->attach(v,a,"NSView")==OK);
            child=capture_child(a);
            EXPECT(child && c->get(edit,100)==last && pixels(child)==changed);
            state.at=0;
            EXPECT(c->sync(edit,&state)==OK && c->get(edit,100)==initial);
            EXPECT(pixels(child)==original && !t->n);
        }else if(CASE("C6-release") || CASE("C6-worker-release")){
            drag(child,160,112);
            EXPECT(!strcmp(t->calls,"BP"));
            if(CASE("C6-worker-release")){
                CHECK(!pthread_create(&thread,NULL,worker_drop,v));
                CHECK(!pthread_join(thread,NULL));
            }else drop(v);
            t->panel=NULL;
            pump_main();
            EXPECT(!children(a) && detached(child) && frame.refs==1 && !frame.bad);
            EXPECT(!strcmp(t->calls,"BPE") && !t->bad);
            mouse_input(child,'U',160,112);
            drag(child,160,122);
            EXPECT(!strcmp(t->calls,"BPE") && c->get(edit,100)==t->value);
            discard(child);
            t->panel=v=c->view(edit,"editor");
            EXPECT(v);
            view=VT(PlugView,v);
            EXPECT(view->attach(v,b,"NSView")==OK);
            child=capture_child(b);
            EXPECT(child && !children(a) && !strcmp(t->calls,"BPE"));
        }else if(CASE("C8-focus-escape")){
            drag(child,305,112); // beyond the dial, still inside the child
            EXPECT(!strcmp(t->calls,"BP") && t->value!=0.25);
            double moved=t->value;
            EXPECT(view->focus(v,0)==OK && view->focus(v,0)==OK);
            mouse_input(child,'M',160,85);
            mouse_input(child,'U',160,85);
            EXPECT(!strcmp(t->calls,"BPE") && c->get(edit,100)==moved);
            EXPECT(view->focus(v,1)==OK);
            clear_trace(t,0);
            drag(child,160,172);
            EXPECT(!strcmp(t->calls,"BP") && t->value!=moved);
            key_input(child,'E');
            EXPECT(!strcmp(t->calls,"BPPE") && c->get(edit,100)==moved);
            clear_trace(t,0);
            drag(child,160,172);
            EXPECT(!strcmp(t->calls,"BP") && t->value!=0.875);
            EXPECT(c->set(edit,100,0.875)==OK);
            key_input(child,'E');
            mouse_input(child,'U',160,172);
            // The hand owns the knob until end, so Escape returns to the press.
            EXPECT(!strcmp(t->calls,"BPPE") && c->get(edit,100)==moved);
        }else if(CASE("C9-native-right")){
            uint64_t before=pixels(child);
            EXPECT(before && !t->n);
            for(int refused=0;refused<=1;refused++){
                clear_trace(t,refused?'E':0);
                EXPECT(c->set(edit,100,0.25)==OK && !t->n && pixels(child)==before);
                key_input(child,'R');
                EXPECT(!strcmp(t->calls,"BPE") && t->value==0.26 && c->get(edit,100)==0.26);
                uint64_t after=pixels(child);
                EXPECT(after && before!=after && shortcuts(a)==refused);
                key_input(child,'K');
                EXPECT(shortcuts(a)==refused+1 && !strcmp(t->calls,"BPE") && pixels(child)==after);
            }
        }else return 2;
        if(!detached(child))EXPECT(view->remove(v)==OK);
        EXPECT(detached(child));
    }
    // Same view, frame, controller and handler counts as before the case.
    if(t->panel)EXPECT(let_go(t->panel)==0);
    EXPECT(frame.refs==1 && !frame.bad && held(edit)==t->alone);
    EXPECT(!children(a) && !children(b) && !t->bad);
    discard(child);
    discard(a);
    discard(b);
    ov3_close(token);
    if(t->refs!=1){
        fprintf(stderr,"FAIL %s: %u handler references left after close, expected 1\n",name,t->refs);
        return 44;
    }
    printf("PASS %s\n",name);
    return 0;
}

// The host changes something while one edit is open. These objects are never
// freed, so a call or release after the last reference is counted, not a crash.
typedef struct { const void *vt; U refs; int late; } Counted;
static U count_add(void *p){Counted *o=p;if(!o->refs)o->late++;return ++o->refs;}
static U count_drop(void *p){Counted *o=p;if(!o->refs){o->late++;return 0;}return --o->refs;}
typedef struct {
    const EditHandler *vt;
    U refs;
    int late;
    char calls[16],reject;
    unsigned n;
    double value;
} Peer;
static struct {
    const char *name;
    void *edit,*view,*child;
    const Controller *c;
    Peer *old,*next;
    char act,when;       // what the host does, inside which call
    double wish,at_end;  // host's own value, value the host reads during end
    I answer;
    int acted,wrong;
    bool deaf,stale;     // self-tests, see run.sh
} scene;

static void host_acts(void){
    void *edit=scene.edit,*v=scene.view;
    const Controller *c=scene.c;
    scene.acted=1;
    if(scene.deaf)return; // looks like an edge that ignores the host
    switch(scene.act){
    case 'S': scene.answer=c->set(edit,100,scene.wish);return;
    case 'C': scene.answer=c->handler(edit,NULL);break;
    case 'R': scene.answer=c->handler(edit,scene.next);break;
    case 'T': scene.answer=c->term(edit);break;
    case 'X':
        scene.edit=scene.view=NULL;
        if(scene.child)VT(PlugView,v)->remove(v);
        drop(v);
        c->handler(edit,NULL);
        scene.answer=c->term(edit);
        drop(edit);
        break;
    }
    // The host is done with this handler. Only a reference the edge holds
    // itself can keep it for the matching end.
    drop(scene.old);
}
// A host that answers from one queue, first in and first out. `held` is the
// value it ends on: our last request or its own later change.
static struct {bool on,open; int head,tail; double held,line[8192];} queue;
static void queued(double v){
    queue.held=v;
    if(queue.tail<8192)queue.line[queue.tail++]=v;else scene.wrong=1;
}
static I peer_call(Peer *h,U id,char what){
    if(!h->refs)h->late++;
    if(queue.on){
        if((what=='B')==queue.open)scene.wrong=1; // begin twice, or a call outside
        if(what!='P')queue.open=what=='B';
        if(what=='P')queued(h->value);
        return OK;
    }
    if(!pthread_main_np() || id!=100 || h->n>=sizeof h->calls-1)scene.wrong=1;
    else{h->calls[h->n++]=what;h->calls[h->n]=0;}
    if(what=='E' && scene.edit){
        if(scene.stale)scene.c->set(scene.edit,id,h->value);
        scene.at_end=scene.c->get(scene.edit,id);
    }
    if(h==scene.old && what==scene.when && !scene.acted)host_acts();
    return h->reject==what?NO:OK;
}
static I peer_query(void *p,ID id,void **out){
    I rc=edit_query(p,id,out);
    if(rc==OK)count_add(p);
    return rc;
}
static I peer_begin(void *p,U id){return peer_call(p,id,'B');}
static I peer_perform(void *p,U id,double value){((Peer *)p)->value=value;return peer_call(p,id,'P');}
static I peer_end(void *p,U id){return peer_call(p,id,'E');}
static const EditHandler peer={peer_query,count_add,count_drop,peer_begin,peer_perform,peer_end,restart};
static I context_query(void *p,ID id,void **out){
    I rc=app_query(p,id,out);
    if(rc==OK)count_add(p);
    return rc;
}
static const Application context_methods={context_query,count_add,count_drop,app_name,app_create};

// One whole edit, from the Right key or from a mouse drag on the native child.
static I one_edit(void){
    if(!scene.child)return VT(PlugView,scene.view)->down(scene.view,0,13,0);
    drag(scene.child,160,112);
    if(scene.when=='-' && !scene.acted)host_acts();
    mouse_input(scene.child,'U',160,112);
    pump_main();
    return OK;
}
// Counts cannot show an object that nobody released. The sanitizer can.
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
static bool freed(void *p,bool expected){return __asan_address_is_poisoned(p)==expected;}
#else
static bool freed(void *p,bool expected){(void)p;(void)expected;return true;}
#endif
static bool ended_once(const char *calls){return !strcmp(calls,"BE") || !strcmp(calls,"BPE");}
static bool near(double a,double b){return fabs(a-b)<1e-9;}
static void *worker_handler(void *h){
    scene.answer=scene.c->handler(scene.edit,h);
    return NULL;
}
#define WANT(expr,why) do{if(!(expr)){ \
    fprintf(stderr,"FAIL %s line %d: %s [%s] (old=%s/%u/%d next=%s/%u/%d frame=%u context=%u answer=%d value=%.3f)\n", \
        name,__LINE__,why,#expr,old.calls,old.refs,old.late,next.calls,next.refs,next.late, \
        frame.refs,context.refs,scene.answer,scene.edit?scene.c->get(scene.edit,100):-1); \
    return 44; \
}}while(0)
// A host that answers each perform through its setter, `late` performs behind.
// Requests are 0.25 plus 0.05 each. The answers after the release follow in order.
static double answer(int how,double value){
    return how=='f'?(float)value:how=='r'?round(value*127)/127:value;
}
static double requested[8];
static int slide(int late,int how,double flat){
    Peer *h=scene.old;
    h->n=0;h->calls[0]=0;
    scene.c->set(scene.edit,100,0.25);
    mouse_input(scene.child,'D',160,200);
    for(int i=0;i<8;i++){
        if(flat>0)scene.c->set(scene.edit,100,flat);
        mouse_input(scene.child,'M',160,190-10*i);
        requested[i]=h->value;
        if(fabs(h->value-0.3-0.05*i)>1e-9)return 0;
        if(i>=late)scene.c->set(scene.edit,100,answer(how,requested[i-late]));
    }
    return 1;
}
static double lift(void){
    mouse_input(scene.child,'U',160,120);
    if(scene.deaf)scene.c->set(scene.edit,100,0.9); // a self-test, no case expects this
    return scene.c->get(scene.edit,100);
}
// Deliver until `behind` answers are left.
static void answer_to(int behind,int how){
    while(queue.tail-queue.head>behind)scene.c->set(scene.edit,100,answer(how,queue.line[queue.head++]));
}
static void start_queue(double v){
    scene.c->set(scene.edit,100,v);
    queue.on=true;queue.open=false;queue.head=queue.tail=0;queue.held=v;
}
static double shown(void){
    if(scene.deaf)scene.c->set(scene.edit,100,0.9); // a self-test, no case expects this
    return scene.c->get(scene.edit,100);
}
static bool agrees(void){return fabs(shown()-queue.held)<2e-7;}
static void grab(void){mouse_input(scene.child,'D',160,152);}
static void move(int up){mouse_input(scene.child,'M',160,152-up);}
static void let(void){mouse_input(scene.child,'U',160,152);}
static void tap(int16_t key){VT(PlugView,scene.view)->down(scene.view,0,key,0);}
static uint64_t dice;
static int roll(int n){dice^=dice<<13;dice^=dice>>7;dice^=dice<<17;return (int)((dice>>11)%(uint64_t)n);}
// NULL or what went wrong. Once every answer is in, the knob shows what the host holds.
static I load_default(void *f);
static const char *queue_case(const char *name,void *f){
    enum { HOME=10,LEFT=11,RIGHT=13 };
    if(CASE("E-wiggle")){ // the hand passes the value at the press
        for(int late=0;late<4;late++){
            start_queue(0.5);grab();
            for(int i=0;i<3;i++){move((const int[]){1,0,-1}[i]);answer_to(late,0);}
            answer_to(0,0);let();
            if(!agrees() || fabs(queue.held-0.495)>1e-9)return "the knob stayed on the value at the press";
        }
    }else if(CASE("E-between")){ // the host sets its own value between two requests
        start_queue(0.25);grab();move(10);queued(0.8);move(20);answer_to(0,0);let();
        if(!agrees() || fabs(queue.held-0.35)>1e-9)return "a value the host had already left came back";
        grab();move(1);let();answer_to(0,0);
        if(!agrees() || fabs(queue.held-0.355)>1e-9)return "the next drag started from a value the host does not hold";
        start_queue(0.25);grab();move(10);queued(0.8);move(20);answer_to(1,0);let();
        grab();answer_to(0,0);let(); // pressed on 0.8, then the newest answer comes
        if(!agrees() || fabs(queue.held-0.35)>1e-9)return "a press hid the newest answer";
        start_queue(0.25);grab();
        for(int i=1;i<=20;i++){queued(0.8-i*0.01);move(i);answer_to(1,0);}
        answer_to(0,0);let();
        if(!agrees())return "automation the host had already left came back";
    }else if(CASE("E-limit")){ // a key at its limit asks for nothing
        start_queue(1);tap(HOME);grab();move(3);move(7);answer_to(1,0);
        VT(PlugView,scene.view)->focus(scene.view,0);
        tap(LEFT);answer_to(0,0);
        if(!agrees())return "a key at its limit hid the newest answer";
        start_queue(0);queued(0.02);answer_to(0,0);
        grab();move(-10);let();tap(LEFT);tap(HOME);answer_to(0,0);
        if(!agrees() || queue.held!=0)return "a key at its limit moved the knob";
    }else if(CASE("E-keys")){
        for(int late=0;late<=4;late++)for(int how=0;how<=1;how++){
            start_queue(0.5);
            for(int i=0;i<10;i++){
                tap(RIGHT);answer_to(late,how?'f':0);
                if(!agrees())return "a late answer took back a key";
            }
            if(fabs(queue.held-0.6)>1e-9)return "ten keys were not ten steps";
            for(int i=0;i<12;i++){ // back and forth over the same values
                tap(i%3==1?RIGHT:LEFT);answer_to(late,how?'f':0);
                if(!agrees())return "a late answer took back a key over the same values";
            }
            if(fabs(queue.held-0.56)>1e-9)return "keys back and forth lost a step";
            queue.head=queue.tail; // the rest never comes
            if(!agrees())return "missing answers took back a key";
        }
    }else if(CASE("E-again")){ // a second press before the first drag is answered
        start_queue(0.25);grab();
        for(int i=1;i<=100;i++){move(i);answer_to(3,0);}
        let();grab();answer_to(1,0);let();
        if(!agrees() || fabs(queue.held-0.75)>1e-9)return "a second press fell back to a late answer";
        grab();move(1);let();
        if(!agrees() || fabs(queue.held-0.755)>1e-9)return "the second press started from a late answer";
        queue.head=queue.tail;
        if(!agrees())return "the second drag was lost with its answers";
    }else if(CASE("E-beside")){ // the release was lost, then a press on the paper
        start_queue(0.25);grab();move(20);answer_to(0,0);
        mouse_input(scene.child,'D',5,5);
        if(queue.open)return "a press beside the knob left the lost edit open";
        mouse_input(scene.child,'M',5,4);mouse_input(scene.child,'U',5,4);
        if(!agrees() || fabs(queue.held-0.35)>1e-9)return "a press beside the knob moved it";
        grab();move(1);let();answer_to(0,0);
        if(!agrees() || fabs(queue.held-0.355)>1e-9)return "the knob did not turn after that";
    }else if(CASE("E-quiet")){ // a host that never answers, and undo after a pause
        start_queue(0.5);tap(RIGHT);tap(RIGHT);
        queue.head=queue.tail;
        usleep(700000);
        queued(0.51);answer_to(0,0);
        if(!agrees())return "undo was taken for an answer that never came";
        tap(RIGHT);
        if(!agrees() || fabs(queue.held-0.52)>1e-9)return "the next key did not start from the undo";
    }else if(CASE("E-reaper")){
        // What REAPER 7.86 did, recorded with a plug-in that logs its calls. No
        // answer to a perform, ever. Undo, redo and presets come as a state 28
        // to 58 ms after the edit. Automation comes in single precision about
        // every 17 ms and rests while a hand holds the knob, but for one value
        // that arrives just after begin.
        static const double line[]={0.460945100,0.429832727,0.414276540,0.389819741,0.393302709,0.395044208,
            0.398527205,0.400268704,0.402010202,0.405493200,0.407234699,0.410717696,0.412459195,0.415942162};
        const int n=sizeof line/sizeof *line;
        start_queue(0.5);
        for(int round=0;round<2;round++){ // a drag, then ten keys
            if(round)for(int i=0;i<10;i++)tap(LEFT);
            else{grab();for(int i=1;i<=25;i++)move(i);let();}
            if(!near(shown(),round?0.4:0.625))return "the edit does not show without an answer";
            usleep(28000);
            if(load_default(f)!=OK || shown()!=0.5)return "undo soon after the edit did not show";
        }
        grab();for(int i=1;i<=36;i++)move(i); // undo while the hand holds the knob
        if(load_default(f)!=OK)return "no state";
        for(int i=37;i<=100;i++)move(i);
        let();
        if(!near(shown(),1))return "undo during the drag took the knob from the hand";
        if(load_default(f)!=OK)return "no state";
        grab(); // while automation plays
        scene.c->set(scene.edit,100,(float)0.280105442);
        for(int i=1;i<=25;i++)move(-i);
        let();
        if(!near(shown(),0.375))return "automation just after begin took the knob from the hand";
        for(int i=0;i<n;i++){
            scene.c->set(scene.edit,100,(float)line[i]);
            if(shown()!=(float)line[i])return "automation after the drag was taken for an answer";
        }
    }else if(CASE("E-random")){
        for(int seed=1;seed<=120;seed++){
            dice=0x9E3779B97F4A7C15ull*(uint64_t)seed;
            int late=roll(12),how=roll(2)?'f':0;
            bool own=seed%2; // even seeds: the hand alone
            start_queue(0.25);
            for(int step=0;step<25;step++){
                int kind=roll(4),up=0;
                if(kind<2){
                    grab();
                    for(int i=roll(90);i>0;i--){
                        up+=roll(9)-3;move(up);answer_to(roll(late+1),how);
                        if(own && !roll(40))queued(roll(1000)/1000.0+0.0003);
                        if(!roll(60))tap((int16_t)(9+roll(6)));
                        if(!roll(80))tap(6);
                        if(!roll(90))VT(PlugView,scene.view)->focus(scene.view,0);
                    }
                    if(roll(12))let(); // else the release is lost
                }else if(kind==2){
                    for(int i=roll(8);i>0;i--){tap((int16_t)(9+roll(6)));answer_to(roll(late+1),how);}
                }else if(own)queued(roll(1000)/1000.0+0.0003);
                if(roll(3))continue;
                VT(PlugView,scene.view)->focus(scene.view,0);
                answer_to(0,how);
                if(!agrees()){
                    fprintf(stderr,"seed %d step %d: shows %.4f, the host holds %.4f\n",seed,step,shown(),queue.held);
                    return "the knob and the host disagree with every answer in";
                }
                queue.head=queue.tail=0;
            }
            VT(PlugView,scene.view)->focus(scene.view,0);
        }
    }else return "unknown case";
    if(queue.open)return "an edit was left open";
    return NULL;
}
static I load_default(void *f){ // Glint's own saved state, 0.5
    Class k;
    void *made=NULL;
    Byte data[64];
    Memory s={.vt=&stream,.input=data,.output=data,.limit=sizeof data};
    if(VT(Factory,f)->get(f,0,&k)!=OK || VT(Factory,f)->create(f,k.cid,componentID,&made)!=OK)return NO;
    const Component *unit=VT(Component,made);
    I rc=unit->init(made,&app);
    if(rc==OK)rc=unit->save(made,&s);
    s.at=0;
    if(rc==OK)rc=scene.c->sync(scene.edit,&s);
    unit->term(made);drop(made);
    return rc;
}

static int lifetime_case(Token token,const char *name){
    static const struct {const char *word; char act;} acts[]={
        {"clear-",'C'},{"replace-",'R'},{"terminate-",'T'},{"close-",'X'}};
    static const struct {const char *word; char when;} places[]={
        {"begin",'B'},{"perform",'P'},{"end",'E'},{"drag",'-'},{"refuse",'P'}};
    Peer old={.vt=&peer,.refs=1},next={.vt=&peer,.refs=1};
    Counted context={.vt=&context_methods,.refs=1};
    Frame frame={.vt=&frame_methods,.refs=1},frame2=frame;
    void *f=host(token)->factory,*edit=NULL,*v,*parent=NULL,*child=NULL;
    Class k;
    CHECK(VT(Factory,f)->get(f,1,&k)==OK && !strcmp(k.category,"Component Controller Class"));
    CHECK(VT(Factory,f)->create(f,k.cid,controllerID,&edit)==OK && edit);
    const Controller *c=VT(Controller,edit);
    scene.name=name;scene.edit=edit;scene.c=c;scene.old=&old;scene.next=&next;
    CHECK(held(edit)==1 && c->init(edit,&context)==OK && c->handler(edit,&old)==OK);
    CHECK(c->set(edit,100,0.25)==OK && held(edit)==1);
    scene.view=v=c->view(edit,"editor");
    CHECK(v && VT(PlugView,v)->frame(v,&frame)==OK);
    char kind=name[0];
    if(kind=='M' || kind=='E'){
        parent=new_parent();
        CHECK(parent);
        I rc=VT(PlugView,v)->attach(v,parent,"NSView");
        child=scene.child=capture_child(parent);
        WANT(rc==OK && child,"no native editor to drag");
    }
    const char *rest=name+2;
    for(unsigned i=0;i<sizeof acts/sizeof *acts;i++){
        size_t len=strlen(acts[i].word);
        if(strncmp(rest,acts[i].word,len))continue;
        for(unsigned j=0;j<sizeof places/sizeof *places;j++)
            if(!strcmp(rest+len,places[j].word)){scene.act=acts[i].act;scene.when=places[j].when;}
        if(!strcmp(rest+len,"refuse"))old.reject='P'; // the host also refuses that perform
    }
    if(kind=='S'){
        // Host sets its own value inside begin.
        scene.act='S';scene.when='B';
        scene.wish=CASE("S-limit")?1:0.5;
        if(CASE("S-refuse"))old.reject='P';
        else if(CASE("S-reject-begin"))old.reject='B';
        else if(!CASE("S-accept") && !CASE("S-limit"))return 2;
        I rc=one_edit();
        CHECK(scene.acted && !scene.wrong);
        if(CASE("S-reject-begin")){
            WANT(rc!=OK && !strcmp(old.calls,"B"),"a refused begin was not the only call");
            WANT(c->get(edit,100)==0.5,"the host's value was lost");
        }else{
            WANT(CASE("S-limit")?ended_once(old.calls):!strcmp(old.calls,"BPE"),"the edit did not end exactly once");
            if(CASE("S-accept"))WANT(rc==OK && near(old.value,0.51) && near(c->get(edit,100),0.51),
                                     "Right did not build on the value the host set in begin");
            if(CASE("S-refuse"))WANT(rc!=OK && c->get(edit,100)==0.5,
                                     "a refused perform did not leave the value the host set in begin");
            if(CASE("S-limit"))WANT(c->get(edit,100)==1,"Right lowered the limit the host set in begin");
        }
    }else if(kind=='E' && !strstr("E-late E-missing E-single E-rounded E-undo E-preset E-flat",name)){
        const char *why=queue_case(name,f);
        queue.on=false;
        WANT(!why,why);
    }else if(kind=='E'){
        const int lates[]={0,1,2,5};
        for(int i=0;i<4;i++){
            int late=lates[i];
            const double last=0.65;
            CHECK(slide(late,CASE("E-single")?'f':CASE("E-rounded")?'r':0,CASE("E-flat")?0.45:0));
            if(CASE("E-late")){
                WANT(near(lift(),last),"a late answer moved the knob at the release");
                for(int k=8-late;k<8;k++){
                    c->set(edit,100,requested[k]);
                    WANT(near(c->get(edit,100),last),"a late answer moved the knob after the release");
                }
                // The same values again are automation that plays the drag back.
                for(int k=0;late && k<8;k++){
                    c->set(edit,100,requested[k]);
                    WANT(c->get(edit,100)==requested[k],"the played back drag was taken for answers");
                }
            }else if(CASE("E-missing"))WANT(near(lift(),last),"a missing answer moved the knob");
            else if(CASE("E-single"))WANT(lift()==requested[7],"single precision answers changed the value");
            else if(CASE("E-rounded"))WANT(lift()==answer('r',requested[7-late]),"the host's rounded value is not shown");
            else if(CASE("E-flat")){
                c->set(edit,100,0.45);
                WANT(lift()==0.45,"flat automation lost against the hand");
            }else if(CASE("E-undo") || CASE("E-preset")){
                bool undo=CASE("E-undo");
                // A host that answers in order sends its own change after the
                // answers to all earlier requests, never before one of them.
                for(int k=8-late;k<8;k++)c->set(edit,100,requested[k]);
                if(undo)c->set(edit,100,0.25);else CHECK(load_default(f)==OK);
                WANT(lift()==(undo?0.25:0.5),"the host's own change during the drag was lost");
                if(undo)c->set(edit,100,0.25);else CHECK(load_default(f)==OK);
                WANT(c->get(edit,100)==(undo?0.25:0.5),"the host's own change after the drag was lost");
            }else return 2;
            WANT(!strcmp(old.calls,"BPPPPPPPPE"),"the drag was not one whole edit");
        }
    }else if(scene.act){
        CHECK(freed(v,false) && freed(edit,false));
        (void)one_edit();
        CHECK(scene.acted && !scene.wrong);
        printf("%s: host call returned %d, edit %s\n",name,scene.answer,old.calls);
        WANT(ended_once(old.calls),"the edit did not end exactly once on the handler that began it");
        WANT(!old.late,"the handler was used after its last reference");
        if(scene.act=='X'){
            WANT(!old.refs && context.refs==1,"a closed editor still holds the handler or context");
            WANT(frame.refs==1 && !frame.bad,"a closed editor still holds the frame");
            if(child)WANT(detached(child) && !children(parent),"a closed editor left its child behind");
            WANT(freed(v,true) && freed(edit,true),"a closed editor was never freed");
            discard(child);discard(parent);
            ov3_close(token);
            printf("PASS %s\n",name);
            return 0;
        }
        // The rest of a drag may open a new edit on the replacement, but only a whole one.
        WANT(!next.n || (child && ended_once(next.calls)),"the replacement saw part of an edit it did not begin");
        next.n=0;next.calls[0]=0;
        if(old.reject && !child)WANT(c->get(edit,100)==0.25,"a refused perform was not rolled back");
        unsigned seen=old.n;
        double was=c->get(edit,100);
        (void)one_edit();
        WANT(old.n==seen && !old.late,"another edit reached the handler the host had removed");
        if(scene.act=='R'){
            WANT(!strcmp(next.calls,"BPE") && !next.late,"the replacement missed the next edit");
            WANT(near(next.value,c->get(edit,100)) && (child || near(next.value,was+0.01)),"the next edit has a wrong value");
            WANT(next.refs==2,"the replacement is not held exactly once");
        }else WANT(!next.n,"an unknown handler was called");
        WANT(!old.refs,"the removed handler is still held");
        if(scene.act=='T'){
            WANT(context.refs==1 && !context.late,"terminate left the host context held");
            printf("%s: frame references with the view still open: %u\n",name,frame.refs);
            WANT(c->init(edit,&context)==OK,"initialize after terminate failed");
            CHECK(c->handler(edit,&next)==OK && next.refs==2);
            (void)one_edit();
            WANT(!next.n && old.n==seen,"a view from before terminate came back to life");
            if(child)(void)VT(PlugView,v)->remove(v);
            WANT(let_go(v)==0 && held(edit)==1,"view or controller references are not balanced");
            scene.view=v=c->view(edit,"editor");
            WANT(v && VT(PlugView,v)->frame(v,&frame)==OK,"no view after initialize");
            if(child){
                WANT(detached(child) && !children(parent),"the old child stayed in the parent");
                discard(child);
                WANT(VT(PlugView,v)->attach(v,parent,"NSView")==OK,"no native editor after initialize");
                child=scene.child=capture_child(parent);
                WANT(child,"no native child after initialize");
            }
            (void)one_edit();
            WANT(!strcmp(next.calls,"BPE") && old.n==seen,"no edit after a new initialize");
        }
    }else if(CASE("L-replace")){
        CHECK(old.refs==2);
        WANT(c->handler(edit,&old)==OK && old.refs==2,"setting the same handler again changed its count");
        WANT(c->handler(edit,&next)==OK && old.refs==1 && next.refs==2,"the replaced handler is still held");
        WANT(one_edit()==OK && !old.n && !strcmp(next.calls,"BPE"),"the edit missed the new handler");
    }else if(CASE("L-last-release")){
        // The host lets go of the controller while it still knows the handler.
        WANT(let_go(v)==0 && held(edit)==1,"view or controller references are not balanced");
        scene.edit=NULL;
        WANT(let_go(edit)==0 && freed(v,true) && freed(edit,true),"the controller survives its last reference");
        WANT(old.refs==1 && !old.late,"the handler is still held after the controller is gone");
        WANT(frame.refs==1 && !frame.bad,"the frame is still held after the view is gone");
        ov3_close(token);
        printf("PASS %s\n",name);
        return 0;
    }else if(CASE("L-frame")){
        const PlugView *view=VT(PlugView,v);
        WANT(frame.refs==2,"the view does not hold its frame");
        WANT(view->frame(v,&frame)==OK && frame.refs==2,"setting the same frame again changed its count");
        WANT(view->frame(v,&frame2)==OK && frame.refs==1 && frame2.refs==2,"the replaced frame is still held");
        WANT(view->frame(v,NULL)==OK && frame2.refs==1,"the cleared frame is still held");
        WANT(view->frame(v,&frame)==OK && frame.refs==2 && !frame.bad && !frame2.bad,"the frame was over-released");
    }else if(CASE("L-worker-handler")){
        // setComponentHandler belongs to the UI thread.
        void *wanted[]={&next,NULL};
        for(int i=0;i<2;i++){
            pthread_t thread;
            CHECK(!pthread_create(&thread,NULL,worker_handler,wanted[i]) && !pthread_join(thread,NULL));
            WANT(scene.answer!=OK,"another thread changed the handler");
            WANT(old.refs==2 && next.refs==1,"a refused handler change moved a reference");
        }
        WANT(one_edit()==OK && !strcmp(old.calls,"BPE") && !next.n,"the edit left the handler set on the main thread");
    }else if(CASE("L-rollback")){
        old.reject='P';
        WANT(one_edit()!=OK && !strcmp(old.calls,"BPE"),"a refused perform did not close the edit");
        WANT(scene.at_end==0.25,"the host still read the refused value during end");
        WANT(c->get(edit,100)==0.25,"a refused perform was not rolled back");
    }else return 2;
    // Everything back to the exact starting counts.
    bool dropped=scene.act && scene.act!='S' && !scene.deaf;
    if(child)(void)VT(PlugView,v)->remove(v);
    WANT(let_go(v)==0,"the view survives its last reference");
    if(child)WANT(detached(child) && !children(parent),"the child stayed in the parent");
    WANT(frame.refs==1 && frame2.refs==1 && !frame.bad && !frame2.bad,"frame references are not balanced");
    WANT(held(edit)==1,"controller references are not balanced");
    WANT(c->handler(edit,NULL)==OK && next.refs==1 && old.refs==!dropped,"handler references are not balanced");
    WANT(c->term(edit)==OK && context.refs==1 && !context.late,"context references are not balanced");
    scene.edit=NULL;
    WANT(let_go(edit)==0 && freed(v,true) && freed(edit,true),"the controller survives its last reference");
    WANT(!old.late && !next.late && !scene.wrong,"a handler was used after its last reference or from a wrong thread");
    discard(child);discard(parent);
    ov3_close(token);
    printf("PASS %s\n",name);
    return 0;
}

// Without this an ordinary crash would open a dialog. Sanitized builds report
// the place themselves, so leave their handlers alone.
static void crashed(int sig){
    static const char text[]="CRASH without a named place\n";
    (void)sig;
    if(write(2,text,sizeof text-1)<0)_exit(47);
    _exit(46);
}

int run_caller(int argc,char **argv){
    CHECK(argc==3 || argc==4);
#if !__has_feature(address_sanitizer)
    int fatal[]={SIGSEGV,SIGBUS,SIGILL,SIGABRT,SIGTRAP,SIGFPE};
    for(unsigned i=0;i<sizeof fatal/sizeof *fatal;i++)signal(fatal[i],crashed);
#else
    (void)crashed;
#endif
    // Self-tests: play a faulty edge from outside, whatever its source says.
    const char *fault=argc==4?argv[3]:"";
    scene.deaf=!strcmp(fault,"deaf");
    scene.stale=!strcmp(fault,"stale");
    bool propagate=!strcmp(fault,"propagate");
    CHECK(argc==3 || scene.deaf || scene.stale || propagate);
    Token token=ov3_open((const Byte *)argv[1],strlen(argv[1]));
    CHECK(token);
    if(argv[2][0] && argv[2][1]=='-')return lifetime_case(token,argv[2]);
    Byte info[372];
    CHECK(ov3_class(token,0,info,sizeof info)==OK);
    CHECK(ov3_create(token,info,16)==OK && ov3_controller(token)==OK);
    void *edit=host(token)->edit;
    CHECK(edit);
    const Controller *c=VT(Controller,edit);
    Trace t={.vt=&observe,.refs=1,.edit=edit};
    CHECK(c->handler(edit,&t)==OK);
    CHECK(c->set(edit,100,0.25)==OK && c->get(edit,100)==0.25 && !t.n);
    CHECK(c->view(edit,"other")==NULL);
    t.alone=held(edit);
    void *v=c->view(edit,"editor");
    if(!strcmp(argv[2],"plain")){
        CHECK(!v && t.refs==1);
        ov3_close(token);
        CHECK(t.refs==1 && !t.n);
        puts("plain: no editor, host setter silent, no handler ownership");
        return 0;
    }
    CHECK(v && t.refs==2);
    t.panel=v;
    if(strcmp(argv[2],"keys"))return native_case(token,&t,argv[2]);
    const PlugView *view=VT(PlugView,v);
    CHECK(c->view(edit,"editor")==NULL);
    pthread_t thread;
    void *result=NULL;
    CHECK(!pthread_create(&thread,NULL,worker_key,v));
    CHECK(!pthread_join(thread,&result) && !result && !t.n);
    CHECK(view->down(v,0,13,1)==NO && view->down(v,0,2,0)==NO && !t.n);
    CHECK(view->down(v,0,13,0)==OK && view->up(v,0,13,0)==NO);
    CHECK(!strcmp(t.calls,"BPE") && !t.bad && t.value==0.26 && c->get(edit,100)==0.26);
    printf("right: %s id=100 value=%.2f\n",t.calls,t.value);

    clear_trace(&t,'B');
    CHECK(view->down(v,0,10,0)==NO && !strcmp(t.calls,"B") && c->get(edit,100)==0.26);
    clear_trace(&t,'P');
    CHECK(view->down(v,0,10,0)==NO);
    if(strcmp(t.calls,"BPE")){
        fprintf(stderr,"rejected perform: expected BPE, got %s\n",t.calls);
        return 42;
    }
    CHECK(c->get(edit,100)==0.26 && !t.bad);
    puts("rejected begin: B only; rejected perform: BPE with rollback");
    clear_trace(&t,'R');
    CHECK(view->down(v,0,10,0)==NO && !strcmp(t.calls,"BPE"));
    CHECK(c->get(edit,100)==0.75);
    clear_trace(&t,'E');
    // Route an unhandled Right key once more, as a parent shortcut might.
    I handled=view->down(v,0,13,0);
    if(propagate)handled=NO;
    if(handled!=OK){
        view->down(v,0,13,0);
        fprintf(stderr,"end failure propagated Right: %s value=%.2f\n",t.calls,c->get(edit,100));
        return 43;
    }
    CHECK(!strcmp(t.calls,"BPE") && c->get(edit,100)==0.76);
    clear_trace(&t,'H');
    CHECK(view->down(v,0,13,0)==OK && !strcmp(t.calls,"BPE"));
    CHECK(c->get(edit,100)==0.625 && !t.bad);
    puts("failed end consumed Right once: 0.75 to 0.76, host correction preserved");
    clear_trace(&t,0);
    CHECK(view->down(v,0,9,0)==OK && !strcmp(t.calls,"BPE") && c->get(edit,100)==1);
    clear_trace(&t,0);
    CHECK(view->down(v,0,9,0)==OK && !t.n);
    CHECK(view->down(v,0,11,0)==OK && !strcmp(t.calls,"BPE") && c->get(edit,100)==0.99);
    CHECK(c->handler(edit,NULL)==OK && t.refs==1);
    CHECK(view->down(v,0,13,0)==NO && !strcmp(t.calls,"BPE") && !t.bad);
    CHECK(c->handler(edit,&t)==OK && t.refs==2);
    CHECK(c->term(edit)==OK && t.refs==1);
    CHECK(c->init(edit,&app)==OK && c->handler(edit,&t)==OK);
    CHECK(view->down(v,0,13,0)==NO && !strcmp(t.calls,"BPE"));
    void *replacement=c->view(edit,"editor");
    CHECK(replacement);
    CHECK(let_go(v)==0);
    t.panel=replacement;
    clear_trace(&t,0);
    CHECK(VT(PlugView,replacement)->down(replacement,0,10,0)==OK);
    CHECK(!strcmp(t.calls,"BPE") && !t.bad && c->get(edit,100)==0);
    clear_trace(&t,'C');
    CHECK(VT(PlugView,replacement)->down(replacement,0,13,0)==NO);
    CHECK(!t.panel && !strcmp(t.calls,"BPE") && !t.bad && c->get(edit,100)==0);
    void *again=c->view(edit,"editor");
    CHECK(again);
    CHECK(let_go(again)==0 && held(edit)==t.alone);
    puts("off-main input rejected, host close during cancellation balanced");
    ov3_close(token);
    CHECK(t.refs==1);
    puts("host override, end failure, limit, retry, detach and release passed");
    return 0;
}
