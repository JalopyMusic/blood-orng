// Blood calls the system's __atomic functions, and the thread checker cannot look into
// those. Loaded with the test, this library puts its own in their place. They do the same
// and are built with the checker, so it learns who waited for whom.
#include <stdint.h>
#define SWAP(system,mine) __attribute__((used,section("__DATA,__interpose"))) static const struct {const void *to,*from;} \
    swap_##mine={(const void *)mine,(const void *)system}
#define SIZE(n,T) \
    T sys_swap##n(volatile T *,T,int) __asm__("___atomic_exchange_" #n); \
    T sys_load##n(const volatile T *,int) __asm__("___atomic_load_" #n); \
    void sys_store##n(volatile T *,T,int) __asm__("___atomic_store_" #n); \
    T sys_add##n(volatile T *,T,int) __asm__("___atomic_fetch_add_" #n); \
    T sys_sub##n(volatile T *,T,int) __asm__("___atomic_fetch_sub_" #n); \
    T my_swap##n(volatile T *p,T v,int o){(void)o;return __atomic_exchange_n(p,v,__ATOMIC_SEQ_CST);} \
    T my_load##n(const volatile T *p,int o){(void)o;return __atomic_load_n(p,__ATOMIC_SEQ_CST);} \
    void my_store##n(volatile T *p,T v,int o){(void)o;__atomic_store_n(p,v,__ATOMIC_SEQ_CST);} \
    T my_add##n(volatile T *p,T v,int o){(void)o;return __atomic_fetch_add(p,v,__ATOMIC_SEQ_CST);} \
    T my_sub##n(volatile T *p,T v,int o){(void)o;return __atomic_fetch_sub(p,v,__ATOMIC_SEQ_CST);} \
    SWAP(sys_swap##n,my_swap##n);SWAP(sys_load##n,my_load##n);SWAP(sys_store##n,my_store##n); \
    SWAP(sys_add##n,my_add##n);SWAP(sys_sub##n,my_sub##n)
SIZE(4,uint32_t);
SIZE(8,uint64_t);
