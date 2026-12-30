// How this thread counts: its rounding, and whether tiny numbers are zero.
#pragma once
#include <stdint.h>
#if defined(__aarch64__)
#define TINY (1u<<24)  // tiny numbers are zero
#define ROUND (3u<<22) // another rounding
static uint64_t way(void){uint64_t x;__asm__ volatile("mrs %0, fpcr":"=r"(x));return x;}
static void go(uint64_t x){__asm__ volatile("msr fpcr, %0"::"r"(x));}
#else
#include <immintrin.h>
#define TINY 0x8040u
#define ROUND 0x6000u
static uint64_t way(void){return _mm_getcsr()&0xffc0u;}
static void go(uint64_t x){_mm_setcsr((unsigned)x);}
#endif
// Where a test begins. A block before it may have left the thread changed.
static uint64_t plain_way(void){return way() & ~(uint64_t)TINY;}
