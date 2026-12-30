// The editor's NSView. It translates AppKit events and copies pixels. All
// decisions stay in Blood and view.h. Manual retain and release.
#import <AppKit/AppKit.h>
#include "child.h"

// Every plug-in in a host shares one Objective-C class namespace. bundle.sh
// sets ORNG_CHILD to a name of its own for each build.
@interface ORNG_CHILD : NSView {
@public
    void *panel;
    const ChildEvents *events;
    BOOL placing;
}
@end

// One picture of the child at the backing scale of `place`, or nil. Release it.
static NSMutableData *picture(ORNG_CHILD *v,NSView *place,uint32_t *w,uint32_t *h){
    NSSize pixels=[place convertSizeToBacking:v.bounds.size];
    *w=(uint32_t)lround(pixels.width);*h=(uint32_t)lround(pixels.height);
    NSMutableData *rgb=[[NSMutableData alloc] initWithLength:4*(size_t)*w**h];
    if(rgb && v->events->paint(v->panel,rgb.mutableBytes,*w,*h))return rgb;
    [rgb release];
    return nil;
}

@implementation ORNG_CHILD
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }

// The host may close the editor before this returns.
- (BOOL)send:(int32_t)event x:(int32_t)x y:(int32_t)y time:(double)time {
    if(!panel)return NO;
    [self retain];
    BOOL used=events->input(panel,event,x,y,time)!=0;
    [self release];
    return used;
}
- (void)point:(NSEvent *)event as:(int32_t)what {
    NSPoint at=[self convertPoint:event.locationInWindow fromView:nil];
    [self send:what x:(int32_t)floor(at.x) y:(int32_t)floor(at.y) time:0];
}
- (void)mouseDown:(NSEvent *)event { [self point:event as:PRESS]; }
- (void)mouseDragged:(NSEvent *)event { [self point:event as:DRAG]; }
- (void)mouseUp:(NSEvent *)event { [self point:event as:RELEASE]; }

- (void)keyDown:(NSEvent *)event {
    const NSUInteger shortcut=NSEventModifierFlagCommand|NSEventModifierFlagControl|
                              NSEventModifierFlagOption|NSEventModifierFlagShift;
    NSString *text=event.charactersIgnoringModifiers;
    [self retain];
    if((event.modifierFlags&shortcut) || text.length!=1 ||
       ![self send:CHARACTER x:[text characterAtIndex:0] y:0 time:event.timestamp])
        [super keyDown:event]; // up the responder chain to the host
    [self release];
}
- (BOOL)resignFirstResponder {
    if(![super resignFirstResponder])return NO;
    [self send:CANCEL x:0 y:0 time:0];
    return YES;
}
- (void)lostKey:(NSNotification *)note {
    if(note.object==self.window)[self send:CANCEL x:0 y:0 time:0];
}

- (void)drawRect:(NSRect)dirty {
    if(!panel)return;
    uint32_t w,h;
    NSMutableData *rgb=picture(self,self,&w,&h);
    if(!rgb)return;
    CGDataProviderRef data=CGDataProviderCreateWithCFData((CFDataRef)rgb);
    CGColorSpaceRef color=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef image=CGImageCreate(w,h,8,32,4*(size_t)w,color,
        kCGBitmapByteOrder32Little|(CGBitmapInfo)kCGImageAlphaNoneSkipFirst,
        data,NULL,false,kCGRenderingIntentDefault);
    CGRect all=NSRectToCGRect(self.bounds);
    CGContextRef g=NSGraphicsContext.currentContext.CGContext;
    CGContextSaveGState(g);
    CGContextTranslateCTM(g,0,all.size.height); // this view is flipped, images are not
    CGContextScaleCTM(g,1,-1);
    CGContextDrawImage(g,all,image);
    CGContextRestoreGState(g);
    CGImageRelease(image);
    CGColorSpaceRelease(color);
    CGDataProviderRelease(data);
    [rgb release];
}
@end

void *orng_child_open(int32_t width,int32_t height,void *panel,const ChildEvents *events){
    ORNG_CHILD *v=[[ORNG_CHILD alloc] initWithFrame:NSMakeRect(0,0,width,height)];
    if(!v)return NULL;
    v->panel=panel;
    v->events=events;
    return v;
}
int32_t orng_child_place(void *child,void *parent){
    @autoreleasepool {
        ORNG_CHILD *v=child;
        NSView *host=parent;
        if(![host isKindOfClass:[NSView class]])return 0;
        // Refuse before the host sees a child that would stay empty.
        uint32_t w,h;
        NSMutableData *first=picture(v,host,&w,&h);
        [first release];
        if(!first)return 0;
        [NSNotificationCenter.defaultCenter addObserver:v selector:@selector(lostKey:)
            name:NSWindowDidResignKeyNotification object:nil];
        v->placing=YES;
        [host addSubview:v];
        v->placing=NO;
        if(!v->panel){orng_child_close(v);return 0;}
        return v.superview==host;
    }
}
void orng_child_close(void *child){
    @autoreleasepool {
        ORNG_CHILD *v=child;
        v->panel=NULL;
        [NSNotificationCenter.defaultCenter removeObserver:v];
        // A child removed inside didAddSubview: keeps a stale window, and AppKit
        // aborts when it dies. Let addSubview: return first.
        if(v->placing)return;
        [v removeFromSuperview];
        [v release];
    }
}
void orng_child_redraw(void *child){((NSView *)child).needsDisplay=YES;}
double orng_child_key_time(void){
    NSEvent *now=NSApp.currentEvent;
    return now && now.type==NSEventTypeKeyDown?now.timestamp:-1;
}
