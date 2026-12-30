// play LIBRARY   A hand on a pad in the window of tests/play/pads, and what the sound hears of it. The host is
// the one of tests/inst. Nothing on the screen, no sound.
#pragma clang diagnostic ignored "-Wunused-function"
#define main main_of_inst
#include "../inst/inst.c"
#undef main
static int hears(I n,Notes *e){ // the notes of one block, as key and how hard
    double *to[2]={g.out[0],g.out[1]};Audio out={2,0,{.d=to}};Block b={0,1,n,0,1,NULL,&out,NULL,NULL,e,NULL,NULL};
    if(P->process(g.p,&b)!=OK)return -1;
    int k=0;while(2*k+1<n && g.out[0][2*k]!=0)k++;return k;
}
static int is_note(int i,double key,double hard){return g.out[0][2*i]==key && fabs(g.out[0][2*i+1]-hard)<1e-6;}
static void down(void){[child mouseDown:event(NSEventTypeLeftMouseDown,0)];}
static void up(void){[child mouseUp:event(NSEventTypeLeftMouseUp,0)];}
// One output and one input for notes, no sound going in.
static int on(void){
    Setup s={0,1,N,48000};
    EXPECT(P->setup(g.p,&s)==OK && C->activate(g.c,0,1,0,1)==OK && C->activate(g.c,1,0,0,1)==OK && C->active(g.c,1)==OK && P->start(g.p,1)==OK);
    return 0;
}
static int pads(void){
    void *ends[2],*view;
    EXPECT(C->query(g.c,jointID,&ends[0])==OK && E->query(g.e,jointID,&ends[1])==OK);
    EXPECT(VT(Joint,ends[0])->connect(ends[0],ends[1])==OK && VT(Joint,ends[1])->connect(ends[1],ends[0])==OK);
    NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,100,100) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    win.releasedWhenClosed=NO;view=E->view(g.e,"editor");
    EXPECT(view && VT(View,view)->attach(view,win.contentView,"NSView")==OK && win.contentView.subviews.count==1);
    child=win.contentView.subviews.firstObject;
    EXPECT(hears(N,NULL)==0);
    // Down, a long time, up. Each is heard once.
    down();EXPECT(hears(N,NULL)==1 && is_note(0,60,.75) && hears(N,NULL)==0);
    usleep(400000);up();EXPECT(hears(N,NULL)==1 && is_note(0,60,-1) && hears(N,NULL)==0);
    // A tap that is over before the next block sounds for one block. So does each of two.
    down();up();EXPECT(hears(N,NULL)==1 && is_note(0,60,.75));
    EXPECT(hears(N,NULL)==1 && is_note(0,60,-1) && hears(N,NULL)==0);
    down();up();down();up();
    EXPECT(hears(N,NULL)==1 && is_note(0,60,.75));
    EXPECT(hears(N,NULL)==2 && is_note(0,60,-1) && is_note(1,60,.75));
    EXPECT(hears(N,NULL)==1 && is_note(0,60,-1) && hears(N,NULL)==0);
    // A second finger on the same pad: each press has one release, and the last lift ends it.
    down();EXPECT(hears(N,NULL)==1 && is_note(0,60,.75));
    down();EXPECT(hears(N,NULL)==2 && is_note(0,60,-1) && is_note(1,60,.75));
    up();EXPECT(hears(N,NULL)==1 && is_note(0,60,-1));
    up();EXPECT(hears(N,NULL)==0);
    // Six times everything let go and 41 keys pressed, before one block: one time in each block, 82 notes at most.
    Fake *all=event(NSEventTypeRightMouseDown,1);all->at=[child convertPoint:NSMakePoint(80,20) toView:nil];
    for(int i=0;i<6;i++)[child rightMouseDown:all];
    EXPECT(hears(N,NULL)==41);
    for(int i=0;i<5;i++)EXPECT(hears(N,NULL)==82 && is_note(0,1,-1) && is_note(40,41,-1) && is_note(41,1,.25) && is_note(81,41,.25));
    EXPECT(hears(N,NULL)==0 && !plug_off() && !on() && hears(N,NULL)==41 && is_note(40,41,-1) && hears(N,NULL)==0);
    // As a parameter the same tap is two values at one sample, and the second one is all that is left of it.
    Curve c={&curve,100,2,{0,0},{1,0}};Moves m={&moves,1,&c};
    double *to[2]={g.out[0],g.out[1]},most=0;Audio out={2,0,{.d=to}};Block b={0,1,N,0,1,NULL,&out,&m,NULL,NULL,NULL,NULL};
    EXPECT(P->process(g.p,&b)==OK);for(int i=0;i<N;i++)most=fmax(most,g.out[1][i]);
    printf("        a tap inside one block: as a note it sounds for a block, as a parameter the highest value is %.2f\n",most);
    EXPECT(most==0);
    // The host's own notes keep their sample and come behind the hand's.
    Event mine[2]={note(0,0,61,.5f,3,0),note(300,1,61,0,3,0)};Notes both={&notes,2,mine};
    down();EXPECT(hears(N,&both)==2 && is_note(0,60,.75) && is_note(1,61,.5) && g.out[0][300]==61);
    up();EXPECT(hears(N,NULL)==1);
    // Nobody waits for a block of nothing, and nothing is lost in it.
    down();Block empty={0,1,0,0,0,NULL,NULL,NULL,NULL,NULL,NULL,NULL};EXPECT(P->process(g.p,&empty)==OK && hears(N,NULL)==1);
    up();EXPECT(hears(N,NULL)==1);
    // The host did not ask for a while: an old press is not played, and its release is nobody's.
    down();usleep(400000);up();EXPECT(hears(N,NULL)==0);
    // A held note ends when the sound stops, and when the window closes under the hand.
    down();EXPECT(hears(N,NULL)==1 && !plug_off() && !on() && hears(N,NULL)==1 && is_note(0,60,-1));
    up();EXPECT(hears(N,NULL)==0);
    // More than there is room for: what is held is let go, and then the pad plays again.
    down();EXPECT(hears(N,NULL)==1);
    for(int i=0;i<5;i++)[child rightMouseDown:event(NSEventTypeRightMouseDown,1)];
    EXPECT(hears(N,NULL)==1 && is_note(0,60,-1));
    down();EXPECT(hears(N,NULL)==1 && is_note(0,60,.75));
    EXPECT(VT(View,view)->remove(view)==OK && !VT(View,view)->release(view));
    EXPECT(hears(N,NULL)==1 && is_note(0,60,-1) && hears(N,NULL)==0);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->part(ends[i],ends[1-i]);
    for(int i=0;i<2;i++)VT(Joint,ends[i])->release(ends[i]);
    return 0;
}
static int all_of_it(void){if(plug_open() || on())return 1;STEP(pads);return plug_off() || plug_close();}
int main(int argc,char **argv){
    void *lib=argc==2?open_library(argv[1]):NULL;
    if(!lib){fprintf(stderr,"Give the library of tests/play/pads\n");return 2;}
    factory=((void *(*)(void))entry_of(lib))();
    if(!factory){printf("FAIL no factory\n");return 1;}
    int rc;@autoreleasepool{[NSApplication sharedApplication];rc=all_of_it();}
    return rc;
}
