/* ARMv5 kennt kein LDREX/STREX. Die __sync_*-Funktionen, die Zig nicht mitbringt,
 * laufen hier ueber den Kernel-Helfer __kuser_cmpxchg (Documentation/arm/kernel_user_helpers). */
#include <stdint.h>
typedef int (*cas_fn)(int32_t oldv, int32_t newv, volatile int32_t *p);
#define kuser_cas ((cas_fn)0xffff0fc0)

/* aendert das Teilfeld im umgebenden 32-Bit-Wort, liefert den alten Wert */
static inline uint32_t rmw(volatile void *ptr, unsigned size, int op, uint32_t val, uint32_t expect) {
    volatile int32_t *w = (volatile int32_t *)((uintptr_t)ptr & ~(uintptr_t)3);
    const unsigned sh = ((uintptr_t)ptr & 3) * 8;
    const uint32_t mask = (size == 4 ? 0xffffffffu : ((1u << (size * 8)) - 1)) << sh;
    uint32_t oldw, neww, old;
    do {
        oldw = (uint32_t)*w;
        old = (oldw & mask) >> sh;
        uint32_t n;
        switch (op) {
            case 0: n = old + val; break;
            case 1: n = old - val; break;
            case 2: n = old & val; break;
            case 3: n = old | val; break;
            case 4: n = old ^ val; break;
            case 7: n = ~(old & val); break;              /* nand */
            case 8: n = old < val ? old : val; break;     /* umin */
            case 9: n = old > val ? old : val; break;     /* umax */
            case 10: case 11: {                           /* min/max mit Vorzeichen */
                const unsigned r = 32 - size * 8;
                const int32_t a = (int32_t)(old << r) >> r, b = (int32_t)(val << r) >> r;
                n = (op == 10 ? a < b : a > b) ? old : val;
                break;
            }
            case 5: n = val; break;                       /* exchange */
            default:                                      /* compare and swap */
                if (old != (expect & (mask >> sh))) return old;
                n = val;
        }
        neww = (oldw & ~mask) | ((n << sh) & mask);
    } while (kuser_cas((int32_t)oldw, (int32_t)neww, w));
    return old;
}

#define SYM(name, N) __asm__(#name "_" #N)
#define DEF(N, T) \
    T fa_add_##N(volatile void *p, T v) SYM(__sync_fetch_and_add, N); \
    T fa_add_##N(volatile void *p, T v) { return rmw(p, N, 0, v, 0); } \
    T fa_sub_##N(volatile void *p, T v) SYM(__sync_fetch_and_sub, N); \
    T fa_sub_##N(volatile void *p, T v) { return rmw(p, N, 1, v, 0); } \
    T fa_and_##N(volatile void *p, T v) SYM(__sync_fetch_and_and, N); \
    T fa_and_##N(volatile void *p, T v) { return rmw(p, N, 2, v, 0); } \
    T fa_or_##N(volatile void *p, T v) SYM(__sync_fetch_and_or, N); \
    T fa_or_##N(volatile void *p, T v) { return rmw(p, N, 3, v, 0); } \
    T fa_xor_##N(volatile void *p, T v) SYM(__sync_fetch_and_xor, N); \
    T fa_xor_##N(volatile void *p, T v) { return rmw(p, N, 4, v, 0); } \
    T fa_nand_##N(volatile void *p, T v) SYM(__sync_fetch_and_nand, N); \
    T fa_nand_##N(volatile void *p, T v) { return rmw(p, N, 7, v, 0); } \
    T fa_umin_##N(volatile void *p, T v) SYM(__sync_fetch_and_umin, N); \
    T fa_umin_##N(volatile void *p, T v) { return rmw(p, N, 8, v, 0); } \
    T fa_umax_##N(volatile void *p, T v) SYM(__sync_fetch_and_umax, N); \
    T fa_umax_##N(volatile void *p, T v) { return rmw(p, N, 9, v, 0); } \
    T fa_min_##N(volatile void *p, T v) SYM(__sync_fetch_and_min, N); \
    T fa_min_##N(volatile void *p, T v) { return rmw(p, N, 10, v, 0); } \
    T fa_max_##N(volatile void *p, T v) SYM(__sync_fetch_and_max, N); \
    T fa_max_##N(volatile void *p, T v) { return rmw(p, N, 11, v, 0); } \
    T tas_##N(volatile void *p, T v) SYM(__sync_lock_test_and_set, N); \
    T tas_##N(volatile void *p, T v) { return rmw(p, N, 5, v, 0); } \
    T vcas_##N(volatile void *p, T o, T v) SYM(__sync_val_compare_and_swap, N); \
    T vcas_##N(volatile void *p, T o, T v) { return rmw(p, N, 6, v, o); } \
    _Bool bcas_##N(volatile void *p, T o, T v) SYM(__sync_bool_compare_and_swap, N); \
    _Bool bcas_##N(volatile void *p, T o, T v) { return (T)rmw(p, N, 6, v, o) == o; }
DEF(1, uint8_t)
DEF(2, uint16_t)
DEF(4, uint32_t)
void sync_sync(void) __asm__("__sync_synchronize");
void sync_sync(void) { __asm__ volatile("" ::: "memory"); } /* ein Kern */

/* 64 Bit: ein gemeinsames Schloss. sched_yield statt Warteschleife, weil unter
 * Echtzeit-Prioritaeten auf einem Kern sonst nichts vorankaeme. */
#include <sched.h>
static volatile int32_t lock64;
static void lock(void) { while (kuser_cas(0, 1, &lock64)) sched_yield(); }
static void unlock(void) { __asm__ volatile("" ::: "memory"); lock64 = 0; }
#define OP8(fn, sym, expr)                                              \
    uint64_t fn(volatile void *p, uint64_t v) __asm__(sym);             \
    uint64_t fn(volatile void *p, uint64_t v) {                         \
        volatile uint64_t *q = p;                                       \
        lock(); const uint64_t o = *q; *q = (expr); unlock(); return o; \
    }
OP8(add8, "__sync_fetch_and_add_8", o + v)
OP8(sub8, "__sync_fetch_and_sub_8", o - v)
OP8(and8, "__sync_fetch_and_and_8", o & v)
OP8(or8, "__sync_fetch_and_or_8", o | v)
OP8(xor8, "__sync_fetch_and_xor_8", o ^ v)
OP8(nand8, "__sync_fetch_and_nand_8", ~(o & v))
OP8(tas8, "__sync_lock_test_and_set_8", v)
OP8(umin8, "__sync_fetch_and_umin_8", o < v ? o : v)
OP8(umax8, "__sync_fetch_and_umax_8", o > v ? o : v)
OP8(min8, "__sync_fetch_and_min_8", (int64_t)o < (int64_t)v ? o : v)
OP8(max8, "__sync_fetch_and_max_8", (int64_t)o > (int64_t)v ? o : v)
uint64_t vcas8(volatile void *p, uint64_t e, uint64_t v) __asm__("__sync_val_compare_and_swap_8");
uint64_t vcas8(volatile void *p, uint64_t e, uint64_t v) {
    volatile uint64_t *q = p;
    lock(); const uint64_t o = *q; if (o == e) *q = v; unlock(); return o;
}
_Bool bcas8(volatile void *p, uint64_t e, uint64_t v) __asm__("__sync_bool_compare_and_swap_8");
_Bool bcas8(volatile void *p, uint64_t e, uint64_t v) { return vcas8(p, e, v) == e; }
