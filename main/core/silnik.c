#include "silnik.h"
#include <math.h>
#include <string.h>
#include "bity.h"

#define ID_423 0x423u
#define ID_DIAG_PH1 0x79Bu
#define ID_373 0x373u

int zl_silnik_sygnal_idx(const zl_slownik_t *sl, const char *nazwa)
{
    for (int i = 0; i < sl->n_sygnalow; i++) {
        if (!strcmp(sl->sygnaly[i].nazwa, nazwa)) {
            return i;
        }
    }
    return -1;
}

// Dopisuje ramke zrodlowa (bus, id) do cache kopii, jesli jeszcze jej tam nie ma.
static void rejestruj_kopie(zl_silnik_t *s, uint8_t bus, uint32_t id)
{
    for (int k = 0; k < s->n_kopie; k++) {
        if (s->kopie[k].bus == bus && s->kopie[k].id == id) {
            return;
        }
    }
    if (s->n_kopie < ZL_KOPIE_MAX) {
        s->kopie[s->n_kopie].bus = bus;
        s->kopie[s->n_kopie].id = id;
        s->kopie[s->n_kopie].t_us = -1;
        s->n_kopie++;
    }
}

void zl_silnik_init(zl_silnik_t *s, const zl_slownik_t *sl, zl_silnik_cb_t cb, void *ctx)
{
    memset(s, 0, sizeof(*s));
    s->sl = sl;
    s->cb = cb;
    s->ctx = ctx;
    for (int i = 0; i < ZL_SYG_MAX; i++) {
        s->syg[i].t_us = -1;
    }
    s->last_423_us = -ZL_BRAMKA_423_US * 10;
    s->last_bms_rx_us = -1;
    s->t_budzenie_us = -1;
    s->bms_cisza_us = 500000;
    s->max_regen_kw = 50;
    s->max_rozlad_kw = 150;  // ZE50 podaje do 105,75 kW; 8-bitowe pole 424.B3 i tak scina na 127,5 kW
    s->idx_regen = zl_silnik_sygnal_idx(sl, "p_regen_max");
    s->idx_rozlad = zl_silnik_sygnal_idx(sl, "p_rozlad_max");
    s->idx_lad = zl_silnik_sygnal_idx(sl, "p_lad_max");
    s->czas_unix_ofs_s = 1745452800;  // jak Battery-Emulator, dopoki nie ma NTP
    s->budz_ustap = true;
    s->last_obcy373_us = -1;
    s->start_od_us = -1;
    s->last_kolizja_us = s->last_obcy_us = s->last_stary_us = -1;
    s->uds_zgl_us = -1;
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        s->kol_zgl_us[b] = -1;
    }
    for (int i = 0; i < ZL_RAMKI_MAX; i++) {
        s->niegotowa_od_us[i] = -1;
    }
    // Lista unikalnych ramek zrodlowych dla pol ZL_ZR_KOPIA/MAPA/WARUNEK (np. 0x423 -> 0x373, 0x426 -> 0x425).
    for (int i = 0; i < sl->n_ramek; i++) {
        for (int p = 0; p < sl->ramki[i].n_pol; p++) {
            const zl_pole_t *f = &sl->ramki[i].pola[p];
            if (f->zrodlo == ZL_ZR_WARUNEK) {
                // Oba zrodla do cache; warunek nie wstrzymuje ramki, wiec nie podnosi wymagane_bity
                // (za krotka ramka = warunek niespelniony, patrz warunek_zrodla).
                rejestruj_kopie(s, f->zr_bus, f->zr_id);
                rejestruj_kopie(s, f->zr2_bus, f->zr2_id);
                continue;
            }
            if (f->zrodlo != ZL_ZR_KOPIA && f->zrodlo != ZL_ZR_MAPA) {
                continue;
            }
            rejestruj_kopie(s, f->zr_bus, f->zr_id);
            // Zrodlo musi pokrywac wszystkie WYMAGANE pola, ktore z niego kopiujemy (np. 0x423: B4 i B6 -> 56 bitow).
            // Pole z wartoscia zastepcza (zr_zastepcza) nie podnosi wymogu: krotsza ramka nadal odswieza
            // pozostale pola (0x381 DLC 7 = SOC jest, energii 52..60 brak -> 425 dostaje `param`).
            zl_kopia_t *k = &s->kopie[s->n_kopie - 1];
            for (int q = 0; q < s->n_kopie; q++) {
                if (s->kopie[q].bus == f->zr_bus && s->kopie[q].id == f->zr_id) {
                    k = &s->kopie[q];
                }
            }
            uint16_t koniec = (uint16_t)(f->zr_bit + (f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc));
            if (!f->zr_zastepcza && koniec > k->wymagane_bity && koniec <= 64) {
                k->wymagane_bity = (uint8_t)koniec;
            }
        }
    }
    if (sl->uds) {
        zl_isotp_init(&s->isotp, sl->uds->id_odpowiedzi);
        zl_uds_init(&s->uds, sl->uds, 200);
    }
}

void zl_silnik_parametry(zl_silnik_t *s, uint32_t bms_cisza_ms, float max_regen_kw, float max_rozlad_kw, uint32_t uds_okres_ms)
{
    s->bms_cisza_us = (int64_t)bms_cisza_ms * 1000;
    s->max_regen_kw = max_regen_kw;
    s->max_rozlad_kw = max_rozlad_kw;
    s->uds.okres_us = (int64_t)uds_okres_ms * 1000;
}

void zl_silnik_nadawanie(zl_silnik_t *s, bool auto_on, bool budz_on, bool uds_on)
{
    s->nadawaj_auto = auto_on;
    s->nadawaj_budz = budz_on;
    zl_uds_wlacz(&s->uds, uds_on && s->sl->uds != NULL);
    if (!uds_on) {
        s->czeka_fc = false;  // porzucona transakcja: zadnego flow control po wylaczeniu
    }
}

// Nowe budzenie albo wejscie w NASZ: zrodla z poprzedniej sesji nie wchodza do ramek, a ramki zaczynaja
// od fazy startu (pola bez zrodla = znaczniki, jak stary tlumacz po wlasnym starcie).
static void wyczysc_kopie(zl_silnik_t *s)
{
    for (int k = 0; k < s->n_kopie; k++) {
        s->kopie[k].t_us = -1;
    }
    // Sygnaly z ramek okresowych tez (Astra 19.12): inaczej po wejsciu w NASZ pierwsza 155 ze znacznikami nioslaby
    // prad/napiecie odebrane jeszcze w NAGRYWARCE. Odczyty UDS (did != 0) zostaja - nie wchodza do ramek.
    for (int i = 0; i < s->sl->n_sygnalow; i++) {
        if (s->sl->sygnaly[i].did == 0) {
            s->syg[i].t_us = -1;
            s->syg[i].przeterm_zgloszone = false;
        }
    }
    memset(s->pelna, 0, sizeof(s->pelna));
    memset(s->grupa_ruszyla, 0, sizeof(s->grupa_ruszyla));
    s->start_od_us = -1;
}

static void zdarzenie(zl_silnik_t *s, zl_silnik_ev_t ev, uint32_t a, uint32_t b);

