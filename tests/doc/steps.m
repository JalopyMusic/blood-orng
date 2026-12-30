// steps BUNDLE [KEYS | eleven | seam]   The tape recorder with a window that edits its tape
// (tests/doc/steps beside tests/doc/tape). A gesture in the window is in the
// next save at once and in the sound at its next block; a step back or
// forward takes it out and puts it in again, in both; what the sound records
// is a step too. Then the same with the sound on a thread of its own.
// The DAW, the songs and the blocks are those of doc.c. The undo list is
// kept here a second time, by the rules in pkg/vst3/README.md, and after
// every key the save, the sound and the two counts have to agree with it.
// Nothing appears on the screen, no sound.
#import <AppKit/AppKit.h>
#undef NO
#define Component PlugComponent
#define Class PlugClass
#define Point PlugPoint
#define main doc_main
#include "doc.c"
#undef main
#undef Class

typedef struct {
    UNKNOWN;
    I (*supports)(void *,const char *), (*attach)(void *,void *,const char *), (*remove)(void *), (*wheel)(void *,float);
    I (*down)(void *,W,int16_t,int16_t), (*up)(void *,W,int16_t,int16_t), (*size)(void *,I *), (*resize)(void *,I *);
    I (*focus)(void *,Byte), (*frame)(void *,void *), (*can_resize)(void *), (*constrain)(void *,I *);
} View;
typedef struct { UNKNOWN; I (*connect)(void *,void *); I (*part)(void *,void *); I (*notify)(void *,void *); } Joint;
GUID(jointID,0x70a4156f,0x6e6e4026,0x989148bf,0xaa60d8d1);

// The DAW's handler, with the second face that hears "the project changed".
GUID(handler2ID,0xf040b4b3,0xa36045ec,0xabcdc045,0xb4d5a2cc);
typedef struct { UNKNOWN; I (*dirty)(void *,Byte); I (*open)(void *,const char *); I (*start)(void *); I (*finish)(void *); } Handler2;
static int dirty,cleaned;
static I h_query(void *p,ID id,void **out);
static I h2_dirty(void *p,Byte on){(void)p;if(on)dirty++;else cleaned++;return OK;}
static I h2_open(void *p,const char *name){(void)p;(void)name;return NO;}
static I h2_group(void *p){(void)p;return OK;}
static const Handler2 table2={h_query,q_one,q_one,h2_dirty,h2_open,h2_group,h2_group};
static const Handler2 *face2=&table2;
static I h_edit(void *p,U id){(void)p;(void)id;return OK;}
static int performed;
static I h_perform(void *p,U id,double v){(void)p;(void)id;(void)v;performed++;return OK;}
static I h_restart(void *p,I flags){(void)p;(void)flags;return UNIMPL;}
static const EditHandler table1={h_query,q_one,q_one,h_edit,h_perform,h_edit,h_restart};
static const EditHandler *face1=&table1;
static I h_query(void *p,ID id,void **out){
    (void)p;
    if(!memcmp(id,handler2ID,16)){*out=(void *)&face2;return OK;}
    *out=NULL;return NO_INTERFACE;
}

// What the window says: at its opening (0), for each key (the letter, whether
// it did it, how many samples), and when it is told that its data is another
// document (15, how many samples, the first of them). Always with the steps
// it can go back and forward.
typedef struct { uint64_t what,a,b; uint32_t back,forward; } Told;
static Told told[1<<16];
static int tolds;
SHOWN void probe_window(uint64_t what,uint64_t a,uint64_t b,uint32_t back,uint32_t forward){
    if(tolds<(int)(sizeof told/sizeof *told))told[tolds]=(Told){what,a,b,back,forward};
    tolds++;
}
// The window reads its document and then refuses to open.
static int refuse;
SHOWN int probe_refuses(void){return refuse;}
// Once, in the middle of what the edge does when it holds or edits a tape.
static void (^between)(void);
SHOWN void probe_between(long long none){(void)none;if(between){void (^b)(void)=between;between=nil;b();}}

static Plug g;
static void *view,*ends[2];
static NSView *child,*box;
static double when=1;
static uint64_t bits(double x){uint64_t v;memcpy(&v,&x,8);return v;}

