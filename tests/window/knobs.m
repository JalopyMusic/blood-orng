// Test-only host for an editor with two knobs. knobs BUNDLE CASE [mixed]
// Duet has Left, parameter 100, Right, 101, and the switch Swap, 102. The log
// writes a call for Left in capitals, one for Right in small letters and begin,
// perform and end of Swap as 1, 2 and 3. No window, no sound.
#import <AppKit/AppKit.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include "../abi.h"
#undef Class

typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *);
    I (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t);
} ViewPrefix;
#define V VT(ViewPrefix,view)
#define CHECK(condition) do{if(!(condition)){fprintf(stderr,"%s line %d: %s, calls %s, Left %.4f, Right %.4f\n", \
    name,__LINE__,#condition,calls,value(LEFT),value(RIGHT));return 1;}}while(0)
enum { LEFT=100,RIGHT=101,SWAP=102,BYPASS=103,SPACE=7,RETURN=4,TAB=2,ARROW=13,SHIFT=1 };

static void *edit;
static const Controller *c;
static bool mixed,reject,reject_begin;
static char calls[64];
static double sent[32];
static int count,late=-1; // answer Left this many performs behind
static U which(U id){return mixed && id<SWAP?201-id:id;}
static double value(U id){return c?c->get(edit,which(id)):-1;}
static void put(U id,double v){c->set(edit,which(id),v);}
static bool near(double a,double b){return fabs(a-b)<1e-9;}
static bool said(const char *s){bool same=!strcmp(calls,s);if(same)calls[0]=0;return same;}
static U ref(void *p){(void)p;return 1;}
static I query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static I call(U id,char what){
    size_t n=strlen(calls);
    if(late<0 && n<sizeof calls-1){calls[n]=(char)(id==SWAP?what=='B'?'1':what=='P'?'2':'3':which(id)==LEFT?what:what+32);calls[n+1]=0;}
    return OK;
}
static I begin(void *p,U id){(void)p;I rc=call(id,'B');return reject_begin?NO:rc;}
static I perform(void *p,U id,double v){
    (void)p;
    if(late>=0 && id==LEFT && count<32){sent[count++]=v;if(count>late)put(LEFT,sent[count-1-late]);}
    I rc=call(id,'P');
    return reject?NO:rc;
}
static I end(void *p,U id){(void)p;return call(id,'E');}
static I restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler observe={query,ref,ref,begin,perform,end,restart};

static NSView *child;
static void mouse(NSEventType type,double x,double y){
    NSEvent *e=[NSEvent mouseEventWithType:type location:[child convertPoint:NSMakePoint(x,y) toView:nil]
        modifierFlags:0 timestamp:1 windowNumber:0 context:nil eventNumber:1 clickCount:1 pressure:1];
    if(type==NSEventTypeLeftMouseDown)[child mouseDown:e];
    else if(type==NSEventTypeLeftMouseDragged)[child mouseDragged:e];
    else [child mouseUp:e];
}
// Knob centers of examples/duet/editor.blood. 200 points are the whole range.
static void press(U id){mouse(NSEventTypeLeftMouseDown,id==LEFT?124:316,112);}
static void pull(double up){mouse(NSEventTypeLeftMouseDragged,220,112-up);}
static void lift(void){mouse(NSEventTypeLeftMouseUp,220,112);}
static void type_key(unichar key,NSEventModifierFlags flags){
    NSString *s=[NSString stringWithCharacters:&key length:1];
    [child keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:flags
        timestamp:1 windowNumber:0 context:nil characters:s charactersIgnoringModifiers:s isARepeat:0 keyCode:0]];
}
static NSData *picture(void){
    NSBitmapImageRep *b=[child bitmapImageRepForCachingDisplayInRect:child.bounds];
    [child cacheDisplayInRect:child.bounds toBitmapImageRep:b];
    return [NSData dataWithBytes:b.bitmapData length:(size_t)(b.bytesPerRow*b.pixelsHigh)];
}

// Bypass changes everything, so this paints all of it again.
static NSData *repainted(void){
    double was=value(BYPASS);
    put(BYPASS,1-was);picture();
    put(BYPASS,was);return picture();
}
static void *elsewhere(void *p){(void)p;put(RIGHT,0.2);return NULL;}
static id named(NSString *title){
    for(id e in [child accessibilityChildren])if([[e accessibilityLabel] isEqualToString:title])return e;
    return nil;
}