// Wyjscie z NASZ: kolizje / obce UDS z ostatniej sekundy (jeszcze niewpisane) ida do logu od razu, z flaga
// ogon_wyjscia. Inaczej tick dopisalby je juz w NAGRYWARCE i zapalil alarm, ktory zmiana trybu wlasnie zgasila.
static void wypisz_ogony(zl_silnik_t *s)
{
    s->ogon_wyjscia = true;
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        if (s->kol_od_zgl[b]) {
            zdarzenie(s, ZL_SE_KOLIZJA, (uint32_t)b, s->kol_ost[b].id);
            s->kol_od_zgl[b] = 0;
        }
        s->kol_zgl_us[b] = -1;
    }
    if (s->uds_od_zgl && s->sl->uds) {
        zdarzenie(s, ZL_SE_OBCY_TLUMACZ, s->sl->uds->id_zadania, s->uds_od_zgl);
    }
    s->uds_od_zgl = 0;
    s->uds_zgl_us = -1;
    s->ogon_wyjscia = false;
}

void zl_silnik_w_nasz(zl_silnik_t *s, bool w_nasz)
{
    if (!w_nasz && s->w_nasz) {
        wypisz_ogony(s);
    }
    if (w_nasz && !s->w_nasz) {
        s->alarm_373 = s->alarm_uds = s->alarm_373_puste = false;
        s->last_obcy373_us = -1;
        s->uds_od_zgl = 0;
        s->uds_zgl_us = -1;
        wyczysc_kopie(s);  // zrodla kopii z NAGRYWARKI (inna sesja) nie wchodza do naszych ramek
    }
    s->w_nasz = w_nasz;
}

void zl_silnik_polityka(zl_silnik_t *s, bool budz_ustap)
{
    s->budz_ustap = budz_ustap;
}

void zl_silnik_czas_unix(zl_silnik_t *s, int64_t unix_s, int64_t now_us)
{
    s->czas_unix_ofs_s = unix_s - now_us / 1000000;
}

static void zdarzenie(zl_silnik_t *s, zl_silnik_ev_t ev, uint32_t a, uint32_t b)
{
    if (s->cb) {
        s->cb(ev, a, b, s->ctx);
    }
}

static void ustaw_sygnal(zl_silnik_t *s, int i, uint32_t surowe, int64_t t_us)
{
    const zl_sygnal_t *g = &s->sl->sygnaly[i];
    zl_syg_stan_t *st = &s->syg[i];
    float v;
    if (g->ze_znakiem && g->dlugosc < 32 && (surowe & (1u << (g->dlugosc - 1)))) {
        v = (float)((int32_t)surowe - (int32_t)(1u << g->dlugosc));
    } else {
        v = (float)surowe;
    }
    v = (v - g->przesuniecie) * g->skala;
    if (v < g->min || v > g->max) {
        v = v < g->min ? g->min : g->max;
        if (!st->zakres_zgloszony) {
            st->zakres_zgloszony = true;
            zdarzenie(s, ZL_SE_POZA_ZAKRESEM, (uint32_t)i, surowe);
        }
    }
    st->wartosc = v;
    st->surowe = surowe;
    st->t_us = t_us;
    st->przeterm_zgloszone = false;
}

typedef enum { ZR_OK = 0, ZR_ZNACZNIK, ZR_KROTKA } zl_zrodlo_stan_t;

// Znaczniki niedostepnosci (BMS mowi "nie wiem") uniewazniaja cala ramke zrodlowa: ZR_ZNACZNIK kasuje
// od razu ostatnia dobra wartosc. Za krotka ramka (ZR_KROTKA) to uszkodzenie, nie informacja z BMS:
// pomijamy ja, ostatnia dobra wartosc zostaje do konca swojej waznosci.
static zl_zrodlo_stan_t zrodlo_stan(const zl_frame_t *f)
{
    if (f->bus != ZL_BUS_BMS || (f->flags & (ZL_FLAG_RTR | ZL_FLAG_EXT))) return ZR_OK;
    switch (f->id) {
    case 0x0F8:
        if (f->dlc < 6) return ZR_KROTKA;
        return ((f->data[2] == 0xFF && f->data[3] == 0xFF) || (f->data[4] == 0xFF && f->data[5] == 0xFF))
                   ? ZR_ZNACZNIK : ZR_OK;
    case 0x381:
        // SOC = 14 bitow od bitu 38 (0x3FFF = brak danych). Stare 13 b od 39 uznawalo prawdziwe 81,91 % za brak.
        if (f->dlc < 7) return ZR_KROTKA;
        return (zl_bity_czytaj(f->data, f->dlc, 38, 14, ZL_KOL_MSB) == 0x3FFF ||
                zl_bity_czytaj(f->data, f->dlc, 28, 10, ZL_KOL_MSB) == 0x3FF) ? ZR_ZNACZNIK : ZR_OK;
    case 0x382:
        if (f->dlc < 2) return ZR_KROTKA;
        return f->data[1] == 0xFF ? ZR_ZNACZNIK : ZR_OK;
    case 0x612:
        if (f->dlc < 3) return ZR_KROTKA;
        return (f->data[1] == 0x7F || f->data[2] == 0x7F) ? ZR_ZNACZNIK : ZR_OK;
    case 0x4AE:
        // Tuz po budzeniu BMS wysyla 4AE = FE x 8 (nagrania 06-12.12: 9 razy); stary tlumacz nigdy tego
        // nie przekazuje do auta (zawsze D2B23CA0925A8884) - traktujemy jak "brak danych".
        if (f->dlc < 8) return ZR_KROTKA;  // znacznikiem jest tylko pelne FE x 8
        for (int b = 0; b < f->dlc; b++) {
            if (f->data[b] != 0xFE) {
                return ZR_OK;
            }
        }
        return ZR_ZNACZNIK;
    default:
        return ZR_OK;
    }
}

// true = ramka ustawila co najmniej jeden sygnal
static bool dekoduj_okresowa(zl_silnik_t *s, const zl_frame_t *f)
{
    bool jest = false;
    if (f->flags & (ZL_FLAG_RTR | ZL_FLAG_EXT)) {
        return false;  // wpisy okresowe slownika to ID 11-bit; 29-bit 0x000004DB to NIE 0x4DB
    }
    for (int i = 0; i < s->sl->n_sygnalow; i++) {
        const zl_sygnal_t *g = &s->sl->sygnaly[i];
        if (g->did == 0 && g->bus == f->bus && g->id == f->id && g->bit + g->dlugosc <= f->dlc * 8) {
            // za krotka ramka: pole nie istnieje -> zostaje ostatni poprawny pomiar
            ustaw_sygnal(s, i, zl_bity_czytaj(f->data, f->dlc, g->bit, g->dlugosc, g->kolejnosc), f->t_us);
            jest = true;
        }
    }
    return jest;
}

