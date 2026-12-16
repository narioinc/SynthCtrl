#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include "sc_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Must be a power of 2 for lock-free bitmask wrap */
#define SC_MIDI_RING_CAP  512u
#define SC_MIDI_RING_MASK (SC_MIDI_RING_CAP - 1u)

typedef struct {
    sc_usb_midi_pkt_t buf[SC_MIDI_RING_CAP];
    _Atomic uint32_t  head;
    _Atomic uint32_t  tail;
} sc_midi_ring_t;

static inline void sc_midi_ring_init(sc_midi_ring_t *r) {
    atomic_init(&r->head, 0u);
    atomic_init(&r->tail, 0u);
}

static inline bool sc_midi_ring_push(sc_midi_ring_t *r, sc_usb_midi_pkt_t pkt) {
    uint32_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if ((head - tail) >= SC_MIDI_RING_CAP) {
        return false;
    }
    r->buf[head & SC_MIDI_RING_MASK] = pkt;
    atomic_store_explicit(&r->head, head + 1u, memory_order_release);
    return true;
}

static inline bool sc_midi_ring_pop(sc_midi_ring_t *r, sc_usb_midi_pkt_t *out_pkt) {
    uint32_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    uint32_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (tail == head) {
        return false;
    }
    *out_pkt = r->buf[tail & SC_MIDI_RING_MASK];
    atomic_store_explicit(&r->tail, tail + 1u, memory_order_release);
    return true;
}

static inline uint32_t sc_midi_ring_count(const sc_midi_ring_t *r) {
    uint32_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    uint32_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    return head - tail;
}

#ifdef __cplusplus
}
#endif