static int open_window(void){
    EXPECT(VT(Joint,g.c)->query(g.c,jointID,&ends[0])==OK && VT(Joint,g.e)->query(g.e,jointID,&ends[1])==OK);
    EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
    EXPECT(VT(Controller,g.e)->handler(g.e,(void *)&face1)==OK);
    NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,400,300) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=0;
    box=[[NSView alloc] initWithFrame:NSMakeRect(0,0,400,300)];win.contentView=box;
    view=VT(Controller,g.e)->view(g.e,"editor");
    EXPECT(view && VT(View,view)->attach(view,box,"NSView")==OK && [box subviews].count==1);
    child=[box subviews].firstObject;
    return 0;
}
static int close_window(void){
    (void)VT(View,view)->remove(view);
    EXPECT([box subviews].count==0 && !VT(View,view)->release(view));
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    EXPECT(VT(Controller,g.e)->handler(g.e,NULL)==OK);
    return 0;
}
// One key in the window: 1 the window did it, 0 it did not, -1 it said nothing.
static int key(char letter){
    unichar c=(unichar)letter;
    NSString *s=[NSString stringWithCharacters:&c length:1];
    int before=tolds;
    when+=0.01;
    [child keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0 timestamp:when windowNumber:0
        context:nil characters:s charactersIgnoringModifiers:s isARepeat:0 keyCode:0]];
    if(tolds!=before+1 || told[before].what!=(uint64_t)letter)return -1;
    return (int)told[before].a;
}
// The next picture of the screen.
static void tick(void){[child performSelector:@selector(tick:) withObject:nil];}

// The whole tape as the sound plays it, against the document in a save: the
// same samples in the same order, from wherever the sound is on it.
static int same_tape(void){
    static double heard[8192+N];
    EXPECT(save(&g)==OK && saved.size>=PACKET+HEAD+8);
    Byte *frame=saved.data+PACKET;
    int64_t bytes=(int64_t)w64(frame+8),count=bytes?bytes/8-1:0;
    EXPECT(count<=8192 && saved.size==PACKET+HEAD+bytes+8);
    const Byte *doc=frame+HEAD+8;
    int64_t n=0;
    while(n<count || n<N){EXPECT(block(&g,0,0,0)==OK);memcpy(heard+n,g.out,sizeof g.out);n+=N;}
    for(int64_t from=0;from<(count?count:1);from++){
        int same=1;
        for(int64_t i=0;i<n && same;i++){
            double x=0;
            if(count)memcpy(&x,doc+8*((from+i)%count),8);
            same=heard[i]==x;
        }
        if(same)return 0;
    }
    printf("FAIL in: %s: the sound does not play the tape that a save writes, %lld samples\n",step,(long long)count);
    return 1;
}

// The undo list a second time: the tape now, and the tapes back and forward.
// Both piles together hold four, as the tape recorder asks; the step
// furthest back goes first.
typedef struct { double s[160]; int n; } Roll;
static Roll now,back[8],forward[8];
static int backs,forwards;
static void room(void){
    if(backs+forwards<4)return;
    if(backs){memmove(back,back+1,(size_t)--backs*sizeof *back);}
    else memmove(forward,forward+1,(size_t)--forwards*sizeof *forward);
}
static void becomes(Roll next){forwards=0;room();back[backs++]=now;now=next;}
static int steps_back(void){
    if(!backs)return 0;
    forward[forwards++]=now;now=back[--backs];
    return 1;
}
static int steps_forward(void){
    if(!forwards)return 0;
    back[backs++]=now;now=forward[--forwards];
    return 1;
}
// Under everything forward: the last step that going forward comes to.
static void under(Roll late){
    room();
    memmove(forward+1,forward,(size_t)forwards++*sizeof *forward);
    forward[0]=late;
}
static Roll added(Roll r,int n,double x){for(int i=0;i<n;i++)r.s[r.n++]=x;return r;}
static Roll taken(double first,double in){Roll r={{first},1};return added(r,16,in);}

