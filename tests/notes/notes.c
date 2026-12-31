// notes PLUGIN   The notes a plug-in sends, as a music program hears them.
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../abi.h"
#define EXPECT(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#define CHECK(x,...) do{if(!(x)){printf("FAIL ");printf(__VA_ARGS__);puts("");return 1;}}while(0)
enum {N=256,MOST=4096,AUDIO=0,NOTES=1,IN=0,OUT=1,WHAT=100,BYPASS=102};
enum {OCTAVE,FORGETS,FLOODS,BREAKS,GOES_ON};
static I no_query(void *p,ID id,void **out){(void)p;(void)id;*out=NULL;return NO_INTERFACE;}
static U one(void *p){(void)p;return 1;}
// Changes of the two controls: one point each at most.
typedef struct {const void *vt;U id;I at;double value;} Turn;
static U turn_id(void *p){return ((Turn *)p)->id;}
static I turn_count(void *p){(void)p;return 1;}
static I turn_point(void *p,I i,I *at,double *v){Turn *t=p;if(i)return INVALID;*at=t->at;*v=t->value;return OK;}
static const Queue turn_table={no_query,one,one,turn_id,turn_count,turn_point,NULL};
static Turn turns[2];static int turns_n;
static I changes_count(void *p){(void)p;return turns_n;}
static void *changes_get(void *p,I i){(void)p;return i>=0&&i<turns_n?&turns[i]:NULL;}
static const Changes changes_table={no_query,one,one,changes_count,changes_get,NULL};
static struct {const void *vt;} changes={&changes_table};
static void turn(U id,int at,double v){turns[turns_n++]=(Turn){&turn_table,id,at,v};}
// What goes in, and what came out, with an account of every key.
static Event in[MOST],out[MOST];static int in_n,out_n,refuse,asked;
static int sounding[16][128],begun,ended,wrong,last;static char why[200];
static I in_count(void *p){(void)p;return in_n;}
static I in_get(void *p,I i,Event *e){(void)p;if(i<0||i>=in_n)return INVALID;*e=in[i];return OK;}
static I no_add(void *p,Event *e){(void)p;(void)e;return NO;}
static void odd(const char *what,int at,int key){if(!wrong++)snprintf(why,sizeof why,"%s: key %d at sample %d",what,key,at);}
static I out_add(void *p,Event *e){
    (void)p;if(++asked>5000){puts("FAIL a host that takes nothing is asked for ever");exit(1);}
    if(refuse)return NO;
    int on=e->type==0,ch=on?e->on.channel:e->off.channel,key=on?e->on.pitch:e->off.pitch;
    if(e->type>1||ch<0||ch>15||key<0||key>127){odd("no such note",e->offset,key);return NO;}
    if(e->offset<last||e->offset>=N)odd("out of order",e->offset,key);
    last=e->offset;
    if(on){if(sounding[ch][key]++)odd("begins twice",e->offset,key);begun++;}
    else {if(!sounding[ch][key])odd("ends without a beginning",e->offset,key);else sounding[ch][key]--;ended++;}
    if(out_n<MOST)out[out_n++]=*e;
    return OK;
}
static I none(void *p){(void)p;return 0;}
static const Events in_table={no_query,one,one,in_count,in_get,no_add},out_table={no_query,one,one,none,in_get,out_add};
static struct {const void *vt;} in_list={&in_table},out_list={&out_table};
static int on_now(void){int n=0;for(int c=0;c<16;c++)for(int k=0;k<128;k++)n+=sounding[c][k];return n;}
static void note(int on,int at,int ch,int key,float v){
    Event *e=&in[in_n++];memset(e,0,sizeof *e);e->offset=at;e->type=on?0:1;
    if(on){e->on.channel=ch;e->on.pitch=key;e->on.velocity=v;e->on.id=-1;}else{e->off.channel=ch;e->off.pitch=key;e->off.id=-1;}
}
static void *plug,*unit;static float sound[2][N];static Context *song;
static int over; // one frame more than the plug-in was promised, so that it has to refuse
static int run(int listed){ // one block, then what went in is used up
    float *o[2]={sound[0],sound[1]};Audio to={.channels=2,.f=o};
    Block d={.n=N+over,.no=1,.out=&to,.changes=turns_n?&changes:NULL,.events=&in_list,.context=song,.output_events=listed?&out_list:NULL};
    out_n=0;last=0;asked=0;
    I ok=VT(Processor,plug)->process(plug,&d);in_n=turns_n=0;return ok;
}
static int is(int i,int on,int at,int ch,int key){
    Event *e=&out[i];return i<out_n&&e->type==!on&&e->offset==at&&(on?e->on.channel==ch&&e->on.pitch==key:e->off.channel==ch&&e->off.pitch==key);
}
static int off(void){return VT(Processor,plug)->start(plug,0)==OK&&VT(Component,unit)->active(unit,0)==OK;}
static int on(void){return VT(Component,unit)->active(unit,1)==OK&&VT(Processor,plug)->start(plug,1)==OK;}
#define TIDY(when) do{CHECK(!wrong,"%s: %s",when,why);CHECK(!on_now(),"%s: %d notes hang",when,on_now());}while(0)
static void *shop;
static int open_it(const char *path){
    void *lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);if(!lib){fprintf(stderr,"%s\n",dlerror());return 2;}
    void *(*make)(void)=(void *(*)(void))dlsym(lib,"GetPluginFactory");Class a;void *f=make?make():NULL,*c;
    if(!f||VT(Factory,f)->get(f,0,&a)||VT(Factory,f)->create(f,a.cid,componentID,&c)||VT(Component,c)->init(c,NULL)||VT(Component,c)->query(c,processorID,&plug))return 2;
    unit=c;shop=f;
    return 0;
}
static int close_it(void){
    EXPECT(off()&&VT(Component,unit)->term(unit)==OK);VT(Processor,plug)->release(plug);VT(Component,unit)->release(unit);VT(Factory,shop)->release(shop);return 0;
}
// The example: C, E and G are held, four notes a beat at 120 beats a minute, so one every 6000 samples, half as long.
static int arpeggiator(const char *path){
    int rc=open_it(path);if(rc)return rc;
    VT(Component,unit)->activate(unit,AUDIO,OUT,0,1);VT(Component,unit)->activate(unit,NOTES,IN,0,1);VT(Component,unit)->activate(unit,NOTES,OUT,0,1);
    Setup s={.max=N,.rate=48000};EXPECT(VT(Processor,plug)->setup(plug,&s)==OK && on());
    static const int keys[]={60,64,67};
    for(int stands=0;stands<2;stands++){
        Context x={.flags=stands?1<<10:1<<1|1<<9|1<<10,.rate=48000,.bpm=120};
        // The song is at beat 8. While it stands the clock begins with the first key, at sample 100.
        song=&x;int first=stands?100:0,seen=0,ends=0;begun=ended=0;
        for(int block=0;block<400;block++){
            x.quarter=8+(double)block*N/24000;
            if(!block)for(int k=0;k<3;k++)note(1,first,1,keys[2-k],.5f);
            if(block==300)for(int k=0;k<3;k++)note(0,0,1,keys[k],0);
            EXPECT(run(1)==OK);
            for(int i=0;i<out_n;i++){
                int at=block*N+out[i].offset;
                if(out[i].type==0){CHECK(at==first+6000*seen&&out[i].on.pitch==keys[seen%3]&&out[i].on.channel==1,"%s: note %d is key %d at sample %d",stands?"the song stands":"the song plays",seen,out[i].on.pitch,at);seen++;}
                else{CHECK(at==first+6000*ends+3000,"%s: note %d ends at sample %d",stands?"the song stands":"the song plays",ends,at);ends++;}
            }
        }
        CHECK(seen==13,"%s: %d notes in 76800 samples and not 13",stands?"the song stands":"the song plays",seen);TIDY("the arpeggiator");
        EXPECT(off()&&on());
    }
    // A key on another channel while one sounds: that one still ends where it began.
    song=NULL;note(1,0,1,60,1);EXPECT(run(1)==OK);note(1,0,2,64,1);
    for(int block=0;block<20;block++)EXPECT(run(1)==OK);
    CHECK(!sounding[1][60],"a key on another channel, and the first note hangs");
    note(0,0,1,60,0);note(0,0,2,64,0);for(int block=0;block<60;block++)EXPECT(run(1)==OK);
    TIDY("two channels");EXPECT(off()&&on());begun=ended=0;
    // The end of the only key comes in a block that has to be refused, and nobody hears it. The arpeggiator may not go on with that key.
    note(1,0,1,60,1);EXPECT(run(1)==OK&&on_now()==1);
    note(0,0,1,60,0);over=1;for(int block=0;block<3;block++)CHECK(run(1)!=OK,"%d frames are taken",N+1);
    over=0;for(int block=0;block<100;block++){EXPECT(run(1)==OK);CHECK(begun==1,"block %d after a refused one: a key begins that nobody holds",block);}
    CHECK(ended==1,"after a refused block %d ends",ended);TIDY("a refused block");
    note(1,0,1,60,1);EXPECT(run(1)==OK);CHECK(begun==2,"no new key after a refused block");EXPECT(off()&&on()&&run(1)==OK);TIDY("a key after a refused block");begun=ended=0;
    puts("ok the arpeggiator: every note at its sample, with the song and on a clock of its own");
    return close_it();
}
int main(int count_args,char **args){
    if(count_args<2)return 2;
    if(count_args>2){int rc=arpeggiator(args[2]);if(rc)return rc;}
    int rc=open_it(args[1]);if(rc)return rc;
    void *c=unit;
    CHECK(VT(Component,c)->count(c,NOTES,OUT)==1&&VT(Component,c)->count(c,NOTES,IN)==1,"no way in or out for notes");
    CHECK(VT(Component,c)->count(c,AUDIO,IN)==0&&VT(Component,c)->count(c,AUDIO,OUT)==1,"sound inputs %d, outputs %d",VT(Component,c)->count(c,AUDIO,IN),VT(Component,c)->count(c,AUDIO,OUT));
    Bus b;EXPECT(VT(Component,c)->bus(c,NOTES,OUT,0,&b)==OK && VT(Component,c)->bus(c,NOTES,OUT,1,&b)!=OK);
    VT(Component,c)->activate(c,AUDIO,OUT,0,1);VT(Component,c)->activate(c,NOTES,IN,0,1);VT(Component,c)->activate(c,NOTES,OUT,0,1);
    Setup s={.max=N,.rate=48000};EXPECT(VT(Processor,plug)->setup(plug,&s)==OK && on());

    // A thousand notes: each begins and ends once, at the sample and as loud as it was played.
    int played=0;
    while(played<1000){
        int from=played;
        for(int k=0;k<20;k++,played++)note(1,(k*13+played)%7+k*12,played%16,20+k,(k+1)/20.f);
        EXPECT(run(1)==OK);CHECK(out_n==20,"20 notes in, %d out",out_n);
        for(int k=0;k<20;k++)CHECK(is(k,1,(k*13+from+k)%7+k*12,(from+k)%16,32+k)&&out[k].on.velocity==(k+1)/20.f,"note %d is not where it was played: key %d at %d, %g loud",from+k,out[k].on.pitch,out[k].offset,out[k].on.velocity);
        for(int ch=0;ch<2;ch++)for(int i=0;i<N;i++)EXPECT(sound[ch][i]==0);
        for(int k=0;k<20;k++)note(0,k*12,(from+k)%16,20+k,0);
        EXPECT(run(1)==OK);for(int k=0;k<20;k++)CHECK(is(k,0,k*12,(from+k)%16,32+k),"end %d is not where it was let go",from+k);
    }
    CHECK(begun==1000&&ended==1000,"1000 notes: %d beginnings, %d ends",begun,ended);TIDY("a thousand notes");
    // A key there is no octave for is not sent, and an end without a beginning is not either.
    note(1,0,0,120,1);note(0,9,0,120,0);note(0,9,0,40,0);EXPECT(run(1)==OK);CHECK(out_n==0,"%d notes that cannot be",out_n);
    puts("ok 1000 notes: 1000 beginnings and 1000 ends, each at its sample");

    // The sound function forgets every end. After a stop the first block brings them, before anything new.
    turn(WHAT,0,FORGETS/4.);EXPECT(run(1)==OK);
    note(1,5,2,60,.5f);note(1,5,3,64,.5f);EXPECT(run(1)==OK);CHECK(out_n==2&&on_now()==2,"two notes begin, %d are on",on_now());
    note(1,30,2,60,.5f);EXPECT(run(1)==OK);CHECK(out_n==2&&is(0,0,30,2,60)&&is(1,1,30,2,60),"a key that is on begins again without an end");
    EXPECT(off()&&on());
    note(1,0,2,60,.5f);EXPECT(run(1)==OK);
    CHECK(out_n==3&&is(0,0,0,2,60)&&is(1,0,0,3,64)&&is(2,1,0,2,60),"the first block after a stop: %d events, not both ends and then the new note",out_n);
    EXPECT(off()&&on()&&run(1)==OK);TIDY("after a stop");
    EXPECT(off()&&on()&&run(1)==OK);CHECK(out_n==0,"an end comes twice");
    puts("ok a stop: every end in the first block after it, before a new note");

    // Bypass, at its sample. After it the incoming notes go through as they are.
    note(1,0,0,50,1);note(1,100,0,51,1);note(1,101,0,52,1);turn(BYPASS,100,1);EXPECT(run(1)==OK);
    CHECK(out_n==4&&is(0,1,0,0,50)&&is(1,0,100,0,50)&&is(2,1,100,0,51)&&is(3,1,101,0,52),"Bypass at 100: %d events, the first end at %d",out_n,out[1].offset);
    note(0,7,0,51,0);EXPECT(run(1)==OK);CHECK(out_n==1&&is(0,0,7,0,51),"an end does not pass through Bypass");
    turn(BYPASS,60,0);note(1,60,0,70,1);EXPECT(run(1)==OK);
    CHECK(out_n==2&&is(0,0,60,0,52)&&is(1,1,60,0,70),"Bypass off at 60: %d events",out_n);
    EXPECT(off()&&on()&&run(1)==OK);TIDY("Bypass");
    puts("ok Bypass: ends at its sample, then what comes in goes through");

    // A host that takes nothing, or has no list for notes: the ends are not forgotten.
    note(1,3,0,40,1);EXPECT(run(1)==OK);
    refuse=1;EXPECT(off()&&on()&&run(1)==OK);refuse=0;
    EXPECT(run(1)==OK);CHECK(out_n==1&&is(0,0,0,0,40),"an end the host did not take is not told again");
    refuse=1;note(1,3,0,41,1);EXPECT(run(1)==OK);refuse=0;EXPECT(run(1)==OK);CHECK(out_n==0,"a beginning the host did not take gets an end");
    note(1,3,0,42,1);EXPECT(run(1)==OK);EXPECT(run(0)==OK);EXPECT(run(1)==OK);CHECK(out_n==1&&is(0,0,0,0,42),"a block without a list for notes leaves one on");
    // A key that is on begins again, and the host does not take its end: asked once, and told again later.
    note(1,3,0,43,1);EXPECT(run(1)==OK);
    refuse=1;note(1,3,0,43,1);note(1,4,0,44,1);EXPECT(run(1)==OK);CHECK(asked==1,"a host that takes no end is asked %d times",asked);refuse=0;
    EXPECT(run(1)==OK);CHECK(out_n==1&&is(0,0,0,0,43),"a key that began again hangs: %d events",out_n);
    TIDY("a host that takes nothing");
    puts("ok a host that takes no note, or has no list: every end comes later");

    // A list that breaks a rule: nothing of it is sent, what is on ends, and the block is refused.
    note(1,3,0,40,1);EXPECT(run(1)==OK);
    turn(WHAT,0,BREAKS/4.);note(1,5,0,41,1);CHECK(run(1)!=OK,"a list that cannot be is taken");
    CHECK(out_n==1&&is(0,0,0,0,40),"a list that cannot be: %d events, not one end",out_n);
    turn(WHAT,0,OCTAVE);EXPECT(run(1)==OK);CHECK(out_n==0,"%d events after a refused block",out_n);TIDY("a broken list");
    puts("ok a list that breaks a rule: refused whole, and nothing hangs");

    // The end of a key comes in a refused block: what the plug-in holds is forgotten with it.
    turn(WHAT,0,GOES_ON/4.);note(1,0,0,40,1);EXPECT(run(1)==OK);CHECK(out_n==2&&is(0,1,8,0,40),"it does not go on: %d events",out_n);
    note(0,0,0,40,0);over=1;CHECK(run(1)!=OK,"%d frames are taken",N+1);over=0;
    for(int k=0;k<9;k++){EXPECT(run(1)==OK);CHECK(out_n==0,"after a refused block it goes on with a key that nobody holds");}
    note(0,3,0,40,0);EXPECT(run(1)==OK);CHECK(out_n==0,"an end that comes after all: %d events",out_n);
    // As many ends at one sample as there is room for, then two more: refused whole, never two as one.
    turn(WHAT,0,OCTAVE);note(1,0,0,40,1);EXPECT(run(1)==OK&&on_now()==1);
    for(int k=0;k<256;k++)note(0,9,k/128,k%128,0);
    EXPECT(run(1)==OK);CHECK(out_n==1&&is(0,0,9,0,52),"256 ends at one sample: %d events",out_n);
    note(1,0,0,40,1);EXPECT(run(1)==OK&&on_now()==1);
    for(int k=0;k<258;k++)note(0,9,k/128,k<2?40:k%128,0);
    CHECK(run(1)!=OK,"258 ends at one sample are taken");
    EXPECT(run(1)==OK);TIDY("258 ends at one sample");
    puts("ok a refused block: a plug-in that hears notes begins anew");

    // Far too many: no more than there is room for, and nothing hangs.
    turn(WHAT,0,FLOODS/4.);EXPECT(run(1)==OK);
    for(int k=0;k<4;k++){EXPECT(run(1)==OK);CHECK(out_n>0&&out_n<MOST,"a flood: %d events",out_n);CHECK(!wrong,"a flood: %s",why);}
    turn(WHAT,0,OCTAVE);EXPECT(run(1)==OK);EXPECT(off()&&on()&&run(1)==OK);TIDY("a flood");
    puts("ok a flood of notes: bounded, and nothing hangs");
    return close_it();
}