// Duet's sound half, joined to the controller as a host does it.
typedef struct { UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *); } Joint;
GUID(jointID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
static void *sound,*ends[2];
static int left_count;
static U left_id;
static double left_value;
__attribute__((visibility("default"),used)) void probe_left(U id,double v){left_count++;left_id=id;left_value=v;}
static bool join(void *f){
    PlugClass info;
    if(VT(Factory,f)->get(f,0,&info)!=OK || VT(Factory,f)->create(f,info.cid,componentID,&sound)!=OK)return false;
    if(VT(PlugComponent,sound)->init(sound,NULL)!=OK)return false;
    if(VT(Joint,sound)->query(sound,jointID,&ends[0])!=OK || VT(Joint,edit)->query(edit,jointID,&ends[1])!=OK)return false;
    return VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK;
}
static void split(void){
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    VT(PlugComponent,sound)->term(sound);VT(PlugComponent,sound)->release(sound);
}
static bool left(int n,U id,double v){
    bool same=left_count==n && (!n || (left_id==id && near(left_value,v)));
    if(!same)fprintf(stderr,"let go %d times, last %u at %.4f\n",left_count,left_id,left_value);
    left_count=0;
    return same;
}

static int run(const char *name,void *view){
    if(!strcmp(name,"drags")){
        press(LEFT);pull(50);lift();
        CHECK(near(value(LEFT),0.5) && value(RIGHT)==0.75 && said("BPE"));
        press(RIGHT);pull(-50);lift();
        CHECK(near(value(LEFT),0.5) && near(value(RIGHT),0.5) && said("bpe"));
        mouse(NSEventTypeLeftMouseDown,220,112);pull(50);lift(); // between the knobs
        CHECK(said("") && near(value(LEFT),0.5) && near(value(RIGHT),0.5));
    }else if(!strcmp(name,"tab")){
        CHECK(V->down(view,0,ARROW,0)==OK && said("BPE"));
        CHECK(V->down(view,0,TAB,0)==OK && V->down(view,0,ARROW,0)==OK && said("bpe"));
        CHECK(V->down(view,0,TAB,0)==OK && V->down(view,0,ARROW,0)!=OK && said("")); // on the switch
        CHECK(V->down(view,0,TAB,0)!=OK && V->down(view,0,TAB,SHIFT)==OK);
        CHECK(V->down(view,0,ARROW,0)==OK && said("bpe"));
        CHECK(V->down(view,0,TAB,SHIFT)==OK && V->down(view,0,TAB,SHIFT)!=OK);
        type_key(0xf703,0);CHECK(said("BPE"));
        type_key(9,0);type_key(0xf703,0);CHECK(said("bpe"));
        type_key(25,NSEventModifierFlagShift);type_key(0xf703,0);CHECK(said("BPE"));
        press(LEFT);pull(20);
        CHECK(V->down(view,0,TAB,0)==OK && V->down(view,0,ARROW,0)==OK);
        pull(40);lift();
        CHECK(said("BPPE") && near(value(LEFT),0.48) && near(value(RIGHT),0.78));
    }else if(!strcmp(name,"switch")){
        mouse(NSEventTypeLeftMouseDown,220,203);
        CHECK(value(SWAP)==1 && said("123"));
        pull(80);lift();
        CHECK(value(SWAP)==1 && said(""));
        type_key(' ',0);CHECK(value(SWAP)==0 && said("123"));
        type_key('\r',0);CHECK(value(SWAP)==1 && said("123"));
        CHECK(V->down(view,0,SPACE,0)==OK && value(SWAP)==0 && said("123"));
        CHECK(V->down(view,' ',0,0)==OK && value(SWAP)==1 && said("123"));
        CHECK(V->down(view,0,RETURN,0)==OK && value(SWAP)==0 && said("123"));
        CHECK(V->down(view,0,ARROW,0)!=OK && value(SWAP)==0 && said(""));
        reject=true;mouse(NSEventTypeLeftMouseDown,220,203);lift();reject=false;
        CHECK(value(SWAP)==0 && said("123"));
        press(LEFT);pull(20);mouse(NSEventTypeLeftMouseDown,220,203);lift(); // a lost release
        CHECK(value(SWAP)==1 && near(value(LEFT),0.35) && said("BPE123"));
        press(LEFT);lift();
        CHECK(V->down(view,0,SPACE,0)!=OK && said("BE")); // the host may play
    }else if(!strcmp(name,"parts")){
        NSData *first=picture();
        put(LEFT,0.6);put(RIGHT,0.1);put(SWAP,1);
        NSData *now=picture();
        CHECK(![now isEqualToData:first] && [now isEqualToData:repainted()]);
        press(RIGHT);pull(30);
        now=picture();
        CHECK([now isEqualToData:repainted()]); // the focus has moved
        reject=true;pull(60);reject=false; // rolled back
        now=picture();
        CHECK([now isEqualToData:repainted()] && near(value(RIGHT),0.25) && said("bppe"));
        put(BYPASS,1);
        now=picture();
        CHECK([now isEqualToData:repainted()]);
    }else if(!strcmp(name,"other-thread")){
        NSData *first=picture();
        pthread_t t;
        CHECK(!pthread_create(&t,NULL,elsewhere,NULL) && !pthread_join(t,NULL));
        while(CFRunLoopRunInMode(kCFRunLoopDefaultMode,0,true)==kCFRunLoopRunHandledSource){}
        NSData *now=picture();
        CHECK(value(RIGHT)==0.2 && ![now isEqualToData:first] && [now isEqualToData:repainted()]);
        press(LEFT);lift();CHECK(said("BE"));
    }else if(!strcmp(name,"clock")){ // with a Duet that moves, see knobs.sh
        NSData *first=picture();
        CHECK([picture() isEqualToData:first]);
        [child performSelector:@selector(tick:) withObject:nil];
        NSData *now=picture();
        CHECK(![now isEqualToData:first] && [picture() isEqualToData:now]);
        press(LEFT);lift();CHECK(said("BE"));
    }else if(!strcmp(name,"let-go")){ // once for each edit that left a new value
        press(LEFT);pull(10);pull(20);CHECK(left(0,0,0));lift();CHECK(left(1,LEFT,0.35));
        CHECK(V->down(view,0,ARROW,0)==OK && left(1,LEFT,0.36));
        mouse(NSEventTypeLeftMouseDown,220,203);CHECK(left(1,SWAP,1));lift();CHECK(left(0,0,0));
        press(RIGHT);lift();CHECK(left(0,0,0));
        press(RIGHT);pull(-20);type_key(27,0);lift();CHECK(near(value(RIGHT),0.75) && left(0,0,0));
        reject=true;press(RIGHT);pull(-20);lift();reject=false;CHECK(left(0,0,0));
        put(RIGHT,0.5);CHECK(left(0,0,0));
        press(RIGHT);pull(20);press(LEFT);CHECK(left(1,RIGHT,0.6));lift(); // a lost release
        press(LEFT);pull(20);
        CHECK(V->remove(view)==OK && left(1,LEFT,0.46));
    }else if(!strcmp(name,"refusal")){
        id left=named(@"Left"),right=named(@"Right"),swap=named(@"Swap");
        CHECK(left && right && swap);
        // A refusal leaves the picture and the keyboard on the same control.
        NSData *before=picture();
        reject=true;
        CHECK(![right accessibilityPerformIncrement] && said("bpe"));
        reject=false;
        CHECK([before isEqualToData:picture()] && near(value(RIGHT),0.75));
        CHECK(V->down(view,0,SPACE,0)!=OK && said(""));
        CHECK(V->down(view,0,ARROW,0)==OK && said("BPE"));
        [right setAccessibilityFocused:YES];
        before=picture();
        reject=true;
        [left setAccessibilityValue:@60];
        reject=false;
        CHECK(said("BPE") && [before isEqualToData:picture()]);
        CHECK(V->down(view,0,ARROW,0)==OK && said("bpe"));
        [swap setAccessibilityFocused:YES];
        reject=true;
        CHECK(![left accessibilityPerformIncrement] && said("BPE"));
        reject=false;
        CHECK(V->down(view,0,SPACE,0)==OK && said("123") && value(SWAP)==1);
        [left setAccessibilityFocused:YES];
        reject_begin=true;
        CHECK(![right accessibilityPerformIncrement] && said("b"));
        reject_begin=false;
        CHECK(V->down(view,0,ARROW,0)==OK && said("BPE"));
    }else if(!strcmp(name,"helpers")){
        id left=[named(@"Left") retain],right=named(@"Right");
        CHECK(left && right);
        CHECK([left accessibilityPerformIncrement] && near(value(LEFT),0.26) && said("BPE"));
        CHECK([right accessibilityPerformDecrement] && near(value(RIGHT),0.74) && said("bpe"));
        [left setAccessibilityValue:@60];
        CHECK(near(value(LEFT),0.6) && said("BPE") && near([[left accessibilityValue] doubleValue],60));
        CHECK([[left accessibilityValueDescription] isEqualToString:@"60 %"]);
        id swap=named(@"Swap");
        CHECK(swap && [[swap accessibilityRole] isEqualToString:NSAccessibilityCheckBoxRole] && !named(@"Bypass"));
        CHECK([swap accessibilityPerformPress] && value(SWAP)==1 && said("123") && [[swap accessibilityValue] intValue]==1);
        [right setAccessibilityFocused:YES];
        CHECK(said("") && V->down(view,0,ARROW,0)==OK && near(value(RIGHT),0.75) && said("bpe"));
        press(LEFT);
        CHECK(![right accessibilityPerformIncrement] && said("B")); // a hand holds the other knob
        lift();CHECK(said("E"));
        CHECK(V->remove(view)==OK && ![left accessibilityPerformIncrement] && said(""));
        [left release];
    }else if(!strcmp(name,"lost-release")){
        press(LEFT);pull(20);press(RIGHT);
        CHECK(!strcmp(calls,"BPEb"));
        pull(20);lift();
        CHECK(said("BPEbpe") && near(value(LEFT),0.35) && near(value(RIGHT),0.85));
        press(LEFT);pull(20);
        mouse(NSEventTypeLeftMouseDown,220,20); // on the paper
        CHECK(said("BPE"));
        mouse(NSEventTypeLeftMouseDragged,220,19);mouse(NSEventTypeLeftMouseUp,220,19);
        CHECK(said("") && near(value(LEFT),0.45) && near(value(RIGHT),0.85));
    }else if(!strcmp(name,"other-knob")){
        put(LEFT,0.35);put(RIGHT,0.2);
        NSData *want=picture();
        put(LEFT,0.25);put(RIGHT,0.75);
        press(LEFT);pull(20);
        put(RIGHT,0.2);put(LEFT,0.9); // the first shows now, the second after end
        CHECK([picture() isEqualToData:want]);
        lift();
        CHECK(value(LEFT)==0.9 && value(RIGHT)==0.2 && said("BPE"));
    }else if(!strcmp(name,"late-answers")){
        late=3;press(LEFT);
        for(int i=1;i<=10;i++)pull(4*i);
        lift();press(RIGHT);pull(20);
        for(int i=count-3;i<count;i++){
            put(LEFT,sent[i]);
            CHECK(near(value(LEFT),0.45) && near(value(RIGHT),0.85));
        }
        put(LEFT,0.25);lift(); // undo
        CHECK(value(LEFT)==0.25 && near(value(RIGHT),0.85));
    }else return 2;
    printf("%s: each knob kept its own edit\n",name);
    return 0;
}

int main(int argc,char **argv){@autoreleasepool{
    if(argc!=3 && argc!=4)return 2;
    const char *name=argv[2];
    mixed=argc==4;
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    CHECK(bundle && CFBundleLoadExecutable(bundle));
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    CHECK(enter && factory && enter(bundle));
    void *f=factory();
    PlugClass info;
    CHECK(VT(Factory,f)->get(f,1,&info)==OK && VT(Factory,f)->create(f,info.cid,controllerID,&edit)==OK);
    c=VT(Controller,edit);
    const EditHandler *handler=&observe;
    CHECK(c->init(edit,NULL)==OK && c->handler(edit,&handler)==OK);
    put(LEFT,0.25);put(RIGHT,0.75);
    NSView *box=[[NSView alloc] initWithFrame:NSMakeRect(0,0,440,268)];
    void *view=c->view(edit,"editor");
    CHECK(view && V->attach(view,box,"NSView")==OK && box.subviews.count==1);
    child=[box.subviews.firstObject retain];
    bool joined=!strcmp(name,"let-go");
    CHECK(!joined || join(f));
    int rc=run(name,view);
    if(rc)return rc;
    if(joined)split();
    CHECK(V->remove(view)==OK && !box.subviews.count && !V->release(view));
    CHECK(c->handler(edit,NULL)==OK && c->term(edit)==OK && !c->release(edit));
    return 0;
}}
