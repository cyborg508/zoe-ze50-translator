// Testy maszyny trybu na PC: make -C test test_tryb
#include <stdio.h>
#include "tryb.h"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { checks++; long long _a = (long long)(a), _b = (long long)(b); if (_a != _b) { failures++; printf("FAIL %s:%d: %s=%lld != %lld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)

int main(void)
{
    zl_tryb_t t;
    zl_tryb_init(&t, false);
    CHECK_EQ(zl_tryb_tick(&t, 0, false, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel && !t.wy.nadawaj);
    // Zadanie w czasie jazdy czeka (zdarzenie raz)
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, false, false), ZL_TE_CZEKA);
    CHECK(!t.wy.rel && t.czeka);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, false, false), ZL_TE_NONE);
    // Auto zasnelo -> cewki, czekamy na styk
    CHECK_EQ(zl_tryb_tick(&t, 30000, true, true, false), ZL_TE_NONE);
    CHECK(t.wy.rel && !t.wy.nadawaj && t.stan == ZL_TS_WCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 80000, true, true, true), ZL_TE_NASZ);
    CHECK(t.wy.nadawaj && t.wy.rs_nisko && t.wy.auto_normal && !t.wy.bms_normal);
    zl_tryb_bms_tx(&t, true);
    CHECK(t.wy.bms_normal);
    // Wyjscie w czasie jazdy czeka
    CHECK_EQ(zl_tryb_tick(&t, 90000, false, false, true), ZL_TE_CZEKA);
    CHECK(t.wy.nadawaj);
    CHECK_EQ(zl_tryb_tick(&t, 100000, false, true, true), ZL_TE_NONE);
    CHECK(!t.wy.rel && !t.wy.nadawaj && !t.wy.rs_nisko && !t.wy.auto_normal && t.stan == ZL_TS_WYCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 150000, false, true, false), ZL_TE_NAGRYWARKA);
    CHECK_EQ(t.stan, ZL_TS_NAGRYWARKA);

    // Usterka: styk nie potwierdza w 200 ms; brak ponawiania do zmiany S1
    zl_tryb_init(&t, false);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, true, false), ZL_TE_NONE);
    CHECK(t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 100000, true, true, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 201000, true, true, false), ZL_TE_USTERKA_ZAL);
    CHECK(!t.wy.rel && t.usterka && t.stan == ZL_TS_NAGRYWARKA);
    CHECK_EQ(zl_tryb_tick(&t, 300000, true, true, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 310000, false, true, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 320000, true, true, false), ZL_TE_NONE);
    CHECK(t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 330000, true, true, true), ZL_TE_NASZ);
    CHECK(!t.usterka);
    // Przyklejony przy wyjsciu
    CHECK_EQ(zl_tryb_tick(&t, 340000, false, true, true), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 541000, false, true, true), ZL_TE_PRZYKLEJONY);
    CHECK(t.usterka && t.stan == ZL_TS_NAGRYWARKA && !t.wy.rel);

    // Start z S1 = NASZ: od razu, mimo ze auto nie spi
    zl_tryb_init(&t, true);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel && t.stan == ZL_TS_WCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, false, true), ZL_TE_NASZ);
    CHECK(t.wy.bms_normal);
    // Przekaznik puscil sam w NASZ -> przelot + blokada
    CHECK_EQ(zl_tryb_tick(&t, 30000, true, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 231000, true, false, false), ZL_TE_USTERKA_WYL);
    CHECK(!t.wy.nadawaj && !t.wy.rel && t.stan == ZL_TS_NAGRYWARKA);
    CHECK_EQ(zl_tryb_tick(&t, 240000, true, true, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);

    // Awaria z zewnatrz (wezel CAN nie wstal) w NASZ: przelot, usterka, blokada do zmiany S1
    zl_tryb_init(&t, false);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, true, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, true, true), ZL_TE_NASZ);
    zl_tryb_awaria(&t);
    CHECK(t.stan == ZL_TS_NAGRYWARKA && t.usterka && !t.wy.rel && !t.wy.nadawaj);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, true, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 30000, false, true, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 40000, true, true, false), ZL_TE_NONE);
    CHECK(t.wy.rel);

    printf("test_tryb: %d sprawdzen, %d bledow\n", checks, failures);
    return failures ? 1 : 0;
}
