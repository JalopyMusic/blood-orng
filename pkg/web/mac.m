// WebKit delivers navigation decisions, rule compilation and script replies
// as Objective-C blocks. Only this optional companion imports WebKit.
#import <WebKit/WebKit.h>
#import <dlfcn.h>
typedef int32_t (*Call)(void *,int32_t,int32_t,double,void *);
typedef struct {
    uint32_t bytes; int32_t steps; double value,start; int32_t enabled,toggle;
    unichar name[128],text[160];
} Control;
_Static_assert(sizeof(Control)==608,"Control layout");
static NSString *const home=@"owb://bundle/index.html";
static NSString *const rule=@"[{\"trigger\":{\"url-filter\":\".*\"},\"action\":{\"type\":\"block\"}},"
    "{\"trigger\":{\"url-filter\":\"^owb://bundle/\"},\"action\":{\"type\":\"ignore-previous-rules\"}}]";
static NSString *const policy=@"<!doctype html><meta charset=utf-8><meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
    "script-src owb:; style-src owb: 'unsafe-inline'; img-src data:; connect-src 'none'; frame-src 'none'; worker-src 'none'; "
    "base-uri 'none'; form-action 'none'; object-src 'none'\"><meta http-equiv=\"x-dns-prefetch-control\" content=\"off\">";
