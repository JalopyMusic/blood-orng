// Uses the dialog as a window does, and answers it without a person. Needs a
// desktop, and puts panels on it: run it in a guest. Argument: the built library.
// It picks a file with the keys a person would use, and needs the right to press them.
#import <AppKit/AppKit.h>
#import <dlfcn.h>
static uint64_t (*ask)(const uint8_t *,size_t,const uint8_t *,size_t);
static int64_t (*answer)(uint64_t,uint8_t *,size_t);
static void (*forget)(uint64_t);
static uint8_t room[131072];
static int bad;
#define CHECK(x) do { if(!(x)){printf("NO line %d: %s\n",__LINE__,#x);bad++;} } while(0)
static void run(double seconds) {
    NSDate *end=[NSDate dateWithTimeIntervalSinceNow:seconds];
    while(end.timeIntervalSinceNow>0)@autoreleasepool {
        NSEvent *e=[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.02] inMode:NSDefaultRunLoopMode dequeue:YES];
        if(e)[NSApp sendEvent:e];
    }
}
static NSOpenPanel *shown(void) {
    for(NSWindow *w in NSApp.windows)if([w isKindOfClass:NSOpenPanel.class] && w.visible)return (NSOpenPanel *)w;
    return nil;
}
static uint64_t open_one(void) { return ask((const uint8_t *)"Open a sound",12,(const uint8_t *)"wav aif",7); }
static int64_t wait_for(uint64_t t) {
    int64_t n=0;
    for(int i=0;i<100 && !(n=answer(t,room,sizeof room));i++)run(0.05);
    return n;
}
static void press(CGKeyCode key,CGEventFlags with) {
    for(int down=1;down>=0;down--) {
        CGEventRef e=CGEventCreateKeyboardEvent(NULL,key,down);
        CGEventSetFlags(e,with);CGEventPost(kCGHIDEventTap,e);CFRelease(e);run(0.1);
    }
}
static void type(NSString *text) {
    for(NSUInteger i=0;i<text.length;i++) {
        unichar one=[text characterAtIndex:i];
        for(int down=1;down>=0;down--) {
            CGEventRef e=CGEventCreateKeyboardEvent(NULL,0,down);
            CGEventSetFlags(e,0);CGEventKeyboardSetUnicodeString(e,1,&one);CGEventPost(kCGHIDEventTap,e);CFRelease(e);run(0.02);
        }
    }
}
static void *image;
static void load(const char *path) {
    image=dlopen(path,RTLD_NOW|RTLD_LOCAL);
    if(!image){printf("%s\n",dlerror());exit(2);}
    ask=dlsym(image,"ofl_ask");answer=dlsym(image,"ofl_answer");forget=dlsym(image,"ofl_forget");
}
int main(int c,char **v) { @autoreleasepool {
    if(c!=2)return 2;
    setvbuf(stdout,NULL,_IONBF,0);
    [NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];[NSApp activateIgnoringOtherApps:YES];
    load(v[1]);

    CFAbsoluteTime before=CFAbsoluteTimeGetCurrent();
    uint64_t one=open_one();
    printf("ask came back after %.0f ms\n",1000*(CFAbsoluteTimeGetCurrent()-before));
    CHECK(one);CHECK(answer(one,room,sizeof room)==0);CHECK(!open_one());run(1.5);
    CHECK(shown());CHECK(answer(one,room,sizeof room)==0);CHECK(answer(one+1,room,sizeof room)==-1);
    [shown() cancel:nil];
    CHECK(wait_for(one)==-1);CHECK(answer(one,room,sizeof room)==-1);run(0.5);CHECK(!shown());puts("cancel");

    // A name with an accent, an ideograph and a space.
    NSString *name=[NSTemporaryDirectory() stringByAppendingPathComponent:@"Größe 音 a.wav"];
    CHECK([[NSData dataWithBytes:"RIFF" length:4] writeToFile:name atomically:YES]);
    uint64_t two=open_one();CHECK(two && two!=one);run(1.5);CHECK(shown());
    if(!CGPreflightPostEventAccess())puts("this program may not press keys, so no file can be picked");
    // Go to folder, the whole path, Return for the place, Return for Open.
    press(5,kCGEventFlagMaskCommand|kCGEventFlagMaskShift);run(1.5);
    type(name);run(1.5); // no Cmd+V: that needs an Edit menu, which this program has not
    press(36,0);run(1.5);
    int64_t n=answer(two,room,sizeof room);
    if(!n){press(36,0);n=wait_for(two);}
    CHECK(n>0);
    if(n>0)printf("picked %.*s\n",(int)n,room);
    else forget(two);
    if(n>0){NSString *got=[[NSString alloc] initWithBytes:room length:(NSUInteger)n encoding:NSUTF8StringEncoding];
        CHECK([got.lastPathComponent.precomposedStringWithCanonicalMapping isEqual:name.lastPathComponent.precomposedStringWithCanonicalMapping]);
        CHECK([[NSData dataWithContentsOfFile:got] length]==4);}
    run(0.5);

    uint64_t three=open_one();CHECK(three);run(1);CHECK(shown());
    forget(three);run(1);CHECK(!shown());CHECK(answer(three,room,sizeof room)==-1);forget(three);
    uint64_t four=open_one();CHECK(four);forget(four);run(1);CHECK(!shown());puts("forget, also at once");

    // The host takes the window away while the panel is open, and the plug-in right after it. Later it loads it again.
    uint64_t five=open_one();CHECK(five);run(1);CHECK(shown());
    forget(five);dlclose(image);run(1);CHECK(!shown());
    load(v[1]);
    uint64_t six=open_one();CHECK(six);run(1);CHECK(shown());
    [shown() cancel:nil];CHECK(wait_for(six)==-1);run(0.5);CHECK(!shown());puts("window closed, unloaded, loaded again");

    // A window that broke its duty and never called forget. The panel stays, but nothing may crash when the person answers.
    CHECK(open_one());run(1);dlclose(image);
    NSOpenPanel *p=shown();CHECK(p);[p cancel:nil];run(1);CHECK(!shown());puts("without forget: no crash");
    puts(bad?"RED":"YES");return bad?1:0;
} }
