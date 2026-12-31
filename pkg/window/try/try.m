// try PLUGIN.vst3 PICTURE.png [no-meter|deaf]   A small host without a window and without sound.
// It opens the finished plug-in and asks it what VoiceOver would ask: what is there, and
// what is it called. Every knob it drags, turns with the wheel and moves as VoiceOver does,
// every switch and choice it clicks, and it checks what a DAW would hear: begin, change,
// end, for the right parameter. Then it turns the knob as automation would, plays a tone,
// or notes and then the window's pads if it is an instrument, and takes a picture. "no-meter" says that the window shows nothing of the sound. "deaf" is a host that hears nothing: then this check has to fail.
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdbool.h>
#include <unistd.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#include "abi.h"
#undef Class

typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *);
    I (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t);
    I (*size)(void *,int32_t *);
} ViewPrefix;
#define V VT(ViewPrefix,view)
#define NEED(condition,...) do{if(!(condition)){fprintf(stderr,"try: " __VA_ARGS__);fputc('\n',stderr);return 1;}}while(0)

static char calls[64];
static U heard;
static int others;
static bool deaf,meter=true;
static I call(U id,char what){
    size_t n=strlen(calls);
    if(deaf)return OK;
    if(n && id!=heard)others++;
    heard=id;
    if(n<sizeof calls-1){calls[n]=what;calls[n+1]=0;}
    return OK;
}
static U ref(void *p){(void)p;return 1;}
static I query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static I begin(void *p,U id){(void)p;return call(id,'B');}
static I perform(void *p,U id,double v){(void)p;(void)v;return call(id,'P');}
static I end(void *p,U id){(void)p;return call(id,'E');}
static I restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler observe={query,ref,ref,begin,perform,end,restart};

static NSUInteger letters(const W *s){NSUInteger n=0;while(n<128 && s[n])n++;return n;}

static NSView *child;
static void mouse(NSEventType type,NSPoint at){
    NSEvent *e=[NSEvent mouseEventWithType:type location:[child convertPoint:at toView:nil]
        modifierFlags:0 timestamp:1 windowNumber:0 context:nil eventNumber:1 clickCount:1 pressure:1];
    if(type==NSEventTypeLeftMouseDown)[child mouseDown:e];
    else if(type==NSEventTypeLeftMouseDragged)[child mouseDragged:e];
    else [child mouseUp:e];
}
// AppKit makes no wheel for tests, so this says what one notch upwards would.
@interface Notch : NSEvent { @public NSPoint at; } @end
@implementation Notch
- (NSEventType)type{return NSEventTypeScrollWheel;}
- (NSPoint)locationInWindow{return at;}
- (NSEventModifierFlags)modifierFlags{return 0;}
- (NSTimeInterval)timestamp{return 1;}
- (CGFloat)scrollingDeltaX{return 0;}
- (CGFloat)scrollingDeltaY{return 1;}
- (BOOL)hasPreciseScrollingDeltas{return 0;}
- (NSEventPhase)momentumPhase{return NSEventPhaseNone;}
- (NSWindow *)window{return nil;}
@end
static void notch(NSPoint at){Notch *e=[[[Notch alloc] init] autorelease];e->at=[child convertPoint:at toView:nil];[child scrollWheel:e];}
// What stands now where `item` stood. The list is made anew when something changes.
static id fresh(id item){
    for(id other in child.accessibilityChildren)if([[other accessibilityLabel] isEqual:[item accessibilityLabel]])return other;
    return item;
}
static NSRect place(NSWindow *window,id item){return [child convertRect:[window convertRectFromScreen:[item accessibilityFrame]] fromView:nil];}
static void tick(void){if([child respondsToSelector:@selector(tick:)])[child performSelector:@selector(tick:) withObject:nil];}
static NSBitmapImageRep *picture(void){
    NSBitmapImageRep *b=[child bitmapImageRepForCachingDisplayInRect:child.bounds];
    [child cacheDisplayInRect:child.bounds toBitmapImageRep:b];
    return b;
}
static bool same(NSBitmapImageRep *a,NSBitmapImageRep *b){
    return !memcmp(a.bitmapData,b.bitmapData,(size_t)(a.bytesPerRow*a.pixelsHigh));
}

GUID(linkID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);
typedef struct { UNKNOWN; I (*connect)(void *,void *),(*part)(void *,void *),(*notify)(void *,void *); } Link;

