// Exercise the real private runtime entry points without starting an audio device.
#include <pthread.h>
#include <sched.h>
// Whoever lets our lock go steps aside for a moment while `aside` is set. That is always allowed, and
// a place in wait.c that lets go of the lock where it must not is then open wide enough to be met.
static int aside;
static int let_go(pthread_mutex_t *m){
    int rc=pthread_mutex_unlock(m);
    if(aside)sched_yield();
    return rc;
}
#define pthread_mutex_unlock let_go
#include "../../pkg/vst3/exporter/wait.c"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"wait test failed at line %d: %s (errno %d)\n",__LINE__,#x,errno); exit(1);} } while(0)
enum { THREADS=16 };
static _Atomic uint32_t small;
static _Atomic uint64_t big;
static size_t width;
static void *word;
static long protected_count;
static _Atomic int done,asleep,leave;
static _Atomic long steps;
static const char *part="start";
static uint64_t swap_word(uint64_t x){
    if(width==4)return atomic_exchange(&small,(uint32_t)x);
    return atomic_exchange(&big,x);
}
static void *contend(void *arg){
    for(int i=0;i<2000;i++){
        while(swap_word(1)){asleep++;os_sync_wait_on_address(word,1,width,0);asleep--;}
        long previous=protected_count;
        // Seldom: beside many busy threads each of these costs the lock a turn of 20 ms.
        if(!(i%400))sched_yield();
        protected_count=previous+1;steps++;
        swap_word(0);
        os_sync_wake_by_address_any(word,width,0);
    }
    return arg;
}
static void *sleep_once(void *arg){
    CHECK(os_sync_wait_on_address_with_timeout(word,0,width,0,32,60000000000ULL)>=0);
    done++;
    return arg;
}
static void *noise(void *arg){
    while(!done){
        pthread_mutex_lock(&lock);
        for(Sleeper *s=head;s;s=s->next)pthread_cond_signal(&s->cond);
        pthread_mutex_unlock(&lock);
        usleep(100);
    }
    return arg;
}
// Each part below goes on for this long, and longer only on a machine that gets nothing done.
static int enough(uint64_t since,long n,long least){return n>=least && now_ns()-since>300000000;}
// The gap between a wait's compare and its sleep. One thread says 1 and goes to sleep on it, the other
// answers with 0 and a wake, sooner or later by up to a few microseconds. A wake that falls into a gap
// is lost, and nobody comes to wake the sleeper again.
static void *answer(void *arg){
    unsigned x=7;
    for(;;){
        int turns=0;
        while((width==4?small:big)!=1){if(leave)return arg;if(++turns>2000)sched_yield();}
        x=x*1103515245u+12345u;
        for(volatile unsigned i=(x>>16)%1500;i;i--){}
        swap_word(0);
        os_sync_wake_by_address_any(word,width,0);
    }
}
static void test_gap(void){
    pthread_t t;
    part="a wake just before the sleep";
    leave=0;aside=1;
    CHECK(!pthread_create(&t,NULL,answer,NULL));
    uint64_t start=now_ns();
    for(long n=0;!enough(start,n,100);n++){
        swap_word(1);
        while((width==4?small:big)==1)os_sync_wait_on_address(word,1,width,0);
        steps++;
    }
    leave=1;
    CHECK(!pthread_join(t,NULL));
    aside=0;
}
// Time-outs against wake-ups. The word stays 0, so every wait goes to sleep, and each wake that says it
// woke somebody has to be matched by one wait that says it was woken, however close its time was.
static _Atomic long woken;
static _Atomic int left;
static void *doze(void *arg){
    int k=(int)(intptr_t)arg;
    unsigned x=(unsigned)k*77+1;
    while(!leave){
        x=x*1103515245u+12345u;
        int rc=k%4?os_sync_wait_on_address_with_timeout(word,0,width,0,32,1000+(x>>8)%50000)
                  :os_sync_wait_on_address(word,0,width,0);
        CHECK(rc>=0 || errno==ETIMEDOUT);
        if(rc>=0){woken++;steps++;}
    }
    left++;
    return arg;
}
static void test_close(void){
    pthread_t t[THREADS];
    part="time-outs against wake-ups";
    woken=0;leave=left=0;
    for(int i=0;i<THREADS;i++)CHECK(!pthread_create(&t[i],NULL,doze,(void *)(intptr_t)i));
    long wakes=0;
    for(uint64_t start=now_ns();!enough(start,wakes,100);){
        if(!os_sync_wake_by_address_any(word,width,0))wakes++;
        else usleep(100); // nobody sleeps: let them have the processor
    }
    for(int i=0;woken<wakes && i<10000;i++)usleep(1000);
    CHECK(woken==wakes);
    leave=1;
    while(left<THREADS){os_sync_wake_by_address_all(word,width,0);usleep(100);}
    for(int i=0;i<THREADS;i++)CHECK(!pthread_join(t[i],NULL));
    CHECK(!head);
}
// Slow or stuck? A busy machine may take its time, a lost wake-up never ends. A thread of
// its own looks, so that no thread of the test stands still for it.
static void *watch(void *arg){
    long last=-1;
    int still=0,all=0;
    while(still<20 && all<240){
        sleep(1);
        long now=steps;
        still=now==last?still+1:0;
        last=now;
        all++;
    }
    fprintf(stderr,"wait test: %s. %s, %zu bits, %s, %ld steps done, the word is %llu, %d threads wait for the lock\n",
        still<20?"too slow, 240 s":"stuck, no step in 20 s",native?"Apple":"pthread",width*8,part,last,
        (unsigned long long)(width==4?small:big),(int)asleep);
    _exit(1);
    return arg;
}
static void test_width(void){
    pthread_t t[THREADS];
    part="one lock";
    protected_count=0;
    for(int i=0;i<THREADS;i++)CHECK(!pthread_create(&t[i],NULL,contend,NULL));
    for(int i=0;i<THREADS;i++)CHECK(!pthread_join(t[i],NULL));
    CHECK(protected_count==THREADS*2000);
    test_gap();
    part="late, timed and woken";
    // Store and wake before entry. Compare must keep the late thread awake.
    swap_word(width==4?1:1ULL<<32);
    os_sync_wake_by_address_all(word,width,0);
    CHECK(os_sync_wait_on_address(word,0,width,0)>=0);
    swap_word(0);
    CHECK(os_sync_wait_on_address_with_timeout(word,0,width,0,32,0)==-1 && errno==EINVAL);
    done=0;
    if(!native)CHECK(!pthread_create(&t[0],NULL,noise,NULL));
    uint64_t start=now_ns();
    CHECK(os_sync_wait_on_address_with_timeout(word,0,width,0,32,10000000)==-1 && errno==ETIMEDOUT);
    uint64_t elapsed=now_ns()-start;
    done=1;
    if(!native)CHECK(!pthread_join(t[0],NULL));
    CHECK(elapsed>=9000000 && elapsed<60000000000ULL);
    if(!native){
        done=0;
        for(int i=0;i<THREADS;i++)CHECK(!pthread_create(&t[i],NULL,sleep_once,NULL));
        for(;;){
            pthread_mutex_lock(&lock);
            int n=waiting(word,width);
            pthread_mutex_unlock(&lock);
            if(n==THREADS)break;
            usleep(100);
        }
        CHECK(!os_sync_wake_by_address_any(word,width,0));
        while(!done)usleep(100);
        CHECK(done==1);
        CHECK(!os_sync_wake_by_address_all(word,width,0));
        for(int i=0;i<THREADS;i++)CHECK(!pthread_join(t[i],NULL));
        CHECK(done==THREADS && !head);
        CHECK(os_sync_wake_by_address_all(word,width,0)==-1 && errno==ENOENT);
        test_close();
    }
    printf("%s, %zu bits, %d threads, %ld increments, timeout %.2f ms\n",
           native?"Apple":"pthread",width*8,THREADS,protected_count,elapsed/1e6);
}
int main(void){
    setvbuf(stdout,NULL,_IOLBF,0);
    pthread_t watcher;
    CHECK(!pthread_create(&watcher,NULL,watch,NULL) && !pthread_detach(watcher));
    width=4;word=&small;test_width();
    width=8;word=&big;test_width();
    return 0;
}
