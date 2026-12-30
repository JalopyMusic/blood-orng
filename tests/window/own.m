// own BUNDLE CASE   A plug-in that owns its window, with both of its neighbours in this file:
// the DAW, and by way of tests/window/own/window.blood the plug-in's side of the window.
// Balance is parameter 100, Level 101, Bypass 102. The log has B, P and E for begin, perform
// and end of the first, small letters for the second and 1, 2, 3 for the third.
// Nothing appears on the screen, no sound.
#import <AppKit/AppKit.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include "../abi.h"
#undef Class
#include "native.h"
typedef orng_vst3_WindowEvent Happening;
typedef orng_vst3_WindowReply Reply;
_Static_assert(offsetof(Happening,time_ns)==16 && offsetof(Happening,dx)==40 && offsetof(Happening,zoom)==56 && offsetof(Happening,width)==72
    && offsetof(Happening,touch)==88 && offsetof(Happening,modifiers)==96 && offsetof(Happening,key)==104 && offsetof(Happening,flags)==116
    && offsetof(Happening,control)==120 && offsetof(Reply,edit)==16 && offsetof(Reply,part)==1552,"the records have changed");
enum { PRESS=1,MOVE,RELEASE,CANCEL,CANCEL_ALL,KEY_DOWN,KEY_UP,WHEEL,ZOOM,LEAVE,FRAME,CHANGED,REFUSED,RESIZED };
enum { ONE=100,TWO=101,THREE=102 };

typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *), (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t), (*size)(void *,I *), (*resize)(void *,I *);
    I (*focus)(void *,Byte), (*frame)(void *,void *), (*can_resize)(void *), (*constrain)(void *,I *);
} View;
#define V VT(View,view)
static const char *name;
static char calls[512];
static void *edit,*view;
static const Controller *c;
static NSView *child;
static id box;
static double value(U id){return c->get(edit,id);}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s line %d: %s (calls %s, events %d, last %u, values %.4f %.4f %.4f)\n", \
    name,__LINE__,#x,calls,events,last.kind,value(ONE),value(TWO),value(THREE));exit(1);}}while(0)
static bool said(const char *s){bool same=!strcmp(calls,s);if(same)calls[0]=0;return same;}
static bool near(double a,double b){return fabs(a-b)<1e-9;}

// The plug-in's side.
static int opened,closed,events,count[20],inside,nested;
static Happening last,seen[400];
static double shown[3],read_out[32];
static uint64_t read_n;
static void (^answer)(const Happening *,Reply *); // what the plug-in does
static int refuse_open,refuse_paint,points[6]={400,300,200,150,1000,900};
#define PROBE __attribute__((visibility("default"),used))
// `data` is how a window reaches the plug-in's own saved data: four calls, as pkg/vst3/exporter/saved.blood
// makes them. Plane saves none, so there is no document and there are no steps.
PROBE uint64_t probe_open(uint64_t data){
    const uint64_t *calls=(const uint64_t *)data;
    if(!data || ((uint64_t (*)(uint64_t))calls[0])(data) || ((uint32_t (*)(uint64_t,int32_t))calls[3])(data,-1)
        || ((int32_t (*)(uint64_t,int32_t))calls[2])(data,-1))exit(9);
    opened++;return refuse_open?0:4710+(uint64_t)opened;
}
PROBE void probe_close(uint64_t w){if(w!=4710+(uint64_t)opened)exit(9);closed++;}
PROBE int32_t probe_size(uint64_t w,int32_t *to,uint64_t n){if(w!=4710+(uint64_t)opened || n!=6)exit(9);memcpy(to,points,sizeof points);return 1;}
PROBE int32_t probe_event(uint64_t w,const Happening *e,const double *v,uint64_t n,const double *m,uint64_t mn,Reply *r){
    if(w!=4710+(uint64_t)opened || closed==opened || n!=3 || e->size!=128 || r->used || r->again || r->edits || r->parts || inside)nested++;
    inside=1;
    if(events<400)seen[events]=*e;
    events++;last=*e;if(e->kind<20)count[e->kind]++;
    memcpy(shown,v,sizeof shown);read_n=mn;if(mn)memcpy(read_out,m,mn*sizeof *m);
    if(answer)answer(e,r);
    inside=0;
    return 1;
}
static int paints;static U painted[40][4];static double scale;static U size_w,size_h;static uint32_t color=0x203040;
PROBE int32_t probe_paint(uint64_t w,uint32_t *rgb,uint64_t n,uint32_t width,uint32_t height,uint32_t l,uint32_t t,uint32_t r,uint32_t b,
        double s,uint64_t now,const double *v,uint64_t vn,const double *m,uint64_t mn){
    (void)m;(void)mn;
    if(w!=4710+(uint64_t)opened || n!=(uint64_t)width*height || vn!=3 || !now || inside || l>=r || t>=b || r>width || b>height)exit(9);
    if(refuse_paint)return 0;
    memcpy(shown,v,sizeof shown);
    if(paints<40){U a[4]={l,t,r,b};memcpy(painted[paints],a,sizeof a);}
    paints++;scale=s;size_w=width;size_h=height;
    for(U y=t;y<b;y++)for(U x=l;x<r;x++)rgb[(size_t)y*width+x]=color;
    return 1;
}
static int left_calls;static U left_id;static double left_value;
PROBE void probe_left(U id,double v){left_calls++;left_id=id;left_value=v;}
static double level;
PROBE int32_t probe_meters(double *to,uint64_t n){if(n<2)return 0;to[0]=level;to[1]=-level;return 2;}
typedef orng_vst3_WindowItem Thing;
_Static_assert(sizeof(Thing)==320 && offsetof(Thing,x)==32 && offsetof(Thing,value)==64 && offsetof(Thing,name)==96 && offsetof(Thing,words)==208,"the item has changed");
static Thing things[4];static int things_n,listed;static U did[3];static double did_value;
static void thing(int i,U id,I option,U role,U flags,double x,double value,const char *name,const char *words){
    Thing *t=things+i;memset(t,0,sizeof *t);t->id=id;t->option=option;t->role=role;t->flags=flags;t->x=x;t->y=10;t->w=50;t->h=20;t->value=value;t->high=10;
    t->name_bytes=(U)strlen(name);memcpy(t->name,name,strlen(name));t->words_bytes=(U)strlen(words);memcpy(t->words,words,strlen(words));
}
PROBE int32_t probe_items(uint64_t w,Thing *to,uint64_t n,const double *v,uint64_t vn,const double *m,uint64_t mn){
    (void)m;(void)mn;
    if(w!=4710+(uint64_t)opened || n<4 || vn!=3 || inside)exit(9);
    listed++;memcpy(shown,v,sizeof shown);memcpy(to,things,sizeof things);return things_n;
}
PROBE int32_t probe_act(uint64_t w,U id,I option,U what,double value,const double *v,uint64_t vn,const double *m,uint64_t mn,Reply *r){
    (void)v;(void)m;(void)mn;
    if(w!=4710+(uint64_t)opened || vn!=3 || inside || r->used || r->edits)exit(9);
    did[0]=id;did[1]=(U)option;did[2]=what;did_value=value;
    inside=1;if(answer)answer(&last,r);inside=0;
    return id!=77;
}
static void forget(void){events=paints=left_calls=0;memset(count,0,sizeof count);calls[0]=0;}

