// look   The kept picture, damage, time, sliders and end of orng.native's window.
// One host window that is never shown. No events from outside, no device.
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <time.h>
typedef struct { void *input,*paint,*part,*tick,*knob,*adjust,*event; } Calls;
typedef struct { const uint16_t *title; double value; int32_t focused,enabled,area[4]; const uint16_t *words; } Knob;
extern void *look_open(const char *,int32_t,int32_t,void *,const Calls *);
extern bool look_place(void *,void *);
extern void look_close(void *),look_redraw(void *),look_damage(void *,int32_t,int32_t,int32_t,int32_t);

#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);fflush(stdout);exit(1);}}while(0)
enum { W=200,H=100 };
static struct {
    int inputs,paints,parts,ticks,adjusts;
    uint32_t w,h,part[40][4]; uint64_t now[40];
    int32_t kind,x,y,ax,akind,aindex; uint64_t time; uint32_t mods,pointer,cancelled;
    uint32_t color; int refuse_part,refuse_paint; int32_t area[4]; int tick_says; double value,flag; int focused; void *close_in_adjust;
} S;
static uint64_t uptime(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);}
static int32_t input(void *p,int32_t kind,int32_t x,int32_t y,uint64_t t,uint32_t m,uint32_t id,uint32_t c){
    EXPECT(p==&S);S.inputs++;S.kind=kind;S.x=x;S.y=y;S.time=t;S.mods=m;S.pointer=id;S.cancelled=c;return 1;
}
// Every pixel says where it is, and in which color generation it was painted.
static uint32_t pixel(uint32_t x,uint32_t y){return (S.color<<16)|((x*255/S.w)<<8)|(y*255/S.h);}
static int32_t paint(void *p,uint32_t *rgb,uint32_t w,uint32_t h){
    EXPECT(p==&S);S.paints++;if(S.refuse_paint)return 0;
    S.w=w;S.h=h;for(uint32_t y=0;y<h;y++)for(uint32_t x=0;x<w;x++)rgb[y*w+x]=pixel(x,y);
    return 1;
}
static int32_t part(void *p,uint32_t *rgb,uint32_t w,uint32_t h,uint32_t l,uint32_t t,uint32_t r,uint32_t b,uint64_t now){
    EXPECT(p==&S && l<r && t<b && r<=w && b<=h && S.parts<40);
    uint32_t a[4]={l,t,r,b};memcpy(S.part[S.parts],a,sizeof a);S.now[S.parts++]=now;
    if(S.refuse_part)return 0;
    S.w=w;S.h=h;for(uint32_t y=t;y<b;y++)for(uint32_t x=l;x<r;x++)rgb[y*w+x]=pixel(x,y);
    return 1;
}
static int32_t tick(void *p,uint64_t now,int32_t *a){
    EXPECT(p==&S && now<=uptime() && uptime()-now<1000000000);S.ticks++;memcpy(a,S.area,sizeof S.area);return S.tick_says;
}
static int32_t knob(void *p,int32_t i,Knob *k){
    static const uint16_t name[]={'C','u','t',0x00f6,0};
    static const uint16_t dark[]={'d','a','r','k',0};
    EXPECT(p==&S);if(i==1)return 0; if(i>3)return -1;
    if(i==3){*k=(Knob){name,S.flag,0,1,{150,20,190,60},NULL};return 2;}
    *k=(Knob){name,i?0.5:S.value,i?0:S.focused,1,{10+30*i,20,40+30*i,60},i?dark:NULL};return 1;
}
static int32_t adjust(void *p,int32_t i,int32_t kind,int32_t x){
    EXPECT(p==&S);S.adjusts++;S.aindex=i;S.akind=kind;S.ax=x;
    if(!kind)S.focused=1;
    if(S.close_in_adjust){void *v=S.close_in_adjust;S.close_in_adjust=NULL;look_close(v);}
    return 1;
}
@interface Hidden : NSWindow { @public CGFloat factor; } @end
@implementation Hidden
- (CGFloat)backingScaleFactor { return factor?factor:1; }
- (BOOL)canBecomeKeyWindow { return YES; }
@end
static NSRect all(NSView *v){return v.bounds;}
// Draw part of the view as AppKit would, into a cleared bitmap of the view's pixels.
static NSBitmapImageRep *shown(NSView *v,NSRect ask){
    int w=(int)lround(v.bounds.size.width),h=(int)lround(v.bounds.size.height);
    NSBitmapImageRep *rep=[[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h bitsPerSample:8
        samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:4*w bitsPerPixel:32] autorelease];
    rep=[rep bitmapImageRepByRetaggingWithColorSpace:NSColorSpace.sRGBColorSpace];
    memset(rep.bitmapData,0,4*(size_t)w*h);
    NSGraphicsContext *g=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if(NSEqualRects(ask,v.bounds)){[v displayRectIgnoringOpacity:ask inContext:g];return rep;}
    // AppKit moves a part to where nobody can find it. Clip and turn over ourselves.
    [NSGraphicsContext saveGraphicsState];
    CGContextTranslateCTM(g.CGContext,0,h);CGContextScaleCTM(g.CGContext,1,-1);CGContextClipToRect(g.CGContext,ask);
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:g.CGContext flipped:YES];
    [v drawRect:ask];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}