static void dekoduj_uds(zl_silnik_t *s, const zl_frame_t *f)
{
    const uint8_t *msg;
    uint16_t len;
    int r = zl_isotp_odbior(&s->isotp, f, &msg, &len);
    if (r == 2) {
        uint16_t did = (uint16_t)((msg[0] << 8) | msg[1]);
        if (zl_uds_czeka_na(&s->uds) == did) {
            s->czeka_fc = true;  // nasza odpowiedz wieloramkowa — flow control na ticku
        }
        return;
    }
    if (r != 1 || len < 3 || msg[0] != 0x62) {
        return;
    }
    uint16_t did = (uint16_t)((msg[1] << 8) | msg[2]);
    for (int i = 0; i < s->sl->n_sygnalow; i++) {
        const zl_sygnal_t *g = &s->sl->sygnaly[i];
        if (g->did == did && g->bus == f->bus && g->id == f->id && g->bit + g->dlugosc <= (len - 3) * 8) {
            ustaw_sygnal(s, i, zl_bity_czytaj(msg + 3, len - 3, g->bit, g->dlugosc, g->kolejnosc), f->t_us);
        }
    }
    zl_uds_odpowiedz(&s->uds, did, f->t_us);
}

bool zl_silnik_sygnal(const zl_silnik_t *s, int idx, int64_t now_us, float *v, uint32_t *wiek_ms, bool *przeterm)
{
    if (idx < 0 || idx >= s->sl->n_sygnalow || s->syg[idx].t_us < 0) {
        return false;
    }
    const zl_syg_stan_t *st = &s->syg[idx];
    int64_t wiek = now_us - st->t_us;
    *v = st->wartosc;
    *wiek_ms = wiek < 0 ? 0 : (uint32_t)(wiek / 1000);
    *przeterm = wiek > (int64_t)s->sl->sygnaly[idx].wazne_ms * 1000;
    return true;
}

void zl_silnik_statystyki_zeruj(zl_silnik_t *s)
{
    memset(s->rx, 0, sizeof(s->rx));
    memset(s->tx, 0, sizeof(s->tx));
    s->op_suma_us = s->op_max_us = 0;
    s->op_n = 0;
    s->przeterminowane = 0;
    memset(s->cien, 0, sizeof(s->cien));
    memset(s->kolizje, 0, sizeof(s->kolizje));
    memset(s->kol_od_zgl, 0, sizeof(s->kol_od_zgl));
    s->uds_od_zgl = 0;
    s->zrodlo_braki = 0;
    s->n_nieznane = 0;
    s->diag_bez_odp = 0;
}

/* ------------------------------------------------------------ skladanie ramek */

static zl_kopia_t *znajdz_kopie(zl_silnik_t *s, uint8_t bus, uint32_t id)
{
    for (int k = 0; k < s->n_kopie; k++) {
        if (s->kopie[k].bus == bus && s->kopie[k].id == id) {
            return &s->kopie[k];
        }
    }
    return NULL;
}

// Odebrana ramka jako zrodlo kopii: do cache tylko, gdy pokrywa wszystkie kopiowane pola
// (wymagane_bity); krotsza/RTR/29-bit nie nadpisuje ostatniej dobrej. true = zapisana.
static bool zapisz_kopie(zl_silnik_t *s, const zl_frame_t *f)
{
    if (f->flags & (ZL_FLAG_RTR | ZL_FLAG_EXT)) {
        return false;
    }
    zl_kopia_t *k = znajdz_kopie(s, f->bus, f->id);
    if (!k || (int)f->dlc * 8 < k->wymagane_bity) {
        return false;
    }
    memcpy(k->data, f->data, 8);
    k->dlc = f->dlc;
    k->t_us = f->t_us;
    return true;
}

// Swieze zrodlo pola KOPIA/MAPA albo NULL (brak, nigdy nie odebrane, starsze niz zr_wazne_ms).
static zl_kopia_t *zrodlo_swieze(zl_silnik_t *s, const zl_pole_t *f, int64_t now_us)
{
    zl_kopia_t *k = znajdz_kopie(s, f->zr_bus, f->zr_id);
    if (!k || k->t_us < 0) {
        return NULL;
    }
    if (f->zr_wazne_ms && now_us - k->t_us > (int64_t)f->zr_wazne_ms * 1000) {
        return NULL;
    }
    return k;
}

static bool sygnal_swiezy(const zl_silnik_t *s, int idx, int64_t now_us)
{
    return idx >= 0 && idx < s->sl->n_sygnalow && s->syg[idx].t_us >= 0 &&
           now_us - s->syg[idx].t_us <= (int64_t)s->sl->sygnaly[idx].wazne_ms * 1000;
}

// Czy pole ma teraz swieze wlasne zrodlo (bez wartosci zastepczej i bez znacznika startu).
// STALA ze znacznikiem zaleznym od sygnalu (start_zal_syg) "ma zrodlo", gdy ten sygnal jest swiezy.
static bool pole_ma_zrodlo(zl_silnik_t *s, const zl_pole_t *f, int64_t now_us)
{
    switch (f->zrodlo) {
    case ZL_ZR_SYGNAL:
        return sygnal_swiezy(s, f->sygnal, now_us);
    case ZL_ZR_KOPIA:
    case ZL_ZR_MAPA:
        return zrodlo_swieze(s, f, now_us) != NULL;
    case ZL_ZR_STALA:
        return f->start_zal_syg == 0 || sygnal_swiezy(s, (int)f->start_zal_syg - 1, now_us);
    default:
        return true;
    }
}

// Pole w fazie startu ramki dostaje znacznik "brak danych" zamiast czekac na zrodlo.
static bool pole_na_znaczniku(zl_silnik_t *s, const zl_pole_t *f, bool start, int64_t now_us)
{
    return start && f->start_znacznik && !pole_ma_zrodlo(s, f, now_us);
}

// Ramka gotowa do nadania = kazde jej pole SYGNAL/KOPIA/MAPA ma zrodlo odebrane w ostatnich zr_wazne_ms
// (chyba ze pole ma wartosc zastepcza: zr_zastepcza, albo - w fazie startu - znacznik startu).
// Nieswieze zrodlo = ramka nie wychodzi (nie nadajemy nieaktualnych danych, jak przy ciszy BMS).
// Zwraca ID ramki zrodlowej pierwszego pola bez swiezego zrodla albo 0, gdy ramka gotowa.
static uint32_t brakujace_zrodlo(zl_silnik_t *s, int i, int64_t now_us, bool start)
{
    const zl_ramka_wy_t *r = &s->sl->ramki[i];
    for (int p = 0; p < r->n_pol; p++) {
        const zl_pole_t *f = &r->pola[p];
        if (f->zrodlo == ZL_ZR_SYGNAL && f->sygnal < 0) {
            return 0xFFFFFFFFu;
        }
        bool wymaga = f->zrodlo == ZL_ZR_SYGNAL ||
                      ((f->zrodlo == ZL_ZR_KOPIA || f->zrodlo == ZL_ZR_MAPA) && !f->zr_zastepcza);
        if (!wymaga || pole_ma_zrodlo(s, f, now_us) || (start && f->start_znacznik)) {
            continue;
        }
        return f->zrodlo == ZL_ZR_SYGNAL ? s->sl->sygnaly[f->sygnal].id : f->zr_id;
    }
    return 0;
}

