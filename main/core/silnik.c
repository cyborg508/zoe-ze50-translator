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
    // Lista unikalnych ramek zrodlowych dla pol ZL_ZR_KOPIA (np. 0x423 -> 0x373, 0x612 -> 0x424).
    for (int i = 0; i < sl->n_ramek; i++) {
        for (int p = 0; p < sl->ramki[i].n_pol; p++) {
            const zl_pole_t *f = &sl->ramki[i].pola[p];
            if (f->zrodlo != ZL_ZR_KOPIA) {
                continue;
            }
            bool jest = false;
            for (int k = 0; k < s->n_kopie; k++) {
                if (s->kopie[k].bus == f->zr_bus && s->kopie[k].id == f->zr_id) {
                    jest = true;
                    break;
                }
            }
            if (!jest && s->n_kopie < ZL_KOPIE_MAX) {
                s->kopie[s->n_kopie].bus = f->zr_bus;
                s->kopie[s->n_kopie].id = f->zr_id;
                s->kopie[s->n_kopie].t_us = -1;
                s->n_kopie++;
            }
            // Zrodlo musi pokrywac wszystkie pola, ktore z niego kopiujemy (np. 0x423: B4 i B6 -> 56 bitow).
            zl_kopia_t *k = &s->kopie[s->n_kopie - 1];
            for (int q = 0; q < s->n_kopie; q++) {
                if (s->kopie[q].bus == f->zr_bus && s->kopie[q].id == f->zr_id) {
                    k = &s->kopie[q];
                }
            }
            uint16_t koniec = (uint16_t)(f->zr_bit + (f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc));
            if (koniec > k->wymagane_bity && koniec <= 64) {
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

static void wyczysc_kopie(zl_silnik_t *s)
{
    for (int k = 0; k < s->n_kopie; k++) {
        s->kopie[k].t_us = -1;
    }
}

void zl_silnik_w_nasz(zl_silnik_t *s, bool w_nasz)
{
    if (w_nasz && !s->w_nasz) {
        s->alarm_373 = s->alarm_uds = s->alarm_373_puste = false;
        s->last_obcy373_us = -1;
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

// Znaczniki niedostepnosci uniewazniaja cala ramke zrodlowa.
static bool zrodlo_dostepne(const zl_frame_t *f)
{
    if (f->bus != ZL_BUS_BMS) return true;
    switch (f->id) {
    case 0x0F8:
        return f->dlc >= 6 && !(f->data[2] == 0xFF && f->data[3] == 0xFF) &&
               !(f->data[4] == 0xFF && f->data[5] == 0xFF);
    case 0x381:
        return f->dlc >= 7 && zl_bity_czytaj(f->data, f->dlc, 39, 13, ZL_KOL_MSB) != 0x1FFF &&
               zl_bity_czytaj(f->data, f->dlc, 28, 10, ZL_KOL_MSB) != 0x3FF;
    case 0x382:
        return f->dlc >= 2 && f->data[1] != 0xFF;
    case 0x612:
        return f->dlc >= 3 && f->data[1] != 0x7F && f->data[2] != 0x7F;
    default:
        return true;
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

// Ramka gotowa do nadania = kazde jej pole ZL_ZR_KOPIA ma zrodlo odebrane w ostatnich zr_wazne_ms.
// Nieswieze zrodlo = ramka nie wychodzi (nie nadajemy nieaktualnych danych, jak przy ciszy BMS).
static bool ramka_gotowa(zl_silnik_t *s, int i, int64_t now_us)
{
    const zl_ramka_wy_t *r = &s->sl->ramki[i];
    for (int p = 0; p < r->n_pol; p++) {
        const zl_pole_t *f = &r->pola[p];
        if (f->zrodlo == ZL_ZR_SYGNAL) {
            if (f->sygnal < 0 || s->syg[f->sygnal].t_us < 0 ||
                now_us - s->syg[f->sygnal].t_us > (int64_t)s->sl->sygnaly[f->sygnal].wazne_ms * 1000) {
                return false;
            }
        }
        if (f->zrodlo == ZL_ZR_KOPIA) {
            zl_kopia_t *k = znajdz_kopie(s, f->zr_bus, f->zr_id);
            if (!k || k->t_us < 0) {
                return false;
            }
            if (f->zr_wazne_ms && now_us - k->t_us > (int64_t)f->zr_wazne_ms * 1000) {
                return false;
            }
        }
    }
    return true;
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

// Wartosc pola ZL_ZR_KOPIA z cache zrodel (0, gdy zrodla nie ma).
static uint32_t surowe_kopii(zl_silnik_t *s, const zl_pole_t *f)
{
    zl_kopia_t *k = znajdz_kopie(s, f->zr_bus, f->zr_id);
    if (!k || k->t_us < 0) {
        return 0;
    }
    uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;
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
    for (int p = 0; p < r->n_pol; p++) {
        const zl_pole_t *f = &r->pola[p];
        if (f->zrodlo == ZL_ZR_CRC8_J1850) {
            crc = f;
            continue;
        }
        uint32_t v;
        if (f->zrodlo == ZL_ZR_LICZNIK4) {
            v = s->licznik4[i];
        } else if (f->zrodlo == ZL_ZR_KOPIA) {
            v = surowe_kopii(s, f);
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

    bool pierwsza_auto = true;
    for (int i = 0; i < s->sl->n_ramek && n < max; i++) {
        const zl_ramka_wy_t *r = &s->sl->ramki[i];
        bool on = (r->zestaw == ZL_ZESTAW_AUTO) ? s->tx_aktywne_auto : tx_budz;
        if (!on) {
            s->nastepna_us[i] = now_us;
            continue;
        }
        if (now_us < s->nastepna_us[i]) {
            continue;
        }
        // Ramka z polem KOPIA bez swiezego zrodla (np. 0x4AE przed pierwszym 0x4AE z BMS): nie nadajemy.
        if (!ramka_gotowa(s, i, now_us)) {
            s->nastepna_us[i] = now_us;
            continue;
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
    if (!s->sl->uds || !s->uds.wlaczone || !budzi) {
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

static void cien_lub_kolizja(zl_silnik_t *s, int i, const zl_frame_t *f)
{
    const zl_ramka_wy_t *r = &s->sl->ramki[i];
    bool nasz = (r->zestaw == ZL_ZESTAW_AUTO) ? s->nadawaj_auto : s->nadawaj_budz;
    if (nasz) {
        s->kolizje[f->bus]++;
        if (s->kolizje[f->bus] == 1 || s->kolizje[f->bus] % 1000 == 0) {
            zdarzenie(s, ZL_SE_KOLIZJA, f->bus, f->id);
        }
        return;
    }
    if (r->zestaw != ZL_ZESTAW_AUTO) {
        return;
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
            }
            s->last_423_us = f->t_us;
        }
        zapisz_kopie(s, f);  // 0x423 jest zrodlem 0x373 (B4/B6); krotka ramka nie nadpisze dobrej
        return;
    }
    if (!zrodlo_dostepne(f)) return;
    bool kopia_ok = zapisz_kopie(s, f);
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
                    s->obcy_373++;
                    if (!s->alarm_373 || s->obcy_373 % 100 == 0) {
                        s->alarm_373 = true;
                        zdarzenie(s, ZL_SE_OBCY_TLUMACZ, ID_373, tresc);
                    }
                } else {
                    // Zglaszane 1. raz w tym wejsciu w NASZ i co 100. (stary moze nadawac je co 100 ms).
                    s->obcy_373_puste++;
                    if (!s->alarm_373_puste || s->obcy_373_puste % 100 == 0) {
                        s->alarm_373_puste = true;
                        zdarzenie(s, ZL_SE_OBCY_373_PUSTE, ID_373, tresc);
                    }
                }
            } else if (!rtr && ext && s->sl->uds && f->id == s->sl->uds->id_zadania) {
                s->obcy_uds++;
                if (!s->alarm_uds) {
                    s->alarm_uds = true;
                    zdarzenie(s, ZL_SE_OBCY_TLUMACZ, s->sl->uds->id_zadania, 0);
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
            cien_lub_kolizja(s, i, f);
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