// The save, the sound and what the window last said, against the list here.
static int agree(void){
    const double *doc;
    EXPECT(save(&g)==OK);
    int64_t count=saved_doc(&doc);
    if(count!=now.n || (count && memcmp(saved.data+PACKET+HEAD+8,now.s,(size_t)now.n*8))){
        printf("FAIL in: %s: the save has %lld samples beginning with %g, expected %d beginning with %g\n",step,
            (long long)count,count>0?doc[0]:0.0,now.n,now.n?now.s[0]:0.0);
        return 1;
    }
    if(same_tape())return 1;
    Told last=told[tolds-1];
    if((int)last.back!=backs || (int)last.forward!=forwards){
        printf("FAIL in: %s: the window counts %u steps back and %u forward, expected %d and %d\n",step,last.back,last.forward,backs,forwards);
        return 1;
    }
    return 0;
}
// How often the window was told since `from` that its data is another document.
static int news(int from){int n=0;for(int i=from;i<tolds;i++)n+=told[i].what==15;return n;}

static int off_and_on(void){
    EXPECT(VT(Processor,g.sound)->start(g.sound,0)==OK && VT(Component,g.c)->active(g.c,0)==OK);
    EXPECT(VT(Component,g.c)->active(g.c,1)==OK && VT(Processor,g.sound)->start(g.sound,1)==OK);
    return 0;
}