// Faza startu: od budzenia (albo wejscia w NASZ) ramka nie miala jeszcze kompletu swiezych zrodel.
static bool w_starcie(const zl_silnik_t *s, int i)
{
    return !s->pelna[i];
}

// Ramka z grupy startu czeka, az ruszy cala grupa (zl_silnik_tick ustawia grupa_ruszyla).
static bool czeka_na_grupe(const zl_silnik_t *s, int i)
{
    uint8_t g = s->sl->ramki[i].grupa;
    return g && g < ZL_RAMKI_MAX && !s->grupa_ruszyla[g];
}

static bool ramka_gotowa(zl_silnik_t *s, int i, int64_t now_us)
{
    return !czeka_na_grupe(s, i) && brakujace_zrodlo(s, i, now_us, w_starcie(s, i)) == 0;
}

// Limit z cfg nalozony na surowe zrodlo kopii (np. regen 0,5 kW/bit: max_regen_kw / 0,5).
static uint32_t ogranicz_zrodlo(const zl_silnik_t *s, const zl_pole_t *f, uint32_t raw)
{
    float max_kw = f->zr_limit == ZL_LIM_REGEN ? s->max_regen_kw : f->zr_limit == ZL_LIM_ROZLAD ? s->max_rozlad_kw : -1;
    if (max_kw < 0 || f->zr_kw_bit <= 0) {
        return raw;
    }
    float cap = floorf(max_kw / f->zr_kw_bit);
    return (cap < 0) ? 0 : (raw > (uint32_t)cap ? (uint32_t)cap : raw);
}

// Wartosc pola ZL_ZR_KOPIA z cache zrodel. Brak zrodla: 0; pole z wartoscia zastepcza (zr_zastepcza):
// `param` takze przy nieswiezym zrodle.
static uint32_t surowe_kopii(zl_silnik_t *s, const zl_pole_t *f, int64_t now_us)
{
    zl_kopia_t *k = f->zr_zastepcza ? zrodlo_swieze(s, f, now_us) : znajdz_kopie(s, f->zr_bus, f->zr_id);
    uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;
    if (!k || k->t_us < 0 || (int)f->zr_bit + zdl > (int)k->dlc * 8) {
        // brak zrodla albo ramka za krotka na to pole (mozliwe tylko dla zr_zastepcza - patrz init)
        return f->zr_zastepcza ? f->param : 0;
    }
    uint32_t raw = ogranicz_zrodlo(s, f, zl_bity_czytaj(k->data, k->dlc, f->zr_bit, zdl, f->kolejnosc));
    uint32_t limit = (f->max != 0xFFFFFFFFu) ? f->max : ((f->dlugosc < 32) ? (1u << f->dlugosc) - 1 : 0xFFFFFFFFu);
    if (f->zr_dzielnik) {
        // Calkowitoliczbowo i dokladnie (np. 155 SOC = 4*raw, napiecie = raw/40) - floor jak stary tlumacz.
        uint64_t v = ((uint64_t)raw * f->zr_mnoznik) / f->zr_dzielnik;
        return v > limit ? limit : (uint32_t)v;
    }
    if (f->skala != 1.0f) {
        // Kopia skalowana zmiennoprzecinkowo z zaokragleniem (155.B0 = round(1,5 * 382.B1)).
        float sv = roundf(f->skala * (float)raw);
        return (sv < 0) ? 0 : (sv > (float)limit ? limit : (uint32_t)sv);
    }
    return raw > limit ? limit : raw;
}

// Wartosc pola ZL_ZR_MAPA: wejscie = zrodlo[zr_dlugosc bitow od zr_bit] & zr_maska, wyjscie z par
// {wejscie, wyjscie}. Brak pary, brak albo nieswieze zrodlo: `param`.
static uint32_t surowe_mapy(zl_silnik_t *s, const zl_pole_t *f, int64_t now_us)
{
    zl_kopia_t *k = zrodlo_swieze(s, f, now_us);
    uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;  // jak w slownik.h i wymagane_bity
    if (!k || !f->zr_mapa || (int)f->zr_bit + zdl > (int)k->dlc * 8) {
        return f->param;
    }
    uint32_t we = zl_bity_czytaj(k->data, k->dlc, f->zr_bit, zdl, f->kolejnosc);
    if (f->zr_maska) {
        we &= f->zr_maska;
    }
    for (int i = 0; i < f->zr_n_mapa; i++) {
        if (f->zr_mapa[2 * i] == we) {
            return f->zr_mapa[2 * i + 1];
        }
    }
    return f->param;
}

// Jedno zrodlo warunku: swieze, dosc dlugie i (wartosc & maska) == wart.
static bool warunek_zrodla(zl_silnik_t *s, uint8_t bus, uint32_t id, uint16_t bit, uint8_t dl, uint8_t maska,
                           uint8_t wart, uint16_t wazne_ms, int64_t now_us)
{
    zl_kopia_t *k = znajdz_kopie(s, bus, id);
    if (!k || k->t_us < 0 || (wazne_ms && now_us - k->t_us > (int64_t)wazne_ms * 1000) || dl == 0 ||
        (int)bit + dl > (int)k->dlc * 8) {
        return false;
    }
    uint32_t v = zl_bity_czytaj(k->data, k->dlc, bit, dl, ZL_KOL_MSB);
    if (maska) {
        v &= maska;
    }
    return v == wart;
}

// Wartosc pola ZL_ZR_WARUNEK: zr_tak, gdy oba zrodla swieze i pasuja; inaczej param.
static uint32_t surowe_warunku(zl_silnik_t *s, const zl_pole_t *f, int64_t now_us)
{
    uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;
    bool a = warunek_zrodla(s, f->zr_bus, f->zr_id, f->zr_bit, zdl, f->zr_maska, f->zr_wart, f->zr_wazne_ms, now_us);
    bool b = a && warunek_zrodla(s, f->zr2_bus, f->zr2_id, f->zr2_bit, f->zr2_dlugosc, f->zr2_maska, f->zr2_wart,
                                 f->zr2_wazne_ms, now_us);
    return b ? f->zr_tak : f->param;
}

static uint32_t surowe_pola(zl_silnik_t *s, const zl_pole_t *p, int64_t now_us)
{
    switch (p->zrodlo) {
    case ZL_ZR_STALA:
        return p->param;
    case ZL_ZR_HEARTBEAT_55AA:
        return ((now_us / 500000) & 1) ? 0xAA : 0x55;
    case ZL_ZR_CZAS_UNIX32:
        return (uint32_t)(s->czas_unix_ofs_s + now_us / 1000000);
    case ZL_ZR_SYGNAL: {
        float v = 0;
        if (p->sygnal >= 0 && s->syg[p->sygnal].t_us >= 0) {
            v = s->syg[p->sygnal].wartosc;
        }
        if ((p->sygnal == s->idx_regen || p->sygnal == s->idx_lad) && v > s->max_regen_kw) {
            v = s->max_regen_kw;
        }
        if (p->sygnal == s->idx_rozlad && v > s->max_rozlad_kw) {
            v = s->max_rozlad_kw;
        }
        // Stary tlumacz obcina (floor), nie zaokragla - sprawdzone na nagraniach (0F8->155, 381->424).
        float r = floorf((v - p->przesuniecie) / p->skala);
        if (r < (float)p->min) {
            r = (float)p->min;
        }
        if (r > (float)p->max) {
            r = (float)p->max;
        }
        return (uint32_t)r;
    }
    default:
        return 0;  // LICZNIK4 i CRC8 obslugiwane w zl_silnik_zbuduj
    }
}