// An instrument: notes from the host, then a hand on everything in the window that can be pressed.
static Event now_on;static int waiting;
static I one_or_none(void *p){(void)p;return waiting;}
static I the_note(void *p,I i,Event *e){(void)p;(void)i;*e=now_on;return OK;}
static I no_more(void *p,Event *e){(void)p;(void)e;return UNIMPL;}
static const Events score={query,ref,ref,one_or_none,the_note,no_more};
static double block_of(const Processor *proc,void *audio){ // the loudest sample, below 0 when something is wrong
    static float l[512],r[512];
    static const Events *notes=&score;
    float *samples[]={l,r};
    Audio io={.channels=2,.f=samples};
    Block block={.n=512,.no=1,.out=&io,.events=&notes};
    if(proc->process(audio,&block)!=OK)return -1;
    waiting=0;
    double most=0;
    for(int i=0;i<512;i++){if(!isfinite(l[i]) || !isfinite(r[i]))return -1;most=fmax(most,fmax(fabs(l[i]),fabs(r[i])));}
    return most;
}
static double heard_in(const Processor *proc,void *audio,int blocks){
    double most=0;
    for(int n=0;n<blocks;n++){double x=block_of(proc,audio);if(x<0)return x;most=fmax(most,x);}
    return most;
}
static void strike(int key,bool down){
    waiting=1;now_on=(Event){.type=down?0:1};
    if(down){now_on.on.pitch=(int16_t)key;now_on.on.velocity=0.8f;now_on.on.id=-1;}
    else{now_on.off.pitch=(int16_t)key;now_on.off.id=-1;}
}
static int notes_and_pads(const Processor *proc,void *audio,void *edit,NSWindow *window,NSArray *players){
    NSBitmapImageRep *rest=picture();
    int key=0;double loud=0;
    for(int k=36;k<=84 && !key;k++){ // drums hear some keys only
        strike(k,1);loud=heard_in(proc,audio,20);strike(k,0);
        NEED(loud>=0,"the sound refuses a block or is not a number");
        double after=heard_in(proc,audio,1);
        if(loud>0.0001)key=k;
        NEED(after>=0,"the sound refuses the end of a note");
    }
    NEED(key,"notes 36 to 84 were played and it stayed silent");
    NEED(loud<8,"a note comes out with %.1f: far too loud",loud);
    bool moves=0;
    for(int n=0;meter && n<100 && !moves;n++){
        usleep(16000);if(n%20==0)strike(key,1);
        NEED(block_of(proc,audio)>=0,"the sound refuses a block");
        tick();moves=!same(rest,picture());
    }
    strike(key,0);NEED(block_of(proc,audio)>=0,"the sound refuses a block");
    NEED(!meter || moves,"notes are played and the window shows nothing of it. If it has no meter, say no-meter");
    printf("note %d: peak %.2f, %s\n",key,loud,meter?"the window shows it":"no meter");
    const Controller *c=VT(Controller,edit);
    for(id item in [[child.accessibilityChildren copy] autorelease]){
        if(![[item accessibilityRole] isEqual:NSAccessibilityButtonRole])continue;
        bool host=0;
        for(int k=0;k<c->count(edit);k++){Param p={0};c->info(edit,k,&p);if([[NSString stringWithCharacters:p.title length:letters(p.title)] isEqual:[item accessibilityLabel]])host=1;}
        if(host)continue;
        for(int n=0;n<2000 && block_of(proc,audio)>0.0001;n++){} // the one before rings out
        NSRect a=[child convertRect:[window convertRectFromScreen:[item accessibilityFrame]] fromView:nil];
        NSPoint mid=NSMakePoint(NSMidX(a),NSMidY(a));
        mouse(NSEventTypeLeftMouseDown,mid);double peak=heard_in(proc,audio,20);mouse(NSEventTypeLeftMouseUp,mid);
        NEED(peak>=0 && heard_in(proc,audio,1)>=0,"the sound refuses a block after a press");
        const char *name=[item accessibilityLabel].UTF8String;
        NEED(peak>0.0001 || ![players containsObject:[item accessibilityLabel]],"%s is a pad that plays a note, and a press on it is silent",name);
        printf("%-14s %s %.2f\n",name,peak>0.0001?"a press plays it, peak":"a press is silent, peak",peak);
    }
    return 0;
}

