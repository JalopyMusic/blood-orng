// One panel, to open or to save. AppKit hands its answer to a block, and Blood has no block
// that outlives the plug-in, so these functions are here.
// No class is defined: two plug-ins in one host would fight over its name.
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h> // only its header: AppKit brings the class along
#import <dlfcn.h>
#if __has_feature(objc_arc)
#error "This file counts references by hand."
#endif

enum { WAITING, CANCELLED, PICKED };
// The main thread alone touches these. `now` is 0 when no dialog is open.
static uint64_t last,now;
static int state;
static NSSavePanel *panel; // an open panel is one too
static NSData *path;

// The block below lives in this image. It may run after the host has let go of
// the plug-in, so the image stays loaded from the first dialog on.
static BOOL stay(void) {
    static BOOL stays;
    Dl_info here;
    if(!stays && dladdr((const void *)stay,&here) && here.dli_fname)
        stays=dlopen(here.dli_fname,RTLD_LAZY|RTLD_NOLOAD|RTLD_NODELETE)!=NULL;
    return stays;
}

static void clear(void) {
    now=0;
    [path release];path=nil;
    [panel release];panel=nil;
}

static NSString *text(const uint8_t *s,size_t n) {
    return [[[NSString alloc] initWithBytes:n?(const void *)s:"" length:n encoding:NSUTF8StringEncoding] autorelease];
}

static NSArray<UTType *> *types(NSString *list) {
    NSMutableArray<UTType *> *all=[NSMutableArray array];
    for(NSString *one in [list componentsSeparatedByString:@" "]) {
        UTType *type=one.length?[NSClassFromString(@"UTType") typeWithFilenameExtension:one]:nil;
        if(type)[all addObject:type];
    }
    return all;
}

static uint64_t begin(NSSavePanel *p,NSString *words) {
    p.message=words;
    // Hosts float the windows of plug-ins above their own. The panel belongs above both.
    p.level=NSModalPanelWindowLevel;
    uint64_t mine=++last;
    now=mine;state=WAITING;panel=[p retain];
    [p beginWithCompletionHandler:^(NSModalResponse what) {
        if(now!=mine)return; // forgotten
        NSURL *url=what==NSModalResponseOK?panel.URL:nil;
        const char *file=url.isFileURL?url.fileSystemRepresentation:NULL;
        if(file)path=[[NSData alloc] initWithBytes:file length:strlen(file)];
        state=path.length?PICKED:CANCELLED;
    }];
    return mine;
}

uint64_t ofl_ask(const uint8_t *title,size_t n,const uint8_t *kinds,size_t m) {
    if(![NSThread isMainThread] || now || !stay())return 0;
    @autoreleasepool {
        NSString *words=text(title,n),*list=text(kinds,m);
        if(!words || !list)return 0;
        NSOpenPanel *p=[NSOpenPanel openPanel];
        if(!p)return 0;
        p.canChooseFiles=YES;p.canChooseDirectories=NO;p.allowsMultipleSelection=NO;
        p.resolvesAliases=YES;
        NSArray<UTType *> *only=types(list);
        if(only.count)p.allowedContentTypes=only;
        return begin(p,words);
    }
}

uint64_t ofl_save(const uint8_t *title,size_t n,const uint8_t *name,size_t k,const uint8_t *kind,size_t m,const uint8_t *folder,size_t f) {
    if(![NSThread isMainThread] || now || !stay())return 0;
    @autoreleasepool {
        NSString *words=text(title,n),*file=text(name,k),*ending=text(kind,m),*where=text(folder,f);
        NSArray<UTType *> *only=ending?types(ending):nil;
        if(!words || !file || !only.count)return 0;
        NSSavePanel *p=[NSSavePanel savePanel];
        if(!p)return 0;
        // With one type and no other allowed, the panel puts the ending there itself.
        p.allowedContentTypes=only;p.allowsOtherFileTypes=NO;p.extensionHidden=NO;p.canCreateDirectories=YES;
        BOOL is=NO;
        if(where.absolutePath && [NSFileManager.defaultManager fileExistsAtPath:where isDirectory:&is] && is)p.directoryURL=[NSURL fileURLWithPath:where isDirectory:YES];
        if(file.length)p.nameFieldStringValue=[file stringByAppendingFormat:@".%@",ending];
        return begin(p,words);
    }
}

int64_t ofl_answer(uint64_t ticket,uint8_t *to,size_t room) {
    if(![NSThread isMainThread] || !ticket || ticket!=now)return -1;
    if(state==WAITING)return 0;
    int64_t n=-1;
    if(state==PICKED && path.length<=room){n=(int64_t)path.length;memcpy(to,path.bytes,path.length);}
    @autoreleasepool { clear(); }
    return n;
}

void ofl_forget(uint64_t ticket) {
    if(![NSThread isMainThread] || !ticket || ticket!=now)return;
    @autoreleasepool {
        NSSavePanel *p=[[panel retain] autorelease];
        BOOL open=state==WAITING;
        clear(); // first, so that the block finds its ticket gone
        if(open)[p cancel:nil];
    }
}
