// Bufor pierścieniowy jeden-producent / jeden-konsument.
// Producent = przerwanie TWAI (jedna magistrala), konsument = zadanie zapisu.
// Funkcje są inline, żeby trafiły do IRAM razem z callbackiem przerwania.
#pragma once

#include <stddef.h>
#include "ramka.h"

typedef struct {
    zl_frame_t *buf;
    uint32_t    mask;     // rozmiar - 1 (rozmiar = potęga dwójki)
    uint32_t    head;     // pisze tylko producent
    uint32_t    tail;     // pisze tylko konsument
    uint32_t    dropped;  // ramki odrzucone, bo bufor był pełny (pisze producent)
    uint32_t    peak;     // największe zapełnienie (pisze producent)
} zl_ring_t;

static inline void zl_ring_init(zl_ring_t *r, zl_frame_t *storage, uint32_t size_pow2)
{
    r->buf = storage;
    r->mask = size_pow2 - 1;
    r->head = r->tail = r->dropped = r->peak = 0;
}

static inline __attribute__((always_inline)) bool zl_ring_push(zl_ring_t *r, const zl_frame_t *f)
{
    uint32_t head = r->head;
    uint32_t used = head - __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE);
    if (used > r->mask) {
        r->dropped++;
        return false;
    }
    r->buf[head & r->mask] = *f;
    if (used + 1 > r->peak) {
        r->peak = used + 1;
    }
    __atomic_store_n(&r->head, head + 1, __ATOMIC_RELEASE);
    return true;
}

static inline const zl_frame_t *zl_ring_peek(zl_ring_t *r)
{
    uint32_t tail = r->tail;
    if (tail == __atomic_load_n(&r->head, __ATOMIC_ACQUIRE)) {
        return NULL;
    }
    return &r->buf[tail & r->mask];
}

static inline void zl_ring_pop(zl_ring_t *r)
{
    __atomic_store_n(&r->tail, r->tail + 1, __ATOMIC_RELEASE);
}

static inline uint32_t zl_ring_count(zl_ring_t *r)
{
    return __atomic_load_n(&r->head, __ATOMIC_ACQUIRE) - r->tail;
}
