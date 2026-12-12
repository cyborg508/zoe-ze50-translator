#include "budzenie.h"

#include <stdio.h>

#define GAP_US (3 * 1000000LL)  // 30 okresów 0x423 bez ramki = auto śpi

void zl_wake_init(zl_wake_t *w, uint32_t deadline_ms)
{
    *w = (zl_wake_t){
        .gap_us = GAP_US,
        .deadline_us = (int64_t)deadline_ms * 1000,
        .dt_tl_bms_us = -1,
        .dt_lbc_us = -1,
        .dt_bat_auto_us = -1,
    };
}

static bool is_translator_on_bms(uint32_t id)
{
    return id == 0x373 || id == 0x375 || id == 0x376 || id == 0x0EE;
}

static bool is_battery_on_auto(uint32_t id)
{
    return id == 0x155 || id == 0x424;
}

static void mark(int64_t *slot, const zl_wake_t *w, int64_t t_us)
{
    if (*slot < 0) {
        *slot = t_us - w->start_us;
    }
}

zl_wake_ev_t zl_wake_frame(zl_wake_t *w, const zl_frame_t *f)
{
    // Strażnik steruje trybem (AUTOMAT, S1 przy martwej baterii): dowodem są tylko pełne ramki danych.
    if (f->flags & (ZL_FLAG_EXT | ZL_FLAG_RTR)) {
        return ZL_WAKE_NONE;
    }
    if (f->bus == ZL_BUS_AUTO && f->id == ZL_ID_EVC_WAKE) {
        if (f->dlc != 8) {
            return ZL_WAKE_NONE;  // jak silnik: krótka 0x423 nie budzi
        }
        w->last_wake_us = f->t_us;
        if (!w->awake) {
            w->awake = true;
            w->done = false;
            w->start_us = f->t_us;
            w->dt_tl_bms_us = w->dt_lbc_us = w->dt_bat_auto_us = -1;
            w->attempts++;
            return ZL_WAKE_START;
        }
        return ZL_WAKE_NONE;
    }
    if (!w->awake) {
        return ZL_WAKE_NONE;
    }
    if (f->bus == ZL_BUS_BMS && is_translator_on_bms(f->id)) {
        mark(&w->dt_tl_bms_us, w, f->t_us);
    } else if (f->bus == ZL_BUS_AUTO && is_battery_on_auto(f->id)) {
        mark(&w->dt_bat_auto_us, w, f->t_us);
    } else if (f->bus == ZL_BUS_BMS && f->id == ZL_ID_LBC_ALIVE && f->dlc >= 6 && w->dt_lbc_us < 0) {
        // dlc >= 6 jak zrodlo 0x0F8 w silniku (napiecie/prad w B2-B5); krótsza nie dowodzi, że LBC żyje
        mark(&w->dt_lbc_us, w, f->t_us);
        // Spóźnienie tylko wtedy, gdy alarm podniosło TO budzenie (done po FAIL);
        // alarm z poprzedniego budzenia zgasi zwykłe OK w terminie.
        if (w->alarm && w->done) {
            w->alarm = false;
            return ZL_WAKE_LATE;
        }
    }
    return ZL_WAKE_NONE;
}

zl_wake_ev_t zl_wake_tick(zl_wake_t *w, int64_t now_us)
{
    if (!w->awake) {
        return ZL_WAKE_NONE;
    }
    if (!w->done && now_us - w->start_us >= w->deadline_us) {
        w->done = true;
        if (w->dt_lbc_us >= 0) {
            w->alarm = false;
            return ZL_WAKE_OK;
        }
        w->alarm = true;
        w->fails++;
        return ZL_WAKE_FAIL;
    }
    if (now_us - w->last_wake_us >= w->gap_us) {
        w->awake = false;
        return ZL_WAKE_SLEEP;
    }
    return ZL_WAKE_NONE;
}

bool zl_wake_bateria_milczy(const zl_wake_t *w, int64_t now_us)
{
    return w->awake && w->done && w->dt_lbc_us < 0 && now_us - w->last_wake_us < ZL_WAKE_SWIEZE_US;
}

static int put_ms(char *out, size_t cap, const char *name, int64_t dt_us)
{
    if (dt_us < 0) {
        return snprintf(out, cap, "%s=brak", name);
    }
    return snprintf(out, cap, "%s=%lldms", name, (long long)(dt_us / 1000));
}

size_t zl_wake_describe(const zl_wake_t *w, char *out, size_t cap)
{
    size_t n = 0;
    const struct {
        const char *name;
        int64_t dt;
    } parts[] = {
        {"lbc", w->dt_lbc_us},
        {"tlum_bms", w->dt_tl_bms_us},
        {"auto_bat", w->dt_bat_auto_us},
    };
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]) && n < cap; i++) {
        if (i) {
            n += (size_t)snprintf(out + n, cap - n, " ");
        }
        if (n < cap) {
            n += (size_t)put_ms(out + n, cap - n, parts[i].name, parts[i].dt);
        }
    }
    return n < cap ? n : cap - 1;
}
