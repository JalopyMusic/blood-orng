// Remove when Blood itself no longer needs macOS 14.4.
// Blood uses private, aligned words. Never mix Apple waiters and local wakers.
// The names are hidden in this image and cannot intercept calls in the host.
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#define OURS __attribute__((visibility("hidden")))
typedef int (*Wait)(void *,uint64_t,size_t,uint32_t);
typedef int (*Timed)(void *,uint64_t,size_t,uint32_t,uint32_t,uint64_t);
typedef int (*Wake)(void *,size_t,uint32_t);
static Wait apple_wait;
static Timed apple_timeout;
static Wake apple_any,apple_all;
static int native;
#ifndef ORNG_TEST_OLD_MAC
__attribute__((constructor)) static void resolve(void){
    // Ask the system library itself. Another plug-in may export these names.
    void *sys=dlopen("/usr/lib/libSystem.B.dylib",RTLD_LAZY|RTLD_NOLOAD);
    if(!sys)return;
    apple_wait=(Wait)dlsym(sys,"os_sync_wait_on_address");
    apple_timeout=(Timed)dlsym(sys,"os_sync_wait_on_address_with_timeout");
    apple_any=(Wake)dlsym(sys,"os_sync_wake_by_address_any");
    apple_all=(Wake)dlsym(sys,"os_sync_wake_by_address_all");
    native=apple_wait && apple_timeout && apple_any && apple_all;
    dlclose(sys); // Balance the lookup. This image links libSystem directly.
}
#endif

// A waiter lives on its thread's stack until it unlinks under the same
// mutex used for compare, enqueue and signal. A wake just before compare
// sees no waiter, but the compare then sees the caller's preceding store.
typedef struct Sleeper {
    struct Sleeper *next;
    void *at;
    size_t size;
    int ready;
    pthread_cond_t cond;
} Sleeper;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static Sleeper *head;
static int error_code(int code){errno=code;return -1;}
static int valid(void *at,size_t size,uint32_t flags){
    return at && !flags && (size==4 || size==8) && (uintptr_t)at%size==0;
}
static int waiting(void *at,size_t size){
    int count=0;
    for(Sleeper *s=head;s;s=s->next)if(s->at==at && !s->ready){
        if(s->size!=size)return -1;
        count++;
    }
    return count;
}
static void finish(void *arg){
    Sleeper *s=arg;
    Sleeper **p=&head;
    while(*p!=s)p=&(*p)->next;
    *p=s->next;
    pthread_mutex_unlock(&lock);
    pthread_cond_destroy(&s->cond);
}
static uint64_t now_ns(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);}
static int park(void *at,uint64_t value,size_t size,uint32_t flags,uint64_t timeout){
    if(!valid(at,size,flags))return error_code(EINVAL);
    uint64_t start=timeout?now_ns():0;
    pthread_mutex_lock(&lock);
    int count=waiting(at,size);
    int equal=size==4 ? atomic_load((_Atomic uint32_t *)at)==(uint32_t)value
                      : atomic_load((_Atomic uint64_t *)at)==value;
    if(count<0 || !equal){
        pthread_mutex_unlock(&lock);
        return count<0?error_code(EINVAL):count;
    }
    Sleeper s={.at=at,.size=size,.next=head,.cond=PTHREAD_COND_INITIALIZER};
    head=&s;
    int rc=0;
    pthread_cleanup_push(finish,&s);
    while(!s.ready && !rc){
        if(!timeout)rc=pthread_cond_wait(&s.cond,&lock);
        else{
            uint64_t elapsed=now_ns()-start;
            if(elapsed>=timeout){rc=ETIMEDOUT;break;}
            uint64_t left=timeout-elapsed;
            struct timespec delta={(time_t)(left/1000000000),(long)(left%1000000000)};
            rc=pthread_cond_timedwait_relative_np(&s.cond,&lock,&delta);
        }
    }
    if(s.ready)rc=0;
    count=waiting(at,size);
    pthread_cleanup_pop(1);
    return rc?error_code(rc):count;
}
static int wake(void *at,size_t size,uint32_t flags,int all){
    if(!valid(at,size,flags))return error_code(EINVAL);
    pthread_mutex_lock(&lock);
    int count=waiting(at,size);
    if(count>0)for(Sleeper *s=head;s;s=s->next)if(s->at==at && !s->ready){
        s->ready=1;
        pthread_cond_signal(&s->cond);
        if(!all)break;
    }
    pthread_mutex_unlock(&lock);
    return count>0?0:error_code(count<0?EINVAL:ENOENT);
}
OURS int os_sync_wait_on_address(void *at,uint64_t value,size_t size,uint32_t flags){
    return native?apple_wait(at,value,size,flags):park(at,value,size,flags,0);
}
OURS int os_sync_wait_on_address_with_timeout(void *at,uint64_t value,size_t size,
                                             uint32_t flags,uint32_t clock,uint64_t ns){
    if(native)return apple_timeout(at,value,size,flags,clock,ns);
    if(clock!=32 || !ns)return error_code(EINVAL); // OS_CLOCK_MACH_ABSOLUTE_TIME
    return park(at,value,size,flags,ns);
}
OURS int os_sync_wake_by_address_all(void *at,size_t size,uint32_t flags){
    return native?apple_all(at,size,flags):wake(at,size,flags,1);
}
OURS int os_sync_wake_by_address_any(void *at,size_t size,uint32_t flags){
    return native?apple_any(at,size,flags):wake(at,size,flags,0);
}
