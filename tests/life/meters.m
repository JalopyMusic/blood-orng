// meters BUNDLE   The sound counts its blocks on one thread, the window shows the count on
// another. All 32 readings of a set are the same number, so a torn set would show.
#import <AppKit/AppKit.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include "../abi.h"
#undef Class
GUID(linkID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
typedef struct {UNKNOWN; I (*connect)(void *,void *),(*part)(void *,void *),(*notify)(void *,void *);} Link;
typedef struct {UNKNOWN; I (*supports)(void *,const char *),(*attach)(void *,void *,const char *),(*remove)(void *);} ViewPrefix;
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s (shown %d, first %g)\n",__LINE__,#x,shown,seen[0]);return 1;}}while(0)

// The plug-in's side.
static atomic_int kind; // 0 the count, 1 bad numbers, 2 too many, 3 less than none, 4 seven
static double blocks;
int probe_meters(double *out,uint64_t n){
    int how=atomic_load(&kind);
    blocks++;
    for(uint64_t i=0;i<n;i++)out[i]=blocks;
    if(how==1){out[1]=NAN;out[2]=INFINITY;}
    return how==2?33:how==3?-1:how==4?7:(int)n;
}
static int shown,torn,back; // the window's thread only
static double seen[32],last;
void probe_painted(U left,U right,const double *m,uint64_t n){
    (void)left;(void)right;
    shown=(int)n;memset(seen,0,sizeof seen);
    if(!n)return;
    memcpy(seen,m,(n<32?n:32)*sizeof *m);
    if(atomic_load(&kind))return;
    for(uint64_t i=1;i<n;i++)torn+=m[i]!=m[0];
    back+=m[0]<last;last=m[0];
}
static int left_calls;static U left_id;static double left_value;static uint64_t left_made;
uint64_t probe_made(const char *h,uint64_t n){(void)h;(void)n;return 4711;}
void probe_left(uint64_t made,U id,double v){left_calls++;left_made=made;left_id=id;left_value=v;}

static I query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U ref(void *p){(void)p;return 1;}
static int refuse,ends;
static I begin(void *p,U id){(void)p;(void)id;return OK;}
static I perform(void *p,U id,double v){(void)p;(void)id;(void)v;return refuse?NO:OK;}
static I end(void *p,U id){(void)p;(void)id;ends++;return OK;}
static I restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler handler_table={query,ref,ref,begin,perform,end,restart};

static void *processor;
static float sound[2][64];
static I one_block(void){
    float *in[2]={sound[0],sound[1]},*out[2]={sound[0],sound[1]};
    Audio a={2,0,{in}},b={2,0,{out}};Block d={0,0,64,1,1,&a,&b,NULL,NULL,NULL,NULL,NULL};
    return VT(Processor,processor)->process(processor,&d);
}
static atomic_int run;
static void *play(void *p){(void)p;while(atomic_load(&run))if(one_block()!=OK)atomic_store(&run,-1);return NULL;}

static NSView *child;
static bool spoken(NSString *name,NSString *want){
    for(id part in [child accessibilityChildren])
        if([[part accessibilityLabel] isEqualToString:name])return [[part accessibilityValueDescription] isEqualToString:want];
    return false;
}
static void tick(void){
    [child performSelector:@selector(tick:) withObject:nil];
    NSBitmapImageRep *b=[child bitmapImageRepForCachingDisplayInRect:child.bounds];
    [child cacheDisplayInRect:child.bounds toBitmapImageRep:b];
}
static void mouse(NSEventType type,double y){
    NSEvent *e=[NSEvent mouseEventWithType:type location:[child convertPoint:NSMakePoint(100,y) toView:nil]
        modifierFlags:0 timestamp:1 windowNumber:0 context:nil eventNumber:1 clickCount:1 pressure:1];
    if(type==NSEventTypeLeftMouseDown)[child mouseDown:e];
    else if(type==NSEventTypeLeftMouseDragged)[child mouseDragged:e];
    else [child mouseUp:e];
}
// The window counts its half second from the picture that first shows a block. A busy computer can sleep far
// longer than it was told, so a second picture is judged only by the time that really passed.
static double now(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1e9;}
static int again(void){ // the readings shown 0.3 seconds later, or -1 when this computer was never in time
    for(int i=0;i<40;i++){
        double from=now();
        if(one_block()!=OK)return -1;
        tick();if(shown!=32)return shown;
        [NSThread sleepForTimeInterval:0.3];tick();
        if(now()-from<0.45)return shown;
    }
    puts("this computer is too busy: 40 times 0.3 seconds took more than 0.45");
    return -1;
}
static int round_trip(void *lib,int processor_first){
    void *f=((void *(*)(void))dlsym(lib,"GetPluginFactory"))(),*c,*e,*cl,*el;
    PlugClass a,b;Param knob;const EditHandler *handler=&handler_table;
    EXPECT(VT(Factory,f)->get(f,0,&a)==OK && VT(Factory,f)->get(f,1,&b)==OK);
    EXPECT(VT(Factory,f)->create(f,a.cid,componentID,&c)==OK && VT(Factory,f)->create(f,b.cid,controllerID,&e)==OK);
    VT(Factory,f)->release(f);
    EXPECT(VT(PlugComponent,c)->init(c,NULL)==OK && VT(Controller,e)->init(e,NULL)==OK);
    EXPECT(VT(PlugComponent,c)->query(c,linkID,&cl)==OK && VT(Controller,e)->query(e,linkID,&el)==OK);
    EXPECT(VT(PlugComponent,c)->query(c,processorID,&processor)==OK && VT(Controller,e)->info(e,0,&knob)==OK);
    EXPECT(VT(Controller,e)->handler(e,&handler)==OK);
    Setup setup={0,0,64,48000};
    EXPECT(VT(Processor,processor)->setup(processor,&setup)==OK && VT(PlugComponent,c)->active(c,1)==OK);
    EXPECT(VT(PlugComponent,c)->activate(c,0,0,0,1)==OK && VT(PlugComponent,c)->activate(c,0,1,0,1)==OK);
    VT(Processor,processor)->start(processor,1);
    kind=0;last=0;torn=back=0;shown=-1;
    void *view=VT(Controller,e)->view(e,"editor");
    NSView *parent=[[NSView alloc] initWithFrame:NSMakeRect(0,0,256,64)];
    EXPECT(view && VT(ViewPrefix,view)->attach(view,parent,"NSView")==OK && parent.subviews.count==1);
    child=parent.subviews[0];

    // VoiceOver hears each knob in its own unit.
    EXPECT(spoken(@"Gain",@"50 %") && spoken(@"Level",@"-18 dB") && spoken(@"Tone",@"200 Hz"));

    // Not joined: no readings. Then joined, and half a second later it asks again.
    EXPECT(one_block()==OK);tick();EXPECT(shown==0);
    EXPECT(VT(Link,cl)->connect(cl,el)==OK && VT(Link,el)->connect(el,cl)==OK);
    [NSThread sleepForTimeInterval:0.55];
    EXPECT(one_block()==OK);tick();EXPECT(shown==32 && seen[0]==blocks && seen[31]==blocks);

    // Two threads.
    atomic_store(&run,1);pthread_t t;EXPECT(!pthread_create(&t,NULL,play,NULL));
    double from=last;int news=0;
    for(int i=0;i<3000;i++){double was=last;tick();news+=last!=was;}
    int ran=atomic_exchange(&run,0);pthread_join(t,NULL);
    EXPECT(ran==1 && !torn && !back && last>from && news>100);
    EXPECT(one_block()==OK);tick();EXPECT(shown==32 && seen[0]==blocks);

    // What a plug-in must not hand out.
    kind=1;one_block();tick();EXPECT(shown==32 && seen[0]==blocks && seen[1]==0 && seen[2]==0 && seen[3]==blocks);
    kind=2;one_block();tick();EXPECT(shown==0);
    kind=4;one_block();tick();EXPECT(shown==7 && seen[6]==blocks);
    kind=3;one_block();tick();EXPECT(shown==0);

    // At rest: after a stop, and half a second after a host that only falls silent.
    kind=0;one_block();tick();EXPECT(shown==32);
    VT(Processor,processor)->start(processor,0);tick();EXPECT(shown==0);
    VT(Processor,processor)->start(processor,1);one_block();tick();EXPECT(shown==32);
    EXPECT(again()==32);
    [NSThread sleepForTimeInterval:0.3];tick();EXPECT(shown==0);
    one_block();tick();EXPECT(shown==32);
    VT(PlugComponent,c)->active(c,0);tick();EXPECT(shown==0);

    // A hand lets go: once, with where it ended. Not after a refusal, not for automation.
    left_calls=0;
    mouse(NSEventTypeLeftMouseDown,40);mouse(NSEventTypeLeftMouseDragged,20);EXPECT(!left_calls);
    mouse(NSEventTypeLeftMouseUp,20);
    EXPECT(left_calls==1 && left_made==4711 && left_id==knob.id && left_value>0.55 && left_value==VT(Controller,e)->get(e,knob.id));
    VT(Controller,e)->set(e,knob.id,0.25);EXPECT(left_calls==1);
    refuse=1;ends=0;mouse(NSEventTypeLeftMouseDown,40);mouse(NSEventTypeLeftMouseDragged,20);mouse(NSEventTypeLeftMouseUp,20);refuse=0;
    EXPECT(ends==1 && left_calls==1);

    // Either half may go first, and the window still paints.
    if(processor_first){
        VT(Link,cl)->part(cl,el);VT(Link,el)->part(el,cl);
        VT(PlugComponent,c)->term(c);
        VT(Processor,processor)->release(processor);VT(Link,cl)->release(cl);EXPECT(VT(PlugComponent,c)->release(c)==0);
        tick();EXPECT(shown==0);
    }
    EXPECT(VT(ViewPrefix,view)->remove(view)==OK);VT(ViewPrefix,view)->release(view);
    VT(Controller,e)->handler(e,NULL);VT(Controller,e)->term(e);
    // The processor holds the controller until it ends or they are parted.
    VT(Link,el)->release(el);EXPECT(VT(Controller,e)->release(e)==(processor_first?0:1));
    if(!processor_first){
        VT(PlugComponent,c)->active(c,1);EXPECT(one_block()==OK);
        VT(PlugComponent,c)->term(c);
        VT(Processor,processor)->release(processor);VT(Link,cl)->release(cl);EXPECT(VT(PlugComponent,c)->release(c)==0);
    }
    [parent release];
    return 0;
}
int main(int n,char **v){@autoreleasepool{
    [NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    void *lib=n==2?dlopen(v[1],RTLD_NOW|RTLD_LOCAL):NULL;
    if(!lib){puts(n==2?dlerror():"meters LIBRARY");return 2;}
    for(int way=0;way<2;way++)if(round_trip(lib,way))return 1;
    puts("meters: no set torn or late, at rest when the sound is, and a hand's last word. Each knob is spoken in its unit");
    return 0;
}}
