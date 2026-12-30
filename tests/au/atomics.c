// Only for the thread sanitizer run. The Blood edge reaches the atomics by
// their C names, and the system's copies are not built for the sanitizer, so
// it would not know which words two threads share on purpose. These are the
// same operations, compiled with the sanitizer.
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#define BOTH(bits, n) \
    uint##bits##_t __atomic_load_##n(_Atomic uint##bits##_t *p, int order) { (void)order; return atomic_load(p); } \
    void __atomic_store_##n(_Atomic uint##bits##_t *p, uint##bits##_t v, int order) { (void)order; atomic_store(p, v); } \
    uint##bits##_t __atomic_exchange_##n(_Atomic uint##bits##_t *p, uint##bits##_t v, int order) { (void)order; return atomic_exchange(p, v); } \
    uint##bits##_t __atomic_fetch_add_##n(_Atomic uint##bits##_t *p, uint##bits##_t v, int order) { (void)order; return atomic_fetch_add(p, v); } \
    uint##bits##_t __atomic_fetch_sub_##n(_Atomic uint##bits##_t *p, uint##bits##_t v, int order) { (void)order; return atomic_fetch_sub(p, v); } \
    bool __atomic_compare_exchange_##n(_Atomic uint##bits##_t *p, uint##bits##_t *was, uint##bits##_t v, int order, int otherwise) { \
        (void)order; (void)otherwise; return atomic_compare_exchange_strong(p, was, v); }
BOTH(32, 4)
BOTH(64, 8)
