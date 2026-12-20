// Silnik slownika: dekoduje ramki baterii do sygnalow, sklada ramki dla auta, liczy cien,
// pilnuje przeterminowania, ciszy BMS, kolizji i nieznanych ID. Czas podaje wolajacy.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ramka.h"
#include "slownik.h"
#include "uds.h"

#define ZL_NIEZNANE_MAX 16
#define ZL_KOPIE_MAX    8            // rozne ramki zrodlowe dla pol ZL_ZR_KOPIA/MAPA (423, 426, 612, 4AE...)
#define ZL_BRAMKA_423_US 1000000LL   // nadajemy tylko, gdy 0x423 bylo w ostatniej sekundzie
#define ZL_WSTRZYMANA_US 500000LL    // nadana juz ramka AUTO bez zrodla przy zywym BMS dluzej niz tyle = alarm
#define ZL_KOLIZJA_ZGL_US 1000000LL  // kolizje do logu najwyzej raz na sekunde na magistrale (z licznikiem)
#define ZL_KONFLIKT_US   2000000LL   // kontrolka KONFLIKT trzyma sie tyle po ostatniej obcej ramce
#define ZL_STARY_US      1000000LL   // stary tlumacz "nadaje", gdy jego ramka do auta byla w ostatniej sekundzie
#define ZL_START_MAX_US  5000000LL   // fw 0.6.0: faza startu (znaczniki) najdluzej tyle od pierwszego ticku z zywym
                                     // BMS; stary ma komplet danych po ~3 s. Potem brak zrodla = ramka stoi + alarm

// Kto faktycznie tlumaczy (kontrolka "na czym jade" w telefonie).
typedef enum { ZL_KTO_SEN = 0, ZL_KTO_NIKT, ZL_KTO_STARY, ZL_KTO_NASZ, ZL_KTO_KONFLIKT } zl_kto_t;

typedef struct {
    float    wartosc;
    uint32_t surowe;
    int64_t  t_us;               // -1 = nigdy nie odebrany
    bool     przeterm_zgloszone;
    bool     zakres_zgloszony;
} zl_syg_stan_t;

typedef struct {
    uint32_t porownania, zgodne;
    uint32_t zgodne_bajt[8];
    uint8_t  nasza[8], ich[8];
} zl_cien_t;

typedef enum {
    ZL_SE_BMS_CISZA = 1,  // a = ms ciszy
    ZL_SE_BMS_WROCIL,
    ZL_SE_KOLIZJA,        // a = bus, b = id; najwyzej 1/s na magistrale: kol_ost[a] = ostatnia obca ramka,
                          //   kol_od_zgl[a] = ile kolizji od poprzedniego wpisu (zadna nie ginie)
    ZL_SE_PRZETERM,       // a = indeks sygnalu
    ZL_SE_POZA_ZAKRESEM,  // a = indeks sygnalu, b = surowe
    ZL_SE_NIEZNANE_ID,    // a = id (pierwsze wystapienie)
    ZL_SE_DIAG_BEZ_ODP,   // a = id zapytania (pierwsze wystapienie)
    ZL_SE_OBCY_TLUMACZ,   // a = id (0x373 albo 0x18DADBF1): stary tlumacz zywy na U2 w trybie NASZ;
                          //   dla 0x373 b = bajty B0..B3 obcej ramki (wazne budzenie B2/5D -> ustepujemy);
                          //   dla UDS b = ile obcych zapytan od poprzedniego wpisu (najwyzej 1/s, jak kolizje)
    ZL_SE_OBCY_373_PUSTE, // a = 0x373, b = B0..B3: obce 373 BEZ waznego budzenia (np. C140FFFF) - nadajemy swoje
    ZL_SE_ZRODLO_BRAK,    // a = id ramki do auta, b = id brakujacego zrodla: ramka wstrzymana mimo zywego BMS
    ZL_SE_ZRODLO_WROCILO, // a = id ramki do auta: zrodlo wrocilo, ramka znow wychodzi
} zl_silnik_ev_t;
typedef void (*zl_silnik_cb_t)(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx);

typedef struct { uint32_t id, n; } zl_nieznane_t;

// Ostatnia odebrana ramka zrodlowa dla pol ZL_ZR_KOPIA (np. 0x423, 0x612, 0x4AE).
typedef struct {
    uint8_t  bus;
    uint32_t id;
    uint8_t  data[8];
    uint8_t  dlc;
    uint8_t  wymagane_bity;  // ramka krotsza (DLC*8 < tyle) nie trafia do cache - zostaje ostatnia dobra
    int64_t  t_us;           // -1 = jeszcze nie odebrana (czyszczone przy budzeniu i wejsciu w NASZ)
} zl_kopia_t;