static int by_keys(void){
    Byte a[256],b[256];
    Roll one={{0.5,-0.25,0.125,0.0625},4},two={{7,6,5},3};
    int64_t an=song(a,0.5,one.s,one.n),bn=song(b,0.5,two.s,two.n);
    EXPECT(!plug_open(&g,48000,1));

    STEP("a window opened on a loaded tape reads it");
    EXPECT(load(&g,a,an,0)==OK && block(&g,0,0,0)==OK);
    EXPECT(!open_window());
    now=one;
    EXPECT(tolds==1 && told[0].what==0 && told[0].a==4 && told[0].b==bits(0.5) && !agree());
    PASSED();

    STEP("a gesture is in the next save at once, in the sound at its next block, and is one step");
    long long offered=atomic_load(&offers);
    EXPECT(key('a')==1);
    becomes(added(now,4,0.25));
    EXPECT(save(&g)==OK && saved.size==an+32 && !agree());
    // The sound got the rows of the gesture, not a whole document.
    EXPECT(atomic_load(&offers)==offered);
    PASSED();

    STEP("the host hears that the project changed; the window is not told about its own gesture");
    int mark=tolds;
    EXPECT(!dirty);
    tick();
    EXPECT(dirty==1 && !cleaned && !news(mark));
    tick();
    EXPECT(dirty==1 && !news(mark));
    PASSED();

    STEP("one step back: the save is the song as loaded, the sound plays it, the window is told");
    mark=tolds;
    EXPECT(key('z')==1 && steps_back() && !agree() && saved_is(a,an));
    EXPECT(atomic_load(&offers)==offered+1);
    tick();
    EXPECT(dirty==2 && news(mark)==1 && told[tolds-1].a==4 && told[tolds-1].b==bits(0.5));
    // It answers that news with an edit of a control: the host hears of none.
    EXPECT(!performed);
    PASSED();

    STEP("one step forward: the gesture is there again");
    mark=tolds;
    EXPECT(key('y')==1 && steps_forward() && !agree());
    tick();
    EXPECT(dirty==3 && news(mark)==1 && told[tolds-1].a==8);
    EXPECT(key('y')==0 && !agree());
    PASSED();

    STEP("a gesture and a step back before the sound's next block: the sound ends without the gesture");
    EXPECT(key('a')==1 && key('z')==1);
    becomes(added(now,4,0.25));(void)steps_back();
    EXPECT(!agree() && key('y')==1 && key('z')==1 && !agree() && forwards==1);
    PASSED();

    STEP("a gesture that cannot be done changes nothing and is no step");
    tick();
    mark=tolds;
    int was=dirty;
    EXPECT(key('q')==0 && !agree());
    tick();
    EXPECT(dirty==was && !news(mark));
    PASSED();

    STEP("two rows in one gesture are one step");
    Roll both=added(now,1,0.75);both.s[0]=0.125;
    EXPECT(key('b')==1);
    becomes(both);
    EXPECT(!agree() && key('z')==1 && steps_back() && !agree());
    PASSED();

    STEP("a new gesture after a step back: nothing is forward any more");
    Roll half=now;half.n/=2;
    EXPECT(forwards==1 && key('h')==1);
    becomes(half);
    EXPECT(!forwards && !agree() && key('y')==0);
    PASSED();

    STEP("the plug-in asked for four steps: a fifth back is not there, and the oldest tapes are given up");
    long long alive=0;
    for(int i=0;i<9;i++){
        EXPECT(key('a')==1);
        becomes(added(now,4,0.25));
        EXPECT(!agree());
        // The piles are full by now: each new tape pushes the oldest out.
        if(i==5)alive=atomic_load(&living);
    }
    EXPECT(backs==4 && atomic_load(&living)==alive);
    for(int i=0;i<4;i++)EXPECT(key('z')==1 && steps_back() && !agree());
    EXPECT(key('z')==0 && !agree() && forwards==4);
    PASSED();

    STEP("what the sound records is a step: back is the tape before, forward the take");
    mark=tolds;
    Roll before=now;
    EXPECT(block(&g,0.3,RECORD,1)==OK && block(&g,1,RECORD,0)==OK);
    tick();
    becomes(taken(before.s[0],0.3));
    EXPECT(news(mark)==1 && told[tolds-1].a==17 && !agree());
    offered=atomic_load(&offers);
    EXPECT(key('z')==1 && steps_back() && !agree() && now.n==before.n && atomic_load(&offers)==offered+1);
    EXPECT(key('y')==1 && steps_forward() && !agree() && now.n==17);
    PASSED();

    STEP("a gesture made while a take was on its way from the sound: the take gets the gesture too");
    // The sound finishes the take in the middle of the gesture, when the
    // edge has looked for takes already.
    before=now;
    EXPECT(block(&g,0.4,RECORD,1)==OK);
    between=^{(void)block(&g,1,RECORD,0);};
    mark=tolds;
    EXPECT(key('a')==1 && !between);
    becomes(added(before,4,0.25));
    becomes(added(taken(before.s[0],0.4),4,0.25));
    tick();
    EXPECT(news(mark)==1 && !agree() && now.n==21);
    // Back: first the gesture without the take, then the tape before both.
    EXPECT(key('z')==1 && steps_back() && !agree() && now.n==before.n+4);
    EXPECT(key('z')==1 && steps_back() && !agree() && now.n==before.n);
    PASSED();

    STEP("a take the sound finished before it saw a step back is the last step forward");
    before=now;
    EXPECT(backs>=1 && block(&g,0.6,RECORD,1)==OK);
    between=^{(void)block(&g,1,RECORD,0);};
    EXPECT(key('z')==1 && !between && steps_back());
    under(taken(before.s[0],0.6));
    tick();
    EXPECT(!agree());
    while(forwards)EXPECT(key('y')==1 && steps_forward() && !agree());
    EXPECT(now.n==17 && now.s[1]==0.6 && key('y')==0);
    PASSED();

    STEP("a loaded song begins the list anew, and a step back that it overtook does not reach the sound");
    EXPECT(key('z')==1);
    tick();
    mark=tolds;
    int heard=dirty;
    EXPECT(load(&g,b,bn,0)==OK);
    tick();
    now=two;backs=forwards=0;
    EXPECT(news(mark)==1 && told[tolds-1].a==3 && told[tolds-1].b==bits(7) && !agree());
    // The window is told, the host is not: the song is the host's own, and
    // a project that was only opened has not changed.
    EXPECT(dirty==heard);
    EXPECT(key('z')==0 && key('y')==0 && !agree() && saved_is(b,bn));
    PASSED();

    STEP("with the sound switched off: a gesture and a step are in the save, and the next sound plays them");
    EXPECT(VT(Processor,g.sound)->start(g.sound,0)==OK && VT(Component,g.c)->active(g.c,0)==OK);
    EXPECT(key('a')==1 && key('z')==1 && key('a')==1);
    becomes(added(now,4,0.25));(void)steps_back();becomes(added(now,4,0.25));
    const double *doc;
    EXPECT(save(&g)==OK && saved_doc(&doc)==7 && !memcmp(saved.data+PACKET+HEAD+8,now.s,7*8));
    // The step back was sent to a sound that is not there. The next one
    // gets the tape as it is now, and not that step after it.
    EXPECT(VT(Component,g.c)->active(g.c,1)==OK && VT(Processor,g.sound)->start(g.sound,1)==OK);
    EXPECT(!agree() && key('z')==1 && steps_back() && !agree() && now.n==3);
    PASSED();

    STEP("a step back that still waited when the sound was switched off: it plays the tape before all the same");
    EXPECT(key('y')==1 && steps_forward() && !agree() && key('z')==1 && steps_back());
    EXPECT(!off_and_on() && !agree() && now.n==3);
    PASSED();

    STEP("a window that reads its document and then refuses to open");
    EXPECT(!close_window());
    mark=tolds;refuse=1;
    void *second=VT(Controller,g.e)->view(g.e,"editor");
    refuse=0;
    EXPECT(tolds==mark+1 && told[mark].what==0 && told[mark].a==(uint64_t)now.n);
    if(second)VT(View,second)->release(second);
    EXPECT(!open_window() && !agree());
    PASSED();

    STEP("window and plug-in closed with steps in both piles: all memory given back");
    EXPECT(key('a')==1 && key('a')==1 && key('z')==1 && !close_window() && !plug_close(&g,1));
    EXPECT(atomic_load(&living)==0);
    PASSED();

    STEP("a plug-in with nothing saved yet: the first gesture, and the step back to nothing");
    now=(Roll){{0},0};backs=forwards=0;
    mark=tolds;
    EXPECT(!plug_open(&g,48000,1) && block(&g,0,0,0)==OK && !open_window());
    EXPECT(tolds==mark+1 && told[mark].what==0 && told[mark].a==0 && !agree());
    EXPECT(key('z')==0 && key('a')==1);
    becomes(added(now,4,0.25));
    EXPECT(!agree() && key('z')==1 && steps_back() && !agree() && now.n==0);
    // The same step while the sound is off: then it has to become silent.
    EXPECT(key('y')==1 && steps_forward() && !agree() && key('z')==1 && steps_back() && !off_and_on() && !agree() && now.n==0);
    EXPECT(key('y')==1 && steps_forward() && !agree() && now.n==4);
    EXPECT(!close_window() && !plug_close(&g,1) && atomic_load(&living)==0);
    PASSED();
    return 0;
}

