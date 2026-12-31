// Uses the dialog as a window does, and answers it without a person. Needs a
// desktop, and puts panels on it: run it in a guest. Argument: the built library.
// It picks a file with the keys a person would use, and needs the right to press them.
#import <AppKit/AppKit.h>
#import <dlfcn.h>
static uint64_t (*ask)(const uint8_t *,size_t,const uint8_t *,size_t);
static uint64_t (*save)(const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t);
static int64_t (*answer)(uint64_t,uint8_t *,size_t);
static void (*forget)(uint64_t);
static uint8_t room[131072];
static int bad;
#define CHECK(x) do { if(!(x)){printf("NO line %d: %s\n",__LINE__,#x);bad++;} } while(0)
// For what the test writes or removes: it goes on only with a file of its own.
#define MUST(x) do { if(!(x)){printf("NO line %d: %s, stopped here\nRED\n",__LINE__,#x);exit(1);} } while(0)
static BOOL make(NSString *file,const char *text) { return [[NSData dataWithBytes:text length:strlen(text)] writeToFile:file options:NSDataWritingWithoutOverwriting error:nil]; }
static void run(double seconds) {
    NSDate *end=[NSDate dateWithTimeIntervalSinceNow:seconds];
    while(end.timeIntervalSinceNow>0)@autoreleasepool {
        NSEvent *e=[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.02] inMode:NSDefaultRunLoopMode dequeue:YES];
        if(e)[NSApp sendEvent:e];
    }
}
static NSSavePanel *shown(void) { // an open panel is one too
    for(NSWindow *w in NSApp.windows)if([w isKindOfClass:NSSavePanel.class] && w.visible)return (NSSavePanel *)w;
    return nil;
}
static uint64_t open_one(void) { return ask((const uint8_t *)"Open a sound",12,(const uint8_t *)"wav aif",7); }
static uint64_t save_in(const char *name,NSString *folder) { return save((const uint8_t *)"Save the beat",13,(const uint8_t *)name,strlen(name),(const uint8_t *)"wav",3,(const uint8_t *)folder.UTF8String,strlen(folder.UTF8String)); }
static uint64_t save_one(const char *name) { return save_in(name,@""); }
static NSString *got(int64_t n) { return n>0?[[NSString alloc] initWithBytes:room length:(NSUInteger)n encoding:NSUTF8StringEncoding].precomposedStringWithCanonicalMapping:nil; }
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
    ask=dlsym(image,"ofl_ask");save=dlsym(image,"ofl_save");answer=dlsym(image,"ofl_answer");forget=dlsym(image,"ofl_forget");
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

    uint64_t three=open_one();CHECK(three);run(1);CHECK(shown());
    forget(three);run(1);CHECK(!shown());CHECK(answer(three,room,sizeof room)==-1);forget(three);
    uint64_t four=open_one();CHECK(four);forget(four);run(1);CHECK(!shown());puts("forget, also at once");

    // The host takes the window away while the panel is open, and the plug-in right after it. Later it loads it again.
    uint64_t five=open_one();CHECK(five);run(1);CHECK(shown());
    forget(five);dlclose(image);run(1);CHECK(!shown());
    load(v[1]);
    uint64_t six=open_one();CHECK(six);run(1);CHECK(shown());
    [shown() cancel:nil];CHECK(wait_for(six)==-1);run(0.5);CHECK(!shown());puts("window closed, unloaded, loaded again");

    // Saving. The panel comes up in the folder of the last one, and Return takes the name that stands there.
    uint64_t s=save_one("Größe 音");CHECK(s);CHECK(!open_one());CHECK(!save_one("b"));run(1.5);CHECK(shown());CHECK(answer(s,room,sizeof room)==0);
    [shown() cancel:nil];CHECK(wait_for(s)==-1);run(0.5);CHECK(!shown());puts("save: cancel");
    NSString *mark=NSUUID.UUID.UUIDString,*full=[@"Größe 音 " stringByAppendingString:mark];
    s=save_one(full.UTF8String);run(1.5);CHECK(shown());press(36,0);
    int64_t n=wait_for(s);NSString *beat=got(n);if(n<=0)forget(s);
    MUST([beat.lastPathComponent isEqual:[full stringByAppendingString:@".wav"].precomposedStringWithCanonicalMapping]);
    MUST(![NSFileManager.defaultManager fileExistsAtPath:beat]); // the plug-in writes, not the dialog
    run(0.5);CHECK(!shown());printf("save: %s\n",beat.UTF8String);
    // It begins in the folder that the plug-in names. A folder that is not there, or is a file, or is no whole path, changes nothing.
    NSString *home=[beat stringByDeletingLastPathComponent],*own=[home stringByAppendingPathComponent:[@"Größe 音 folder " stringByAppendingString:mark]];
    MUST([NSFileManager.defaultManager createDirectoryAtPath:own withIntermediateDirectories:NO attributes:nil error:nil]);
    s=save_in("in it",own);run(1.5);CHECK(shown());press(36,0);n=wait_for(s);if(n<=0)forget(s);
    CHECK([got(n) isEqual:[own stringByAppendingPathComponent:@"in it.wav"].precomposedStringWithCanonicalMapping]);
    if(n>0)printf("save: begins in %s\n",got(n).UTF8String);
    MUST(rmdir(own.fileSystemRepresentation)==0); // empty: the dialog wrote nothing
    NSString *file=[own stringByAppendingString:@".txt"];MUST(make(file,"old"));
    for(NSString *no in @[own,file,@"Music"]) {
        s=save_in("in it",no);CHECK(s);run(1.5);CHECK(shown());[shown() cancel:nil];CHECK(wait_for(s)==-1);run(0.5);CHECK(!shown());
    }
    [NSFileManager.defaultManager removeItemAtPath:file error:nil];puts("save: a folder that is none");
    s=save_in("back",home);run(1.5);press(36,0);n=wait_for(s);if(n<=0)forget(s); // the tests below begin where this one ended
    CHECK([got(n) isEqual:[home stringByAppendingPathComponent:@"back.wav"].precomposedStringWithCanonicalMapping]);run(0.5);
    // Another ending: whatever the panel says to it, only a .wav may come back.
    s=save_one("x");run(1.5);press(0,kCGEventFlagMaskCommand);type(@"other.mp3");run(0.5);press(36,0);run(1.5);
    n=answer(s,room,sizeof room);
    if(!n){puts("save: the panel asks about another ending");press(36,0);n=wait_for(s);}
    CHECK(n<=0 || [got(n).pathExtension isEqual:@"wav"]);
    if(n>0)printf("save: other.mp3 became %s\n",got(n).lastPathComponent.UTF8String);
    else {puts("save: other.mp3 was not taken");forget(s);}
    run(1);CHECK(!shown());
    // The same kind has more than one ending on a Mac. What comes back is written down here, not judged: on macOS 15 it is same.wave.wav.
    s=save_one("x");run(1.5);press(0,kCGEventFlagMaskCommand);type(@"same.wave");run(0.5);press(36,0);run(1.5);
    n=answer(s,room,sizeof room);
    if(n>0)printf("save: same.wave became %s\n",got(n).lastPathComponent.UTF8String);
    else {puts("save: same.wave was not taken");forget(s);}
    run(1);CHECK(!shown());
    // A file of that name: the system asks. The window closes in the middle of it.
    MUST(make(beat,"old"));
    s=save_one(full.UTF8String);run(1.5);press(36,0);run(1.5);
    CHECK(answer(s,room,sizeof room)==0);CHECK(shown());
    forget(s);run(1.5);CHECK(!shown());CHECK(answer(s,room,sizeof room)==-1);CHECK([[NSData dataWithContentsOfFile:beat] length]==3);puts("save: forget while it asks whether to replace");
    s=open_one();CHECK(s);run(1);CHECK(shown());forget(s);run(0.5);CHECK(!shown());puts("save: another dialog opens after it");
    [NSFileManager.defaultManager removeItemAtPath:beat error:nil];

    // Picking a file. The panel comes up in the folder where the last one saved. There the first letter
    // chooses the file and Return opens it. The name has an accent, an ideograph and a space.
    if(!CGPreflightPostEventAccess())puts("this program may not press keys, so no file can be picked");
    NSString *name=[[beat stringByDeletingLastPathComponent] stringByAppendingPathComponent:[NSString stringWithFormat:@"k Größe 音 %@.wav",mark]];
    MUST(make(name,"RIFF"));
    uint64_t two=open_one();CHECK(two && two!=one);run(2);CHECK(shown());
    press(40,0);run(1);press(36,0);
    n=wait_for(two);CHECK(n>0);if(n<=0)forget(two);
    CHECK([got(n).lastPathComponent isEqual:name.lastPathComponent.precomposedStringWithCanonicalMapping]);
    CHECK(n>0 && [[NSData dataWithContentsOfFile:got(n)] length]==4);
    if(n>0)printf("picked %s\n",got(n).UTF8String);
    [NSFileManager.defaultManager removeItemAtPath:name error:nil];run(0.5);

    // A window that broke its duty and never called forget. The panel stays, but nothing may crash when the person answers.
    CHECK(open_one());run(1);dlclose(image);
    NSSavePanel *p=shown();CHECK(p);[p cancel:nil];run(1);CHECK(!shown());puts("without forget: no crash");
    puts(bad?"RED":"YES");return bad?1:0;
} }
