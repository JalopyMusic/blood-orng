// Blood 0.0.28 calls the compiler atomic ABI by address. The MSVC target
// has no libatomic. Supply its aligned 32/64-bit operations directly with
// Clang intrinsics. Every caller requests sequential consistency (order 5).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>

#define ATOMICS(N,T) \
T __atomic_load_##N(T *p, int order) { return __atomic_load_n(p,5); } \
void __atomic_store_##N(T *p,T x,int order) { __atomic_store_n(p,x,5); } \
T __atomic_exchange_##N(T *p,T x,int order) { return __atomic_exchange_n(p,x,5); } \
T __atomic_fetch_add_##N(T *p,T x,int order) { return __atomic_fetch_add(p,x,5); } \
bool __atomic_compare_exchange_##N(T *p,T *old,T x,int order,int failure) { \
    return __atomic_compare_exchange_n(p,old,x,false,5,5); \
}
ATOMICS(4,uint32_t)
ATOMICS(8,uint64_t)
uint32_t __atomic_fetch_sub_4(uint32_t *p,uint32_t x,int order) { return __atomic_fetch_sub(p,x,5); }

// Private to this image. The native package uses only nonrecursive locks
// with the default attributes. SRW locks own no resources when unlocked.
int pthread_mutex_init(SRWLOCK *p,void *how) {
    if(how)return ERROR_INVALID_PARAMETER;
    InitializeSRWLock(p);
    return 0;
}
int pthread_mutex_lock(SRWLOCK *p) { AcquireSRWLockExclusive(p); return 0; }
int pthread_mutex_unlock(SRWLOCK *p) { ReleaseSRWLockExclusive(p); return 0; }
int pthread_mutex_destroy(SRWLOCK *p) { (void)p; return 0; }
uint64_t pthread_self(void) { return GetCurrentThreadId(); }
int sched_yield(void) { SwitchToThread(); return 0; }