static uint32_t at(NSBitmapImageRep *r,int x,int y){const uint8_t *p=r.bitmapData+y*r.bytesPerRow+4*x;return p[3]?(uint32_t)(p[0]<<16|p[1]<<8|p[2]):0xff000000;}
static bool near(uint32_t a,uint32_t b){
    for(int i=0;i<3;i++)if(abs((int)(a>>8*i&255)-(int)(b>>8*i&255))>3)return false;
    return a<0x1000000 && b<0x1000000;
}
// The whole view shows this generation at the right places.
static bool whole(NSView *v,uint32_t color){
    NSBitmapImageRep *r=shown(v,all(v));int w=(int)r.pixelsWide,h=(int)r.pixelsHigh;
    for(int y=2;y<h;y+=7)for(int x=2;x<w;x+=7)if(!near(at(r,x,y),(color<<16)|((uint32_t)(x*255/w)<<8)|(uint32_t)(y*255/h)))return false;
    return true;
}
static void turn(double s){[NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:s]];}
static bool is(int i,uint32_t l,uint32_t t,uint32_t r,uint32_t b){uint32_t *a=S.part[i];return a[0]==l && a[1]==t && a[2]==r && a[3]==b;}
static void quiet(void){S.paints=S.parts=S.inputs=S.adjusts=0;}
// Asked to show all of it. A hidden window never clears needsDisplay, so count.
static int asked;
static void ask_all(id self,SEL _c,BOOL yes){
    if(yes)asked++;
    ((void (*)(id,SEL,BOOL))class_getMethodImplementation(NSView.class,_c))(self,_c,yes);
}
static BOOL no_link(id self,SEL _c,SEL s){
    BOOL (*usual)(id,SEL,SEL)=(void *)class_getMethodImplementation(NSView.class,_c);
    return s!=NSSelectorFromString(@"displayLinkWithTarget:selector:") && usual(self,_c,s);
}

