// Typy slownika: co czytamy z baterii (sygnaly), co nadajemy (ramki wyjsciowe),
// o co pytamy po UDS. Same dane — silnik (silnik.c) nic o Zoe nie wie.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ramka.h"

#define ZL_SYG_MAX   48
#define ZL_RAMKI_MAX 16
#define ZL_POLA_MAX  10
#define ZL_DID_MAX   32
#define ZL_KOL_MSB 0  // bit 0 = najstarszy bit bajtu 0, pole ciagle ku mlodszym (CanZE)
#define ZL_KOL_LSB 1  // Intel: bit 0 = najmlodszy bit bajtu 0

typedef struct {
    const char *nazwa;
    uint8_t     bus;        // ZL_BUS_AUTO / ZL_BUS_BMS
    uint32_t    id;         // ID ramki okresowej albo ID odpowiedzi UDS
    uint16_t    did;        // 0 = ramka okresowa; inaczej DID (odpowiedz 62 DD DD, bit od bajtu 3)
    uint16_t    bit;
    uint8_t     dlugosc;    // 1..32
    uint8_t     kolejnosc;  // ZL_KOL_*
    bool        ze_znakiem;
    float       skala;      // wartosc = (surowe - przesuniecie) * skala
    float       przesuniecie;
    float       min, max;   // zakres dopuszczalny po skali (uciecie + zdarzenie)
    uint32_t    wazne_ms;   // po tylu ms bez odswiezenia sygnal jest przeterminowany
    const char *jednostka;
} zl_sygnal_t;

enum {
    ZL_ZR_SYGNAL = 0,     // pole = sygnal o indeksie `sygnal` (surowe = floor((wartosc-przes)/skala))
    ZL_ZR_STALA,          // pole = `param` (surowe)
    ZL_ZR_HEARTBEAT_55AA, // 0x55 / 0xAA, zmiana co 500 ms
    ZL_ZR_LICZNIK4,       // 0..15, +1 co ramke
    ZL_ZR_CRC8_J1850,     // CRC8 bajtow 0..dlc-2 ^ param (liczone na koncu)
    ZL_ZR_CZAS_UNIX32,    // czas unix w sekundach
    ZL_ZR_KOPIA,          // kopia `dlugosc` bitow od `zr_bit` z ostatniej ramki (zr_bus, zr_id)
    ZL_ZR_MAPA,           // tablica: (zrodlo[zr_dlugosc bitow od zr_bit] & zr_maska) -> wartosc (pary w zr_mapa);
                          //   brak pary = `param`. Zrodlo jak w KOPIA (cache ramek, swiezosc zr_wazne_ms).
    ZL_ZR_WARUNEK,        // fw 0.6.0: pole = `zr_tak`, gdy OBA zrodla sa swieze i (zrodlo1 & zr_maska) == zr_wart
                          //   oraz (zrodlo2 & zr2_maska) == zr2_wart; inaczej `param`. Nigdy nie wstrzymuje ramki.
};

