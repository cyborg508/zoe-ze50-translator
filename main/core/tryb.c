#include "tryb.h"
#include <string.h>

void zl_tryb_init(zl_tryb_t *t, bool bms_tx_potrzebne)
{
    memset(t, 0, sizeof(*t));
    t->bms_tx_potrzebne = bms_tx_potrzebne;
    t->pierwszy_tick = true;
    t->t_styk_brak_us = -1;
}

void zl_tryb_bms_tx(zl_tryb_t *t, bool potrzebne)
{
    t->bms_tx_potrzebne = potrzebne;
    if (t->stan == ZL_TS_NASZ) {
        t->wy.bms_normal = potrzebne;
    }
}

const char *zl_tryb_nazwa(const zl_tryb_t *t)
{
    static const char *const n[] = {"NAGRYWARKA", "wchodze", "NASZ", "wychodze"};
    return n[t->stan];
}

static void przelot(zl_tryb_t *t, bool usterka)
{
    memset(&t->wy, 0, sizeof(t->wy));
    t->stan = ZL_TS_NAGRYWARKA;
    t->usterka = usterka;
    t->zablokowane = usterka;
}

void zl_tryb_awaria(zl_tryb_t *t)
{
    przelot(t, true);
}

bool zl_tryb_zadanie(zl_tryb_t *t, bool automat, bool s1_nasz, bool bateria_milczy, bool auto_spi)
{
    if (!automat) {
        t->auto_przejal = false;  // po powrocie do AUTOMATU zaczynamy od NAGRYWARKI
        return s1_nasz;
    }
    if (auto_spi) {
        t->auto_przejal = false;
    } else if (bateria_milczy) {
        t->auto_przejal = true;
    }
    return t->auto_przejal;
}

zl_tryb_ev_t zl_tryb_tick(zl_tryb_t *t, int64_t now_us, bool s1_nasz, bool auto_spi, bool styk, bool pilne)
{
    bool start = t->pierwszy_tick;
    t->pierwszy_tick = false;
    if (!s1_nasz) {
        t->zablokowane = false;
    }
    switch (t->stan) {
    case ZL_TS_NAGRYWARKA:
        if (s1_nasz && !t->zablokowane) {
            if (auto_spi || start || pilne) {
                t->stan = ZL_TS_WCHODZE;
                t->t_krok_us = now_us;
                t->wy.rel = true;
                t->czeka = false;
            } else if (!t->czeka) {
                t->czeka = true;
                return ZL_TE_CZEKA;
            }
        } else {
            t->czeka = false;
        }
        return ZL_TE_NONE;
    case ZL_TS_WCHODZE:
        if (styk) {
            t->stan = ZL_TS_NASZ;
            t->wy.rs_nisko = true;
            t->wy.auto_normal = true;
            t->wy.bms_normal = t->bms_tx_potrzebne;
            t->wy.nadawaj = true;
            t->usterka = false;
            t->t_styk_brak_us = -1;
            return ZL_TE_NASZ;
        }
        if (now_us - t->t_krok_us > ZL_TRYB_STYK_US) {
            przelot(t, true);
            return ZL_TE_USTERKA_ZAL;
        }
        return ZL_TE_NONE;
    case ZL_TS_NASZ:
        if (!styk) {
            if (t->t_styk_brak_us < 0) {
                t->t_styk_brak_us = now_us;
            } else if (now_us - t->t_styk_brak_us > ZL_TRYB_STYK_US) {
                przelot(t, true);
                return ZL_TE_USTERKA_WYL;
            }
        } else {
            t->t_styk_brak_us = -1;
        }
        if (!s1_nasz) {
            if (auto_spi) {
                memset(&t->wy, 0, sizeof(t->wy));
                t->stan = ZL_TS_WYCHODZE;
                t->t_krok_us = now_us;
                t->czeka = false;
            } else if (!t->czeka) {
                t->czeka = true;
                return ZL_TE_CZEKA;
            }
        } else {
            t->czeka = false;
        }
        return ZL_TE_NONE;
    case ZL_TS_WYCHODZE:
        if (!styk) {
            t->stan = ZL_TS_NAGRYWARKA;
            return ZL_TE_NAGRYWARKA;
        }
        if (now_us - t->t_krok_us > ZL_TRYB_STYK_US) {
            przelot(t, true);
            return ZL_TE_PRZYKLEJONY;
        }
        return ZL_TE_NONE;
    }
    return ZL_TE_NONE;
}
