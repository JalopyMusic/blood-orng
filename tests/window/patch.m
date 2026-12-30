// patch PLUGIN.vst3 [deaf]   Uses the window of examples/patchbay as a hand does: moves a box, pulls a cable, takes it away
// with Delete, and checks what a DAW hears and what it sees when the DAW undoes it. No window is shown and nothing sounds.
#define main try_main
#include "../../pkg/window/try/try.m"
#undef main

static NSWindow *window;
static const Controller *c;
static void *edit;
static id item(NSString *name){
    for(id i in [[child.accessibilityChildren copy] autorelease])if([[i accessibilityLabel] isEqual:name])return i;
    return nil;
}
static NSPoint middle(NSString *name){
    NSRect a=[child convertRect:[window convertRectFromScreen:[item(name) accessibilityFrame]] fromView:nil];
    return NSMakePoint(NSMidX(a),NSMidY(a));
}
static void drag(NSPoint a,NSPoint b){
    mouse(NSEventTypeLeftMouseDown,a);
    for(int i=1;i<=4;i++)mouse(NSEventTypeLeftMouseDragged,NSMakePoint(a.x+(b.x-a.x)*i/4,a.y+(b.y-a.y)*i/4));
    mouse(NSEventTypeLeftMouseUp,b);
}
static double at(U id){return c->get(edit,id);}

int main(int argc,char **argv){@autoreleasepool{
    NEED(argc==2 || (argc==3 && !strcmp(argv[2],"deaf")),"use: patch PLUGIN.vst3");
    deaf=argc==3;
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    NEED(bundle && CFBundleLoadExecutable(bundle),"%s does not load",argv[1]);
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    NEED(enter && factory && enter(bundle),"no VST3 entry");
    void *f=factory();
    PlugClass info;
    NEED(VT(Factory,f)->get(f,1,&info)==OK && VT(Factory,f)->create(f,info.cid,controllerID,&edit)==OK,"no controller");
    c=VT(Controller,edit);
    const EditHandler *handler=&observe;
    NEED(c->init(edit,NULL)==OK && c->handler(edit,&handler)==OK,"the controller does not start");
    void *view=c->view(edit,"editor");
    int32_t size[4]={0};
    NEED(view && V->size(view,size)==OK,"no window of its own");
    NSView *box=[[NSView alloc] initWithFrame:NSMakeRect(0,0,size[2],size[3])];
    NEED(V->attach(view,box,"NSView")==OK && box.subviews.count==1,"the window does not open");
    child=[box.subviews.firstObject retain];
    window=[[NSWindow alloc] initWithContentRect:box.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:1];
    window.contentView=box;
    tick();

    // Echo, from column 6, row 3 to column 4, row 2. 60 points are one place.
    NSPoint echo=middle(@"Echo"),there=NSMakePoint(echo.x-120,echo.y-60);
    NSBitmapImageRep *before=picture();
    calls[0]=0;
    drag(echo,there);
    NEED(!strcmp(calls,"BPBPEE"),"a box was moved and the host heard \"%s\"",calls);
    NEED(fabs(at(112)-.4)<1e-6 && fabs(at(122)-.5)<1e-6,"the box lies at %.3f, %.3f",at(112),at(122));
    NEED(!same(before,picture()),"nobody can see that the box moved");
    c->set(edit,112,.6);c->set(edit,122,.75);tick(); // what an undo does
    NSPoint back=middle(@"Echo");
    NEED(fabs(back.x-echo.x)<.5 && fabs(back.y-echo.y)<.5,"after an undo the box is not where it was");
    printf("box: begin change end for both places, seen. Undone: back in its place.\n");

    // A cable from In to Out, that was not there.
    NEED(at(132)==0,"In to Out is there already");
    tick();before=picture();calls[0]=0;others=0;
    drag(middle(@"In, Out"),middle(@"Out, In"));
    NEED(!strcmp(calls,"BPE") && heard==132 && at(132)==1,"a cable was laid and the host heard \"%s\"",calls);
    NSBitmapImageRep *laid=picture();
    NEED(!same(before,laid),"nobody can see the cable");
    c->set(edit,132,0);tick();
    NEED(!same(laid,picture()),"after an undo the cable is still in the picture");
    printf("cable: begin change end, seen. Undone: gone.\n");

    // The one from In to Drive goes with a click on it and Delete.
    NSPoint a=middle(@"In, Out"),b=middle(@"Drive, In"),on=NSMakePoint((a.x+b.x)/2,(a.y+b.y)/2);
    mouse(NSEventTypeLeftMouseDown,on);mouse(NSEventTypeLeftMouseUp,on);
    calls[0]=0;others=0;
    unichar del=NSDeleteCharacter;
    [child keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0 timestamp:1 windowNumber:0 context:nil
        characters:[NSString stringWithCharacters:&del length:1] charactersIgnoringModifiers:[NSString stringWithCharacters:&del length:1] isARepeat:NO keyCode:51]];
    NEED(!strcmp(calls,"BPE") && heard==130 && at(130)==0,"a cable was deleted and the host heard \"%s\"",calls);
    printf("Delete: begin change end.\n");

    // VoiceOver presses one dot, then the other.
    calls[0]=0;
    NEED([item(@"In, Out") accessibilityPerformPress] && [item(@"Drive, In") accessibilityPerformPress],"VoiceOver cannot press the dots");
    NEED(!strcmp(calls,"BPE") && at(130)==1,"VoiceOver joined two dots and the host heard \"%s\"",calls);
    NEED([[[item(@"Drive, In") accessibilityValue] description] isEqual:@"Connected"],"VoiceOver does not hear that it is connected");
    printf("VoiceOver: joins two dots, says Connected.\n");

    // The window closes and opens again: everything is where the host has it.
    drag(middle(@"Echo"),there);
    NEED(V->remove(view)==OK,"the window does not close");
    V->release(view);[child release];
    view=c->view(edit,"editor");
    NEED(view && V->attach(view,box,"NSView")==OK && box.subviews.count==1,"the window does not open again");
    child=[box.subviews.firstObject retain];tick();
    NSPoint again=middle(@"Echo");
    NEED(fabs(again.x-there.x)<.5 && fabs(again.y-there.y)<.5,"the box is not where it was when the window closed");
    NEED(V->remove(view)==OK,"the window does not close again");
    V->release(view);c->handler(edit,NULL);c->term(edit);c->release(edit);
    printf("closed and opened again: the box lies where it was.\n");
    return 0;
}}