int main(void){@autoreleasepool{
    [NSApplication sharedApplication];
    Hidden *win=[[Hidden alloc] initWithContentRect:NSMakeRect(0,0,400,300) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=NO;
    Calls calls={input,paint,part,NULL,knob,adjust,NULL};
    S.color=40;S.value=0.25;
    NSView *v=look_open("LookEditor_1",W,H,&S,&calls);
    EXPECT(v && class_addMethod(objc_getClass("LookEditor_1"),@selector(setNeedsDisplay:),(IMP)ask_all,"v@:B"));
    EXPECT(look_place(v,win.contentView) && v.superview==win.contentView);
    EXPECT(S.parts==1 && is(0,0,0,W,H) && !S.paints);
    // An exposure shows the same picture again and asks nobody.
    quiet();EXPECT(whole(v,40));EXPECT(whole(v,40));
    NSBitmapImageRep *some=shown(v,NSMakeRect(50,20,30,10));
    EXPECT(near(at(some,60,25),40<<16|(60*255/W)<<8|25*255/H) && !S.parts && !S.paints);
    EXPECT(at(some,48,25)==0xff000000 && at(some,82,25)==0xff000000 && at(some,60,18)==0xff000000 && at(some,60,31)==0xff000000);
    // One change, then two that have nothing to do with each other.
    S.color=90;look_damage(v,30,40,50,60);
    NSBitmapImageRep *r=shown(v,all(v));
    EXPECT(S.parts==1 && is(0,30,40,50,60) && !S.paints);
    EXPECT(near(at(r,40,50),90<<16|(40*255/W)<<8|50*255/H) && at(r,40,50)>>16>80);
    EXPECT(at(r,28,50)>>16<50 && at(r,52,50)>>16<50 && at(r,40,38)>>16<50 && at(r,40,62)>>16<50);
    quiet();look_damage(v,0,0,10,10);look_damage(v,190,90,200,100);look_damage(v,2,2,8,8);
    shown(v,NSMakeRect(100,50,5,5));EXPECT(S.parts==2 && is(0,0,0,10,10) && is(1,190,90,200,100) && S.now[0]==S.now[1]);
    // Nonsense and too many are the whole picture.
    quiet();look_damage(v,-1,0,5,5);shown(v,all(v));EXPECT(S.parts==1 && is(0,0,0,W,H));
    quiet();for(int i=0;i<33;i++)look_damage(v,3*i,0,3*i+2,2);
    shown(v,all(v));EXPECT(S.parts==1 && is(0,0,0,W,H));
    // A refused part is painted whole, and all of it reaches the screen a turn later.
    quiet();S.color=130;S.refuse_part=1;look_damage(v,30,40,50,60);
    shown(v,NSMakeRect(30,40,20,20));EXPECT(S.parts==1 && S.paints==1 && whole(v,130));
    asked=0;for(int i=0;i<250 && !asked;i++)turn(0.02); // a busy machine is late
    turn(0.02);EXPECT(asked==1);
    // Nobody can paint: the old picture stays, and the next chance makes all of it.
    quiet();S.color=170;S.refuse_paint=1;look_damage(v,30,40,50,60);shown(v,all(v));EXPECT(S.paints>=1);
    S.refuse_paint=S.refuse_part=0;quiet();asked=0;look_damage(v,30,40,50,60);
    EXPECT(asked==1 && whole(v,170) && S.parts==1 && is(0,0,0,W,H));
    // A stretched view: the plug-in's points stay its own.
    [v setFrameSize:NSMakeSize(2*W,2*H)];EXPECT(whole(v,170));
    quiet();look_damage(v,30,40,50,60);shown(v,all(v));EXPECT(S.parts==1 && is(0,60,80,100,120));
    // Time, keys held and pointer of an event.
    NSEvent *(^mouse)(NSEventType,double,double,NSEventModifierFlags,double)=^(NSEventType k,double x,double y,NSEventModifierFlags m,double t){
        return [NSEvent mouseEventWithType:k location:[v convertPoint:NSMakePoint(x,y) toView:nil] modifierFlags:m timestamp:t
            windowNumber:win.windowNumber context:nil eventNumber:1 clickCount:1 pressure:1];};
    [v mouseDown:mouse(NSEventTypeLeftMouseDown,101,61,NSEventModifierFlagShift|NSEventModifierFlagOption,12.5)];
    EXPECT(S.kind==-1 && S.x==50 && S.y==30 && S.time==12500000000ull && S.mods==5 && S.pointer==1 && !S.cancelled);
    [v setFrameSize:NSMakeSize(W,H)];
    [v mouseDragged:mouse(NSEventTypeLeftMouseDragged,-3.5,7,NSEventModifierFlagCommand|NSEventModifierFlagControl,0)];
    EXPECT(S.kind==-2 && S.x==-4 && S.y==7 && S.time==0 && S.mods==10);
    NSEvent *(^key)(NSString *,NSEventModifierFlags)=^(NSString *s,NSEventModifierFlags m){return [NSEvent keyEventWithType:NSEventTypeKeyDown
        location:NSZeroPoint modifierFlags:m timestamp:3 windowNumber:win.windowNumber context:nil characters:s charactersIgnoringModifiers:s isARepeat:NO keyCode:48];};
    quiet();[v keyDown:key(@"\x19",NSEventModifierFlagShift)];EXPECT(S.inputs==1 && S.kind==-6 && S.x==25 && S.mods==1 && S.pointer==0 && S.time==3000000000ull);
    quiet();[v keyDown:key(@"K",NSEventModifierFlagShift)];[v keyDown:key(@"k",NSEventModifierFlagCommand)];EXPECT(!S.inputs);
    // Taken out of the window with the button down.
    uint64_t before=uptime();[v retain];[v removeFromSuperview];
    EXPECT(S.inputs>=1 && S.kind==-4 && S.cancelled==1 && S.pointer==1 && S.time>=before && S.time<=uptime());
    [win.contentView addSubview:v];[v release];
    // The sliders.
    NSArray *sliders=v.accessibilityChildren;
    EXPECT(v.isAccessibilityElement && [v.accessibilityRole isEqual:NSAccessibilityGroupRole] && sliders.count==3);
    NSAccessibilityElement<NSAccessibilitySlider> *cut=[sliders[0] retain];
    EXPECT([cut.accessibilityRole isEqual:NSAccessibilitySliderRole] && [cut.accessibilityLabel isEqual:@"Cut\u00f6"] && cut.accessibilityParent==(id)v);
    EXPECT([cut.accessibilityValue doubleValue]==25 && [[(id)cut accessibilityValueDescription] isEqual:@"25%"]);
    EXPECT([[(id)cut accessibilityMinValue] intValue]==0 && [[(id)cut accessibilityMaxValue] intValue]==100 && [(id)cut isAccessibilityEnabled]);
    NSRect f=cut.accessibilityFrame,want=[win convertRectToScreen:[v convertRect:NSMakeRect(10,20,30,40) toView:nil]];
    EXPECT(NSEqualRects(f,want));
    EXPECT([v accessibilityHitTest:NSMakePoint(NSMidX(f),NSMidY(f))]==(id)cut);
    [(id)cut setAccessibilityValue:@37.5];EXPECT(S.adjusts==1 && S.aindex==0 && S.akind==-9 && S.ax==375000);
    [(id)cut setAccessibilityValue:@"37"];[(id)cut setAccessibilityValue:@101];EXPECT(S.adjusts==1);
    EXPECT([cut accessibilityPerformIncrement] && S.akind==13 && [cut accessibilityPerformDecrement] && S.akind==11);
    EXPECT([sliders[1] accessibilityPerformIncrement] && S.aindex==2);
    S.value=0.375;EXPECT([[(id)cut accessibilityValueDescription] isEqual:@"37.5%"]);S.value=1/3.;EXPECT([[(id)cut accessibilityValueDescription] isEqual:@"33.33%"]);
    S.value=1;EXPECT([[(id)cut accessibilityValueDescription] isEqual:@"100%"]);S.value=0;EXPECT([[(id)cut accessibilityValueDescription] isEqual:@"0%"]);
    S.value=0.0205;EXPECT([[(id)cut accessibilityValueDescription] isEqual:@"2.05%"] && [[sliders[1] accessibilityValueDescription] isEqual:@"dark"]);
    EXPECT(![cut accessibilityPerformPress]);
    // The switch.
    id box=sliders[2];S.adjusts=0;
    EXPECT([[box accessibilityRole] isEqual:NSAccessibilityCheckBoxRole] && [[box accessibilityValue] intValue]==0 && ![box accessibilityPerformIncrement] && !S.adjusts);
    EXPECT([box accessibilityPerformPress] && S.aindex==3 && S.akind==-10);
    S.flag=1;EXPECT([[box accessibilityValue] intValue]==1);[box setAccessibilityValue:@1];EXPECT(S.adjusts==1);[box setAccessibilityValue:@0];EXPECT(S.adjusts==2 && S.akind==-10);
    [win makeFirstResponder:nil];EXPECT(![(id)cut isAccessibilityFocused]);
    [(id)cut setAccessibilityFocused:YES];
    EXPECT(S.akind==0 && win.firstResponder==v && [(id)cut isAccessibilityFocused] && v.accessibilityFocusedUIElement==(id)cut);
    // The host closes the editor inside a helper's move. The helper keeps its slider.
    [v retain];S.close_in_adjust=v;EXPECT([cut accessibilityPerformIncrement]);
    quiet();EXPECT(!v.superview && !cut.isAccessibilityElement && !cut.accessibilityValue && !cut.accessibilityParent && ![cut accessibilityPerformIncrement]);
    EXPECT(!v.isAccessibilityElement && NSIsEmptyRect(cut.accessibilityFrame));
    [(id)cut setAccessibilityValue:@10];[v mouseDown:mouse(NSEventTypeLeftMouseDown,5,5,0,1)];shown(v,all(v));
    EXPECT(!S.inputs && !S.adjusts && !S.parts && !S.paints);
    [v release];[cut release];
    // An animated editor, with the clock of macOS 13 and then with today's.
    for(int old=1;old>=0;old--){
        memset(&S,0,sizeof S);S.color=60;S.tick_says=1;memcpy(S.area,(int32_t[4]){5,5,15,15},16);
        calls=(Calls){input,paint,part,tick,NULL,NULL,NULL};
        const char *name=old?"LookEditor_13":"LookEditor_now";
        v=look_open(name,W,H,&S,&calls);
        if(old)EXPECT(class_addMethod(objc_getClass(name),@selector(respondsToSelector:),(IMP)no_link,"B@::"));
        EXPECT(look_place(v,win.contentView) && !v.accessibilityChildren.count);
        if(old){ // about 60 in a second, counted only while this computer is on time
            int ticks=0;double passed=1;
            for(int i=0;i<40 && passed>=0.4;i++){
                int before=S.ticks;uint64_t from=uptime();
                turn(0.3);ticks=S.ticks-before;passed=(uptime()-from)/1e9;
            }
            EXPECT(passed<0.4 && ticks>=5 && ticks<=25);
        }
        else {turn(0.05);[v performSelector:NSSelectorFromString(@"tick:") withObject:nil];EXPECT(S.ticks>=1);}
        quiet();[v performSelector:NSSelectorFromString(@"tick:") withObject:nil];
        shown(v,all(v));EXPECT(S.parts==1 && is(0,5,5,15,15));
        v.hidden=YES;int seen=S.ticks;[v performSelector:NSSelectorFromString(@"tick:") withObject:nil];EXPECT(S.ticks==seen);v.hidden=NO;
        look_close(v);seen=S.ticks;turn(0.1);EXPECT(S.ticks==seen);
    }
    // Without a part painter everything is painted whole.
    memset(&S,0,sizeof S);S.color=60;calls=(Calls){input,paint,NULL,NULL,NULL,NULL,NULL};
    v=look_open("LookEditor_1",W,H,&S,&calls);EXPECT(look_place(v,win.contentView) && S.paints==1);
    look_damage(v,5,5,9,9);shown(v,all(v));EXPECT(S.paints==2 && whole(v,60));look_close(v);
    [win release];
}
    puts("look: kept picture, damage, refusal, stretch, time, sliders, clock and end");return 0;
}