void zl_silnik_zbuduj(zl_silnik_t *s, int i, int64_t now_us, uint8_t *dane)
{
    const zl_ramka_wy_t *r = &s->sl->ramki[i];
    memset(dane, 0, r->dlc);
    const zl_pole_t *crc = NULL;
    bool start = w_starcie(s, i);
    for (int p = 0; p < r->n_pol; p++) {
        const zl_pole_t *f = &r->pola[p];
        if (f->zrodlo == ZL_ZR_CRC8_J1850) {
            crc = f;
            continue;
        }
        uint32_t v;
        if (pole_na_znaczniku(s, f, start, now_us)) {
            v = f->znacznik;
        } else if (f->zrodlo == ZL_ZR_WARUNEK) {
            v = surowe_warunku(s, f, now_us);
        } else if (f->zrodlo == ZL_ZR_LICZNIK4) {
            v = s->licznik4[i];
        } else if (f->zrodlo == ZL_ZR_KOPIA) {
            v = surowe_kopii(s, f, now_us);
        } else if (f->zrodlo == ZL_ZR_MAPA) {
            v = surowe_mapy(s, f, now_us);
        } else {
            v = surowe_pola(s, f, now_us);
        }
        zl_bity_pisz(dane, r->dlc, f->bit, f->dlugosc, f->kolejnosc, v);
    }
    if (crc) {
        zl_bity_pisz(dane, r->dlc, crc->bit, crc->dlugosc, crc->kolejnosc,
                     zl_crc8_j1850(dane, crc->bit / 8, (uint8_t)crc->param));
    }
}

bool zl_silnik_gotowa(zl_silnik_t *s, int i, int64_t now_us)
{
    if (i < 0 || i >= s->sl->n_ramek) {
        return false;
    }
    bool budzi = (now_us - s->last_423_us) <= ZL_BRAMKA_423_US;
    bool bms_zywy = s->last_bms_rx_us >= 0 && (now_us - s->last_bms_rx_us) <= s->bms_cisza_us;
    if (s->sl->ramki[i].zestaw == ZL_ZESTAW_AUTO && !bms_zywy) {
        return false;
    }
    return budzi && ramka_gotowa(s, i, now_us);
}

// Bity magistral, na ktore nadaje zestaw AUTO (auto=true) albo budzenie (reszta ramek).
static uint8_t magistrale_zestawu(const zl_slownik_t *sl, bool auto_)
{
    uint8_t m = 0;
    for (int i = 0; i < sl->n_ramek; i++) {
        if ((sl->ramki[i].zestaw == ZL_ZESTAW_AUTO) == auto_) {
            m |= (uint8_t)(1u << sl->ramki[i].bus);
        }
    }
    return m;
}