typedef struct {
    uint16_t bit;
    uint8_t  dlugosc;
    uint8_t  kolejnosc;
    uint8_t  zrodlo;       // ZL_ZR_*
    int16_t  sygnal;       // indeks sygnalu (ZL_ZR_SYGNAL)
    float    skala;        // surowe = floor((wartosc - przesuniecie) / skala)
    float    przesuniecie;
    uint32_t min, max;     // uciecie surowego
    uint32_t param;        // STALA: wartosc; CRC8: xor
    // ZL_ZR_KOPIA: skad kopiujemy bity. Wartosc:
    //   surowe = czytaj(zr_dlugosc bitow od zr_bit)            -> ewentualny limit cfg (zr_limit)
    //   -> zr_dzielnik != 0: floor(surowe * zr_mnoznik / zr_dzielnik)   (dokladnie, calkowitoliczbowo)
    //      inaczej skala != 1: round(skala * surowe)                     (zmiennoprzecinkowo)
    //   -> uciete do `max`. Ramka wychodzi tylko, gdy zrodlo odebrano w ostatnich zr_wazne_ms.
    uint32_t zr_id;        // ID ramki zrodlowej
    uint16_t zr_bit;       // bit poczatkowy w ramce zrodlowej
    uint8_t  zr_bus;       // ZL_BUS_* ramki zrodlowej
    uint8_t  zr_dlugosc;   // bitow w zrodle (0 = tyle co `dlugosc`)
    uint16_t zr_mnoznik;   // skalowanie calkowite: surowe * mnoznik / dzielnik (dzielnik 0 = brak)
    uint16_t zr_dzielnik;
    uint16_t zr_wazne_ms;  // zrodlo starsze niz tyle ms = ramka nie wychodzi (0 = bez wymogu swiezosci)
    uint8_t  zr_limit;     // ZL_LIM_*: ucinanie zrodla limitem z cfg (max_regen_kw / max_rozlad_kw)
    float    zr_kw_bit;    // kW na 1 LSB zrodla (do przeliczenia limitu na surowe)
    // ZL_ZR_MAPA: pary {wejscie, wyjscie} (zr_n_mapa par), wejscie po masce zr_maska (0 = bez maski).
    const uint8_t *zr_mapa;
    uint8_t  zr_n_mapa;
    uint8_t  zr_maska;
    // KOPIA/MAPA: true = gdy zrodla brak albo jest nieswieze, pole = `param` i ramka NIE jest wstrzymywana
    // (jak stary tlumacz: 425.B0/B1 = ..FE zanim 0x381 jest wazne). false = ramka czeka na zrodlo.
    bool     zr_zastepcza;
    // ZL_ZR_WARUNEK: oczekiwana wartosc zrodla 1 (po masce zr_maska, 0 = bez maski), drugie zrodlo i wynik.
    uint8_t  zr_wart;
    uint8_t  zr2_bus;
    uint32_t zr2_id;
    uint16_t zr2_bit;
    uint8_t  zr2_dlugosc;  // 1..8
    uint8_t  zr2_maska;    // 0 = bez maski
    uint8_t  zr2_wart;
    uint16_t zr2_wazne_ms;
    uint32_t zr_tak;       // wartosc pola, gdy warunek spelniony
    // Start (fw 0.6.0, jak stary tlumacz): dopoki ramka po budzeniu nie wyszla jeszcze ani razu z kompletem
    // swiezych zrodel, pole bez zrodla dostaje `znacznik` ("brak danych": FF, 7F, FFF8...) i NIE wstrzymuje
    // ramki. Po pierwszej pelnej ramce obowiazuja zwykle zasady (brak zrodla = ramka czeka + alarm).
    // Pole STALA moze miec znacznik zalezny od sygnalu: start_zal_syg = indeks sygnalu + 1 (0 = brak).
    bool     start_znacznik;
    uint32_t znacznik;
    uint8_t  start_zal_syg;
} zl_pole_t;

enum { ZL_LIM_BRAK = 0, ZL_LIM_REGEN, ZL_LIM_ROZLAD };

enum { ZL_ZESTAW_AUTO = 0, ZL_ZESTAW_BUDZENIE_BMS = 1 };

typedef struct {
    uint8_t   bus;
    uint32_t  id;
    uint16_t  okres_ms;
    uint8_t   dlc;
    uint8_t   zestaw;
    uint8_t   n_pol;
    zl_pole_t pola[ZL_POLA_MAX];
    // fw 0.6.0: grupa startu (0 = brak). Po budzeniu (i wejsciu w NASZ) ramki jednej grupy wychodza pierwszy
    // raz RAZEM - dopiero gdy wszystkie sa gotowe (stary tlumacz: 424/425/445 w tej samej ms). Potem kazda
    // ramka zyje osobno (zanik zrodla wstrzymuje tylko ja).
    uint8_t   grupa;
} zl_ramka_wy_t;

typedef struct {
    uint8_t  bus;
    uint32_t id_zadania;
    uint32_t id_odpowiedzi;
    bool     ext;          // ID 29-bit
    uint8_t  n_did;
    uint16_t did[ZL_DID_MAX];
} zl_uds_lista_t;

typedef struct {
    const char           *wersja;
    const char           *data;
    const zl_sygnal_t    *sygnaly;
    uint16_t              n_sygnalow;
    const zl_ramka_wy_t  *ramki;
    uint16_t              n_ramek;
    const zl_uds_lista_t *uds;          // NULL = brak
    const uint32_t       *znane_auto;   // ID od auta, ktore NIE sa "nieznane"
    uint16_t              n_znane_auto;
} zl_slownik_t;

extern const zl_slownik_t ZL_SLOWNIK;
