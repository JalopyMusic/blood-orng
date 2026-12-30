// Offscreen AppKit witness. No NSApplication, NSWindow, event queue or device.
#import <AppKit/AppKit.h>
#import <pthread.h>

@interface GestureParent : NSView
@property unsigned shortcuts, otherKeys, additions, wrongThread;
@end
@implementation GestureParent
- (void)didAddSubview:(NSView *)child {
    if (!pthread_main_np()) ++_wrongThread;
    ++_additions;
    [super didAddSubview:child];
}
- (void)keyDown:(NSEvent *)e {
    if ((e.modifierFlags & NSEventModifierFlagCommand) &&
        [e.charactersIgnoringModifiers isEqual:@"k"]) ++_shortcuts;
    else ++_otherKeys;
}
@end

void *new_parent(void) {
    return [[GestureParent alloc] initWithFrame:NSMakeRect(0,0,320,344)];
}
void discard(void *object) { [(id)object release]; }
unsigned children(GestureParent *parent) { return (unsigned)parent.subviews.count; }
unsigned additions(GestureParent *parent) { return parent.additions; }
int shortcuts(GestureParent *parent) { return parent.otherKeys ? -1 : (int)parent.shortcuts; }

// Hold the exact child so we can deliver a late mouseUp after removal.
void *capture_child(GestureParent *parent) {
    NSView *v = parent.subviews.firstObject;
    if (children(parent)!=1 || parent.wrongThread || parent.window || v.hidden ||
        v.superview!=parent || !NSEqualRects(v.frame,parent.bounds)) return NULL;
    return [v retain];
}
int detached(NSView *child) { return child.superview == nil; }

// Hash initialized RGBA bytes only. Padding or a failed capture must never
// masquerade as a change. A completely transparent image is not a painting.
uint64_t pixels(NSView *child) {
    @autoreleasepool {
        if (!NSEqualSizes(child.bounds.size,NSMakeSize(320,344))) return 0;
        NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL pixelsWide:320 pixelsHigh:344
            bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
            colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:1280 bitsPerPixel:32] autorelease];
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        if (!ctx || !rep.bitmapData) return 0;
        memset(rep.bitmapData,0,1280*344);
        [child displayRectIgnoringOpacity:child.bounds inContext:ctx];
        uint64_t sum = 14695981039346656037ULL;
        unsigned alpha = 0;
        for (int i=0;i<1280*344;i++) {
            sum = (sum ^ rep.bitmapData[i]) * 1099511628211ULL;
            if (i%4==3) alpha |= rep.bitmapData[i];
        }
        return alpha ? sum : 0;
    }
}

void mouse_input(NSView *v,char action,int x,int y) {
    NSEventType kind = action=='D' ? NSEventTypeLeftMouseDown :
                       action=='M' ? NSEventTypeLeftMouseDragged : NSEventTypeLeftMouseUp;
    NSPoint pt = [v convertPoint:NSMakePoint(x,v.flipped ? y : 344-y) toView:nil];
    NSEvent *e = [NSEvent mouseEventWithType:kind location:pt modifierFlags:0
        timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:0 context:nil
        eventNumber:1 clickCount:1 pressure:1];
    if (action=='D') [v mouseDown:e];
    else if (action=='M') [v mouseDragged:e];
    else [v mouseUp:e];
}
void key_input(NSView *v,char action) {
    NSString *text = action=='R' ? @"\uf703" : action=='E' ? @"\033" : @"k";
    NSEvent *e = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
        modifierFlags:action=='K' ? NSEventModifierFlagCommand : 0
        timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:0 context:nil
        characters:text charactersIgnoringModifiers:text isARepeat:NO
        keyCode:action=='R' ? 124 : action=='E' ? 53 : 40];
    [v keyDown:e];
}
void pump_main(void) {
    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
}

// Case 2 control only. A solid swatch reads the real controller on draw.
// Record injected coordinates only. No edit or gesture implementation.
@interface GestureSwatch : NSView {
@public
    unsigned events;
    void *controller;
    double (*readValue)(void *,uint32_t);
}
@end
@implementation GestureSwatch
- (BOOL)isFlipped { return YES; }
- (void)mouseDown:(NSEvent *)e {
    if (e.type==NSEventTypeLeftMouseDown &&
        NSEqualPoints([self convertPoint:e.locationInWindow fromView:nil],NSMakePoint(160,152)))
        events |= 1;
}
- (void)mouseDragged:(NSEvent *)e {
    if (e.type==NSEventTypeLeftMouseDragged &&
        NSEqualPoints([self convertPoint:e.locationInWindow fromView:nil],NSMakePoint(305,112)))
        events |= 2;
}
- (void)mouseUp:(NSEvent *)e {
    if (e.type==NSEventTypeLeftMouseUp) events |= 4;
}
- (void)drawRect:(NSRect)rect {
    [[NSColor colorWithDeviceWhite:readValue(controller,100) alpha:1] setFill];
    NSRectFill(rect);
}
@end
void *swatch(NSView *parent,void *edit,double (*get)(void *,uint32_t)) {
    GestureSwatch *s = [[[GestureSwatch alloc] initWithFrame:parent.bounds] autorelease];
    s->controller = edit;
    s->readValue = get;
    [parent addSubview:s];
    return s;
}
int swatch_events(GestureSwatch *v) { return v->events==7; }
void remove_swatch(NSView *v) { [v removeFromSuperview]; }

int run_caller(int,char **);
int main(int argc,char **argv) {
    @autoreleasepool { return run_caller(argc,argv); }
}