int zl_silnik_tick(zl_silnik_t *s, int64_t now_us, zl_frame_t *out, int max)
{
    int n = 0;
    bool budzi = (now_us - s->last_423_us) <= ZL_BRAMKA_423_US;
    bool bms_zywy = s->last_bms_rx_us >= 0 && (now_us - s->last_bms_rx_us) <= s->bms_cisza_us;
    // Karencja po budzeniu: BMS wstaje ~40 ms po naszym 373, a last_bms_rx_us moze byc z poprzedniej
    // sesji. Alarm "BMS milczy" dopiero, gdy od pierwszego 0x423 minelo bms_cisza_ms bez ramki BMS.
    bool po_karencji = s->t_budzenie_us >= 0 && (now_us - s->t_budzenie_us) >= s->bms_cisza_us;
    if (s->nadawaj_auto && budzi && po_karencji && !bms_zywy && !s->bms_cicho) {
        s->bms_cicho = true;
        zdarzenie(s, ZL_SE_BMS_CISZA,
                  (uint32_t)(s->last_bms_rx_us < 0 ? 0 : (now_us - s->last_bms_rx_us) / 1000), 0);
    }
    // Do auta nadajemy tylko z zywym BMS (pierwsze ramki po budzeniu) - nigdy nieaktualnych wartosci.
    s->tx_aktywne_auto = s->nadawaj_auto && budzi && bms_zywy && !s->bms_cicho;
    // Gdy stary tlumacz nadaje 373 na U2 (ostatnia <1 s), ustepujemy mu z budzeniem - inaczej dwa
    // zrodla 373 na tej samej parze = kolizja. Domyslnie bezpiecznie (budz_ustap=1).
    bool stary_zywy = s->budz_ustap && s->last_obcy373_us >= 0 && (now_us - s->last_obcy373_us) <= 1000000;
    bool tx_budz = s->nadawaj_budz && budzi && !stary_zywy;
    bool tx_uds = s->sl->uds && s->uds.wlaczone && budzi;
    // Cofniecie zgody (np. BMS zamilkl, ustepujemy staremu z 373, nadawanie wylaczone): ramki tego zestawu
    // czekajace w kolejce TX nie moga wyjsc pozniej, gdy magistrala odzyje - wolajacy czysci kolejke.
    s->cofniete = 0;
    if (s->zg_auto && !s->tx_aktywne_auto) {
        s->cofniete |= magistrale_zestawu(s->sl, true);
    }
    if (s->zg_budz && !tx_budz) {
        s->cofniete |= magistrale_zestawu(s->sl, false);
    }
    if (s->zg_uds && !tx_uds) {
        s->cofniete |= (uint8_t)(1u << s->sl->uds->bus);
    }
    s->zg_auto = s->tx_aktywne_auto;
    s->zg_budz = tx_budz;
    s->zg_uds = tx_uds;

    for (int i = 0; i < s->sl->n_sygnalow; i++) {
        zl_syg_stan_t *st = &s->syg[i];
        if (st->t_us >= 0 && !st->przeterm_zgloszone &&
            now_us - st->t_us > (int64_t)s->sl->sygnaly[i].wazne_ms * 1000) {
            st->przeterm_zgloszone = true;
            s->przeterminowane++;
            if (s->tx_aktywne_auto) {
                zdarzenie(s, ZL_SE_PRZETERM, (uint32_t)i, 0);
            }
        }
    }

    // Kolizje, ktore przyszly po ostatnim wpisie do logu, a potem ustaly: dopisz je po sekundzie.
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        if (s->kol_od_zgl[b] && now_us - s->kol_zgl_us[b] >= ZL_KOLIZJA_ZGL_US) {
            s->kol_zgl_us[b] = now_us;
            zdarzenie(s, ZL_SE_KOLIZJA, (uint32_t)b, s->kol_ost[b].id);
            s->kol_od_zgl[b] = 0;
        }
    }
    if (s->w_nasz && s->uds_od_zgl && s->sl->uds && now_us - s->uds_zgl_us >= ZL_KOLIZJA_ZGL_US) {
        s->uds_zgl_us = now_us;
        zdarzenie(s, ZL_SE_OBCY_TLUMACZ, s->sl->uds->id_zadania, s->uds_od_zgl);
        s->uds_od_zgl = 0;
    }

    // Limit fazy startu: najdalej ZL_START_MAX_US od pierwszego ticku z zywym BMS. Liczony PRZED grupami, zeby
    // gotowosc grupy i budowa ramek widzialy ten sam stan znacznikow (Astra 19.12, granica 5 s). Po limicie grupy
    // nie czekaja (kazda ramka sama), znacznikow nie ma, a brak zrodla = ramka stoi + alarm, takze gdy ramka
    // jeszcze nie wychodzila.
    if (!budzi || !bms_zywy) {
        s->start_od_us = -1;  // BMS zamilkl (albo koniec budzenia): po powrocie 5 s liczy sie od nowa
    } else if (s->start_od_us < 0) {
        s->start_od_us = now_us;
    }
    bool start_minal = s->start_od_us >= 0 && now_us - s->start_od_us >= ZL_START_MAX_US;
    if (start_minal) {
        for (int i = 0; i < ZL_RAMKI_MAX; i++) {
            s->pelna[i] = true;
            s->grupa_ruszyla[i] = true;  // wszystkie grupy, bez indeksowania numerem ze slownika (Astra 19.12)
        }
    }

    // Grupa startu rusza, gdy kazda jej ramka jest gotowa (BMS zywy dla zestawu AUTO, zrodla albo znaczniki).
    // Bufor mniejszy niz liczba ramek moglby rozdzielic pierwsze nadanie grupy na dwa ticki (Astra 19.12):
    // wtedy grupa nie rusza (kontrakt zl_silnik_tick; tlumacz.c sprawdza MAX_TX przy kompilacji).
    bool miesci_grupe = max >= s->sl->n_ramek;
    for (int g = 1; g < ZL_RAMKI_MAX; g++) {
        if (s->grupa_ruszyla[g] || !budzi || !miesci_grupe) {
            continue;
        }
        bool jest = false, wszystkie = true;
        for (int i = 0; i < s->sl->n_ramek; i++) {
            if (s->sl->ramki[i].grupa != g) {
                continue;
            }
            jest = true;
            if ((s->sl->ramki[i].zestaw == ZL_ZESTAW_AUTO && !bms_zywy) ||
                brakujace_zrodlo(s, i, now_us, w_starcie(s, i)) != 0) {
                wszystkie = false;
                break;
            }
        }
        s->grupa_ruszyla[g] = jest && wszystkie;
    }

    // Koniec fazy startu ramki: pierwsza PELNA ramka (komplet swiezych zrodel) wyslana w jej terminie, gdy wolno
    // jej wyjsc (BMS zywy, grupa ruszyla). Przy nadawaniu zatrzask przy wpisaniu pelnej ramki do out (petla nizej).
    // Tu cien ramki nienadawanej (NAGRYWARKA): wlasny harmonogram cien_us z tym samym okresem - symulowane
    // nadanie (takze ze znacznikami) przesuwa termin, pelna tylko w terminie (Astra 19.12), jak wyszlaby w NASZ.
    for (int i = 0; i < s->sl->n_ramek; i++) {
        const zl_ramka_wy_t *r = &s->sl->ramki[i];
        bool on_i = (r->zestaw == ZL_ZESTAW_AUTO) ? s->tx_aktywne_auto : tx_budz;
        if (on_i || !budzi) {
            s->cien_us[i] = now_us;  // cien rusza od razu, gdy ramka przestanie byc nadawana
            continue;
        }
        if (now_us < s->cien_us[i]) {
            continue;
        }
        bool auto_bez_bms = r->zestaw == ZL_ZESTAW_AUTO && !bms_zywy;
        if (auto_bez_bms || czeka_na_grupe(s, i) || brakujace_zrodlo(s, i, now_us, w_starcie(s, i)) != 0) {
            s->cien_us[i] = now_us;  // nie wyszlaby: nastepna proba w kolejnym ticku (jak nastepna_us)
            continue;
        }
        if (!s->pelna[i] && brakujace_zrodlo(s, i, now_us, false) == 0) {
            s->pelna[i] = true;
        }
        int64_t okres = (int64_t)r->okres_ms * 1000;
        s->cien_us[i] += okres;
        if (s->cien_us[i] < now_us) {
            s->cien_us[i] = now_us + okres;
        }
    }

    bool pierwsza_auto = true;
    for (int i = 0; i < s->sl->n_ramek && n < max; i++) {
        const zl_ramka_wy_t *r = &s->sl->ramki[i];
        bool on = (r->zestaw == ZL_ZESTAW_AUTO) ? s->tx_aktywne_auto : tx_budz;
        if (!on) {
            s->nastepna_us[i] = now_us;
            s->nadana[i] = s->wstrzymana[i] = s->bez_zrodla[i] = false;  // nowa aktywacja zaczyna od zera
            s->niegotowa_od_us[i] = -1;
            continue;
        }
        if (now_us < s->nastepna_us[i]) {
            continue;
        }
        // Ramka z polem KOPIA bez swiezego zrodla (np. 0x4AE przed pierwszym 0x4AE z BMS): nie nadajemy.
        // Jesli juz wychodzila w tej aktywacji, a BMS zyje, to zanik zrodla (np. 382/612) = alarm, nie cisza.
        if (czeka_na_grupe(s, i)) {
            s->nastepna_us[i] = now_us;  // czekanie na reszte grupy startu to nie brak zrodla (bez alarmu)
            continue;
        }
        uint32_t brak = brakujace_zrodlo(s, i, now_us, w_starcie(s, i));
        if (brak) {
            s->nastepna_us[i] = now_us;
            // Ramka juz wychodzila, a zrodlo wlasnie przestalo byc swieze: jej kopie czekajace w kolejce TX
            // (ponawiane) nie moga wyjsc pozniej - cofamy zgode na jej magistrali (tylko w ticku przejscia).
            if (s->nadana[i] && !s->bez_zrodla[i]) {
                s->bez_zrodla[i] = true;
                s->cofniete |= (uint8_t)(1u << r->bus);
            }
            if (r->zestaw == ZL_ZESTAW_AUTO && (s->nadana[i] || start_minal)) {
                if (s->niegotowa_od_us[i] < 0) {
                    s->niegotowa_od_us[i] = now_us;
                }
                if (!s->wstrzymana[i] && now_us - s->niegotowa_od_us[i] >= ZL_WSTRZYMANA_US) {
                    s->wstrzymana[i] = true;
                    s->zrodlo_braki++;
                    zdarzenie(s, ZL_SE_ZRODLO_BRAK, r->id, brak);
                }
            }
            continue;
        }
        s->niegotowa_od_us[i] = -1;
        s->bez_zrodla[i] = false;
        if (s->wstrzymana[i]) {
            s->wstrzymana[i] = false;
            zdarzenie(s, ZL_SE_ZRODLO_WROCILO, r->id, 0);
        }
        s->nadana[i] = true;
        if (!s->pelna[i] && brakujace_zrodlo(s, i, now_us, false) == 0) {
            s->pelna[i] = true;  // ta ramka wychodzi pelna: koniec jej fazy startu (zbuduj juz bez znacznikow)
        }
        zl_frame_t *f = &out[n++];
        memset(f, 0, sizeof(*f));
        f->t_us = now_us;
        f->id = r->id;
        f->bus = r->bus;
        f->dlc = r->dlc;
        zl_silnik_zbuduj(s, i, now_us, f->data);
        s->licznik4[i] = (uint8_t)((s->licznik4[i] + 1) & 0x0F);
        int64_t okres = (int64_t)r->okres_ms * 1000;
        s->nastepna_us[i] += okres;
        if (s->nastepna_us[i] < now_us) {
            s->nastepna_us[i] = now_us + okres;  // zaleglosc wieksza niz okres: nie nadrabiamy
        }
        s->tx[r->bus]++;
        if (r->zestaw == ZL_ZESTAW_AUTO && pierwsza_auto) {
            pierwsza_auto = false;
            if (s->op_czeka) {
                int64_t dt = now_us - s->t_dane_bms_us;
                s->op_suma_us += dt;
                s->op_n++;
                if (dt > s->op_max_us) {
                    s->op_max_us = dt;
                }
                s->op_czeka = false;
            }
        }
    }
    if (!tx_uds) {
        s->czeka_fc = false;  // FC tylko w ramach naszej, aktywnej transakcji i gdy wolno nadawac
    } else {
        if (n < max && s->czeka_fc) {
            zl_uds_flow_control(s->sl->uds, &out[n]);
            out[n].t_us = now_us;
            s->tx[out[n].bus]++;
            n++;
            s->czeka_fc = false;
        }
        if (n < max && zl_uds_tick(&s->uds, now_us, &out[n])) {
            out[n].t_us = now_us;
            s->tx[out[n].bus]++;
            n++;
        }
    }
    return n;
}