static NSString *words(unichar *s){
    NSUInteger n=0;
    while(s[n])n++;
    return [NSString stringWithCharacters:s length:n];
}
@interface Page : NSObject <WKNavigationDelegate,WKURLSchemeHandler,WKScriptMessageHandler,WKUIDelegate> {
    __weak NSView *native;
    WKWebView *browser;
    void *view;
    Call call;
    NSTimer *timer;
    unsigned ticksLeft, untilProbe;
    NSDictionary *previous, *files;
    BOOL active,waiting,subscribed,started,keyboard;
    id monitor;
    NSTextField *reason;
}
@end
@implementation Page
- (void)stop {
    [timer invalidate]; timer=nil;
    if(monitor){[NSEvent removeMonitor:monitor];monitor=nil;}
    browser.navigationDelegate=nil;browser.UIDelegate=nil;
    [browser.configuration.userContentController removeScriptMessageHandlerForName:@"owb"];
    [browser stopLoading];[browser removeFromSuperview];browser=nil;
    if(active){native.hidden=NO;active=NO;}
    [reason removeFromSuperview];reason=nil;
}
- (void)close { view=NULL;[self stop]; }
- (void)fail {
    if(!view)return;
    if(active){call(view,6,0,0,NULL);if(!view)return;call(view,7,0,0,NULL);}
    [self stop];
    if(!view)return;
    reason=[NSTextField labelWithString:@"Page unavailable. Using native controls."];
    [reason sizeToFit];[native addSubview:reason];
    [reason performSelector:@selector(removeFromSuperview) withObject:nil afterDelay:4];
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)sender { if(browser==sender)[self fail]; }
- (void)webView:(WKWebView *)w didFailProvisionalNavigation:(WKNavigation *)n withError:(NSError *)e {if(!active)[self fail];}
- (void)webView:(WKWebView *)w didFailNavigation:(WKNavigation *)n withError:(NSError *)e {if(!active)[self fail];}
- (void)webView:(WKWebView *)w decidePolicyForNavigationAction:(WKNavigationAction *)a decisionHandler:(void (^)(WKNavigationActionPolicy))answer {
    BOOL allow=!started && w==browser && a.targetFrame.mainFrame && [a.request.URL.absoluteString isEqual:home] && !a.shouldPerformDownload;
    if(allow)started=YES;
    answer(allow?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView *)w runOpenPanelWithParameters:(WKOpenPanelParameters *)p initiatedByFrame:(WKFrameInfo *)f completionHandler:(void (^)(NSArray<NSURL *> *))answer {answer(nil);}
- (void)webView:(WKWebView *)w requestMediaCapturePermissionForOrigin:(WKSecurityOrigin *)o initiatedByFrame:(WKFrameInfo *)f type:(WKMediaCaptureType)t decisionHandler:(void (^)(WKPermissionDecision))answer {answer(WKPermissionDecisionDeny);}
- (void)webView:(WKWebView *)w stopURLSchemeTask:(id<WKURLSchemeTask>)t {}
- (void)webView:(WKWebView *)w startURLSchemeTask:(id<WKURLSchemeTask>)t {
    NSURL *url=t.request.URL;
    NSData *data=files[url.absoluteString];
    if(!data || w!=browser || ![t.request.HTTPMethod isEqual:@"GET"]){
        [t didFailWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNoPermissionsToReadFile userInfo:nil]];return;
    }
    NSString *type=[url.absoluteString isEqual:home]?@"text/html":[url.pathExtension isEqual:@"js"]?@"text/javascript":@"text/css";
    [t didReceiveResponse:[[NSURLResponse alloc]initWithURL:url MIMEType:type expectedContentLength:data.length textEncodingName:@"utf-8"]];
    [t didReceiveData:data];[t didFinish];
}
- (void)publish {
    if(!view || waiting || !subscribed || !browser)return;
    NSMutableArray *controls=[NSMutableArray array], *meters=[NSMutableArray array];
    for(int i=0;i<32;i++){
        Control c={.bytes=sizeof c};
        if(!call(view,4,i,0,&c))break;
        [controls addObject:@{@"index":@(i),@"name":words(c.name),@"value":@(c.value),@"start":@(c.start),
            @"text":words(c.text),@"steps":@(c.steps),@"enabled":@(c.enabled!=0),@"switch":@(c.toggle!=0)}];
    }
    if(!controls.count || !view)return;
    double levels[32]={0};
    int n=call(view,5,0,0,levels);
    for(int j=0;j<n && j<32;j++)[meters addObject:@(levels[j])];
    if(!view)return;
    browser.frame=native.frame;
    NSDictionary *frame=@{@"controls":controls,@"meters":meters,@"width":@(native.bounds.size.width),
        @"height":@(native.bounds.size.height),@"scale":@(native.window.backingScaleFactor ?: NSScreen.mainScreen.backingScaleFactor ?: 1)};
    BOOL same=[frame isEqual:previous];
    if(same && untilProbe)return;
    waiting=YES;previous=frame;
    untilProbe=60;
    if(active)ticksLeft=150;
    __weak Page *owner=self;
    [browser callAsyncJavaScript:(same ? @"return true" : @"return window.owbState(frame)") arguments:(same ? @{} : @{@"frame":frame}) inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:^(id result,NSError *error){ (void)result;
        Page *p=owner;if(!p || !p->browser)return;
        p->waiting=NO;
        if(error){[p fail];return;}
        if(!p->active){
            if(!p->call(p->view,7,1,0,NULL)){p->ticksLeft=450;p->previous=nil;return;}
            p->active=YES;p->native.hidden=YES;p->browser.hidden=NO;
        }
    }];
}
- (void)tick {
    if(!view)return;
    // Count turns of the UI loop. A sleeping computer or a modal host
    // cannot deliver the browser's reply and must not exhaust its time.
    if(untilProbe)untilProbe--;
    if((!active || waiting) && !--ticksLeft){[self fail];return;}
    if(active && (!native.superview || browser.superview!=native.superview)){[self fail];return;}
    if(!active || !native.superview.isHiddenOrHasHiddenAncestor)[self publish];
}
- (void)userContentController:(WKUserContentController *)u didReceiveScriptMessage:(WKScriptMessage *)m {
    // performEdit may synchronously detach us and release the handler.
    __attribute__((objc_precise_lifetime)) Page *keep=self;
    (void)keep;
    if(!view || browser!=m.webView || !m.frameInfo.mainFrame || ![m.frameInfo.request.URL.absoluteString isEqual:home])return;
    NSArray *a=m.body;
    if(![a isKindOfClass:NSArray.class] || a.count!=4)return;
    for(id x in a)if(![x isKindOfClass:NSNumber.class] || CFGetTypeID((__bridge CFTypeRef)x)==CFBooleanGetTypeID() || !isfinite([x doubleValue]))return;
    double serial=[a[0] doubleValue],op=[a[1] doubleValue],i=[a[2] doubleValue],value=[a[3] doubleValue];
    if(serial<1 || serial>INT32_MAX || serial!=floor(serial) || op<0 || (op>3 && op!=8) || op!=floor(op) ||
       i<0 || i>=(op==8?128:32) || i!=floor(i) || value<0 || value>1 || (op!=2 && op!=8 && value!=0))return;
    BOOL ok;
    if(!op){ok=!subscribed && !i;if(ok)subscribed=YES;}
    else ok=active && call(view,op,i,value,NULL)==1;
    if(!browser)return;
    if(op && !ok)previous=nil;
    [browser callAsyncJavaScript:@"window.owbReply(serial,ok)" arguments:@{@"serial":a[0],@"ok":@(ok)} inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];
    if(!op || op==3 || !ok)[self publish];
}
- (void)install:(WKContentRuleList *)rules {
    if(!view || !timer)return;
    if(!rules || !native.superview){[self fail];return;}
    WKWebViewConfiguration *cfg=[WKWebViewConfiguration new];
    cfg.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    cfg.preferences.javaScriptCanOpenWindowsAutomatically=NO;
    [cfg setURLSchemeHandler:self forURLScheme:@"owb"];
    [cfg.userContentController addContentRuleList:rules];
    [cfg.userContentController addScriptMessageHandler:self name:@"owb"];
    NSString *guard=@"Object.defineProperty(navigator,'sendBeacon',{value:()=>false});for(const k of ['RTCPeerConnection','webkitRTCPeerConnection','WebTransport','WebSocket','Worker','SharedWorker','open'])Object.defineProperty(window,k,{value:undefined,writable:false,configurable:false});"
        "window.addEventListener('click',e=>{if(e.composedPath().some(n=>n.localName==='a'||n.localName==='area'))e.preventDefault()},true);";
    [cfg.userContentController addUserScript:[[WKUserScript alloc]initWithSource:guard injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:NO]];
    browser=[[WKWebView alloc]initWithFrame:native.frame configuration:cfg];
    browser.hidden=YES;browser.navigationDelegate=self;browser.UIDelegate=self;
    [native.superview addSubview:browser];
    __weak Page *owner=self;
    monitor=[NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskKeyDown|NSEventMaskKeyUp|NSEventMaskLeftMouseDown) handler:^NSEvent *(NSEvent *e){
        Page *p=owner;
        if(!p || !p->active || !e.window || e.window!=p->browser.window)return e;
        if(e.type==NSEventTypeLeftMouseDown){p->keyboard=NO;return e;}
        NSView *f=(NSView *)e.window.firstResponder;
        if(![f isKindOfClass:NSView.class] || ![f isDescendantOf:p->browser])return e;
        if(e.keyCode==48)p->keyboard=YES;
        if(e.keyCode==48 || ((e.keyCode>=123 && e.keyCode<=126) && !(e.modifierFlags & NSEventModifierFlagCommand)) ||
           (p->keyboard && (e.keyCode==49 || e.keyCode==36)))return e;
        if(e.type==NSEventTypeKeyDown)[p->native.superview keyDown:e];else [p->native.superview keyUp:e];
        return nil;
    }];
    [browser loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:home]]];
}
- (void)start:(NSView *)parent view:(void *)v call:(Call)f path:(NSString *)dir {
    native=parent;call=f;view=v;
    NSMutableDictionary *assets=[NSMutableDictionary dictionary];
    for(NSString *file in @[@"index.html",@"main.js",@"main.css",@"bridge.js"]){
        NSString *path=[dir stringByAppendingPathComponent:file];
        if(![[[NSFileManager defaultManager]attributesOfItemAtPath:path error:nil].fileType isEqual:NSFileTypeRegular]){[self fail];return;}
        NSData *data=[NSData dataWithContentsOfFile:path];
        if(!data){[self fail];return;}
        if([file isEqual:@"index.html"]){
            NSMutableData *body=[[policy dataUsingEncoding:NSUTF8StringEncoding]mutableCopy];
            [body appendData:data];data=body;
        }
        assets[[@"owb://bundle/" stringByAppendingString:file]]=data;
    }
    files=assets;
    ticksLeft=450;
    timer=[NSTimer timerWithTimeInterval:1./30 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
    // One immutable list for this companion. A view cancelled in the
    // meantime must never acquire a browser from a late completion.
    static WKContentRuleList *compiled;
    static NSHashTable<Page *> *pending;
    __weak Page *owner=self;
    if(compiled){dispatch_async(dispatch_get_main_queue(),^{[owner install:compiled];});return;}
    if(pending){[pending addObject:self];return;}
    pending=[NSHashTable weakObjectsHashTable];
    [pending addObject:self];
    [WKContentRuleListStore.defaultStore compileContentRuleListForIdentifier:@"owb-local-v1" encodedContentRuleList:rule completionHandler:^(WKContentRuleList *r,NSError *e){
        NSArray *waitingPages=pending.allObjects;
        pending=nil;
        compiled=e ? nil : r;
        for(Page *p in waitingPages)[p install:compiled];
    }];
}
@end
__attribute__((visibility("default"))) void *owb_open(void *parent,void *view,Call call){
    Dl_info info;
    if(!parent || !view || !call || ![NSThread isMainThread] || !dladdr(owb_open,&info))return NULL;
    NSString *dir=[@(info.dli_fname).stringByDeletingLastPathComponent.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"Resources/web"];
    Page *page=[Page new];
    [page start:(__bridge NSView *)parent view:view call:call path:dir];
    return (__bridge_retained void *)page;
}
__attribute__((visibility("default"))) void owb_close(void *handle){
    Page *p=(__bridge_transfer Page *)handle;
    [p close];
}
