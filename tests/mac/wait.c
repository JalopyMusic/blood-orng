// Exercise the real private runtime entry points without starting an audio device.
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
static _Atomic int done;
static uint64_t swap_word(uint64_t x){
    if(width==4)return atomic_exchange(&small,(uint32_t)x);
    return atomic_exchange(&big,x);
}
static void *contend(void *arg){
    for(int i=0;i<2000;i++){
        while(swap_word(1))os_sync_wait_on_address(word,1,width,0);
        long previous=protected_count;
        if(!(i%17))sched_yield();
        protected_count=previous+1;
        swap_word(0);
        os_sync_wake_by_address_any(word,width,0);
    }
    return arg;
}
static void *sleep_once(void *arg){
    CHECK(os_sync_wait_on_address_with_timeout(word,0,width,0,32,3000000000ULL)>=0);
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
static void test_width(void){
    pthread_t t[THREADS];
    protected_count=0;
    for(int i=0;i<THREADS;i++)CHECK(!pthread_create(&t[i],NULL,contend,NULL));
    for(int i=0;i<THREADS;i++)CHECK(!pthread_join(t[i],NULL));
    CHECK(protected_count==THREADS*2000);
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
    CHECK(elapsed>=9000000 && elapsed<1000000000);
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
    }
    printf("%s, %zu bits, %d threads, %ld increments, timeout %.2f ms\n",
           native?"Apple":"pthread",width*8,THREADS,protected_count,elapsed/1e6);
}
int main(void){
    alarm(30);
    width=4;word=&small;test_width();
    width=8;word=&big;test_width();
    return 0;
}