// The DAW's side.
static void (^in_begin)(U),(^in_perform)(U,double),(^in_end)(U);
static I refuse_begin,refuse_perform;
static int depth,deep;
static U ref(void *p){(void)p;return 1;}
static I query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static void note(U id,int what){size_t n=strlen(calls);if(n<sizeof calls-1){calls[n]="BPEbpe123"[(id-100)*3+(U)what];calls[n+1]=0;}}
static I begin(void *p,U id){(void)p;note(id,0);deep+=depth++>0;if(in_begin)in_begin(id);depth--;return id==(U)refuse_begin?NO:OK;}
static I perform(void *p,U id,double v){(void)p;note(id,1);deep+=depth++>0;if(in_perform)in_perform(id,v);depth--;return id==(U)refuse_perform?NO:OK;}
static I end(void *p,U id){(void)p;note(id,2);deep+=depth++>0;if(in_end)in_end(id);depth--;return OK;}
static I restart(void *p,I f){(void)p;(void)f;return UNIMPL;}
static const EditHandler table={query,ref,ref,begin,perform,end,restart};
static const EditHandler *handler=&table,*other=&table;

// What the plug-in leaves comes here, as it would to a DAW.
@interface Box : NSView { @public int wheels,rights,keys,ups,pinches; } @end
@implementation Box
- (BOOL)isFlipped{return YES;}
- (void)scrollWheel:(NSEvent *)e{(void)e;wheels++;}
- (void)rightMouseDown:(NSEvent *)e{(void)e;rights++;}
- (void)keyDown:(NSEvent *)e{(void)e;keys++;}
- (void)keyUp:(NSEvent *)e{(void)e;ups++;}
- (void)magnifyWithEvent:(NSEvent *)e{(void)e;pinches++;}
@end
// AppKit makes no pinch and no wheel for tests, so this says what one would.
@interface Fake : NSEvent { @public NSEventType what; NSPoint at; NSEventModifierFlags held; double when,x,y,more; BOOL fine; NSEventPhase coast; NSInteger which,times; } @end
@implementation Fake
- (NSEventType)type{return what;}
- (NSPoint)locationInWindow{return at;}
- (NSEventModifierFlags)modifierFlags{return held;}
- (NSTimeInterval)timestamp{return when;}
- (CGFloat)scrollingDeltaX{return x;}
- (CGFloat)scrollingDeltaY{return y;}
- (BOOL)hasPreciseScrollingDeltas{return fine;}
- (NSEventPhase)momentumPhase{return coast;}
- (CGFloat)magnification{return more;}
- (NSInteger)buttonNumber{return which;}
- (NSInteger)clickCount{return times;}
- (NSWindow *)window{return nil;}
@end
static Fake *event(NSEventType type,double x,double y){
    Fake *e=[[[Fake alloc] init] autorelease];
    e->what=type;e->at=[child convertPoint:NSMakePoint(x,y) toView:nil];e->when=2.5;e->times=1;return e;
}
static void press(double x,double y){[child mouseDown:event(NSEventTypeLeftMouseDown,x,y)];}
static void pull(double x,double y){[child mouseDragged:event(NSEventTypeLeftMouseDragged,x,y)];}
static void lift(double x,double y){[child mouseUp:event(NSEventTypeLeftMouseUp,x,y)];}
static NSEvent *key(NSEventType type,unichar letter,NSEventModifierFlags held,double when,BOOL again){
    NSString *s=[NSString stringWithCharacters:&letter length:1];
    return [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:held timestamp:when windowNumber:0 context:nil
        characters:s charactersIgnoringModifiers:s isARepeat:again keyCode:0];
}
static void tick(void){[child performSelector:@selector(tick:) withObject:nil];}
static void draw(void){
    NSBitmapImageRep *b=[child bitmapImageRepForCachingDisplayInRect:child.bounds];
    [child cacheDisplayInRect:child.bounds toBitmapImageRep:b];
}
static void turn(void){while(CFRunLoopRunInMode(kCFRunLoopDefaultMode,0,true)==kCFRunLoopRunHandledSource){}}
static void ask(Reply *r,U what,I control,double v){r->edit[r->edits++]=(__typeof__(r->edit[0])){what,control,v};}
static void part(Reply *r,I l,I t,I rr,I b){I a[4]={l,t,rr,b};memcpy(r->part[r->parts++],a,sizeof a);}
// One hand on two controls: across is the first, down the second.
static void hold_two(void){
    answer=[^(const Happening *e,Reply *r){
        if(e->kind==PRESS){ask(r,1,0,0);ask(r,1,1,0);r->used=1;}
        if(e->kind==MOVE && e->pointer==1){ask(r,2,0,e->x/400);ask(r,2,1,e->y/300);r->used=1;}
        if(e->kind==RELEASE){ask(r,3,0,0);ask(r,3,1,0);r->used=1;}
    } copy];
}