/* --------------------------------------------------------------------- odbior */

// Znacznik "brak danych" po waznej wartosci: kasujemy od razu cache kopii tej ramki i jej sygnaly
// (zamiast trzymac stara wartosc do konca waznosci). Ramka do auta wstaje z nastepna wazna ramka.
static void uniewaznij(zl_silnik_t *s, const zl_frame_t *f)
{
    zl_kopia_t *k = znajdz_kopie(s, f->bus, f->id);
    if (k) {
        k->t_us = -1;
    }
    for (int i = 0; i < s->sl->n_sygnalow; i++) {
        const zl_sygnal_t *g = &s->sl->sygnaly[i];
        if (g->did == 0 && g->bus == f->bus && g->id == f->id) {
            s->syg[i].t_us = -1;
            s->syg[i].przeterm_zgloszone = false;
        }
    }
}

static void cien_lub_kolizja(zl_silnik_t *s, int i, const zl_frame_t *f)
{
    const zl_ramka_wy_t *r = &s->sl->ramki[i];
    bool nasz = (r->zestaw == ZL_ZESTAW_AUTO) ? s->nadawaj_auto : s->nadawaj_budz;
    // Dowodem, ze ktos tlumaczy, jest tylko pelna ramka danych (RTR / krotka nie; Astra 12.12).
    bool pelna = !(f->flags & ZL_FLAG_RTR) && f->dlc == r->dlc;
    // W NASZ (K1 rozciety) obca pelna ramka do auta = stary nadal dociera do auta: konflikt, takze gdy sami
    // milczymy (bez_nadawania=1, test izolacji) - inaczej kontrolka pokazalaby STARY bez alarmu (Astra 12.12).
    if (nasz || (s->w_nasz && r->zestaw == ZL_ZESTAW_AUTO && pelna)) {
        // Kazda kolizja liczona; do logu najwyzej raz na sekunde na magistrale, z liczba od poprzedniego wpisu
        // (reszte dopisuje tick). Surowe obce ramki i tak sa w logu CAN na karcie.
        s->kolizje[f->bus]++;
        s->kol_od_zgl[f->bus]++;
        s->kol_ost[f->bus] = *f;
        s->last_kolizja_us = f->t_us;
        if (s->kol_zgl_us[f->bus] < 0 || f->t_us - s->kol_zgl_us[f->bus] >= ZL_KOLIZJA_ZGL_US) {
            s->kol_zgl_us[f->bus] = f->t_us;
            zdarzenie(s, ZL_SE_KOLIZJA, f->bus, f->id);
            s->kol_od_zgl[f->bus] = 0;
        }
        return;
    }
    if (r->zestaw != ZL_ZESTAW_AUTO) {
        return;
    }
    // Nasza ramka do auta, a nie nadajemy jej my (NAGRYWARKA) = nadaje stary tlumacz.
    if (pelna) {
        s->last_stary_us = f->t_us;
    }
    zl_cien_t *c = &s->cien[i];
    uint8_t nasza[8] = {0};
    zl_silnik_zbuduj(s, i, f->t_us, nasza);
    c->porownania++;
    bool cala = f->dlc == r->dlc;
    for (int b = 0; b < r->dlc && b < 8; b++) {
        if (b < f->dlc && nasza[b] == f->data[b]) {
            c->zgodne_bajt[b]++;
        } else {
            cala = false;
        }
    }
    if (cala) {
        c->zgodne++;
    }
    memcpy(c->nasza, nasza, 8);
    memcpy(c->ich, f->data, 8);
}