typedef struct {
    const zl_slownik_t *sl;
    zl_silnik_cb_t cb;
    void *ctx;
    zl_syg_stan_t syg[ZL_SYG_MAX];
    int idx_regen, idx_rozlad, idx_lad;  // sygnaly ograniczane przez max_regen_kw/max_rozlad_kw (-1 = brak)
    // nadawanie
    bool nadawaj_auto, nadawaj_budz;
    bool w_nasz;           // tryb NASZ (K1 rozciety): wtedy obce 373/UDS na U2 = zywy stary tlumacz
    bool budz_ustap;       // gdy stary tlumacz nadaje 373 na U2, ustepujemy mu (nie nadajemy swojego)
    int64_t last_obcy373_us;
    bool tx_aktywne_auto;
    // fw 0.5.0: cofniecie zgody na nadawanie. Ramki juz zlecone sterownikowi sa ponawiane do skutku, wiec
    // gdy zestaw traci zgode, wolajacy ma wyczyscic kolejke TX magistral z maski `cofniete` (ustawianej
    // w kazdym zl_silnik_tick, tylko w ticku przejscia).
    bool zg_auto, zg_budz, zg_uds;  // zgoda zestawow w poprzednim ticku
    uint8_t cofniete;               // bity (1 << ZL_BUS_*) magistral, na ktorych zestaw albo pojedyncza ramka
                                    // (zrodlo przestalo byc swieze) wlasnie stracily zgode
    int64_t nastepna_us[ZL_RAMKI_MAX];
    uint8_t licznik4[ZL_RAMKI_MAX];
    int64_t czas_unix_ofs_s;
    // bramka 0x423 i cisza BMS (last_bms_rx_us = tylko telemetria BMS: sygnaly/zrodla kopii, nie 373/UDS)
    int64_t last_423_us, last_bms_rx_us;
    int64_t t_budzenie_us;  // pierwsze 0x423 po ciszy; karencja bms_cisza_us zanim uznamy, ze BMS milczy
    int64_t bms_cisza_us;
    bool bms_cicho;
    float max_regen_kw, max_rozlad_kw;
    // cien / kolizje / nieznane
    zl_cien_t cien[ZL_RAMKI_MAX];
    uint32_t kolizje[ZL_BUS_COUNT];
    zl_frame_t kol_ost[ZL_BUS_COUNT];   // ostatnia obca ramka z naszym ID (dane do logu)
    uint32_t kol_od_zgl[ZL_BUS_COUNT];  // kolizje od ostatniego wpisu do logu
    int64_t kol_zgl_us[ZL_BUS_COUNT];   // czas ostatniego wpisu (-1 = jeszcze nie bylo)
    int64_t last_kolizja_us;            // ostatnia kolizja (dowolna magistrala), -1 = brak
    int64_t last_obcy_us;               // ostatnia ramka starego tlumacza na U2 w NASZ (373/UDS), -1 = brak
    int64_t last_stary_us;              // ostatnia ramka starego do auta (nasze ID, gdy nie nadajemy), -1 = brak
    // ramki AUTO wstrzymane przez brak zrodla (kopia/sygnal) przy zywym BMS
    bool grupa_ruszyla[ZL_RAMKI_MAX];
    int64_t start_od_us;                // poczatek fazy startu (pierwszy tick z zywym BMS), -1 = jeszcze nie
    int64_t cien_us[ZL_RAMKI_MAX];      // harmonogram cienia: termin symulowanego nadania ramki nienadawanej   // fw 0.6.0: grupa startu (indeks = numer grupy) ruszyla od budzenia
    bool pelna[ZL_RAMKI_MAX];           // fw 0.6.0: od budzenia (albo wejscia w NASZ) ramka miala juz komplet
                                        // swiezych zrodel; do tego czasu pola bez zrodla daja znaczniki startu
    bool nadana[ZL_RAMKI_MAX];          // wyszla w tej aktywacji nadawania
    bool bez_zrodla[ZL_RAMKI_MAX];      // wyszla, a teraz jej zrodlo jest nieswieze (do cofniecia kolejki TX)
    bool wstrzymana[ZL_RAMKI_MAX];      // ...a teraz od >= ZL_WSTRZYMANA_US nie ma zrodla
    int64_t niegotowa_od_us[ZL_RAMKI_MAX];
    uint32_t zrodlo_braki;              // ile razy ramka zostala wstrzymana
    zl_nieznane_t nieznane[ZL_NIEZNANE_MAX];
    uint8_t n_nieznane;
    uint32_t diag_bez_odp;
    // zrodla kopii (ZL_ZR_KOPIA) i wykrywanie zywego starego tlumacza na U2
    zl_kopia_t kopie[ZL_KOPIE_MAX];
    uint8_t n_kopie;
    bool alarm_373, alarm_uds, alarm_373_puste;   // pierwsze zgloszenie w biezacym trybie NASZ
    uint32_t obcy_373, obcy_uds;   // ramki starego tlumacza na can1 w trybie NASZ (373 z waznym budzeniem)
    uint32_t uds_od_zgl;           // obce UDS od ostatniego wpisu do logu (zadne nie ginie)
    bool ogon_wyjscia;             // true w trakcie zdarzen z wyjscia z NASZ: tylko log, bez alarmu i ntfy
    int64_t uds_zgl_us;            // czas ostatniego wpisu obcego UDS (-1 = jeszcze nie bylo w tym NASZ)
    uint32_t obcy_373_puste;       // obce 373 bez waznego budzenia (B2/B3 poza {B2,5D}) - nie ustepujemy
    // UDS
    zl_isotp_rx_t isotp;
    zl_uds_t uds;
    bool czeka_fc;
    // statystyki
    uint32_t rx[ZL_BUS_COUNT], tx[ZL_BUS_COUNT];
    int64_t op_suma_us, op_max_us, t_dane_bms_us;
    uint32_t op_n;
    bool op_czeka;
    uint32_t przeterminowane;
} zl_silnik_t;

