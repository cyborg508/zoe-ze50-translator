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
    CHECK_EQ(zl_tryb_tick(&t, 0, false, false, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel && !t.wy.nadawaj);
    // Zadanie w czasie jazdy czeka (zdarzenie raz)
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, false, false, false), ZL_TE_CZEKA);
    CHECK(!t.wy.rel && t.czeka);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, false, false, false), ZL_TE_NONE);
    // Auto zasnelo -> cewki, czekamy na styk
    CHECK_EQ(zl_tryb_tick(&t, 30000, true, true, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel && !t.wy.nadawaj && t.stan == ZL_TS_WCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 80000, true, true, true, false), ZL_TE_NASZ);
    CHECK(t.wy.nadawaj && t.wy.rs_nisko && t.wy.auto_normal && !t.wy.bms_normal);
    zl_tryb_bms_tx(&t, true);
    CHECK(t.wy.bms_normal);
    // Wyjscie w czasie jazdy czeka
    CHECK_EQ(zl_tryb_tick(&t, 90000, false, false, true, false), ZL_TE_CZEKA);
    CHECK(t.wy.nadawaj);
    CHECK_EQ(zl_tryb_tick(&t, 100000, false, true, true, false), ZL_TE_NONE);
    CHECK(!t.wy.rel && !t.wy.nadawaj && !t.wy.rs_nisko && !t.wy.auto_normal && t.stan == ZL_TS_WYCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 150000, false, true, false, false), ZL_TE_NAGRYWARKA);
    CHECK_EQ(t.stan, ZL_TS_NAGRYWARKA);

    // Usterka: styk nie potwierdza w 200 ms; brak ponawiania do zmiany S1
    zl_tryb_init(&t, false);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, true, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 100000, true, true, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 201000, true, true, false, false), ZL_TE_USTERKA_ZAL);
    CHECK(!t.wy.rel && t.usterka && t.stan == ZL_TS_NAGRYWARKA);
    CHECK_EQ(zl_tryb_tick(&t, 300000, true, true, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 310000, false, true, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 320000, true, true, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 330000, true, true, true, false), ZL_TE_NASZ);
    CHECK(!t.usterka);
    // Przyklejony przy wyjsciu
    CHECK_EQ(zl_tryb_tick(&t, 340000, false, true, true, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 541000, false, true, true, false), ZL_TE_PRZYKLEJONY);
    CHECK(t.usterka && t.stan == ZL_TS_NAGRYWARKA && !t.wy.rel);

    // Start z S1 = NASZ: od razu, mimo ze auto nie spi
    zl_tryb_init(&t, true);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, false, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel && t.stan == ZL_TS_WCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, false, true, false), ZL_TE_NASZ);
    CHECK(t.wy.bms_normal);
    // Przekaznik puscil sam w NASZ -> przelot + blokada
    CHECK_EQ(zl_tryb_tick(&t, 30000, true, false, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 231000, true, false, false, false), ZL_TE_USTERKA_WYL);
    CHECK(!t.wy.nadawaj && !t.wy.rel && t.stan == ZL_TS_NAGRYWARKA);
    CHECK_EQ(zl_tryb_tick(&t, 240000, true, true, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);

    // Awaria z zewnatrz (wezel CAN nie wstal) w NASZ: przelot, usterka, blokada do zmiany S1
    zl_tryb_init(&t, false);
    CHECK_EQ(zl_tryb_tick(&t, 0, true, true, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, true, true, false), ZL_TE_NASZ);
    zl_tryb_awaria(&t);
    CHECK(t.stan == ZL_TS_NAGRYWARKA && t.usterka && !t.wy.rel && !t.wy.nadawaj);
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, true, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel);
    CHECK_EQ(zl_tryb_tick(&t, 30000, false, true, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 40000, true, true, false, false), ZL_TE_NONE);
    CHECK(t.wy.rel);

    // Pilne (bateria nie wstala): PUSZKA z S1=NASZ wchodzi od razu, bez czekania na sen auta
    zl_tryb_init(&t, true);
    CHECK_EQ(zl_tryb_tick(&t, 0, false, false, false, false), ZL_TE_NONE);   // start: S1=NAGRYWARKA
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, false, false, false), ZL_TE_CZEKA); // jazda, bateria OK: czeka
    CHECK_EQ(zl_tryb_tick(&t, 20000, true, false, false, true), ZL_TE_NONE);   // bateria milczy: od razu
    CHECK(t.wy.rel && t.stan == ZL_TS_WCHODZE && !t.czeka);
    CHECK_EQ(zl_tryb_tick(&t, 30000, true, false, true, true), ZL_TE_NASZ);
    // ...ale S1=NAGRYWARKA i milczenie: nic (PUSZKA = decyduje S1)
    zl_tryb_init(&t, true);
    CHECK_EQ(zl_tryb_tick(&t, 0, false, false, false, false), ZL_TE_NONE);
    CHECK_EQ(zl_tryb_tick(&t, 10000, false, false, false, true), ZL_TE_NONE);
    CHECK(!t.wy.rel && t.stan == ZL_TS_NAGRYWARKA);
    // Wyjscie z NASZ zawsze dopiero w snie, takze gdy "pilne"
    zl_tryb_init(&t, true);
    zl_tryb_tick(&t, 0, true, true, false, false);
    CHECK_EQ(zl_tryb_tick(&t, 10000, true, true, true, false), ZL_TE_NASZ);
    CHECK_EQ(zl_tryb_tick(&t, 20000, false, false, true, true), ZL_TE_CZEKA);
    CHECK(t.stan == ZL_TS_NASZ && t.wy.nadawaj);

    // Sterowanie: PUSZKA = S1
    zl_tryb_init(&t, true);
    CHECK(zl_tryb_zadanie(&t, false, true, false, false));
    CHECK(!zl_tryb_zadanie(&t, false, false, true, false));
    // AUTOMAT: S1 ignorowany; start w NAGRYWARCE nawet z S1=NASZ
    zl_tryb_init(&t, true);
    bool z = zl_tryb_zadanie(&t, true, true, false, false);
    CHECK(!z);
    CHECK_EQ(zl_tryb_tick(&t, 0, z, false, false, false), ZL_TE_NONE);
    CHECK(!t.wy.rel && t.stan == ZL_TS_NAGRYWARKA);
    // Bateria nie wstala -> przejecie od razu (auto nie spi)
    z = zl_tryb_zadanie(&t, true, false, true, false);
    CHECK(z && t.auto_przejal);
    CHECK_EQ(zl_tryb_tick(&t, 10000, z, false, false, true), ZL_TE_NONE);
    CHECK(t.wy.rel && t.stan == ZL_TS_WCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 20000, z, false, true, true), ZL_TE_NASZ);
    // Nasz tlumacz obudzil BMS (0x0F8 jest, milczenie zgaslo): zostajemy w NASZ; S1 nic nie zmienia
    z = zl_tryb_zadanie(&t, true, false, false, false);
    CHECK(z);
    z = zl_tryb_zadanie(&t, true, true, false, false);
    CHECK(z);
    CHECK_EQ(zl_tryb_tick(&t, 30000, z, false, true, false), ZL_TE_NONE);
    CHECK(t.stan == ZL_TS_NASZ);
    // Auto zasnelo: zatrzask kasowany, powrot do NAGRYWARKI (nastepne budzenie znow probuje stary)
    z = zl_tryb_zadanie(&t, true, false, false, true);
    CHECK(!z && !t.auto_przejal);
    CHECK_EQ(zl_tryb_tick(&t, 40000, z, true, true, false), ZL_TE_NONE);
    CHECK(t.stan == ZL_TS_WYCHODZE);
    CHECK_EQ(zl_tryb_tick(&t, 50000, z, true, false, false), ZL_TE_NAGRYWARKA);
    // Nastepne budzenie, stary i bateria wstaja: zostajemy w NAGRYWARCE
    z = zl_tryb_zadanie(&t, true, true, false, false);
    CHECK(!z);
    CHECK_EQ(zl_tryb_tick(&t, 60000, z, false, false, false), ZL_TE_NONE);
    CHECK(t.stan == ZL_TS_NAGRYWARKA && !t.wy.rel);

    // Zmiana sterowania z telefonu w NASZ (AUTOMAT -> PUSZKA przy S1=NAGRYWARKA): czeka na sen, bez przeskoku
    zl_tryb_init(&t, true);
    z = zl_tryb_zadanie(&t, true, false, true, false);
    zl_tryb_tick(&t, 0, z, false, false, true);
    CHECK_EQ(zl_tryb_tick(&t, 10000, z, false, true, true), ZL_TE_NASZ);
    z = zl_tryb_zadanie(&t, false, false, true, false);   // PUSZKA, S1 = NAGRYWARKA
    CHECK(!z && !t.auto_przejal);
    CHECK_EQ(zl_tryb_tick(&t, 20000, z, false, true, true), ZL_TE_CZEKA);
    CHECK(t.stan == ZL_TS_NASZ && t.wy.nadawaj);
    CHECK_EQ(zl_tryb_tick(&t, 30000, z, true, true, false), ZL_TE_NONE);
    CHECK(t.stan == ZL_TS_WYCHODZE);
    // Powrot do AUTOMATU zaczyna od NAGRYWARKI (zatrzask wyzerowany w PUSZCE)
    CHECK(!zl_tryb_zadanie(&t, true, true, false, false));

    // Usterka w AUTOMACIE: blokada trwa do snu auta (zadanie spada), potem nowa proba
    zl_tryb_init(&t, true);
    z = zl_tryb_zadanie(&t, true, false, true, false);
    zl_tryb_tick(&t, 0, z, false, false, true);
    CHECK_EQ(zl_tryb_tick(&t, 201000, z, false, false, true), ZL_TE_USTERKA_ZAL);
    CHECK_EQ(zl_tryb_tick(&t, 210000, z, false, false, true), ZL_TE_NONE);
    CHECK(!t.wy.rel && t.zablokowane);
    z = zl_tryb_zadanie(&t, true, false, false, true);    // sen
    zl_tryb_tick(&t, 220000, z, true, false, false);
    CHECK(!t.zablokowane);
    z = zl_tryb_zadanie(&t, true, false, true, false);    // nowe budzenie, znow milczy
    CHECK_EQ(zl_tryb_tick(&t, 230000, z, false, false, true), ZL_TE_NONE);
    CHECK(t.wy.rel);

    printf("test_tryb: %d sprawdzen, %d bledow\n", checks, failures);
    return failures ? 1 : 0;
}