// The eleven names and a window, without the three: nothing can be edited
// there, but the window reads the tape, is told when the sound makes a new
// one or a song is loaded, and the host hears that the project changed.
static int eleven(void){
    Byte a[256];
    double one[4]={0.5,-0.25,0.125,0.0625};
    int64_t an=song(a,0.5,one,4);
    STEP("eleven names and a window: it reads the tape and is told of a take and of a load; the host hears of the take");
    EXPECT(!plug_open(&g,48000,1) && load(&g,a,an,0)==OK && block(&g,0,0,0)==OK && !open_window());
    EXPECT(tolds==1 && told[0].what==0 && told[0].a==4 && told[0].b==bits(0.5) && !told[0].back && !told[0].forward);
    EXPECT(key('a')==0 && key('z')==0 && save(&g)==OK && saved_is(a,an));
    int mark=tolds;
    tick();
    EXPECT(!dirty && !news(mark));
    EXPECT(block(&g,0.3,RECORD,1)==OK && block(&g,1,RECORD,0)==OK);
    tick();
    EXPECT(dirty==1 && news(mark)==1 && told[tolds-1].a==17 && told[tolds-1].b==bits(0.5) && !told[tolds-1].back);
    if(same_tape())return 1;
    mark=tolds;
    EXPECT(load(&g,a,an,0)==OK);
    tick();
    EXPECT(dirty==1 && news(mark)==1 && told[tolds-1].a==4);
    EXPECT(!close_window() && !plug_close(&g,1) && atomic_load(&living)==0);
    PASSED();
    return 0;
}

// For a copy of the edge in which the sound thread stands still once, where
// tests/doc/steps.sh has put the pause: between taking the rows that wait
// and looking for a loaded song. A song is loaded and a gesture made there.
static int seam(void){
    Byte a[256],b[256];
    double one[4]={0.5,-0.25,0.125,0.0625},two[3]={7,8,9};
    int64_t an=song(a,0.5,one,4),bn=song(b,0.5,two,3);
    STEP("a song loaded and a gesture made while a block stands between its rows and its look for a load: the sound plays the song with the gesture");
    EXPECT(!plug_open(&g,48000,1) && load(&g,a,an,0)==OK && block(&g,0,0,0)==OK && !open_window());
    __block int done=0;
    const Byte *other=b;
    between=^{done=load(&g,other,bn,0)==OK && key('a')==1;};
    EXPECT(block(&g,0,0,0)==OK && done==1 && between==nil);
    EXPECT(block(&g,0,0,0)==OK);
    const double *doc;
    EXPECT(save(&g)==OK && saved_doc(&doc)==7 && doc[0]==7 && doc[6]==0.25);
    if(same_tape())return 1;
    EXPECT(!close_window() && !plug_close(&g,1) && atomic_load(&living)==0);
    PASSED();
    return 0;
}