void zl_silnik_init(zl_silnik_t *s, const zl_slownik_t *sl, zl_silnik_cb_t cb, void *ctx);
void zl_silnik_parametry(zl_silnik_t *s, uint32_t bms_cisza_ms, float max_regen_kw, float max_rozlad_kw, uint32_t uds_okres_ms);
void zl_silnik_nadawanie(zl_silnik_t *s, bool auto_on, bool budz_on, bool uds_on);
void zl_silnik_w_nasz(zl_silnik_t *s, bool w_nasz);  // wejscie/wyjscie z trybu NASZ (K1)
void zl_silnik_polityka(zl_silnik_t *s, bool budz_ustap);  // ustap staremu z 373, gdy zyje na U2
void zl_silnik_czas_unix(zl_silnik_t *s, int64_t unix_s, int64_t now_us);
void zl_silnik_odbior(zl_silnik_t *s, const zl_frame_t *f);
// Ramki do nadania (t_us = now). Zwraca liczbe. max >= liczba ramek slownika + 2 (UDS i FC): kazda ramka
// najwyzej raz na tick, wiec cala grupa startu zawsze miesci sie w out. Mniejszy bufor = grupy startu nie ruszaja.
int  zl_silnik_tick(zl_silnik_t *s, int64_t now_us, zl_frame_t *out, int max);
// Sklada ramke sl->ramki[i] z biezacych sygnalow (do cienia i testow). dane: dlc bajtow.
void zl_silnik_zbuduj(zl_silnik_t *s, int i, int64_t now_us, uint8_t *dane);
// Do odtwarzania nagran: czy ramka sl->ramki[i] wyszlaby teraz (bramka 0x423, zywy BMS, swieze zrodla
// pol). Pomija flagi nadawania i zatrzask bms_cicho.
bool zl_silnik_gotowa(zl_silnik_t *s, int i, int64_t now_us);
// false = nigdy nie odebrany.
bool zl_silnik_sygnal(const zl_silnik_t *s, int idx, int64_t now_us, float *v, uint32_t *wiek_ms, bool *przeterm);
int  zl_silnik_sygnal_idx(const zl_slownik_t *sl, const char *nazwa);
void zl_silnik_statystyki_zeruj(zl_silnik_t *s);
// Kto tlumaczy teraz: SEN (brak 0x423) > KONFLIKT (NASZ i obca ramka < ZL_KONFLIKT_US) > NASZ (nadajemy do auta)
// > STARY (jego ramka do auta < ZL_STARY_US) > NIKT.
zl_kto_t zl_silnik_kto(const zl_silnik_t *s, int64_t now_us);
const char *zl_kto_nazwa(zl_kto_t k);  // "sen" / "nikt" / "stary" / "nasz" / "konflikt"
// Konflikty od startu: kolizje na obu magistralach + ramki starego tlumacza na U2 w trybie NASZ.
uint32_t zl_silnik_konflikty(const zl_silnik_t *s);