void zl_silnik_odbior(zl_silnik_t *s, const zl_frame_t *f)
{
    if (f->bus >= ZL_BUS_COUNT) {
        return;
    }
    s->rx[f->bus]++;
    bool ext = (f->flags & ZL_FLAG_EXT) != 0;
    bool rtr = (f->flags & ZL_FLAG_RTR) != 0;
    if (f->bus == ZL_BUS_AUTO && !ext && f->id == ID_423) {
        // Tylko prawdziwa ramka danych EVC (8 bajtow) budzi; RTR/krotka nie otwiera bramki nadawania.
        if (!rtr && f->dlc == 8) {
            if (f->t_us - s->last_423_us > ZL_BRAMKA_423_US) {
                s->t_budzenie_us = f->t_us;  // poczatek budzenia (pierwsze 0x423 po ciszy)
                wyczysc_kopie(s);            // zrodla z poprzedniej sesji nie wchodza do nowych ramek
                // "BMS zywy" tylko z telemetrii TEGO budzenia (Astra 19.12): inaczej ramka BMS sprzed nowej 0x423
                // otwieralaby nadawanie 155 ze znacznikami, zanim bateria odpowie. Nie w wyczysc_kopie: wejscie
                // w NASZ w trakcie budzenia nie zeruje zywotnosci (BMS gada, alarm ciszy bylby falszywy).
                s->last_bms_rx_us = -1;
            }
            s->last_423_us = f->t_us;
        }
        zapisz_kopie(s, f);  // 0x423 jest zrodlem 0x373 (B4/B6); krotka ramka nie nadpisze dobrej
        return;
    }
    zl_zrodlo_stan_t zr = zrodlo_stan(f);
    if (zr != ZR_OK) {
        if (zr == ZR_ZNACZNIK) {
            uniewaznij(s, f);
        }
        return;
    }
    bool kopia_ok = zapisz_kopie(s, f);
    bool obcy_policzony = false;  // obca 373 juz w obcy_373/_puste: nie liczymy jej drugi raz jako kolizji
    if (f->bus == ZL_BUS_BMS) {
        // W trybie NASZ (K1 rozciety) obce 0x373 lub UDS 0x18DADBF1 na U2 = stary tlumacz zyje.
        if (s->w_nasz) {
            if (!ext && f->id == ID_373) {
                // Ustepujemy tylko pelnej ramce 373 z poprawnym naglowkiem, budzeniem i ogonem. Stary bez 0x423
                // (K1 rozciety) nadaje raczej C140FFFF... - wtedy nadajemy swoje, a tresc idzie do logu.
                uint32_t tresc = ((uint32_t)f->data[0] << 24) | ((uint32_t)f->data[1] << 16) |
                                 ((uint32_t)f->data[2] << 8) | f->data[3];
                bool b2ok = f->data[2] == 0xB2 || f->data[2] == 0x5D;
                bool b3ok = f->data[3] == 0xB2 || f->data[3] == 0x5D;
                if (!rtr && f->dlc == 8 && f->data[0] == 0xC1 && f->data[1] == 0x40 && b2ok && b3ok &&
                    f->data[4] == 0 && f->data[5] == 0 && f->data[6] == 0 && f->data[7] == 0x20) {
                    s->last_obcy373_us = f->t_us;
                    s->last_obcy_us = f->t_us;
                    obcy_policzony = true;
                    s->obcy_373++;
                    if (!s->alarm_373 || s->obcy_373 % 100 == 0) {
                        s->alarm_373 = true;
                        zdarzenie(s, ZL_SE_OBCY_TLUMACZ, ID_373, tresc);
                    }
                } else {
                    // Zglaszane 1. raz w tym wejsciu w NASZ i co 100. (stary moze nadawac je co 100 ms).
                    s->last_obcy_us = f->t_us;
                    obcy_policzony = true;
                    s->obcy_373_puste++;
                    if (!s->alarm_373_puste || s->obcy_373_puste % 100 == 0) {
                        s->alarm_373_puste = true;
                        zdarzenie(s, ZL_SE_OBCY_373_PUSTE, ID_373, tresc);
                    }
                }
            } else if (!rtr && ext && s->sl->uds && f->id == s->sl->uds->id_zadania) {
                // Kazde obce zapytanie liczone; do logu (i "ostatni konflikt") najwyzej 1/s z licznikiem,
                // reszta dopisywana w ticku po sekundzie - jak kolizje (Astra 12.12).
                s->last_obcy_us = f->t_us;
                s->obcy_uds++;
                s->uds_od_zgl++;
                s->alarm_uds = true;
                if (s->uds_zgl_us < 0 || f->t_us - s->uds_zgl_us >= ZL_KOLIZJA_ZGL_US) {
                    s->uds_zgl_us = f->t_us;
                    zdarzenie(s, ZL_SE_OBCY_TLUMACZ, s->sl->uds->id_zadania, s->uds_od_zgl);
                    s->uds_od_zgl = 0;
                }
            }
        }
    }
    bool sygnal = dekoduj_okresowa(s, f);
    // Zywotnosc BMS liczymy TYLKO z jego telemetrii (ramki z sygnalami albo zrodla kopii: 0F8/381/382/
    // 4DB/612/4AE). Obce 373/UDS starego tlumacza, RTR i nieznane ID nie utrzymuja "BMS zywy".
    if (f->bus == ZL_BUS_BMS && !ext && !rtr && (sygnal || kopia_ok)) {
        s->last_bms_rx_us = f->t_us;
        if (s->bms_cicho) {
            s->bms_cicho = false;
            zdarzenie(s, ZL_SE_BMS_WROCIL, 0, 0);
        }
        if (sygnal) {
            s->t_dane_bms_us = f->t_us;
            s->op_czeka = true;
        }
    }
    if (s->sl->uds && f->bus == s->sl->uds->bus && ext) {
        dekoduj_uds(s, f);
        return;
    }
    for (int i = 0; i < s->sl->n_ramek; i++) {
        const zl_ramka_wy_t *r = &s->sl->ramki[i];
        if (r->bus == f->bus && r->id == f->id && !ext) {
            if (!obcy_policzony) {  // jedna obca ramka = jeden konflikt (Astra 12.12)
                cien_lub_kolizja(s, i, f);
            }
            return;
        }
    }
    if (f->bus != ZL_BUS_AUTO || ext) {
        return;
    }
    if (f->id == ID_DIAG_PH1) {
        if (s->diag_bez_odp++ == 0) {
            zdarzenie(s, ZL_SE_DIAG_BEZ_ODP, f->id, 0);
        }
        return;
    }
    for (int k = 0; k < s->sl->n_znane_auto; k++) {
        if (s->sl->znane_auto[k] == f->id) {
            return;
        }
    }
    for (int k = 0; k < s->n_nieznane; k++) {
        if (s->nieznane[k].id == f->id) {
            s->nieznane[k].n++;
            return;
        }
    }
    if (s->n_nieznane < ZL_NIEZNANE_MAX) {
        s->nieznane[s->n_nieznane++] = (zl_nieznane_t){f->id, 1};
        zdarzenie(s, ZL_SE_NIEZNANE_ID, f->id, 0);
    }
}

zl_kto_t zl_silnik_kto(const zl_silnik_t *s, int64_t now_us)
{
    if (now_us - s->last_423_us > ZL_BRAMKA_423_US) {
        return ZL_KTO_SEN;
    }
    bool swieza_kolizja = s->last_kolizja_us >= 0 && now_us - s->last_kolizja_us <= ZL_KONFLIKT_US;
    bool swiezy_obcy = s->last_obcy_us >= 0 && now_us - s->last_obcy_us <= ZL_KONFLIKT_US;
    if (s->w_nasz && (swieza_kolizja || swiezy_obcy)) {
        return ZL_KTO_KONFLIKT;
    }
    if (s->w_nasz && s->tx_aktywne_auto) {
        return ZL_KTO_NASZ;
    }
    if (s->last_stary_us >= 0 && now_us - s->last_stary_us <= ZL_STARY_US) {
        return ZL_KTO_STARY;
    }
    return ZL_KTO_NIKT;
}

const char *zl_kto_nazwa(zl_kto_t k)
{
    static const char *const n[] = {"sen", "nikt", "stary", "nasz", "konflikt"};
    return (unsigned)k < sizeof(n) / sizeof(n[0]) ? n[k] : "nikt";
}

uint32_t zl_silnik_konflikty(const zl_silnik_t *s)
{
    return s->kolizje[ZL_BUS_AUTO] + s->kolizje[ZL_BUS_BMS] + s->obcy_373 + s->obcy_373_puste + s->obcy_uds;
}