typedef struct { UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *); } Joint;
GUID(jointID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
static void *sound,*ends[2];
static void join(void *f){
    PlugClass info;
    CHECK(VT(Factory,f)->get(f,0,&info)==OK && VT(Factory,f)->create(f,info.cid,componentID,&sound)==OK && VT(PlugComponent,sound)->init(sound,NULL)==OK);
    CHECK(VT(Joint,sound)->query(sound,jointID,&ends[0])==OK && VT(Joint,edit)->query(edit,jointID,&ends[1])==OK);
    CHECK(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
}
static void split(void){
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    VT(PlugComponent,sound)->term(sound);VT(PlugComponent,sound)->release(sound);
}
static void block(double now){
    void *p;static float data[2][32];
    level=now;
    CHECK(VT(PlugComponent,sound)->query(sound,processorID,&p)==OK);
    Setup s={0,0,64,48000};static int ready;
    if(!ready){ready=1;CHECK(VT(Processor,p)->setup(p,&s)==OK && VT(PlugComponent,sound)->active(sound,1)==OK);}
    float *io[2]={data[0],data[1]};Audio a={2,0,{io}},b={2,0,{io}};
    Block d={0,0,32,1,1,&a,&b,NULL,NULL,NULL,NULL,NULL};
    CHECK(VT(Processor,p)->process(p,&d)==OK);
    VT(Processor,p)->release(p);
}
// A host that sets another control while it hears about the plug-in's own edit.
static int meddle;
static I linked(void *p,void *q){(void)p;(void)q;return OK;}
static I meddles(void *p,void *m){(void)p;(void)m;if(meddle){meddle=0;c->set(edit,TWO,0.625);}return OK;}
static const Joint meddler={query,ref,ref,linked,linked,meddles};static const Joint *busy=&meddler;
static void *elsewhere(void *p){(void)p;c->set(edit,TWO,0.125);return NULL;}
static void attach(void){
    CHECK(V->attach(view,box,"NSView")==OK && [(NSView *)box subviews].count==1);
    child=[(NSView *)box subviews].firstObject;
}

static void run(void){
    Box *host=(Box *)box;
    NSWindow *win=[(NSView *)box window];
    if(!strcmp(name,"events")){
        // Everything about one press.
        Fake *e=event(NSEventTypeLeftMouseDown,12.25,30.5);
        e->held=NSEventModifierFlagShift|NSEventModifierFlagCommand;e->times=2;
        answer=^(const Happening *h,Reply *r){(void)h;r->used=1;};
        [child mouseDown:e];
        CHECK(events==1 && last.kind==PRESS && last.pointer==1 && last.button==1 && last.clicks==2 && last.modifiers==9);
        CHECK(last.x==12.25 && last.y==30.5 && last.time_ns==2500000000ull && last.width==400 && last.height==300);
        CHECK(last.zoom==1 && last.pressure==-1 && last.touch==0 && last.control==-1 && !last.key && !last.letter && !last.flags);
        // Held, the pointer goes on outside. Then the release, and it has left.
        pull(-20,310);CHECK(last.kind==MOVE && last.button==1 && last.x==-20 && last.y==310);
        [child mouseExited:event(NSEventTypeMouseExited,-20,310)];CHECK(!count[LEAVE]);
        lift(-21,310);CHECK(events==4 && seen[2].kind==RELEASE && last.kind==LEAVE && last.button==0);
        // Without a button.
        [child mouseMoved:event(NSEventTypeMouseMoved,5,6)];CHECK(last.kind==MOVE && last.button==0 && last.pointer==1 && last.x==5);
        [child mouseExited:event(NSEventTypeMouseExited,-1,6)];CHECK(last.kind==LEAVE && events==6);
        CHECK(child.trackingAreas.count==1);
        // A release that nobody pressed for is none of ours.
        forget();lift(5,5);pull(5,5);CHECK(!events);
        // Nothing more comes of a press that was not used, and the pointer still leaves.
        answer=nil;press(5,5);pull(9,9);lift(9,9);CHECK(events==1 && last.kind==PRESS);
        press(5,5);[child mouseExited:event(NSEventTypeMouseExited,-1,6)];CHECK(events==3 && last.kind==LEAVE);
        // An edit counts as used.
        forget();answer=^(const Happening *h,Reply *r){if(h->kind==PRESS)ask(r,1,0,0);if(h->kind==RELEASE)ask(r,3,0,0);};
        press(5,5);lift(5,5);CHECK(count[RELEASE]==1 && said("BE"));answer=nil;
        // The right button, used and not, and the middle one.
        [child rightMouseDown:event(NSEventTypeRightMouseDown,7,8)];
        CHECK(last.kind==PRESS && last.pointer==2 && last.button==2 && host->rights==1);
        forget();[child rightMouseDragged:event(NSEventTypeRightMouseDragged,9,8)];[child rightMouseUp:event(NSEventTypeRightMouseUp,9,8)];CHECK(!events);
        answer=^(const Happening *h,Reply *r){(void)h;r->used=1;};
        [child rightMouseDown:event(NSEventTypeRightMouseDown,7,8)];CHECK(host->rights==1);
        [child rightMouseDragged:event(NSEventTypeRightMouseDragged,9,8)];CHECK(last.kind==MOVE && last.pointer==2);
        [child rightMouseUp:event(NSEventTypeRightMouseUp,9,8)];CHECK(last.kind==RELEASE && last.pointer==2);
        e=event(NSEventTypeOtherMouseDown,1,1);e->which=2;[child otherMouseDown:e];CHECK(last.kind==PRESS && last.pointer==3 && last.button==3);
        forget();e->which=4;[child otherMouseDown:e];CHECK(!events);
        CHECK(said("") && !nested);
    }else if(!strcmp(name,"wheel")){
        Fake *e=event(NSEventTypeScrollWheel,40,50);e->x=3;e->y=-2;
        [child scrollWheel:e];
        CHECK(last.kind==WHEEL && last.dx==-120 && last.dy==80 && last.flags==0 && last.x==40 && last.y==50 && host->wheels==1);
        answer=^(const Happening *h,Reply *r){(void)h;r->used=1;};
        e->fine=YES;e->coast=NSEventPhaseChanged;[child scrollWheel:e];
        CHECK(last.dx==-3 && last.dy==2 && last.flags==5 && host->wheels==1);
        forget();e->x=e->y=0;[child scrollWheel:e];CHECK(!events && host->wheels==2);
        e=event(NSEventTypeMagnify,60,70);e->more=0.25;[child magnifyWithEvent:e];
        CHECK(last.kind==ZOOM && last.zoom==1.25 && last.x==60 && last.y==70 && !host->pinches);
        answer=nil;[child magnifyWithEvent:e];CHECK(host->pinches==1);
        // The host's own way for a wheel: up is positive there.
        CHECK(V->wheel(view,1.5f)==NO && last.kind==WHEEL && last.dy==-60 && last.x==60 && last.y==70);
        answer=^(const Happening *h,Reply *r){(void)h;r->used=1;};CHECK(V->wheel(view,-1)==OK && last.dy==40);
    }else if(!strcmp(name,"keys")){
        [child keyDown:key(NSEventTypeKeyDown,'k',NSEventModifierFlagCommand,3,0)];
        CHECK(last.kind==KEY_DOWN && last.pointer==0 && last.letter=='k' && last.key==0 && last.modifiers==8 && last.time_ns==3000000000ull && host->keys==1);
        [child keyDown:key(NSEventTypeKeyDown,0xf702,0,4,1)];CHECK(last.key==11 && last.letter==0 && last.flags==2);
        [child keyDown:key(NSEventTypeKeyDown,127,0,5,0)];CHECK(last.key==1 && last.letter==0 && host->keys==3);
        [child keyDown:key(NSEventTypeKeyDown,' ',0,6,0)];CHECK(last.key==7 && last.letter==' ');
        [child keyUp:key(NSEventTypeKeyUp,' ',0,7,0)];CHECK(last.kind==KEY_UP && last.key==7 && host->ups==1);
        // The host's way. Its command key is ours, and Alt has another number.
        CHECK(V->down(view,'z',0,4)==NO && last.letter=='z' && last.modifiers==8 && last.kind==KEY_DOWN);
        CHECK(V->up(view,0,22,2)==NO && last.key==22 && last.modifiers==4 && last.kind==KEY_UP);
        answer=^(const Happening *h,Reply *r){(void)h;r->used=1;};
        CHECK(V->down(view,' ',0,0)==OK && last.key==7);
        int before=host->keys;[child keyDown:key(NSEventTypeKeyDown,'x',0,8,0)];CHECK(host->keys==before);
        // One key press by both ways is one event.
        forget();
        NSEvent *e=key(NSEventTypeKeyDown,0xf703,0,9,0);
        [NSApp postEvent:e atStart:YES];e=[NSApp nextEventMatchingMask:NSEventMaskKeyDown untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES];
        CHECK(e && NSApp.currentEvent.type==NSEventTypeKeyDown);
        [child keyDown:NSApp.currentEvent];CHECK(events==1);
        CHECK(V->down(view,0,13,0)==OK && events==1);
        CHECK(V->down(view,0,13,0)==OK && events==2);
    }else if(!strcmp(name,"two")){
        hold_two();
        press(200,150);CHECK(said("Bb"));
        pull(100,60);CHECK(said("Pp") && near(value(ONE),0.25) && near(value(TWO),0.2) && near(shown[0],0.5));
        // While a hand has it, the host's value waits. Another control shows at once.
        c->set(edit,ONE,0.9);c->set(edit,THREE,1);
        pull(120,60);CHECK(near(shown[0],0.25) && shown[2]==1 && said("Pp"));
        lift(120,60);CHECK(said("Ee") && left_calls==2 && left_id==TWO && near(left_value,0.2));
        press(1,1);lift(1,1);CHECK(said("BbEe") && left_calls==2); // nothing changed
        press(1,1);pull(40,30);c->set(edit,ONE,0.9);lift(40,30);
        CHECK(said("BbPpEe") && value(ONE)==0.9 && near(value(TWO),0.1));
        // What the hand did is no news to the plug-in, what the host did is.
        tick();forget();press(1,1);pull(80,30);lift(80,30);tick();CHECK(!count[CHANGED]);
        // A host that answers three requests later.
        static double sent[2][8];static int n[2];
        in_perform=^(U id,double v){int k=id==TWO;sent[k][n[k]++]=v;if(n[k]>3)c->set(edit,id,sent[k][n[k]-4]);};
        press(1,1);for(int i=1;i<=6;i++)pull(40*i,30*i);
        CHECK(near(shown[0],0.5));lift(1,1);in_perform=nil;
        for(int i=3;i<6;i++){c->set(edit,ONE,sent[0][i]);c->set(edit,TWO,sent[1][i]);CHECK(near(value(ONE),0.6) && near(value(TWO),0.6));}
        c->set(edit,ONE,0.2);CHECK(value(ONE)==0.2); // the host's own again
        // Out of order: a value without a begin, a second begin, a control that does not exist.
        forget();answer=^(const Happening *e,Reply *r){if(e->kind==KEY_DOWN){ask(r,2,0,0.7);ask(r,3,1,0);ask(r,1,0,0);ask(r,1,0,0);ask(r,1,7,0);ask(r,1,-1,0);ask(r,3,0,0);}};
        [child keyDown:key(NSEventTypeKeyDown,'a',0,1,0)];CHECK(said("BE") && value(ONE)==0.2);
    }else if(!strcmp(name,"refused")){
        hold_two();
        refuse_begin=ONE;press(1,1);
        CHECK(said("Bb") && count[REFUSED]==1 && last.kind==REFUSED && last.control==0);
        pull(100,60);lift(100,60);CHECK(said("pe") && value(ONE)==0.5 && near(value(TWO),0.2));
        refuse_begin=0;forget();refuse_perform=TWO;press(1,1);pull(200,150);
        CHECK(said("BbPpe") && count[REFUSED]==1 && last.control==1 && near(value(ONE),0.5) && near(value(TWO),0.2) && near(shown[1],0.2));
        pull(100,150);lift(100,150);CHECK(said("PE") && near(value(ONE),0.25) && near(value(TWO),0.2) && left_calls==1 && left_id==ONE);
        refuse_perform=0;
        CHECK(c->handler(edit,NULL)==OK);forget();press(1,1);pull(2,2);lift(2,2);
        CHECK(said("") && count[REFUSED]==2); // no host to ask
    }else if(!strcmp(name,"during")){
        hold_two();
        // The host runs its own event loop inside a call, and the button comes up there.
        __block int once=0;
        in_perform=^(U id,double v){(void)id;(void)v;if(!once++){pull(80,30);lift(80,30);}};
        press(1,1);pull(100,60);
        CHECK(said("BbPpPpEe") && near(value(ONE),0.2) && near(value(TWO),0.1) && !deep && !nested && count[RELEASE]==1);
        in_perform=nil;once=0;forget();
        in_begin=^(U id){(void)id;if(!once++)CHECK(V->focus(view,0)==OK);};
        press(1,1);in_begin=nil;
        CHECK(said("BE") && count[CANCEL_ALL]==1 && count[REFUSED]==2 && !deep);
        // More than the queue holds, while the host stays in one call.
        forget();once=0;
        in_begin=^(U id){(void)id;if(!once++)for(int i=0;i<200;i++)pull(i,i);};
        press(1,1);in_begin=nil;
        size_t n=strlen(calls);CHECK(n>100 && calls[0]=='B' && calls[n-1]=='E' && strspn(calls+1,"P")==n-2 && count[REFUSED]==2);
        calls[0]=0;lift(1,1);press(1,1);lift(1,1);CHECK(said("BbEe"));
    }else if(!strcmp(name,"ended")){
        hold_two();
        press(1,1);pull(100,60);forget();
        CHECK(V->focus(view,0)==OK && said("Ee") && count[CANCEL_ALL]==1);
        forget();pull(120,60);lift(120,60);CHECK(!events && said("")); // the rest of that way is nobody's
        press(1,1);[win makeFirstResponder:child];[win makeFirstResponder:nil];CHECK(said("BbEe"));
        press(1,1);const EditHandler *same=other;CHECK(c->handler(edit,&other)==OK && same && said("BbEe"));
        press(1,1);CHECK(said("Bb"));
        [child retain];NSView *it=child;[it removeFromSuperview];CHECK(said("Ee"));[(NSView *)box addSubview:it];[it release];
        // Another handler, from inside a call.
        __block int once=0;
        in_perform=^(U id,double v){(void)id;(void)v;if(!once++)CHECK(c->handler(edit,&handler)==OK);};
        press(1,1);pull(80,30);CHECK(said("BbPpEe") && !deep);
        // The host takes the view out inside a call, and puts it back later.
        once=0;in_perform=^(U id,double v){(void)id;(void)v;if(!once++)CHECK(V->remove(view)==OK);};
        press(1,1);pull(120,60);in_perform=nil;
        CHECK(said("BbPpEe") && closed==1 && opened==1 && ![(NSView *)box subviews].count);
        attach();CHECK(opened==2 && closed==1);
        press(1,1);pull(80,30);CHECK(said("BbPp") && V->remove(view)==OK && said("Ee") && closed==2);
        // The host ends the plug-in inside a call.
        attach();once=0;in_perform=^(U id,double v){(void)id;(void)v;if(!once++)CHECK(c->term(edit)==OK);};
        press(1,1);pull(120,60);in_perform=nil;
        CHECK(said("BbPEe") && closed==3 && ![(NSView *)box subviews].count);
        CHECK(V->attach(view,box,"NSView")!=OK && opened==3);
    }else if(!strcmp(name,"values")){
        __block double wanted=0;__block I which=0;__block double got=-1;
        answer=^(const Happening *e,Reply *r){if(e->kind==KEY_DOWN){ask(r,1,which,0);ask(r,2,which,wanted);ask(r,3,which,0);}};
        in_perform=^(U id,double v){(void)id;got=v;};
        double to[]={2,-1,0.25};for(int i=0;i<3;i++){
            wanted=to[i];[child keyDown:key(NSEventTypeKeyDown,'a',0,i+1,0)];
            double as=i==0?1:i==1?0:0.25;CHECK(said("BPE") && got==as && value(ONE)==as);
        }
        got=-1;wanted=NAN;[child keyDown:key(NSEventTypeKeyDown,'a',0,5,0)];
        CHECK(said("BE") && got==-1 && value(ONE)==0.25 && last.kind==REFUSED && last.control==0);
        which=2;wanted=0.7;[child keyDown:key(NSEventTypeKeyDown,'a',0,6,0)];CHECK(said("123") && got==1 && value(THREE)==1);
    }else if(!strcmp(name,"news")){
        tick();forget();
        for(int i=1;i<4;i++)c->set(edit,ONE,i/10.);
        CHECK(!events);tick();CHECK(events==1 && last.kind==CHANGED && last.control==0 && near(shown[0],0.3));
        tick();CHECK(events==1);
        c->set(edit,TWO,0.75);[child mouseMoved:event(NSEventTypeMouseMoved,5,6)];
        CHECK(events==3 && seen[1].kind==CHANGED && seen[1].control==1 && last.kind==MOVE && shown[1]==0.75);
        forget();pthread_t t;
        CHECK(!pthread_create(&t,NULL,elsewhere,NULL) && !pthread_join(t,NULL) && !events);
        turn();tick();CHECK(count[CHANGED]==1 && last.control==-1 && shown[1]==0.125);
        CHECK(VT(Joint,ends[1])->part(ends[1],ends[0])==OK && VT(Joint,ends[1])->connect(ends[1],&busy)==OK);
        answer=^(const Happening *e,Reply *r){if(e->kind==KEY_DOWN){ask(r,1,0,0);ask(r,2,0,0.4);ask(r,3,0,0);}};
        forget();meddle=1;[child keyDown:key(NSEventTypeKeyDown,'a',0,1,0)];CHECK(!meddle && said("BPE") && value(TWO)==0.625);
        tick();CHECK(count[CHANGED]==1 && last.control==1 && shown[1]==0.625 && shown[0]==0.4);
        CHECK(VT(Joint,ends[1])->part(ends[1],&busy)==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
        // Edits in the answer to news would chase the host. They do not count.
        answer=^(const Happening *e,Reply *r){(void)e;ask(r,1,0,0);ask(r,3,0,0);};
        c->set(edit,ONE,0.9);tick();CHECK(said(""));
    }else if(!strcmp(name,"frames")){
        tick();tick();CHECK(!count[FRAME]);
        answer=^(const Happening *e,Reply *r){r->again=e->kind==KEY_DOWN;};
        [child keyDown:key(NSEventTypeKeyDown,'a',0,1,0)];
        tick();CHECK(count[FRAME]==1 && last.kind==FRAME && last.time_ns>0);tick();tick();CHECK(count[FRAME]==1);
        block(0.5);tick();CHECK(count[FRAME]==2 && read_n==2 && read_out[0]==0.5 && read_out[1]==-0.5);
        block(0.5);tick();CHECK(count[FRAME]==2);block(0.25);tick();CHECK(count[FRAME]==3 && read_out[0]==0.25);
        // Out of sight it rests.
        child.hidden=YES;block(0.75);tick();CHECK(count[FRAME]==3);child.hidden=NO;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,0.2,false);CHECK(count[FRAME]>=3);
    }else if(!strcmp(name,"damage")){
        draw();forget();U s=(U)lround(scale);CHECK(s>=1 && size_w==400*s && size_h==300*s);
        answer=^(const Happening *e,Reply *r){(void)e;part(r,10,20,30,40);part(r,-5,-5,5,6);part(r,500,10,510,20);part(r,390,290,500,400);};
        [child mouseMoved:event(NSEventTypeMouseMoved,5,6)];draw();
        CHECK(paints==3 && painted[0][0]==10*s && painted[0][1]==20*s && painted[0][2]==30*s && painted[0][3]==40*s);
        CHECK(!painted[1][0] && !painted[1][1] && painted[1][2]==5*s && painted[1][3]==6*s && painted[2][2]==400*s && painted[2][3]==300*s);
        forget();draw();CHECK(!paints); // the picture is kept
        answer=^(const Happening *e,Reply *r){(void)e;r->parts=33;};
        [child mouseMoved:event(NSEventTypeMouseMoved,5,6)];draw();CHECK(paints==1 && !painted[0][0] && painted[0][2]==400*s && painted[0][3]==300*s);
    }else if(!strcmp(name,"sizes")){
        I r[4]={9,9,9,9};CHECK(V->size(view,r)==OK && !r[0] && !r[1] && r[2]==400 && r[3]==300);
        CHECK(V->can_resize(view)==OK);
        memcpy(r,(I[]){10,10,30,30},16);CHECK(V->constrain(view,r)==OK && r[0]==10 && r[2]==210 && r[3]==160);
        memcpy(r,(I[]){0,0,5000,400},16);CHECK(V->constrain(view,r)==OK && r[2]==1000 && r[3]==400);
        draw();double s=scale;forget();
        memcpy(r,(I[]){0,0,500,350},16);CHECK(V->resize(view,r)==OK);
        CHECK(events==1 && last.kind==RESIZED && last.width==500 && last.height==350 && NSEqualSizes(child.frame.size,NSMakeSize(500,350)));
        draw();CHECK(paints==1 && size_w==500*s && size_h==350*s && scale==s && painted[0][3]==size_h);
        CHECK(V->resize(view,r)==OK && events==1);
        [child mouseMoved:event(NSEventTypeMouseMoved,499,349)];CHECK(last.x==499 && last.y==349 && last.width==500);
        memcpy(r,(I[]){0,0,100,100},16);CHECK(V->resize(view,r)!=OK && last.kind==RESIZED && last.width==200 && last.height==150);
        CHECK(V->size(view,r)==OK && r[2]==200 && r[3]==150);
        memcpy(r,(I[]){5,5,605,405},16);CHECK(V->resize(view,r)==OK && last.width==600);
        // The host closes it and shows it again: the size stays, and the plug-in hears it.
        CHECK(V->remove(view)==OK);forget();attach();CHECK(count[RESIZED]==1 && last.width==600 && child.frame.size.width==600);
    }else if(!strcmp(name,"voice")){
        // 1 enabled, 2 focused, 8 selected, 16 press, 32 more and less, 64 set.
        thing(0,5,-1,1,1|32|64,10,3,"Cutoff","3 kHz");thing(1,9,-1,9,1|16|2,40,0,"Clip 9","Track 2, bar 4");thing(2,9,1,5,1|8|16,200,0,"Saw","");thing(3,7,-1,4,0,300,1,"Off","");
        things_n=4;
        tick();tick();CHECK(!listed); // nobody has asked yet
        NSArray *all=[child accessibilityChildren];CHECK(all.count==4 && listed==1);
        id cutoff=all[0],clip=all[1],saw=all[2],off=all[3];
        CHECK([[cutoff accessibilityLabel] isEqual:@"Cutoff"] && [[cutoff accessibilityRole] isEqual:NSAccessibilitySliderRole] && [[cutoff accessibilityValue] doubleValue]==3
            && [[cutoff accessibilityValueDescription] isEqual:@"3 kHz"] && [[cutoff accessibilityMaxValue] doubleValue]==10);
        CHECK([[clip accessibilityRole] isEqual:NSAccessibilityButtonRole] && [[clip accessibilityValue] isEqual:@"Track 2, bar 4"] && [clip accessibilityParent]==child);
        CHECK([[saw accessibilityRole] isEqual:NSAccessibilityRadioButtonRole] && [[saw accessibilityValue] intValue]==1 && [saw isAccessibilitySelected] && ![clip isAccessibilitySelected]);
        CHECK([[off accessibilityRole] isEqual:NSAccessibilityCheckBoxRole] && ![off isAccessibilityEnabled] && [clip isAccessibilityEnabled]);
        CHECK(listed==1); // one list for all of these questions
        NSRect at=[clip accessibilityFrame],whole=[win convertRectToScreen:[child convertRect:child.bounds toView:nil]];
        CHECK(near(at.origin.x-whole.origin.x,40) && near(at.size.width,50) && near(NSMaxY(whole)-NSMaxY(at),10));
        CHECK([child accessibilityHitTest:NSMakePoint(NSMidX(at)+15,NSMidY(at))]==clip && [child accessibilityHitTest:NSMakePoint(at.origin.x+5,NSMidY(at))]==clip);
        // What each of them can do.
        CHECK([cutoff isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)] && ![cutoff isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        CHECK(![clip accessibilityPerformIncrement] && [clip accessibilityPerformPress] && did[0]==9 && did[1]==(U)-1 && did[2]==2);
        CHECK([saw accessibilityPerformPress] && did[0]==9 && did[1]==1);
        did[0]=0;CHECK(![off accessibilityPerformPress] && !did[0]);
        [cutoff setAccessibilityValue:@99];CHECK(!did[0]);[cutoff setAccessibilityValue:@4.5];CHECK(did[0]==5 && did[2]==5 && did_value==4.5);
        // Its edits reach the host, and the new value is there at once.
        answer=^(const Happening *e,Reply *r){(void)e;ask(r,1,0,0);ask(r,2,0,0.8);ask(r,3,0,0);things[0].value=8;};
        CHECK([cutoff accessibilityPerformIncrement] && did[2]==3 && said("BPE") && value(ONE)==0.8 && [[cutoff accessibilityValue] doubleValue]==8 && shown[0]==0.8);
        // It forgets the end: the act has one all the same, and what a hand holds goes on.
        answer=^(const Happening *e,Reply *r){(void)e;ask(r,1,0,0);ask(r,2,0,0.3);};
        CHECK([cutoff accessibilityPerformIncrement] && said("BPE") && value(ONE)==0.3);
        answer=^(const Happening *e,Reply *r){if(e->kind==PRESS){ask(r,1,1,0);r->used=1;}};press(20,20);CHECK(said("b"));
        answer=^(const Happening *e,Reply *r){(void)e;ask(r,1,0,0);ask(r,1,1,0);ask(r,2,0,0.4);ask(r,2,1,0.6);};
        CHECK([cutoff accessibilityPerformIncrement] && said("BPpE") && value(ONE)==0.4 && value(TWO)==0.6);
        answer=^(const Happening *e,Reply *r){if(e->kind==RELEASE)ask(r,3,1,0);};lift(20,20);CHECK(said("e"));
        answer=nil;c->set(edit,TWO,0.125);tick();(void)[cutoff accessibilityValue];CHECK(shown[1]==0.125);
        // The keys go where the helper goes.
        [clip setAccessibilityFocused:YES];CHECK(did[0]==9 && did[2]==1 && win.firstResponder==child && [clip isAccessibilityFocused] && [child accessibilityFocusedUIElement]==clip);
        // It scrolls: the order changes, one is gone, another is new. Whoever stays is the same object.
        Thing keep=things[1];things[1]=things[0];things[0]=keep;thing(2,12,-1,9,1|16,250,0,"Clip 12","");things_n=3;tick();
        NSArray *next=[child accessibilityChildren];
        CHECK(next.count==3 && next[0]==clip && next[1]==cutoff && next[2]!=saw && [[clip accessibilityLabel] isEqual:@"Clip 9"] && [[cutoff accessibilityLabel] isEqual:@"Cutoff"]);
        did[0]=0;CHECK(![saw accessibilityPerformPress] && !did[0] && ![saw accessibilityLabel] && ![saw accessibilityParent] && ![saw isAccessibilityElement]);
        // A list that is too long, and names that are no text.
        things_n=2000;things[0].name[0]=(char)0xff;tick();CHECK([child accessibilityChildren].count<=1024 && [[clip accessibilityLabel] length]==0);
        char longest[113];memset(longest,'a',110);memcpy(longest+110,"\xc3\xa4",3);things_n=1;thing(0,9,-1,9,1|16,40,0,longest,"");tick();
        (void)[child accessibilityChildren];CHECK([[clip accessibilityLabel] length]==111 && [[clip accessibilityLabel] hasSuffix:@"\u00e4"]);
        things_n=-3;tick();CHECK([child accessibilityChildren].count==0 && ![clip accessibilityPerformPress]);
        things_n=1;things[0]=keep;tick();CHECK([child accessibilityChildren].count==1);
        id last_one=[[child accessibilityChildren][0] retain];CHECK(V->remove(view)==OK);
        listed=0;did[0]=0;CHECK(![last_one accessibilityPerformPress] && ![last_one accessibilityLabel] && !did[0] && !listed);[last_one release];
        attach();
        // The window goes, and the plug-in still has a whole edit to send: it counts. A begin without an end gets one.
        c->set(edit,ONE,0.7);c->set(edit,TWO,0.7);tick();(void)said("");
        answer=^(const Happening *e,Reply *r){if(e->kind==CANCEL_ALL){ask(r,1,0,0);ask(r,2,0,0);ask(r,3,0,0);ask(r,1,1,0);ask(r,2,1,0.1);}};
        CHECK(V->remove(view)==OK && said("BPEbpe") && value(ONE)==0 && value(TWO)==0.1);
        answer=nil;attach();
    }else if(!strcmp(name,"dialog")){
        // The plug-in opens a dialog in the middle of an event, and the host's loop turns in there:
        // pictures come, the host moves a control, the focus goes, and the pointer moves over the window.
        __block int open=0;
        __block void (^meanwhile)(void)=^{
            for(int i=0;i<3;i++)tick();
            c->set(edit,THREE,1);tick();[child mouseMoved:event(NSEventTypeMouseMoved,5,6)];tick();
        };
        answer=^(const Happening *e,Reply *r){
            r->used=1;
            if(e->kind==KEY_DOWN)r->again=1; // promises itself a picture
            if(e->kind==PRESS && open){open=0;inside=0;meanwhile();ask(r,1,0,0);ask(r,2,0,0.25);}
        };
        [child keyDown:key(NSEventTypeKeyDown,'k',0,3,0)];
        forget();open=1;press(1,1);
        CHECK(events==1 && said("BP"));                       // it heard nothing in there
        tick();CHECK(count[CHANGED]==1 && count[FRAME]==1 && shown[2]==1); // and all of it afterwards
        lift(1,1);CHECK(count[RELEASE]==1);
        CHECK(V->focus(view,0)==OK);(void)said("BPE");calls[0]=0;
        // The focus goes to the dialog. Afterwards the plug-in hears that everything has ended, before
        // anything else, and what it began on its way out ends too.
        forget();open=1;meanwhile=^{CHECK(V->focus(view,0)==OK);tick();};
        press(1,1);CHECK(events==1 && said("BP"));
        press(2,2);CHECK(events==4 && seen[1].kind==CANCEL_ALL && seen[2].kind==REFUSED && seen[3].kind==PRESS && said("E"));
        lift(2,2);tick();CHECK(count[CANCEL_ALL]==1 && count[RELEASE]==1);
        // The host gives the window another size.
        forget();open=1;meanwhile=^{I r[4]={0,0,500,360};CHECK(V->resize(view,r)==OK);tick();};
        press(1,1);CHECK(events==1);tick();CHECK(count[RESIZED]==1 && last.width==500 && last.height==360);
        CHECK(V->focus(view,0)==OK);calls[0]=0;
        // The host closes the window: each edit that was open ends once, and none begins any more.
        forget();answer=^(const Happening *e,Reply *r){
            r->used=1;
            if(e->kind==PRESS)ask(r,1,0,0);
            if(e->kind==MOVE){inside=0;CHECK(V->remove(view)==OK);ask(r,1,1,0);}
        };
        press(1,1);CHECK(said("B"));pull(9,9);CHECK(said("E"));
        answer=nil;attach();
    }else CHECK(!"no such case");
}

int main(int argc,char **argv){@autoreleasepool{
    if(argc!=3)return 2;
    name=argv[2];
    [NSApplication sharedApplication];
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    if(!bundle || !CFBundleLoadExecutable(bundle))return 4;
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    if(!enter || !factory || !enter(bundle))return 4;
    void *f=factory();
    PlugClass info;
    if(VT(Factory,f)->get(f,1,&info)!=OK || VT(Factory,f)->create(f,info.cid,controllerID,&edit)!=OK)return 4;
    c=VT(Controller,edit);
    CHECK(c->init(edit,NULL)==OK && c->handler(edit,&handler)==OK);
    join(f);
    NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1200,1000) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=NO;
    box=[[Box alloc] initWithFrame:NSMakeRect(0,0,1200,1000)];win.contentView=(NSView *)box;
    // A plug-in without a window, one that cannot paint it and one with nonsense for a size.
    refuse_open=1;CHECK(!c->view(edit,"editor") && opened==1 && !closed);refuse_open=0;opened=0;
    refuse_paint=1;CHECK(!c->view(edit,"editor") && opened==1 && closed==1);refuse_paint=0;opened=closed=0;
    points[2]=500;CHECK(!c->view(edit,"editor") && opened==1 && closed==1);points[2]=200;opened=closed=0;
    int most[2]={points[4],points[5]};points[2]=points[4]=400;points[3]=points[5]=300;
    view=c->view(edit,"editor");CHECK(view && V->can_resize(view)!=OK && !V->release(view) && opened==1 && closed==1);
    opened=closed=0;points[2]=200;points[3]=150;points[4]=most[0];points[5]=most[1];
    view=c->view(edit,"editor");
    CHECK(view && opened==1);
    attach();forget();
    run();
    answer=nil;in_begin=nil;in_perform=nil;in_end=nil;
    CHECK(!nested && !deep);
    (void)V->remove(view);
    CHECK(![(NSView *)box subviews].count && !V->release(view) && opened==closed);
    split();
    if(strcmp(name,"ended"))CHECK(c->handler(edit,NULL)==OK && c->term(edit)==OK);
    CHECK(!c->release(edit));
    printf("%s\n",name);
    return 0;
}}
