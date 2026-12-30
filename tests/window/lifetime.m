// Test-only host for the attached editor. lifetime BUNDLE CASE
// The host's own code runs while the editor opens or closes, and calls back in.
// Build the bundle with the address sanitizer: most failures here are a use
// after free. The view needs no window, and nothing appears on screen.
#import <AppKit/AppKit.h>
#include <pthread.h>
#include <stdbool.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include "../../pkg/vst3/edge/abi.h"
#undef Class

typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *);
    I (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t);
} ViewPrefix;
#define C(p) VT(Controller,p)
#define V(p) VT(ViewPrefix,p)
#define CHECK(condition) do{if(!(condition)){fprintf(stderr,"%s line %d: %s, calls %s\n",name,__LINE__,#condition,calls);return 1;}}while(0)

// One block for one moment: child added, child leaving, or endEdit.
static void (^then)(void);
static char moment,calls[16];
static void now(char what){
    if(!then || moment!=what)return;
    void (^run)(void)=then;
    then=nil;run();
}
static U refs=1;
static U add_ref(void *p){(void)p;return ++refs;}
static U del_ref(void *p){(void)p;return --refs;}
static I query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static I call(char what){size_t n=strlen(calls);if(n<sizeof calls-1)calls[n]=what;return OK;}
static I begin(void *p,U id){(void)p;(void)id;return call('B');}
static I perform(void *p,U id,double v){(void)p;(void)id;(void)v;return call('P');}
static I end(void *p,U id){(void)p;(void)id;call('E');now('E');return OK;}
static I restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler observe={query,add_ref,del_ref,begin,perform,end,restart};

@interface HostBox : NSView @end
@implementation HostBox
- (void)didAddSubview:(NSView *)v {[super didAddSubview:v];now('+');}
- (void)willRemoveSubview:(NSView *)v {now('-');[super willRemoveSubview:v];}
@end

static void mouse(NSView *v,NSEventType type,double y){
    NSPoint at=[v convertPoint:NSMakePoint(160,y) toView:nil];
    NSEvent *e=[NSEvent mouseEventWithType:type location:at modifierFlags:0 timestamp:1 windowNumber:0
        context:nil eventNumber:1 clickCount:1 pressure:1];
    if(type==NSEventTypeLeftMouseDown)[v mouseDown:e];else [v mouseDragged:e];
}
static void *release_view(void *v){V(v)->release(v);return NULL;}
static void on_worker(void *v){pthread_t t;pthread_create(&t,NULL,release_view,v);pthread_join(t,NULL);}

int main(int argc,char **argv){@autoreleasepool{
    if(argc!=3)return 2;
    const char *name=argv[2];
    #define IS(s) (!strcmp(name,s))
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    CHECK(bundle && CFBundleLoadExecutable(bundle));
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    CHECK(enter && factory && enter(bundle));
    void *f=factory(),*edit=NULL;
    PlugClass info;
    CHECK(VT(Factory,f)->get(f,1,&info)==OK && VT(Factory,f)->create(f,info.cid,controllerID,&edit)==OK);
    const EditHandler *handler=&observe;
    CHECK(C(edit)->init(edit,NULL)==OK && C(edit)->handler(edit,&handler)==OK && C(edit)->set(edit,100,0.25)==OK);
    HostBox *box=[[HostBox alloc] initWithFrame:NSMakeRect(0,0,320,344)];
    __block void *view=C(edit)->view(edit,"editor");
    CHECK(view);

    if(IS("attach-in-attach")){
        __block I inner=OK;
        moment='+';then=[^{inner=V(view)->attach(view,box,"NSView");} copy];
        CHECK(V(view)->attach(view,box,"NSView")==OK && inner!=OK && box.subviews.count==1);
        CHECK(V(view)->remove(view)==OK && !box.subviews.count);
        V(view)->release(view);
    }else{
        CHECK(V(view)->attach(view,box,"NSView")==OK && box.subviews.count==1);
        NSView *child=box.subviews.firstObject;
        mouse(child,NSEventTypeLeftMouseDown,160);mouse(child,NSEventTypeLeftMouseDragged,140);
        CHECK(!strcmp(calls,"BP"));
        __block bool ran=false;__block void *more=NULL;
        if(IS("release-in-terminate")){
            // Terminate is a controller call. Here the host lets go of the view
            // when its container hears that the child is leaving.
            moment='-';then=[^{ran=true;V(view)->release(view);} copy];
        }else{
            // The last reference goes on a worker. The main thread finishes the
            // view, and the host calls in once more while it does.
            on_worker(view);
            CHECK(!strcmp(calls,"BP") && box.subviews.count==1);
            moment=IS("view-in-removal")?'-':'E';
            if(IS("terminate-in-end"))then=[^{ran=true;C(edit)->term(edit);} copy];
            else if(IS("view-in-end") || IS("view-in-removal") || IS("next-turn"))then=[^{ran=true;more=C(edit)->view(edit,"editor");} copy];
            else return 2;
        }
        if(IS("next-turn"))CFRunLoopRunInMode(kCFRunLoopDefaultMode,0,true);
        else CHECK(C(edit)->term(edit)==OK);
        CHECK(ran && !more && !strcmp(calls,"BPE") && !box.subviews.count);
    }
    C(edit)->handler(edit,NULL);
    C(edit)->term(edit);
    CHECK(!C(edit)->release(edit) && refs==1);
    printf("%s: edits balanced, no child and no reference left\n",name);
    return 0;
}}
