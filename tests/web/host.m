// Test host for the finished VST3. No NSWindow, device or DAW.
// Reuse the native test's actual handler, factory and controller declarations.
#import <WebKit/WebKit.h>
#import <mach/mach.h>
#import <stdatomic.h>
#define main test_native_knobs
#include "../window/knobs.m"
#undef main
#undef Component
// A host can pump messages from inside performEdit. Model a browser exit
// right there, while the Blood controller is still calling the handler.
static WKWebView *lose;
static I inside(void *obj,U id,double x){
    I rc=perform(obj,id,x);
    if(lose){
        WKWebView *w=[lose retain];lose=nil;
        [w.navigationDelegate webViewWebContentProcessDidTerminate:w];
        [w release];
    }
    return rc;
}
static const EditHandler interactive={query,ref,ref,begin,inside,end,restart};
static double now(void){return NSProcessInfo.processInfo.systemUptime;}
static void pump(double sec) {
    double until=now()+sec;
    do @autoreleasepool {
        [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
    } while(now()<until);
}
static id js(WKWebView *web,NSString *script,NSDictionary *args){
    __block id answer=nil;__block BOOL done=false;
    [web callAsyncJavaScript:script arguments:args inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:^(id x,NSError *e){
        if(e)NSLog(@"script failed %@",e);
        answer=[x retain];done=true;
    }];
    double limit=now()+10;
    while(!done && now()<limit)pump(.01);
    return [answer autorelease];
}
static WKWebView *ready(NSView *box){
    double limit=now()+20;
    while(now()<limit){
        if(box.subviews.count==2 && [box.subviews.lastObject isKindOfClass:WKWebView.class] &&
           !box.subviews.lastObject.hidden && box.subviews.firstObject.hidden)return (WKWebView *)box.subviews.lastObject;
        pump(.01);
    }
    NSLog(@"no page, box %@",box.subviews);return nil;
}
static double mib(void) {
    task_vm_info_data_t info;mach_msg_type_number_t n=TASK_VM_INFO_COUNT;
    if(task_info(mach_task_self(),TASK_VM_INFO,(task_info_t)&info,&n)!=KERN_SUCCESS)return -1;
    return info.phys_footprint/1048576.;
}
static void *processor;
static atomic_bool playing;
static atomic_uint blocks;
static uint64_t process_ns;
static void *audio_thread(void *arg){
    (void)arg;
    float a[64],b[64],lo[64]={0},hi[64]={0};
    for(int i=0;i<64;i++){a[i]=.375;b[i]=-.25;}
    float *in[]={a,b},*out[]={lo,hi};
    Audio input={2,0,{in}},output={2,0,{out}};
    Block d={0,0,64,1,1,&input,&output,NULL,NULL,NULL,NULL,NULL};
    double due=now();
    while(atomic_load(&playing)){
        uint64_t t=clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
        if(VT(Processor,processor)->process(processor,&d)!=OK || lo[63]!=a[63] || hi[63]!=b[63])abort();
        process_ns+=clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID)-t;
        atomic_fetch_add(&blocks,1);
        due+=64./48000.;
        double wait=due-now();
        if(wait>0)usleep((useconds_t)(wait*1e6));
    }
    return NULL;
}
static void cost(const char *mode){
    atomic_store(&blocks,0);process_ns=0;
    pthread_t thread;
    clock_t start=clock();double wall=now();
    atomic_store(&playing,true);pthread_create(&thread,NULL,audio_thread,NULL);
    pump(3);
    atomic_store(&playing,false);pthread_join(thread,NULL);
    unsigned n=atomic_load(&blocks);
    printf("%s %u blocks, audio %.3f us/block, host %.2f%% of one core\n",mode,n,process_ns/1e3/n,
        100.*(clock()-start)/CLOCKS_PER_SEC/(now()-wall));
    if(n<100)abort();
}
static int memory(void *f,int n){
    const char *name="memory";
    void *objects[32],*views[32];NSView *boxes[32];
    const EditHandler *handler=&interactive;
    PlugClass info;
    CHECK(n>=1 && n<=32 && VT(Factory,f)->get(f,1,&info)==OK);
    printf("open 0 host %.2f MiB\n",mib());fflush(stdout);
    for(int j=0;j<n;j++)@autoreleasepool{
        void *controller=NULL;
        CHECK(VT(Factory,f)->create(f,info.cid,controllerID,&controller)==OK);
        const Controller *cc=VT(Controller,controller);
        CHECK(cc->init(controller,NULL)==OK && cc->handler(controller,&handler)==OK);
        objects[j]=controller;
        NSView *box=boxes[j]=[[NSView alloc]initWithFrame:NSMakeRect(0,0,440,268)];
        double t=now();
        void *view=views[j]=cc->view(controller,"editor");
        CHECK(view && V->attach(view,box,"NSView")==OK);
        double attach=now()-t;
        CHECK(ready(box));
        printf("open %d attach %.2f ms ready %.2f ms host %.2f MiB\n",j+1,attach*1e3,(now()-t)*1e3,mib());fflush(stdout);
    }
    pump(1);
    for(int j=n-1;j>=0;j--){
        void *view=views[j],*obj=objects[j];const Controller *cc=VT(Controller,obj);
        CHECK(V->remove(view)==OK && V->release(view)==0 && !boxes[j].subviews.count);
        [boxes[j] release];
        CHECK(cc->handler(obj,NULL)==OK && cc->term(obj)==OK && cc->release(obj)==0);
    }
    pump(.5);printf("closed host %.2f MiB\n",mib());return 0;
}
static double playBlock(void){
    float left[64]={0},right[64]={0},*to[]={left,right};
    Audio output={2,0,{to}};
    Block d={0,0,64,0,1,NULL,&output,NULL,NULL,NULL,NULL,NULL};
    if(VT(Processor,processor)->process(processor,&d)!=OK)return -1;
    double peak=0;
    for(int i=0;i<64;i++){
        if(!isfinite(left[i]) || left[i]!=right[i])return -1;
        peak=fmax(peak,fabs(left[i]));
    }
    return peak;
}
// A release on an unused key fences all earlier page messages.
static bool pad(WKWebView *w,int index,NSString *phase){
    return [js(w,@"const b=document.querySelectorAll('#pads button')[index];"
                 "if(phase==='tap')b.click();else b.dispatchEvent(new PointerEvent(phase,{pointerId:5,button:0}));"
                 "return await orng.note(127,0)",@{@"index":@(index),@"phase":phase}) boolValue];
}
static int instrument(void *f,const char *name,void *view,NSView *box){
    CHECK(join(f));
    CHECK(VT(PlugComponent,sound)->query(sound,processorID,&processor)==OK);
    CHECK(VT(PlugComponent,sound)->activate(sound,1,0,0,1)==OK);
    CHECK(VT(PlugComponent,sound)->activate(sound,0,1,0,1)==OK);
    Setup setup={0,0,64,48000};
    CHECK(VT(Processor,processor)->setup(processor,&setup)==OK && VT(PlugComponent,sound)->active(sound,1)==OK);
    VT(Processor,processor)->start(processor,1);
    CHECK(playBlock()==0 && V->attach(view,box,"NSView")==OK);
    WKWebView *w=ready(box);CHECK(w);
    if(!strcmp(name,"gate")){
        BOOL positioned=[js(w,@"const pads=[...document.querySelectorAll('#pads button')];"
            "return pads.length===8 && pads.every((pad,i)=>{"
            "const x=279+i%2*108, y=28+Math.floor(i/2)*96;"
            "const r=pad.getBoundingClientRect();"
            "return r.left===x && r.top===y && document.elementFromPoint(x+50,y+44)===pad;})",@{}) boolValue];
        CHECK(positioned);
        CHECK([js(w,@"return !window.inlineRan",@{}) boolValue]);
        puts("Eight pads hit at their inline CSS positions, inline script blocked");
        CHECK(pad(w,0,@"pointerdown") && playBlock()>.1 && playBlock()>.1);
        CHECK(pad(w,0,@"pointerup") && playBlock()==0);
        puts("Press sounds, release ends it");
        CHECK(pad(w,0,@"pointerdown") && playBlock()>.1);
        CHECK(pad(w,0,@"pointercancel") && playBlock()==0);
        CHECK(pad(w,0,@"pointerdown") && playBlock()>.1);
        CHECK([box.subviews.firstObject resignFirstResponder] && playBlock()==0);
        puts("Native focus loss silenced the held page note");
        CHECK(pad(w,0,@"pointerup") && playBlock()==0);
        CHECK(pad(w,0,@"pointerdown") && playBlock()>.1);
        CHECK(V->remove(view)==OK);
        double afterClose=playBlock();
        CHECK(afterClose==0);
        puts("Closing the page with a key held leaves silence");
    }else{
        CHECK([js(w,@"return document.querySelectorAll('#pads button').length===8 && "
                     "document.querySelectorAll('input').length===4 && document.body.scrollHeight<=innerHeight && "
                     "document.body.scrollWidth<=innerWidth && getComputedStyle(document.querySelector('#pads')).display==='grid'",@{}) boolValue]);
        for(int j=0;j<8;j++){
            CHECK(pad(w,j,@"tap") && playBlock()>.00001);
            BOOL heard=NO;
            for(int k=0;k<30 && !heard;k++){
                pump(.035);
                heard=[js(w,@"return document.querySelector('meter').value>0 && "
                              "document.querySelector('#hit').value===document.querySelectorAll('#pads button')[i].textContent",@{@"i":@(j)}) boolValue];
            }
            CHECK(heard && playBlock()>=0 && said(""));
        }
        puts("Eight page taps reached the processor and the display, no parameter edits");
        CHECK([js(w,@"const k=document.querySelector('input');"
                     "for(const [type,y] of [['pointerdown',120],['pointermove',30],['pointerup',30]])"
                     "k.dispatchEvent(new PointerEvent(type,{button:0,pointerId:4,clientY:y}));"
                     "return await orng.note(127,0)",@{}) boolValue]);
        CHECK(said("BPE") && near(value(LEFT),.75));
        put(LEFT,.4);pump(.2);
        CHECK([js(w,@"return document.querySelector('input').valueAsNumber===.4",@{}) boolValue]);
        CHECK(V->remove(view)==OK && V->attach(view,box,"NSView")==OK);
        w=ready(box);CHECK(w);
        CHECK([js(w,@"return document.querySelector('input').valueAsNumber===.4",@{}) boolValue]);
        CHECK(V->remove(view)==OK && said(""));
        puts("Drag reached the host, automation reached the page and survived reopening");
    }
    VT(Processor,processor)->start(processor,0);VT(PlugComponent,sound)->active(sound,0);
    VT(Processor,processor)->release(processor);split();
    return 0;
}
int main(int argc,char **argv){@autoreleasepool{
    if(argc<3)return 2;
    [NSApplication.sharedApplication setActivationPolicy:NSApplicationActivationPolicyProhibited];
    const char *name=argv[2];setbuf(stdout,NULL);
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    CHECK(bundle && CFBundleLoadExecutable(bundle));
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*factory)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    CHECK(enter && factory && enter(bundle));
    void *f=factory();
    if(!strcmp(name,"memory"))return memory(f,argc>3?atoi(argv[3]):20);
    PlugClass info;const EditHandler *handler=&interactive;
    CHECK(VT(Factory,f)->get(f,1,&info)==OK && VT(Factory,f)->create(f,info.cid,controllerID,&edit)==OK);
    c=VT(Controller,edit);
    CHECK(c->init(edit,NULL)==OK && c->handler(edit,&handler)==OK);
    put(LEFT,.25);put(RIGHT,.75);
    NSView *box=[[NSView alloc]initWithFrame:NSMakeRect(0,0,440,268)];
    void *view=c->view(edit,"editor");
    CHECK(view);
    if(!strcmp(name,"pads") || !strcmp(name,"gate")){
        box.frame=NSMakeRect(0,0,640,432);
        CHECK(instrument(f,name,view,box)==0);
    }else if(!strcmp(name,"race")){
        for(int j=0;j<1000;j++)@autoreleasepool{
            CHECK(V->attach(view,box,"NSView")==OK);
            if(j%101==0)CHECK(ready(box));
            else if(j%11==0)pump(arc4random_uniform(8)*.001);
            CHECK(V->remove(view)==OK && box.subviews.count==0);
        }
        pump(1);CHECK(!box.subviews.count && said(""));
        puts("1000 detachments, no late edit or child");
    } else {
        CHECK(join(f));
        CHECK(VT(PlugComponent,sound)->query(sound,processorID,&processor)==OK);
        CHECK(VT(PlugComponent,sound)->activate(sound,0,0,0,1)==OK);
        CHECK(VT(PlugComponent,sound)->activate(sound,0,1,0,1)==OK);
        Setup setup={0,0,64,48000};
        CHECK(VT(Processor,processor)->setup(processor,&setup)==OK && VT(PlugComponent,sound)->active(sound,1)==OK);
        VT(Processor,processor)->start(processor,1);
        if(!strcmp(name,"cost"))cost("closed");
        CHECK(V->attach(view,box,"NSView")==OK);
        WKWebView *w=ready(box);CHECK(w);
        CHECK([js(w,@"return document.querySelector('output').value",@{}) isEqual:@"25 %"]);
        if(!strcmp(name,"cost")){
            cost("open");
            NSNumber *meter=js(w,@"return document.querySelector('meter').value",@{});
            printf("meter %.4f\n",meter.doubleValue);CHECK(near(meter.doubleValue,.375));
        }else if(!strcmp(name,"rule")){
            BOOL styleBlocked=[js(w,@"return getComputedStyle(document.querySelector('main')).display==='block'",@{}) boolValue];
            CHECK(styleBlocked);
        }else if(!strcmp(name,"policy")){
            BOOL inlineBlocked=[js(w,@"const s=document.createElement('script');s.textContent='window.inlineRan=true';document.body.appendChild(s);return !window.inlineRan",@{}) boolValue];
            CHECK(inlineBlocked);
        }else if(!strcmp(name,"failure") || !strcmp(name,"deadline")){
            CHECK([js(w,@"return await orng.begin(0)",@{}) boolValue]);
            CHECK(said("B"));
            if(!strcmp(name,"failure")){
                lose=w;
                [w evaluateJavaScript:@"orng.change(0,.45);true" completionHandler:nil];
            }else{
                CHECK([js(w,@"window.owbState=()=>window.pending=new Promise(()=>{});return true",@{}) boolValue]);
                put(RIGHT,.33);
                pump(.2);sleep(6);pump(.1); // the host blocked its UI, the browser still has time
                CHECK(box.subviews.count==2 && box.subviews.firstObject.hidden && said(""));
            }
            for(int j=0;j<900 && box.subviews.count>1;j++)pump(.01);
            CHECK(box.subviews.count==1 && !box.subviews.firstObject.hidden);
            CHECK(said(!strcmp(name,"failure")?"PE":"E"));
            child=box.subviews.firstObject;
            press(RIGHT);pull(20);lift();
            CHECK(said("bpe"));
            puts("browser failed, native drag reached the host");
        }else if(!strcmp(name,"offline")){
            NSString *source=[NSString stringWithContentsOfFile:@"tests/web/offline.js" encoding:NSUTF8StringEncoding error:nil];
            CHECK(source && getenv("WITNESS"));
            NSDictionary *args=@{@"url":@(getenv("WITNESS"))};
            NSDictionary *r=js(w,source,args);
            NSLog(@"request checks %@",r);
            CHECK(r && [r[@"failed"] count]==0 && [r[@"denied"] count]>=3);
            js(w,@"location.href=url+'leave'",args);pump(.2);CHECK([w.URL.scheme isEqual:@"owb"]);
        }else{
            CHECK(V->down(view,0,SPACE,0)!=OK && V->down(view,0,RETURN,0)!=OK && said(""));
            CHECK([js(w,@"return (await orng.note(36,1))===false",@{}) boolValue] && said(""));
            puts("Effect refused the note");
            CHECK([js(w,@"return await orng.begin(0)&&await orng.change(0,.6)&&await orng.change(0,.7)&&await orng.end(0)",@{}) boolValue]);
            CHECK(said("BPPE") && near(value(LEFT),.7));
            reject=true;
            CHECK(![js(w,@"return await orng.begin(1)&&await orng.change(1,.1)",@{}) boolValue]);
            reject=false;CHECK(said("bpe") && near(value(RIGHT),.75));
            put(RIGHT,.33);pump(.25);
            CHECK([js(w,@"return document.querySelectorAll('input')[1].getAttribute('aria-valuetext')",@{}) isEqual:@"33 %"]);
            js(w,@"document.querySelector('button').click()",@{});pump(.25);
            CHECK(said("123") && value(SWAP)==1);
            CHECK([js(w,@"return await orng.begin(1)",@{}) boolValue]);
            CHECK(V->remove(view)==OK && said("be") && box.subviews.count==0);
            CHECK(V->attach(view,box,"NSView")==OK);
            w=ready(box);CHECK(w);
            CHECK([js(w,@"return document.querySelector('output').value",@{}) isEqual:@"70 %"]);
            puts("edits, refusal, automation, switch, host keys, close during edit, reopen passed");
        }
        CHECK(V->remove(view)==OK && box.subviews.count==0);
        VT(Processor,processor)->start(processor,0);VT(PlugComponent,sound)->active(sound,0);
        VT(Processor,processor)->release(processor);split();
    }
    CHECK(!V->release(view));[box release];
    CHECK(c->handler(edit,NULL)==OK && c->term(edit)==OK && !c->release(edit));
    pump(.1);CFBundleUnloadExecutable(bundle);CFRelease(bundle);pump(.2);
    return 0;
}}