// The sound on a thread of its own, recording now and then.
static _Atomic int quiet;
static _Atomic long long rounds;
static PLAY play_on(void *none){
    (void)none;
    for(int k=0;!atomic_load(&quiet);k++){
        if(block(&g,(k%251+1)/256.0,RECORD,k%7<2)!=OK){atomic_store(&failed,1);break;}
        atomic_fetch_add(&rounds,1);
    }
    return NULL;
}
static int race_keys(int keys){
    static const char letters[]="aasbhzzyyazb";
    Byte a[256];
    double one[4]={0.5,-0.25,0.125,0.0625};
    int64_t an=song(a,0.5,one,4);
    int stops=0,done=0;
    uint32_t dice=12345;
    STEP("gestures and steps in the window while the sound plays and records on another thread");
    tolds=0;
    EXPECT(!plug_open(&g,48000,1) && load(&g,a,an,0)==OK && !open_window());
    for(int k=0;k<keys;){
        atomic_store(&quiet,0);
        Thread t=begin(play_on);
        EXPECT(t);
        for(int i=0;i<97 && k<keys;i++,k++){
            dice=dice*1664525u+1013904223u;
            int did=key(letters[(dice>>16)%(sizeof letters-1)]);
            EXPECT(did>=0);
            done+=did;
            if(k%5==0)tick();
            if(k%11==0)EXPECT(save(&g)==OK);
            if(k%197==0)EXPECT(load(&g,a,an,0)==OK);
            if(tolds>60000)tolds=1;
        }
        atomic_store(&quiet,1);
        join(t);
        // The sound stands still: it ends its take, and then both have to be the same tape.
        EXPECT(!atomic_load(&failed) && block(&g,0,RECORD,0)==OK);
        tick();
        if(same_tape())return 1;
        stops++;
    }
    EXPECT(!close_window() && !plug_close(&g,1));
    if(atomic_load(&living)){printf("FAIL %lld pieces of memory alive at the end\n",(long long)atomic_load(&living));return 1;}
    printf("race: %d keys in the window, %d of them done, against %lld blocks: at each of %d stops the sound played the tape a save wrote\n",
        keys,done,(long long)atomic_load(&rounds),stops);
    return 0;
}

int main(int argc,char **argv){@autoreleasepool{
    setvbuf(stdout,NULL,_IOLBF,0);
#ifndef OWN_REPORT
    signal(SIGSEGV,crashed);signal(SIGBUS,crashed);signal(SIGILL,crashed);signal(SIGABRT,crashed);signal(SIGTRAP,crashed);
#endif
    if(argc<2){puts("steps BUNDLE [KEYS | eleven | seam]");return 2;}
    [NSApplication sharedApplication];
    CFBundleRef bundle=CFBundleCreate(NULL,(CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
    if(!bundle || !CFBundleLoadExecutable(bundle)){puts("The bundle does not load.");return 2;}
    bool (*enter)(CFBundleRef)=CFBundleGetFunctionPointerForName(bundle,CFSTR("bundleEntry"));
    void *(*entry)(void)=CFBundleGetFunctionPointerForName(bundle,CFSTR("GetPluginFactory"));
    EXPECT(enter && entry && enter(bundle));
    factory=entry();
    EXPECT(VT(Factory,factory)->get(factory,0,&first)==OK && VT(Factory,factory)->get(factory,1,&second)==OK);
    if(argc>2 && !strcmp(argv[2],"eleven"))return eleven();
    if(argc>2 && !strcmp(argv[2],"seam"))return seam();
    int rc=by_keys();
    if(!rc)rc=race_keys(argc>2?atoi(argv[2]):3000);
    free(saved.data);
    return rc;
}}