// A second of a loud tone through the sound, and does the window show it.
static int tone(const Processor *proc,void *audio){
    NSBitmapImageRep *rest=picture();
    static float l[512],r[512];
    float *samples[]={l,r};
    double left=0,right=0;
    for(int n=0;n<94;n++){
        for(int i=0;i<512;i++)l[i]=r[i]=(float)(0.7*sin((n*512+i)*440*2*M_PI/48000));
        Audio io={.channels=2,.f=samples};
        Block block={.n=512,.ni=1,.no=1,.in=&io,.out=&io};
        NEED(proc->process(audio,&block)==OK,"the sound refuses a block");
        for(int i=0;i<512;i++){NEED(isfinite(l[i]) && isfinite(r[i]),"the sound is not a number");left=fmax(left,fabs(l[i]));right=fmax(right,fabs(r[i]));}
    }
    NEED(left>0.0001 && right>0.0001,"a tone goes in on both sides, and %s silent",left>0.0001?"the right one comes out":right>0.0001?"the left one comes out":"both come out");
    NEED(left<8 && right<8,"a tone of 0.70 goes in and %.1f comes out: far too loud",fmax(left,right));
    // The window looks for the sound again a moment after it was joined, as in a DAW.
    NSBitmapImageRep *playing=rest;
    for(int n=0;meter && n<100 && same(rest,playing);n++){
        usleep(16000);
        for(int i=0;i<512;i++)l[i]=r[i]=(float)(0.7*sin(i*440*2*M_PI/48000));
        Audio io={.channels=2,.f=samples};
        Block block={.n=512,.ni=1,.no=1,.in=&io,.out=&io};
        NEED(proc->process(audio,&block)==OK,"the sound refuses a block");
        tick();playing=picture();
    }
    NEED(!meter || !same(rest,playing),"a loud tone plays and the window shows nothing of it. If it has no meter, say no-meter");
    printf("tone 440 Hz: peak in 0.70, out %.2f left, %.2f right, %s\n",left,right,meter?"the meter moves":"no meter");
    return 0;
}
// The sound joined to the editor, as a DAW joins them.
static int play(void *f,void *edit,const char *path,NSWindow *window){
    PlugClass info;
    void *main=NULL,*audio=NULL,*src=NULL,*dst=NULL;
    NEED(VT(Factory,f)->get(f,0,&info)==OK && VT(Factory,f)->create(f,info.cid,componentID,&main)==OK,"no sound part");
    const PlugComponent *m=VT(PlugComponent,main);
    NEED(m->init(main,NULL)==OK && m->query(main,processorID,&audio)==OK,"the sound does not start");
    const Processor *proc=VT(Processor,audio);
    bool linked=m->query(main,linkID,&src)==OK && VT(Controller,edit)->query(edit,linkID,&dst)==OK;
    Setup setup={.max=512,.rate=48000};
    bool fed=m->count(main,0,0)>0; // an instrument takes notes and no sound
    NEED(proc->setup(audio,&setup)==OK && m->activate(main,fed?0:1,0,0,1)==OK && m->activate(main,0,1,0,1)==OK
        && m->active(main,1)==OK && proc->start(audio,1)==OK,"the sound does not accept 48000 Hz stereo");
    if(linked)NEED(VT(Link,dst)->connect(dst,src)==OK && VT(Link,src)->connect(src,dst)==OK,"sound and editor cannot be joined");
    if(fed){if(tone(proc,audio))return 1;}else{
        // look.sh has just written the names of the pads that play a note beside the pictures.
        NSString *names=[NSString stringWithContentsOfFile:[[@(path) stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"pads.txt"] encoding:NSUTF8StringEncoding error:NULL];
        if(notes_and_pads(proc,audio,edit,window,[names componentsSeparatedByString:@"\n"]))return 1;
    }
    [[picture() representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(path) atomically:1];
    if(linked){VT(Link,src)->part(src,dst);VT(Link,dst)->part(dst,src);VT(Link,src)->release(src);VT(Link,dst)->release(dst);}
    proc->start(audio,0);m->active(main,0);proc->release(audio);m->term(main);m->release(main);
    return 0;
}

int main(int argc,char **argv){@autoreleasepool{
    NEED(argc==3 || argc==4,"use: try PLUGIN.vst3 PICTURE.png");
    deaf=argc==4 && !strcmp(argv[3],"deaf");
    meter=argc!=4 || strcmp(argv[3],"no-meter");
    NEED(argc==3 || deaf || !meter,"no-meter or deaf, not %s",argv[3]);
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    NEED(bundle && CFBundleLoadExecutable(bundle),"%s does not load",argv[1]);
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    NEED(enter && factory && enter(bundle),"no VST3 entry");
    void *f=factory(),*edit=NULL;
    PlugClass info;
    NEED(VT(Factory,f)->get(f,1,&info)==OK && VT(Factory,f)->create(f,info.cid,controllerID,&edit)==OK,"no controller");
    const Controller *c=VT(Controller,edit);
    const EditHandler *handler=&observe;
    NEED(c->init(edit,NULL)==OK && c->handler(edit,&handler)==OK,"the controller does not start");
    void *view=c->view(edit,"editor");
    NEED(view,"no window of its own: the host shows its own controls");
    int32_t size[4]={0};
    NEED(V->size(view,size)==OK && size[2]>size[0] && size[3]>size[1],"the window has no size");
    NSView *box=[[NSView alloc] initWithFrame:NSMakeRect(0,0,size[2]-size[0],size[3]-size[1])];
    NEED(V->attach(view,box,"NSView")==OK && box.subviews.count==1,"the window does not open");
    child=[box.subviews.firstObject retain];
    // It never comes to the front. Places on the screen need a window.
    NSWindow *window=[[NSWindow alloc] initWithContentRect:box.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:1];
    window.contentView=box;
    printf("window %d x %d\n",size[2]-size[0],size[3]-size[1]);
    int count=c->count(edit),shown=0;
    NSMutableArray *inside=[NSMutableArray array];
    tick();
    for(id each in [[child.accessibilityChildren copy] autorelease]){
        id item=each;
        Param p={0};
        const char *label=[item accessibilityLabel].UTF8String,*words=[[item accessibilityValueDescription] description].UTF8String;
        NEED(label && *label,"something in the window has no name");
        int at=0;
        for(;at<count;at++){
            NEED(c->info(edit,at,&p)==OK,"parameter %d has no name",at);
            NSString *title=[NSString stringWithCharacters:p.title length:letters(p.title)];
            if([title isEqual:[item accessibilityLabel]] || [[item accessibilityLabel] hasPrefix:[title stringByAppendingString:@", "]] || [[item accessibilityLabel] hasSuffix:[@", " stringByAppendingString:title]])break; // "Shape, Sine", "Part, Start"
        }
        if(at==count){[inside addObject:[item accessibilityLabel]];continue;} // a pad, a button, a meter
        NSRect a=place(window,item);
        NSPoint mid=NSMakePoint(NSMidX(a),NSMidY(a));
        bool dial=[item isAccessibilitySelectorAllowed:@selector(accessibilityPerformIncrement)];
        if(!dial){
            double from=c->get(edit,p.id);
            NSBitmapImageRep *before=picture();
            calls[0]=0;others=0;
            mouse(NSEventTypeLeftMouseDown,mid);
            // Both a pad and a row of a list change on the press and end on the release. The row stays taken, the pad comes up.
            bool held=!strcmp(calls,"BP");
            double down=c->get(edit,p.id);
            NSBitmapImageRep *pressed=held?picture():nil;
            mouse(NSEventTypeLeftMouseUp,mid);
            if(held)tick();
            if(held && [[fresh(item) accessibilityValue] doubleValue]!=1){ // a pad: above 0 while it is down
                NEED(heard==p.id && !others && down>0,"%s: the pad is down and its parameter is 0",label);
                NEED(!same(before,pressed),"%s: nobody can see that the pad is down",label);
                NEED(!strcmp(calls,"BPPE") && c->get(edit,p.id)==0,"%s: the pad came up and the host heard \"%s\", its parameter is %.2f",label,calls,c->get(edit,p.id));
                calls[0]=0;
                NEED([item accessibilityPerformPress] && !strncmp(calls,"BPE",3),"%s: VoiceOver cannot press it, the host heard \"%s\"",label,calls);
                for(int n=0;n<5;n++)tick();
                NEED(!strcmp(calls,"BPEBPE") && c->get(edit,p.id)==0,"%s: VoiceOver pressed the pad and it stays down, the host heard \"%s\"",label,calls);
                printf("%-14s parameter %u: pad, up while it is down, seen. VoiceOver: the same.\n",label,p.id);
                shown++;continue;
            }
            double now=c->get(edit,p.id);
            if(now==from && !calls[0] && [[item accessibilityValue] doubleValue]==1){printf("%-14s parameter %u: this option is on already\n",label,p.id);shown++;continue;}
            NEED(!strcmp(calls,"BPE") && heard==p.id && !others,"%s: a click told the host \"%s\", not begin, change, end",label,calls);
            NEED(now!=from,"%s: the click did not change the value",label);
            NEED(!same(before,picture()),"%s: the click cannot be seen",label);
            NSBitmapImageRep *clicked=picture();
            c->set(edit,p.id,from);tick(); // automation
            NEED(!same(clicked,picture()),"%s: automation cannot be seen",label);
            printf("%-14s parameter %u: click %.2f to %.2f, begin change end, seen. Automation seen.\n",label,p.id,from,now);
            shown++;continue;
        }
        double from=0.4;
        c->set(edit,p.id,0.9);tick();
        double far=place(window,fresh(item)).origin.x;
        c->set(edit,p.id,from);tick();
        item=fresh(item);a=place(window,item);
        bool rides=fabs(far-a.origin.x)>1; // it stands where its value is, along a picture
        mid=NSMakePoint(NSMidX(a),NSMidY(a)); // a mark or an edge has moved with its value
        NSBitmapImageRep *before=picture();
        // The way of the hand: up for a knob or an upright fader, right for one that lies.
        bool across=a.size.width>2.5*a.size.height;
        NSPoint low=across?NSMakePoint(a.origin.x+a.size.width*0.3,mid.y):mid,high=across?NSMakePoint(a.origin.x+a.size.width*0.6,mid.y):NSMakePoint(mid.x,mid.y-20);
        calls[0]=0;others=0;
        mouse(NSEventTypeLeftMouseDown,low);mouse(NSEventTypeLeftMouseDragged,high);mouse(NSEventTypeLeftMouseUp,high);
        double now=c->get(edit,p.id);
        bool sideways=now==from && !across && rides;
        if(sideways){ // the edge of a stretch, or a mark on a wave
            NEED(!calls[0] || !strcmp(calls,"BE"),"%s: a drag straight up changes nothing, and the host heard \"%s\"",label,calls);
            calls[0]=0;others=0;high=NSMakePoint(mid.x+20,mid.y);
            mouse(NSEventTypeLeftMouseDown,mid);mouse(NSEventTypeLeftMouseDragged,high);mouse(NSEventTypeLeftMouseUp,high);
            now=c->get(edit,p.id);
        }
        size_t n=strlen(calls);
        NEED(n>=3 && calls[0]=='B' && calls[n-1]=='E' && strchr(calls,'P') && heard==p.id && !others,
            "%s: a drag told the host \"%s\", not begin, change, end",label,calls);
        NEED(fabs(now-from)>0.001,"%s: the drag did not change the value",label);
        NEED(!same(before,picture()),"%s: the drag cannot be seen",label);
        c->set(edit,p.id,from);tick();calls[0]=0;
        notch(mid);
        // What goes sideways on a picture may leave the wheel to the page. Then the host hears nothing at all.
        bool still=sideways && !calls[0] && c->get(edit,p.id)==from;
        NEED(still || !strcmp(calls,"BPE") && heard==p.id && c->get(edit,p.id)>from,"%s: a notch of the wheel told the host \"%s\"",label,calls);
        c->set(edit,p.id,from);tick();calls[0]=0;item=fresh(item);
        NEED([item accessibilityPerformIncrement] && !strcmp(calls,"BPE") && c->get(edit,p.id)>from,"%s: VoiceOver cannot turn it up, the host heard \"%s\"",label,calls);
        NSBitmapImageRep *turned=picture();
        c->set(edit,p.id,0.9);tick(); // automation
        NEED(!same(turned,picture()),"%s: automation cannot be seen",label);
        NEED(words && strcmp(words,[[item accessibilityValueDescription] description].UTF8String),"%s: VoiceOver says \"%s\" at every value",label,words?words:"nothing");
        c->set(edit,p.id,p.value);tick();
        printf("%-14s parameter %u: drag %.2f to %.2f, %sVoiceOver: begin change end, seen. Automation seen. Says \"%s\".\n",label,p.id,from,now,still?"":"wheel, ",[[item accessibilityValueDescription] description].UTF8String);
        shown++;
    }
    if(inside.count)printf("No parameter of the host: %s.\n",[inside componentsJoinedByString:@", "].UTF8String);
    NEED(shown,"no parameter has a control in the window");
    if(play(f,edit,argv[2],window))return 1;
    NEED(V->remove(view)==OK && !box.subviews.count,"the window does not close");
    V->release(view);c->handler(edit,NULL);c->term(edit);c->release(edit);
    printf("picture %s\n",argv[2]);
    return 0;
}}
