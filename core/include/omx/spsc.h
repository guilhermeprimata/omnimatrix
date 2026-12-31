#ifndef OMX_SPSC_H
#define OMX_SPSC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(OMX_TARGET_FM1)
/* JieLi pi32v2 Clang lacks <stdatomic.h> __sync_val_compare_and_swap_4.
 * Single-core ARM/pi32v2 main-loop <-> audio-ISR SPSC uses volatile + compiler barrier. */
typedef volatile uint32_t omx_atomic_u32_t;
#define OMX_ATOM_INIT(v)     (v)
#define OMX_ATOM_LOAD(a)     (*(a))
#define OMX_ATOM_STORE(a, v) do { __asm__ volatile("" ::: "memory"); *(a) = (v); __asm__ volatile("" ::: "memory"); } while (0)
#else
#include <stdatomic.h>
typedef _Atomic uint32_t omx_atomic_u32_t;
#define OMX_ATOM_INIT(v)     (v)
#define OMX_ATOM_LOAD(a)     atomic_load_explicit((a), memory_order_acquire)
#define OMX_ATOM_STORE(a, v) atomic_store_explicit((a), (v), memory_order_release)
#endif

#define OMX_SPSC_CAP 64u /* power of 2 */

typedef struct {
    uint8_t  type;
    uint8_t  a;
    uint8_t  b;
    uint8_t  c;
    int32_t  i32;
    float    f32;
} omx_msg_t;

typedef struct {
    omx_msg_t        buf[OMX_SPSC_CAP];
    omx_atomic_u32_t head;
    omx_atomic_u32_t tail;
} omx_spsc_t;

static inline void omx_spsc_init(omx_spsc_t *q)
{
    OMX_ATOM_STORE(&q->head, 0u);
    OMX_ATOM_STORE(&q->tail, 0u);
}

static inline bool omx_spsc_push(omx_spsc_t *q, const omx_msg_t *msg)
{
    uint32_t h = OMX_ATOM_LOAD(&q->head);
    uint32_t next = (h + 1u) & (OMX_SPSC_CAP - 1u);
    if (next == OMX_ATOM_LOAD(&q->tail)) {
        return false;
    }
    q->buf[h] = *msg;
    OMX_ATOM_STORE(&q->head, next);
    return true;
}

static inline bool omx_spsc_pop(omx_spsc_t *q, omx_msg_t *out)
{
    uint32_t t = OMX_ATOM_LOAD(&q->tail);
    if (t == OMX_ATOM_LOAD(&q->head)) {
        return false;
    }
    *out = q->buf[t];
    OMX_ATOM_STORE(&q->tail, (t + 1u) & (OMX_SPSC_CAP - 1u));
    return true;
}

#endif /* OMX_SPSC_H */
