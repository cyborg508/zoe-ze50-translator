// Maszyna trybu NAGRYWARKA <-> NASZ. S1 = zadanie; zmiana tylko gdy auto spi (albo przy starcie).
// Wynik = polecenia dla warstwy sprzetowej (wejscia.c): cewki, Rs, tryb wezlow, nadawanie.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define ZL_TRYB_STYK_US 200000LL  // tyle czekamy na styk K2b po zmianie cewki

typedef enum { ZL_TS_NAGRYWARKA = 0, ZL_TS_WCHODZE, ZL_TS_NASZ, ZL_TS_WYCHODZE } zl_tryb_stan_t;

typedef struct {
    bool rel;          // cewki K1/K2 zalaczone
    bool rs_nisko;     // Rs transceiverow nisko = nadajniki wlaczone
    bool auto_normal;  // wezel AUTO w trybie normalnym (nie listen-only)
    bool bms_normal;   // wezel BMS normalny (gdy UDS lub budzenie)
    bool nadawaj;      // silnik moze nadawac
} zl_tryb_wy_t;

typedef enum {
    ZL_TE_NONE = 0,
    ZL_TE_NASZ,          // weszlismy w NASZ (styk potwierdzil)
    ZL_TE_NAGRYWARKA,    // wrocilismy do przelotu (styk puscil)
    ZL_TE_USTERKA_ZAL,   // styk nie potwierdzil zalaczenia -> przelot, blokada do zmiany S1
    ZL_TE_USTERKA_WYL,   // w NASZ styk puscil sam -> przelot, blokada
    ZL_TE_PRZYKLEJONY,   // przy wyjsciu styk nie puscil
    ZL_TE_CZEKA,         // zadanie czeka, bo auto nie spi (raz na zadanie)
} zl_tryb_ev_t;

typedef struct {
    zl_tryb_stan_t stan;
    zl_tryb_wy_t   wy;
    bool    bms_tx_potrzebne;
    bool    czeka;
    bool    usterka;
    bool    zablokowane;      // po usterce: nie ponawiamy, dopoki S1 nie wroci na NAGRYWARKA
    bool    pierwszy_tick;
    int64_t t_krok_us;
    int64_t t_styk_brak_us;   // -1 = styk jest
} zl_tryb_t;

void zl_tryb_init(zl_tryb_t *t, bool bms_tx_potrzebne);
void zl_tryb_bms_tx(zl_tryb_t *t, bool potrzebne);  // zmiana uds_bms/budz_bms w locie
// Sprzet odmowil (np. wezel TWAI nie wstal): natychmiast przelot + usterka + blokada do zmiany S1.
void zl_tryb_awaria(zl_tryb_t *t);
// Co ~10 ms. s1_nasz = S1 w pozycji NASZ; auto_spi = KL15 wyl. i cisza >= cisza_s; styk = K2b zalaczony.
zl_tryb_ev_t zl_tryb_tick(zl_tryb_t *t, int64_t now_us, bool s1_nasz, bool auto_spi, bool styk);
const char *zl_tryb_nazwa(const zl_tryb_t *t);  // "NAGRYWARKA" / "wchodze" / "NASZ" / "wychodze"
