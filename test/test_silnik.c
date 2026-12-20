// Testy silnika slownika na PC: make -C test
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "bity.h"
#include "silnik.h"
#include "slownik.h"
#include "uds.h"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { checks++; long long _a = (long long)(a), _b = (long long)(b); if (_a != _b) { failures++; printf("FAIL %s:%d: %s=%lld != %lld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
#define CHECK_NEAR(a, b, eps) do { checks++; double _a = (a), _b = (b); if (fabs(_a - _b) > (eps)) { failures++; printf("FAIL %s:%d: %s=%g != %g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)

static void test_bity(void)
{
    const uint8_t f8[8] = {0xFF, 0xFE, 0x6B, 0xEF, 0, 0, 0, 0};
    CHECK_EQ(zl_bity_czytaj(f8, 8, 0, 16, ZL_KOL_MSB), 0xFFFE);
    CHECK_EQ(zl_bity_czytaj(f8, 8, 16, 16, ZL_KOL_MSB), 0x6BEF);
    const uint8_t db[8] = {0xA6, 0x3A, 0x56, 0, 0, 0, 0, 0};
    CHECK_EQ(zl_bity_czytaj(db, 8, 0, 12, ZL_KOL_MSB), 0xA63);
    CHECK_EQ(zl_bity_czytaj(db, 8, 12, 12, ZL_KOL_MSB), 0xA56);
    uint8_t w[8] = {0};
    zl_bity_pisz(w, 8, 38, 9, ZL_KOL_MSB, 0x10A);   // 0x425 B4[1:0]:B5[7:1]
    zl_bity_pisz(w, 8, 55, 9, ZL_KOL_MSB, 0x109);   // 0x425 B6[0]:B7
    CHECK_EQ(w[4], 0x02); CHECK_EQ(w[5], 0x14); CHECK_EQ(w[6], 0x01); CHECK_EQ(w[7], 0x09);
    zl_bity_pisz(w, 8, 12, 12, ZL_KOL_MSB, 0x7F8);  // 0x155 B1[3:0]:B2
    CHECK_EQ(w[1], 0x07); CHECK_EQ(w[2], 0xF8);
    uint8_t li[2] = {0x34, 0x12};
    CHECK_EQ(zl_bity_czytaj(li, 2, 0, 16, ZL_KOL_LSB), 0x1234);
    uint8_t lo[2] = {0};
    zl_bity_pisz(lo, 2, 4, 8, ZL_KOL_LSB, 0xAB);
    CHECK_EQ(lo[0], 0xB0); CHECK_EQ(lo[1], 0x0A);
    CHECK_EQ(zl_bity_czytaj(f8, 8, 60, 8, ZL_KOL_MSB), 0);
    zl_bity_pisz(w, 8, 60, 8, ZL_KOL_MSB, 0xFF);
    CHECK_EQ(w[7], 0x09);
}

static void test_crc8(void)
{
    const uint8_t ee0[7] = {0x32, 0x03, 0x20, 0xAA, 0, 0, 0};
    CHECK_EQ(zl_crc8_j1850(ee0, 7, 0xAC), 0x0F);
    const uint8_t ee1[7] = {0x32, 0x03, 0x20, 0xAA, 0, 0, 1};
    CHECK_EQ(zl_crc8_j1850(ee1, 7, 0xAC), 0x12);
    const uint8_t ee5[7] = {0x32, 0x03, 0x20, 0xAA, 0, 0, 5};
    CHECK_EQ(zl_crc8_j1850(ee5, 7, 0xAC), 0x66);
    const uint8_t x[7] = {1, 2, 3, 4, 5, 6, 7};
    CHECK_EQ(zl_crc8_j1850(x, 7, 0x01), 0x4F);
}

static int syg_idx(const char *nazwa)
{
    for (int i = 0; i < ZL_SLOWNIK.n_sygnalow; i++) {
        if (!strcmp(ZL_SLOWNIK.sygnaly[i].nazwa, nazwa)) return i;
    }
    return -1;
}

static void test_slownik_spojnosc(void)
{
    const zl_slownik_t *s = &ZL_SLOWNIK;
    CHECK(s->n_sygnalow > 0 && s->n_sygnalow <= ZL_SYG_MAX);
    CHECK(s->n_ramek > 0 && s->n_ramek <= ZL_RAMKI_MAX);
    for (int i = 0; i < s->n_sygnalow; i++) {
        const zl_sygnal_t *g = &s->sygnaly[i];
        CHECK(g->dlugosc >= 1 && g->dlugosc <= 32);
        CHECK(g->bit + g->dlugosc <= (g->did ? 61 * 8 : 64));
        CHECK(g->skala != 0.0f);
        CHECK(g->wazne_ms > 0);
        for (int j = 0; j < i; j++) CHECK(strcmp(g->nazwa, s->sygnaly[j].nazwa) != 0);
    }
    for (int i = 0; i < s->n_ramek; i++) {
        const zl_ramka_wy_t *r = &s->ramki[i];
        CHECK(r->dlc >= 1 && r->dlc <= 8 && r->okres_ms > 0 && r->n_pol <= ZL_POLA_MAX);
        for (int p = 0; p < r->n_pol; p++) {
            const zl_pole_t *f = &r->pola[p];
            CHECK(f->bit + f->dlugosc <= r->dlc * 8);
            if (f->zrodlo == ZL_ZR_SYGNAL) {
                CHECK(f->sygnal >= 0 && f->sygnal < s->n_sygnalow);
                CHECK(f->skala != 0.0f);
            }
        }
    }
    CHECK(syg_idx("u_pak") >= 0 && syg_idx("soc") >= 0 && syg_idx("i_pak") >= 0 && syg_idx("p_rozlad_max") >= 0);
    CHECK(s->uds && s->uds->n_did == 11 && s->uds->id_zadania == 0x18DADBF1);
    CHECK(!strcmp(s->wersja, "3.1"));
    // Prad i SOC do ramek ph1 ida z broadcastu (0F8/381), nie z UDS.
    CHECK(s->sygnaly[syg_idx("i_pak")].did == 0 && s->sygnaly[syg_idx("i_pak")].id == 0x0F8);
    CHECK(s->sygnaly[syg_idx("soc")].did == 0 && s->sygnaly[syg_idx("soc")].id == 0x381);
    // Pola ZL_ZR_KOPIA/MAPA maja poprawne zrodlo i wymog swiezosci; wyjscia map mieszcza sie w polu
    bool jest_kopia = false, jest_mapa = false, jest_warunek = false;
    int n_znacznikow = 0;
    for (int i = 0; i < s->n_ramek; i++) {
        for (int p = 0; p < s->ramki[i].n_pol; p++) {
            const zl_pole_t *f = &s->ramki[i].pola[p];
            if (f->zrodlo == ZL_ZR_KOPIA || f->zrodlo == ZL_ZR_MAPA) {
                jest_kopia |= f->zrodlo == ZL_ZR_KOPIA;
                CHECK(f->zr_bus <= ZL_BUS_BMS);
                CHECK(f->zr_wazne_ms > 0);
                CHECK(f->zr_bit + (f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc) <= 64);
                if (f->zr_zastepcza) CHECK(f->dlugosc >= 32 || f->param < (1u << f->dlugosc));
            }
            if (f->zrodlo == ZL_ZR_MAPA) {
                jest_mapa = true;
                uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;  // wejscie mapy to bajt
                CHECK(f->zr_mapa != NULL && f->zr_n_mapa > 0 && zdl > 0 && zdl <= 8);
                CHECK(f->dlugosc >= 32 || f->param < (1u << f->dlugosc));
                for (int m = 0; m < f->zr_n_mapa; m++) {
                    CHECK(f->dlugosc >= 32 || f->zr_mapa[2 * m + 1] < (1u << f->dlugosc));
                    if (f->zr_maska) CHECK((f->zr_mapa[2 * m] & ~f->zr_maska) == 0);  // wejscie osiagalne po masce
                }
            }
            if (f->zrodlo == ZL_ZR_WARUNEK) {  // fw 0.6.0: oba zrodla poprawne, wynik i wartosci osiagalne
                jest_warunek = true;
                uint8_t zdl = f->zr_dlugosc ? f->zr_dlugosc : f->dlugosc;
                CHECK(f->zr_bus <= ZL_BUS_BMS && f->zr2_bus <= ZL_BUS_BMS);
                CHECK(f->zr_wazne_ms > 0 && f->zr2_wazne_ms > 0);
                CHECK(zdl > 0 && zdl <= 8 && f->zr_bit + zdl <= 64);
                CHECK(f->zr2_dlugosc > 0 && f->zr2_dlugosc <= 8 && f->zr2_bit + f->zr2_dlugosc <= 64);
                CHECK(!f->zr_maska || (f->zr_wart & ~f->zr_maska) == 0);
                CHECK(!f->zr2_maska || (f->zr2_wart & ~f->zr2_maska) == 0);
                CHECK(f->dlugosc >= 32 || (f->zr_tak < (1u << f->dlugosc) && f->param < (1u << f->dlugosc)));
                CHECK(f->zr_zastepcza);
            }
            if (f->start_znacznik) {  // znacznik startu miesci sie w polu; zaleznosc STALA od istniejacego sygnalu
                n_znacznikow++;
                CHECK(f->dlugosc >= 32 || f->znacznik < (1u << f->dlugosc));
                CHECK(s->ramki[i].zestaw == ZL_ZESTAW_AUTO);
                if (f->start_zal_syg) CHECK(f->zrodlo == ZL_ZR_STALA && f->start_zal_syg - 1 < s->n_sygnalow);
            } else {
                CHECK(f->start_zal_syg == 0);
            }
        }
    }
    CHECK(jest_kopia && jest_mapa && jest_warunek);
    CHECK_EQ(n_znacznikow, 8);  // 155: B0, nibble, prad, SOC, U; 424: B2, B3 (temperatury bez); 425: stan
    // Grupa startu 1 = 424/425/445 (stary rusza je w tej samej ms); 155 osobno, wczesniej
    for (int i = 0; i < s->n_ramek; i++) {
        uint32_t id = s->ramki[i].id;
        CHECK(s->ramki[i].grupa < ZL_RAMKI_MAX);
        CHECK_EQ(s->ramki[i].grupa, (id == 0x424 || id == 0x425 || id == 0x445) ? 1
                                    : (id == 0x4AE || id == 0x4AF || id == 0x659) ? 2 : 0);
    }
}

static int idx_ramki(uint32_t id)
{
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) if (ZL_SLOWNIK.ramki[i].id == id) return i;
    return -1;
}

static zl_frame_t ramka(uint8_t bus, uint32_t id, int64_t t_us, const char *hex, uint8_t flags)
{
    zl_frame_t f = {.t_us = t_us, .id = id, .bus = bus, .flags = flags};
    size_t n = strlen(hex) / 2;
    f.dlc = (uint8_t)n;
    for (size_t i = 0; i < n; i++) {
        unsigned b;
        sscanf(hex + 2 * i, "%2x", &b);
        f.data[i] = (uint8_t)b;
    }
    return f;
}
#define BMSF(id, t, hex) ramka(ZL_BUS_BMS, id, t, hex, 0)
#define UDSF(t, hex) ramka(ZL_BUS_BMS, 0x18DAF1DB, t, hex, ZL_FLAG_EXT)
#define AUTOF(id, t, hex) ramka(ZL_BUS_AUTO, id, t, hex, 0)

static void test_isotp(void)
{
    zl_isotp_rx_t r;
    zl_isotp_init(&r, 0x18DAF1DB);
    const uint8_t *msg; uint16_t len;
    zl_frame_t sf = UDSF(0, "056290011B58");
    CHECK_EQ(zl_isotp_odbior(&r, &sf, &msg, &len), 1);
    CHECK_EQ(len, 5); CHECK_EQ(msg[0], 0x62); CHECK_EQ(msg[3], 0x1B); CHECK_EQ(msg[4], 0x58);
    zl_frame_t inne = BMSF(0x0F8, 0, "FFFE6BEF00000000");
    CHECK_EQ(zl_isotp_odbior(&r, &inne, &msg, &len), 0);
    // Wieloramkowa: FF (11 bajtow) + CF
    zl_frame_t ff = UDSF(1000, "100B629021AABBCC");
    CHECK_EQ(zl_isotp_odbior(&r, &ff, &msg, &len), 2);
    CHECK_EQ(msg[0], 0x90); CHECK_EQ(msg[1], 0x21);
    zl_frame_t cf = UDSF(2000, "21DDEEFF11223344");
    CHECK_EQ(zl_isotp_odbior(&r, &cf, &msg, &len), 1);
    CHECK_EQ(len, 11); CHECK_EQ(msg[2], 0x21); CHECK_EQ(msg[5], 0xCC); CHECK_EQ(msg[6], 0xDD); CHECK_EQ(msg[10], 0x22);
    // Zly numer sekwencji -> porzucenie
    CHECK_EQ(zl_isotp_odbior(&r, &ff, &msg, &len), 2);
    zl_frame_t zly = UDSF(3000, "23DDEEFF11223344");
    CHECK_EQ(zl_isotp_odbior(&r, &zly, &msg, &len), 0);
    CHECK(!r.w_toku);
    // Timeout 1 s miedzy FF a CF
    CHECK_EQ(zl_isotp_odbior(&r, &ff, &msg, &len), 2);
    zl_frame_t pozno = UDSF(1000 + 1100000, "21DDEEFF11223344");
    CHECK_EQ(zl_isotp_odbior(&r, &pozno, &msg, &len), 0);
}

static void test_uds_harmonogram(void)
{
    static const zl_uds_lista_t l = {.bus = ZL_BUS_BMS, .id_zadania = 0x18DADBF1, .id_odpowiedzi = 0x18DAF1DB,
                                     .ext = true, .n_did = 2, .did = {0x925D, 0x9001}};
    zl_uds_t u;
    zl_uds_init(&u, &l, 200);
    zl_frame_t out;
    CHECK_EQ(zl_uds_tick(&u, 0, &out), 0);  // wylaczony
    zl_uds_wlacz(&u, true);
    CHECK_EQ(zl_uds_tick(&u, 0, &out), 1);
    CHECK_EQ(out.id, 0x18DADBF1); CHECK(out.flags & ZL_FLAG_EXT); CHECK_EQ(out.bus, ZL_BUS_BMS); CHECK_EQ(out.dlc, 8);
    CHECK_EQ(out.data[0], 0x03); CHECK_EQ(out.data[1], 0x22); CHECK_EQ(out.data[2], 0x92); CHECK_EQ(out.data[3], 0x5D); CHECK_EQ(out.data[4], 0xAA);
    CHECK_EQ(zl_uds_czeka_na(&u), 0x925D);
    CHECK_EQ(zl_uds_tick(&u, 50000, &out), 0);
    CHECK(zl_uds_odpowiedz(&u, 0x925D, 60000));
    CHECK(!zl_uds_odpowiedz(&u, 0x9003, 61000));  // cudza odpowiedz
    CHECK_EQ(zl_uds_czeka_na(&u), 0);
    CHECK_EQ(zl_uds_tick(&u, 199000, &out), 0);
    CHECK_EQ(zl_uds_tick(&u, 200000, &out), 1);
    CHECK_EQ(out.data[2], 0x90); CHECK_EQ(out.data[3], 0x01);
    // Brak odpowiedzi: po 100 ms rezygnacja, nastepne o t_wyslano + okres
    CHECK_EQ(zl_uds_tick(&u, 299000, &out), 0);
    CHECK_EQ(u.bez_odp, 0);
    CHECK_EQ(zl_uds_tick(&u, 300000, &out), 0);
    CHECK_EQ(u.bez_odp, 1);
    CHECK_EQ(zl_uds_tick(&u, 400000, &out), 1);
    CHECK_EQ(out.data[2], 0x92);  // lista zawinieta
    CHECK_EQ(u.wyslane, 3); CHECK_EQ(u.odpowiedzi, 1);
    zl_uds_flow_control(&l, &out);
    CHECK_EQ(out.id, 0x18DADBF1); CHECK_EQ(out.data[0], 0x30); CHECK_EQ(out.data[1], 0); CHECK_EQ(out.data[2], 0); CHECK_EQ(out.data[3], 0xAA);
}

typedef struct { zl_silnik_ev_t ev; uint32_t a, b; int n; } ost_ev_t;
static void cb_test(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    ost_ev_t *o = ctx; o->ev = ev; o->a = a; o->b = b; o->n++;
}

static void test_dekodowanie(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    float v; uint32_t wiek; bool przeterm;
    int iu = zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_pak");
    CHECK(!zl_silnik_sygnal(&s, iu, 0, &v, &wiek, &przeterm));
    zl_frame_t f8 = BMSF(0x0F8, 1000000, "FFFE6BEF00000000");
    zl_silnik_odbior(&s, &f8);
    CHECK(zl_silnik_sygnal(&s, iu, 1050000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 345.39, 0.02); CHECK_EQ(wiek, 50); CHECK(!przeterm);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "hvil"), 1050000, &v, &wiek, &przeterm));
    CHECK_EQ((int)v, 0xFFFE);
    CHECK(zl_silnik_sygnal(&s, iu, 1300000, &v, &wiek, &przeterm));
    CHECK(przeterm);  // wazne 200 ms
    zl_frame_t db = BMSF(0x4DB, 1100000, "A63A560000000000");
    zl_silnik_odbior(&s, &db);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_ogn_max"), 1100000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 3659, 0.01);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_ogn_min"), 1100000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 3646, 0.01);
    // Prad i SOC z broadcastu: 0F8 (U=360 V, I=+10 A), 381 (soc=55 %, p_rozlad=100 kW)
    zl_frame_t f8b = BMSF(0x0F8, 1200000, "FFFE7080BFC0BFFF");
    zl_silnik_odbior(&s, &f8b);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "i_pak"), 1200000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 10.0, 0.01);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_pak"), 1200000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 360.0, 0.01);
    zl_frame_t s381 = BMSF(0x381, 1210000, "000000064157C000");
    zl_silnik_odbior(&s, &s381);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "soc"), 1210000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 55.0, 0.01);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "p_rozlad_max"), 1210000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 100.0, 0.01);
    // koniec_lad nadal biernie z UDS 0x9019 (bit 7 danych = 1)
    zl_frame_t kl = UDSF(1220000, "0562901901AAAAAA");
    zl_silnik_odbior(&s, &kl);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "koniec_lad"), 1220000, &v, &wiek, &przeterm));
    CHECK_EQ((int)v, 1);
    // Poza zakresem: ogniwo 1000+4095 mV > 5000 -> uciete + zdarzenie (raz)
    zl_frame_t zle = BMSF(0x4DB, 1300000, "FFFA560000000000");
    zl_silnik_odbior(&s, &zle);
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_ogn_max"), 1300000, &v, &wiek, &przeterm));
    CHECK_NEAR(v, 5000, 0.01);
    CHECK_EQ(ev.ev, ZL_SE_POZA_ZAKRESEM); CHECK_EQ(ev.n, 1);
    zl_silnik_odbior(&s, &zle);
    CHECK_EQ(ev.n, 1);
}

static const zl_frame_t *znajdz(const zl_frame_t *out, int n, uint32_t id)
{
    for (int i = 0; i < n; i++) if (out[i].id == id) return &out[i];
    return NULL;
}
static void check_dane_l(const zl_frame_t *f, const char *hex, int linia)
{
    char got[17] = {0};
    checks++;
    if (!f) { failures++; printf("FAIL %s:%d: brak ramki (oczekiwane %s)\n", __FILE__, linia, hex); return; }
    for (int i = 0; i < f->dlc; i++) sprintf(got + 2 * i, "%02X", f->data[i]);
    if (strcmp(got, hex)) { failures++; printf("FAIL %s:%d: %03X dane %s != %s\n", __FILE__, linia, (unsigned)f->id, got, hex); }
}
#define check_dane(f, hex) check_dane_l((f), (hex), __LINE__)
// Komplet ramek broadcast dajacy znany stan: U=360 V, I=+10 A, SOC=55 %, p_rozlad=100 kW,
// regen 382.B1=0x22, temperatury 612 (Tmax 0x29, Tmin 0x28), ogniwa 4DB. 0x423 B4/B6 = 0x5D (budzenie).
static void sygnaly_testowe(zl_silnik_t *s, int64_t t)
{
    zl_frame_t f;
    // 0x423 najpierw, jak w aucie (BMS odzywa sie po 373): pierwsze 423 po ciszy czysci cache kopii
    f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(s, &f); // budzenie B4/B6 = 0x5D
    f = AUTOF(0x426, t, "00600101466B0040"); zl_silnik_odbior(s, &f); // stan 60 (czuwanie) -> 425.B0 2A
    f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(s, &f);  // U=360, I=+10 A
    f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(s, &f);  // soc=55 %, p_rozlad=100 kW
    f = BMSF(0x382, t, "50227F1651110053"); zl_silnik_odbior(s, &f);  // regen B1=0x22
    f = BMSF(0x612, t, "3C29281F"); zl_silnik_odbior(s, &f);          // Tmax=0x29, Tmin=0x28
    f = BMSF(0x4DB, t, "A63A56"); zl_silnik_odbior(s, &f);            // ogniwa 3659/3646
}

static void test_tick_auto(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_frame_t out[16];
    const int64_t T = 1000000;
    zl_silnik_nadawanie(&s, true, false, false);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 0);          // brak danych i brak 0x423 = nic
    sygnaly_testowe(&s, T);  // sygnaly + 0x423 (brama budzenia)
    int n = zl_silnik_tick(&s, T, out, 16);
    // 155/424/425/445 gotowe; 4AE czeka na 0x4AE z BMS, a 4AF/659 (grupa startu 2, fw 0.6.0) na 4AE.
    // HB: 423.B4 = 5D -> 0x55
    CHECK_EQ(n, 4);
    check_dane(znajdz(out, n, 0x155), "3387F85455F002D0");  // B0=round(1,5*0x22)=33, I=10 A, SOC 55 %, U 360 V
    check_dane(znajdz(out, n, 0x424), "114022C828665529");
    check_dane(znajdz(out, n, 0x425), "2A00449C3E272D12");  // stan 60 -> 2A, energia 381[52..60] = 0
    check_dane(znajdz(out, n, 0x445), "80555565048200");
    CHECK(!znajdz(out, n, 0x4AF) && !znajdz(out, n, 0x659));
    CHECK(znajdz(out, n, 0x4AE) == NULL);  // brak zrodla 0x4AE z BMS
    CHECK(zl_silnik_gotowa(&s, idx_ramki(0x155), T) && !zl_silnik_gotowa(&s, idx_ramki(0x4AE), T));
    CHECK(!zl_silnik_gotowa(&s, idx_ramki(0x155), T + 2000000));  // BMS i 0x423 zamilkly
    CHECK_EQ(out[0].bus, ZL_BUS_AUTO); CHECK_EQ(out[0].t_us, T);
    n = zl_silnik_tick(&s, T + 10000, out, 16);
    CHECK_EQ(n, 1); CHECK_EQ(out[0].id, 0x155);          // tylko 155 (10 ms)
    n = zl_silnik_tick(&s, T + 100000, out, 16);
    CHECK_EQ(n, 4);                                        // 155/424/425/445 (100 ms)
    CHECK_EQ(znajdz(out, n, 0x424)->data[6], 0x55);       // HB nie zalezy od zegara, tylko od 423.B4
    zl_frame_t wb2 = AUTOF(0x423, T + 450000, "071E0006B280B2CC"); zl_silnik_odbior(&s, &wb2);  // auto: B2
    n = zl_silnik_tick(&s, T + 500000, out, 16);          // odpowiedz na B2 = 0xAA
    CHECK_EQ(znajdz(out, n, 0x424)->data[6], 0xAA);
    CHECK_EQ(znajdz(out, n, 0x445)->data[2], 0xAA);       // 445.B2 ten sam HB co 424.B6
    // 0x4AE pojawia sie, gdy BMS przysle swoje 0x4AE (kopia calej ramki); trzymamy brame 0x423 i BMS zywe
    zl_frame_t ae = BMSF(0x4AE, T + 510000, "D2B23CA0925A8884"); zl_silnik_odbior(&s, &ae);
    zl_frame_t w2 = AUTOF(0x423, T + 3000000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w2);
    zl_frame_t f82 = BMSF(0x0F8, T + 3000000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f82);
    zl_frame_t ae2 = BMSF(0x4AE, T + 3000000, "D2B23CA0925A8884"); zl_silnik_odbior(&s, &ae2);
    zl_frame_t t612 = BMSF(0x612, T + 3000000, "3C29281F"); zl_silnik_odbior(&s, &t612);  // nowe budzenie: grupa 1
    n = zl_silnik_tick(&s, T + 3000000, out, 16);
    check_dane(znajdz(out, n, 0x4AE), "D2B23CA0925A8884");
    check_dane(znajdz(out, n, 0x4AF), "653C4B6400");  // grupa 2 rusza razem z 4AE
    check_dane(znajdz(out, n, 0x659), "26015712");
    // Znacznik FE x 8 po waznej 0x4AE kasuje kopie od razu: 4AE czeka na nastepna wazna ramke z BMS.
    zl_frame_t fe = BMSF(0x4AE, T + 3050000, "FEFEFEFEFEFEFEFE"); zl_silnik_odbior(&s, &fe);
    CHECK(!zl_silnik_gotowa(&s, idx_ramki(0x4AE), T + 3060000));
    CHECK(zl_silnik_gotowa(&s, idx_ramki(0x445), T + 3060000));   // reszta ramek bez zmian
    zl_frame_t ae3 = BMSF(0x4AE, T + 3070000, "D2B23CA0925A8884"); zl_silnik_odbior(&s, &ae3);
    uint8_t d4ae[8]; zl_silnik_zbuduj(&s, idx_ramki(0x4AE), T + 3080000, d4ae);
    CHECK(zl_silnik_gotowa(&s, idx_ramki(0x4AE), T + 3080000));
    CHECK_EQ(d4ae[0], 0xD2); CHECK_EQ(d4ae[7], 0x84);
    // Bramka 0x423: po sekundzie bez budzenia cisza
    CHECK_EQ(zl_silnik_tick(&s, T + 5000000, out, 16), 0);
    // Bez nadawania: nic
    zl_silnik_nadawanie(&s, false, false, false);
    zl_frame_t w = AUTOF(0x423, T + 5000000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_tick(&s, T + 5010000, out, 16), 0);
}

static void test_cisza_bms_i_opoznienie(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_parametry(&s, 500, 40, 90, 200);
    zl_frame_t out[16];
    const int64_t T = 3000000;
    sygnaly_testowe(&s, T);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t w = AUTOF(0x423, T, "071E0005B2A0B2BF"); zl_silnik_odbior(&s, &w);
    CHECK(zl_silnik_tick(&s, T + 300, out, 16) > 0);
    CHECK_EQ(s.op_max_us, 300); CHECK_EQ(s.op_n, 1);
    w = AUTOF(0x423, T + 600000, "071E0005B2A0B2BF"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_tick(&s, T + 600000, out, 16), 0);
    CHECK_EQ(ev.ev, ZL_SE_BMS_CISZA); CHECK(s.bms_cicho);
    zl_frame_t f8 = BMSF(0x0F8, T + 650000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f8);
    CHECK_EQ(ev.ev, ZL_SE_BMS_WROCIL); CHECK(!s.bms_cicho);
    CHECK(zl_silnik_tick(&s, T + 650000, out, 16) > 0);
    // Przeterminowanie: sygnaly broadcast (soc/p_rozlad/ogniwa) dawno nie odswiezone -> flaga przeterm
    w = AUTOF(0x423, T + 3600000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    f8 = BMSF(0x0F8, T + 3600000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f8);
    zl_silnik_tick(&s, T + 3600000, out, 16);
    CHECK(s.przeterminowane >= 2);
}

static void test_budzenie_bms(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_frame_t out[16];
    const int64_t T = 10000000;
    zl_silnik_nadawanie(&s, false, true, false);
    // Bez 0x423 nic nie budzi (373 to kopia 423 - potrzebuje zrodla)
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 0);
    zl_frame_t w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);  // B4=5D, B6=5D
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK_EQ(n, 1);  // tylko 0x373 (375/376/0EE/5F8/6BF usuniete - stary tlumacz ich nie nadaje)
    check_dane(znajdz(out, n, 0x373), "C1405D5D00000020");
    CHECK_EQ(out[0].bus, ZL_BUS_BMS);
    // Budzenie na przemian B2 (0xB2) i 5D (0x5D) co 500 ms - kopiowane z 0x423 B4
    w = AUTOF(0x423, T + 500000, "071E0006B280B2CC"); zl_silnik_odbior(&s, &w);  // B4=B2, B6=B2
    n = zl_silnik_tick(&s, T + 500000, out, 16);
    check_dane(znajdz(out, n, 0x373), "C140B2B200000020");
    // ROZNE bajty zrodla (B4=5D, B6=B2) przez 12 kolejnych ramek: zawsze 5D/B2, zadnej zamiany 2/3
    for (int k = 0; k < 12; k++) {
        int64_t t = T + 600000 + k * 100000;
        w = AUTOF(0x423, t, "071E00065D80B2CC"); zl_silnik_odbior(&s, &w);
        n = zl_silnik_tick(&s, t, out, 16);
        check_dane(znajdz(out, n, 0x373), "C1405DB200000020");
    }
}

// Zrodla kopii: swiezosc, czyszczenie przy budzeniu, odrzucanie krotkich ramek.
static void test_kopie_swiezosc_dlc(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    zl_silnik_nadawanie(&s, true, true, false);
    sygnaly_testowe(&s, T);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK(znajdz(out, n, 0x155) && znajdz(out, n, 0x424));
    // 0x382 milknie, reszta plynie: po 1 s 155 i 424 (zrodlo 382) przestaja wychodzic, 425/445 ida
    for (int k = 1; k <= 11; k++) {
        int64_t t = T + k * 100000;
        f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(&s, &f);
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = AUTOF(0x426, t, "00600101466B0040"); zl_silnik_odbior(&s, &f);  // zrodlo stanu 425
        n = zl_silnik_tick(&s, t, out, 16);
    }
    CHECK(!znajdz(out, n, 0x155) && !znajdz(out, n, 0x424));
    CHECK(znajdz(out, n, 0x425) && znajdz(out, n, 0x445));
    // 0x382 wraca: 155 i 424 wracaja (612 sprzed 1,1 s nadal swieze, wazne 2,5 s)
    f = BMSF(0x382, T + 1200000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x423, T + 1200000, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x0F8, T + 1200000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 1200000, out, 16);
    CHECK(znajdz(out, n, 0x155) && znajdz(out, n, 0x424));
    // 0x612 przeterminowane po 2,5 s: 424 znika, 155 (bez 612) zostaje
    for (int k = 13; k <= 27; k++) {
        int64_t t = T + k * 100000;
        f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x382, t, "50227F1651110053"); zl_silnik_odbior(&s, &f);
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        n = zl_silnik_tick(&s, t, out, 16);
    }
    CHECK(znajdz(out, n, 0x155) && !znajdz(out, n, 0x424));
    // Sen (>1 s bez 0x423) i nowe budzenie: cache czyszczony - 612 sprzed 0,1 s tez nie liczy sie
    f = BMSF(0x612, T + 3900000, "3C29281F"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x423, T + 4000000, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);  // > 1 s po poprzednim 423
    f = BMSF(0x382, T + 4000000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x0F8, T + 4000000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x381, T + 4000000, "000000064157C000"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 4000000, out, 16);
    CHECK(znajdz(out, n, 0x155) && znajdz(out, n, 0x373));
    // fw 0.6.0: 424 czeka na wazne 612 (bez znacznika temperatury), a 425/445 (grupa startu) czekaja na 424
    CHECK(!znajdz(out, n, 0x424) && !znajdz(out, n, 0x425) && !znajdz(out, n, 0x445));
    f = BMSF(0x612, T + 4100000, "3C29281F"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 4100000, out, 16);
    check_dane(znajdz(out, n, 0x424), "114022C828665529");
    CHECK(znajdz(out, n, 0x425) && znajdz(out, n, 0x445));
    // Krotka 0x423 (DLC 1) w bramce nie nadpisuje dobrych bajtow budzenia; 373 nadal 5D/B2
    f = AUTOF(0x423, T + 4200000, "071E00065D80B2CC"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x423, T + 4250000, "07"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 4300000, out, 16);
    check_dane(znajdz(out, n, 0x373), "C1405DB200000020");
    // Krotka 0x4AE nie wchodzi do cache (nie ma gotowej ramki); pelna wchodzi; kolejna krotka nie psuje
    f = BMSF(0x4AE, T + 4300000, "D2B23CA0"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 4310000, out, 16);
    CHECK(!znajdz(out, n, 0x4AE));
    f = BMSF(0x4AE, T + 4320000, "D2B23CA0925A8884"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x4AE, T + 4330000, "FEFE"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 4340000, out, 16);
    check_dane(znajdz(out, n, 0x4AE), "D2B23CA0925A8884");
}

// Zywotnosc BMS tylko z telemetrii: same obce 373 (stary tlumacz) + 0x423 nie trzymaja "BMS zywy".
static void test_bms_zywy_tylko_telemetria(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_parametry(&s, 500, 50, 150, 200);
    zl_silnik_w_nasz(&s, true);
    zl_silnik_nadawanie(&s, true, true, false);
    zl_frame_t out[16], f;
    const int64_t T = 5000000;
    sygnaly_testowe(&s, T);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK(s.tx_aktywne_auto && znajdz(out, n, 0x155));
    int cisza = 0;
    for (int k = 1; k <= 12; k++) {           // 1,2 s: tylko 0x423 od auta i obce 373 na can1, BMS milczy
        int64_t t = T + k * 100000;
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x373, t, "C1405D5D00000020"); zl_silnik_odbior(&s, &f);
        zl_frame_t uds = ramka(ZL_BUS_BMS, 0x18DADBF1, t, "021003FFFFFFFFFF", ZL_FLAG_EXT); zl_silnik_odbior(&s, &uds);
        zl_silnik_tick(&s, t, out, 16);
        if (ev.ev == ZL_SE_BMS_CISZA) cisza++;
    }
    CHECK(s.bms_cicho); CHECK(!s.tx_aktywne_auto); CHECK(cisza > 0);
    CHECK_EQ(zl_silnik_tick(&s, T + 1300000, out, 16) + 0, 0 + zl_silnik_tick(&s, T + 1300000, out, 16));
    n = zl_silnik_tick(&s, T + 1310000, out, 16);
    CHECK(!znajdz(out, n, 0x155));
    // Telemetria wraca -> BMS_WROCIL
    f = BMSF(0x0F8, T + 1400000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(ev.ev, ZL_SE_BMS_WROCIL); CHECK(!s.bms_cicho);
}

static void ustaw_bity(zl_frame_t *f, uint16_t bit, uint8_t len, uint32_t v)
{
    zl_bity_pisz(f->data, f->dlc, bit, len, ZL_KOL_MSB, v);
}

// Kodowanie dokladne po calym zakresie: SOC (14 b) -> 4*raw (max 40000), prad (15 b) -> 2000+floor(d/8),
// U (16 b) -> raw/40.
static void test_kodowanie_wyczerpujace(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    const int64_t T = 1000000;
    int i155 = idx_ramki(0x155);
    uint8_t d[8];
    zl_frame_t f = BMSF(0x382, T, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    int zle = 0;
    for (uint32_t raw = 0; raw < 16384; raw++) {
        zl_frame_t g = BMSF(0x381, T, "0000000000000000");
        ustaw_bity(&g, 38, 14, raw);
        zl_silnik_odbior(&s, &g);
        zl_silnik_zbuduj(&s, i155, T, d);
        // SOC=0x3FFF to znacznik "brak danych": kasuje SOC od razu (155 nie wyjdzie). 0x1FFF (81,91 %) jest WAZNE.
        if (raw == 0x3FFF) {
            if (s.syg[syg_idx("soc")].t_us != -1 || zl_silnik_gotowa(&s, i155, T)) zle++;
            continue;
        }
        uint32_t exp = 4 * raw;
        if (exp > 40000) exp = 40000;
        if ((((uint32_t)d[4] << 8) | d[5]) != exp) zle++;
    }
    CHECK_EQ(zle, 0);
    zle = 0;
    for (uint32_t raw = 0; raw < 32768; raw++) {   // prad: bity 33..47 = (B4&0x7F):B5
        zl_frame_t g = BMSF(0x0F8, T, "FFFE70800000BFFF");
        g.data[4] = (uint8_t)(0x80 | (raw >> 8));
        g.data[5] = (uint8_t)raw;
        zl_silnik_odbior(&s, &g);
        if (raw == 0x7FFF) {  // B4-B5 = FFFF: znacznik, prad skasowany
            if (s.syg[syg_idx("i_pak")].t_us != -1) zle++;
            continue;
        }
        zl_silnik_zbuduj(&s, i155, T, d);
        long dd = (long)raw - 16000;
        long q = dd >= 0 ? dd / 8 : -((-dd + 7) / 8);  // floor(dd/8)
        long exp = 2000 + q;
        if (exp > 4000) exp = 4000;                      // sygnal uciety do +500 A
        if (exp < 0) exp = 0;
        if ((long)(((d[1] & 0x0F) << 8) | d[2]) != exp) zle++;
    }
    CHECK_EQ(zle, 0);
    zle = 0;
    for (uint32_t raw = 0; raw < 65536; raw++) {   // napiecie: bity 16..31, pole = floor(raw/40), max 500 V
        zl_frame_t g = BMSF(0x0F8, T, "FFFE0000BE81BFFF");
        g.data[2] = (uint8_t)(raw >> 8);
        g.data[3] = (uint8_t)raw;
        zl_silnik_odbior(&s, &g);
        if (raw == 0xFFFF) {  // B2-B3 = FFFF: znacznik, napiecie skasowane
            if (s.syg[syg_idx("u_pak")].t_us != -1) zle++;
            continue;
        }
        zl_silnik_zbuduj(&s, i155, T, d);
        uint32_t exp = raw / 40 > 1000 ? 1000 : raw / 40;
        if ((((uint32_t)d[6] << 8) | d[7]) != exp) zle++;
    }
    CHECK_EQ(zle, 0);
    // przyklad z recenzji: raw 6405 -> 25620 (nie 25619)
    zl_frame_t g = BMSF(0x381, T, "0000000000000000");
    ustaw_bity(&g, 38, 14, 6405);
    zl_silnik_odbior(&s, &g);
    zl_silnik_zbuduj(&s, i155, T, d);
    CHECK_EQ(((uint32_t)d[4] << 8) | d[5], 25620);
}

// max_regen_kw ucina kopiowany regen: 424.B2 (0,5 kW/bit) i 155.B0 (1,5 x to samo zrodlo).
static void test_limit_regen(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_frame_t out[16];
    const int64_t T = 1000000;
    zl_silnik_nadawanie(&s, true, false, false);
    sygnaly_testowe(&s, T);                       // 382.B1 = 0x22 = 17 kW
    zl_silnik_parametry(&s, 500, 10, 150, 200);   // max_regen_kw = 10 -> 0x14
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK_EQ(znajdz(out, n, 0x424)->data[2], 0x14);
    CHECK_EQ(znajdz(out, n, 0x155)->data[0], 0x1E);   // round(1,5 * 20)
    zl_silnik_parametry(&s, 500, 50, 150, 200);   // limit powyzej zrodla: bez zmian
    n = zl_silnik_tick(&s, T + 100000, out, 16);
    CHECK_EQ(znajdz(out, n, 0x424)->data[2], 0x22);
    CHECK_EQ(znajdz(out, n, 0x155)->data[0], 0x33);
}

static void test_cien_kolizje_nieznane(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    int i155 = -1;
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) if (ZL_SLOWNIK.ramki[i].id == 0x155) i155 = i;
    // Nasza 155 dla tego stanu = 3387F85455F002D0. Identyczna ramka od starego = pelna zgodnosc.
    zl_frame_t ich = AUTOF(0x155, T + 5000, "3387F85455F002D0");
    zl_silnik_odbior(&s, &ich);
    CHECK_EQ(s.cien[i155].porownania, 1); CHECK_EQ(s.cien[i155].zgodne, 1); CHECK_EQ(s.cien[i155].zgodne_bajt[2], 1);
    ich = AUTOF(0x155, T + 15000, "3387F95455F002D0");  // B2 rozny o 1 (jitter 0F8)
    zl_silnik_odbior(&s, &ich);
    CHECK_EQ(s.cien[i155].porownania, 2); CHECK_EQ(s.cien[i155].zgodne, 1);
    CHECK_EQ(s.cien[i155].zgodne_bajt[0], 2); CHECK_EQ(s.cien[i155].zgodne_bajt[2], 1);
    CHECK_EQ(s.cien[i155].ich[2], 0xF9); CHECK_EQ(s.cien[i155].nasza[2], 0xF8);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], 0);
    // Nieznane ID od auta: 0x7E0 liczone, 0x423 i znane (0x19F) nie
    zl_frame_t x = AUTOF(0x7E0, T, "0000000000000000"); zl_silnik_odbior(&s, &x); zl_silnik_odbior(&s, &x);
    zl_frame_t z = AUTOF(0x19F, T, "00007D04006A90FE"); zl_silnik_odbior(&s, &z);
    CHECK_EQ(s.n_nieznane, 1); CHECK_EQ(s.nieznane[0].id, 0x7E0); CHECK_EQ(s.nieznane[0].n, 2);
    CHECK_EQ(ev.ev, ZL_SE_NIEZNANE_ID); CHECK_EQ(ev.a, 0x7E0);
    zl_frame_t d = AUTOF(0x79B, T, "0221410000000000"); zl_silnik_odbior(&s, &d);
    CHECK_EQ(s.diag_bez_odp, 1); CHECK_EQ(ev.ev, ZL_SE_DIAG_BEZ_ODP);
    // NASZ: ta sama ramka 0x155 od kogos = kolizja, bez cienia
    zl_silnik_nadawanie(&s, true, false, false);
    ich = AUTOF(0x155, T + 25000, "3387F85455F002D0");
    zl_silnik_odbior(&s, &ich);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], 1); CHECK_EQ(s.cien[i155].porownania, 2);
    CHECK_EQ(ev.ev, ZL_SE_KOLIZJA); CHECK_EQ(ev.a, ZL_BUS_AUTO); CHECK_EQ(ev.b, 0x155);
    zl_silnik_nadawanie(&s, true, true, false);
    zl_frame_t t373 = BMSF(0x373, T, "C1405D5D00000020"); zl_silnik_odbior(&s, &t373);
    CHECK_EQ(s.kolizje[ZL_BUS_BMS], 1);
}

typedef struct { const zl_silnik_t *s; int n, n_ogon; zl_silnik_ev_t ev; uint32_t b; } ogon_ev_t;
static void cb_ogon(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    (void)a;
    ogon_ev_t *o = ctx;
    if (ev != ZL_SE_OBCY_TLUMACZ && ev != ZL_SE_KOLIZJA) return;
    o->n++; o->ev = ev; o->b = b;
    if (o->s->ogon_wyjscia) o->n_ogon++;
}

// Astra 12.12: kolizje / obce UDS z ostatniej sekundy przed wyjsciem z NASZ ida do logu przy wyjsciu (z flaga
// ogon_wyjscia = bez alarmu), a nie tickiem juz w NAGRYWARCE.
static void test_ogony_przy_wyjsciu_z_nasz(void)
{
    zl_silnik_t s; ogon_ev_t ev = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_ogon, &ev);
    const int64_t T = 1000000;
    zl_frame_t out[16];
    zl_silnik_w_nasz(&s, true);
    zl_frame_t q = ramka(ZL_BUS_BMS, 0x18DADBF1, T, "021003FFFFFFFFFF", ZL_FLAG_EXT);
    zl_silnik_odbior(&s, &q);
    q.t_us = T + 300000; zl_silnik_odbior(&s, &q);
    q.t_us = T + 600000; zl_silnik_odbior(&s, &q);
    CHECK_EQ(ev.n, 1); CHECK_EQ(ev.n_ogon, 0);
    zl_silnik_w_nasz(&s, false);                          // awaryjne wyjscie przed uplywem sekundy
    CHECK_EQ(ev.n, 2); CHECK_EQ(ev.n_ogon, 1); CHECK_EQ(ev.ev, ZL_SE_OBCY_TLUMACZ); CHECK_EQ(ev.b, 2);
    CHECK(!s.ogon_wyjscia); CHECK_EQ(s.uds_od_zgl, 0);
    zl_silnik_tick(&s, T + 3000000, out, 16);
    CHECK_EQ(ev.n, 2);                                    // tick w NAGRYWARCE nic juz nie dopisuje
    zl_silnik_w_nasz(&s, false);                          // drugie wyjscie (juz poza NASZ): nic
    CHECK_EQ(ev.n, 2);
    // kolizje: to samo
    zl_silnik_w_nasz(&s, true);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t k = AUTOF(0x155, T + 4000000, "3387F85455F002D0");
    zl_silnik_odbior(&s, &k);
    k.t_us = T + 4100000; zl_silnik_odbior(&s, &k);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], 2);
    CHECK_EQ(ev.n, 3); CHECK_EQ(ev.n_ogon, 1); CHECK_EQ(ev.ev, ZL_SE_KOLIZJA);
    zl_silnik_w_nasz(&s, false);
    CHECK_EQ(ev.n, 4); CHECK_EQ(ev.n_ogon, 2); CHECK_EQ(ev.ev, ZL_SE_KOLIZJA);
    zl_silnik_nadawanie(&s, false, false, false);
    zl_silnik_tick(&s, T + 7000000, out, 16);
    CHECK_EQ(ev.n, 4);
    // ponowne wejscie w NASZ: pierwszy obcy UDS od razu do logu, bez ogona
    zl_silnik_w_nasz(&s, true);
    q.t_us = T + 7100000; zl_silnik_odbior(&s, &q);
    CHECK_EQ(ev.n, 5); CHECK_EQ(ev.n_ogon, 2); CHECK_EQ(ev.b, 1);
}

// Tryb NASZ: obce 0x373 i UDS na U2 = zywy stary tlumacz; polityka budz_ustap.
static void test_obcy_tlumacz(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    const int64_t T = 1000000;
    // W NAGRYWARCE (nie w_nasz) 0x373 na U2 jest normalne - nie zglaszamy obcego
    zl_frame_t t373 = BMSF(0x373, T, "C1405D5D00000020"); zl_silnik_odbior(&s, &t373);
    CHECK_EQ(s.obcy_373, 0);
    // W NASZ: obce 0x373 -> zdarzenie OBCY_TLUMACZ
    zl_silnik_w_nasz(&s, true);
    zl_silnik_odbior(&s, &t373);
    CHECK_EQ(s.obcy_373, 1); CHECK_EQ(ev.ev, ZL_SE_OBCY_TLUMACZ); CHECK_EQ(ev.a, 0x373);
    // Obce zapytanie UDS (18DADBF1) na U2 tez
    zl_frame_t uds = ramka(ZL_BUS_BMS, 0x18DADBF1, T + 1000, "021003FFFFFFFFFF", ZL_FLAG_EXT);
    zl_silnik_odbior(&s, &uds);
    CHECK_EQ(s.obcy_uds, 1);
    // Polityka budz_ustap: gdy stary nadaje 373, nie nadajemy swojego 373
    zl_frame_t out[16];
    zl_silnik_nadawanie(&s, false, true, false);
    zl_frame_t w = AUTOF(0x423, T + 2000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_tick(&s, T + 2000, out, 16), 0);  // ustepujemy (stary 373 < 1 s temu)
    // budz_ustap=0: nadajemy mimo starego
    zl_silnik_polityka(&s, false);
    int n = zl_silnik_tick(&s, T + 12000, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);
    // po >1 s od ostatniego obcego 373 znow nadajemy (stary zamilkl)
    zl_silnik_polityka(&s, true);
    w = AUTOF(0x423, T + 1100000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    n = zl_silnik_tick(&s, T + 1100000, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);
    // Obce 373 BEZ waznego budzenia (stary bez 0x423 nadaje C140FFFF...): NIE ustepujemy, zdarzenie z trescia
    // (nadawanie budz chwilowo off, zeby po OBCY nie nadpisala go KOLIZJA - oba zdarzenia sa poprawne)
    ev.n = 0;
    zl_silnik_nadawanie(&s, false, false, false);
    zl_frame_t puste = BMSF(0x373, T + 1150000, "C140FFFF00000020"); zl_silnik_odbior(&s, &puste);
    CHECK_EQ(s.obcy_373_puste, 1); CHECK_EQ(s.obcy_373, 1);
    CHECK_EQ(ev.ev, ZL_SE_OBCY_373_PUSTE); CHECK_EQ(ev.a, 0x373); CHECK_EQ(ev.b, 0xC140FFFFu);
    zl_silnik_nadawanie(&s, false, true, false);
    n = zl_silnik_tick(&s, T + 1200000, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);            // nasze 373 idzie dalej
    zl_frame_t inne = BMSF(0x373, T + 1250000, "C140000000000020"); zl_silnik_odbior(&s, &inne);
    CHECK_EQ(s.obcy_373_puste, 2);
    n = zl_silnik_tick(&s, T + 1300000, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);
    // ...a wazne 373 (B2/5D) znowu wycisza nasze
    zl_silnik_nadawanie(&s, false, false, false);
    s.obcy_373 = 99;  // 100. wystapienie -> zdarzenie (zglaszane 1. i co 100.)
    zl_frame_t wazne = BMSF(0x373, T + 1350000, "C140B2B200000020"); zl_silnik_odbior(&s, &wazne);
    CHECK_EQ(s.obcy_373, 100); CHECK_EQ(ev.ev, ZL_SE_OBCY_TLUMACZ); CHECK_EQ(ev.b, 0xC140B2B2u);
    zl_silnik_nadawanie(&s, false, true, false);
    CHECK_EQ(zl_silnik_tick(&s, T + 1400000, out, 16), 0);
    // dalej bez naszego 373: po ponownym wejsciu w NASZ pierwsza KOLIZJA idzie do logu od razu i nadpisalaby ev
    zl_silnik_nadawanie(&s, false, false, false);
    zl_silnik_w_nasz(&s, false);
    zl_silnik_w_nasz(&s, true);
    ev.ev = ZL_SE_BMS_CISZA;
    zl_silnik_odbior(&s, &uds);
    CHECK_EQ(ev.ev, ZL_SE_OBCY_TLUMACZ);
    CHECK_EQ(s.obcy_uds, 2);
    ev.ev = ZL_SE_BMS_CISZA;
    zl_silnik_odbior(&s, &wazne);
    CHECK_EQ(ev.ev, ZL_SE_OBCY_TLUMACZ);
    zl_silnik_w_nasz(&s, false);
    zl_silnik_w_nasz(&s, true);
    // Astra 12.12: kazde obce UDS liczone, do logu najwyzej 1/s z licznikiem, ogon dopisany w ticku
    {
        zl_silnik_t u; ost_ev_t ue = {0};
        zl_silnik_init(&u, &ZL_SLOWNIK, cb_test, &ue);
        zl_silnik_w_nasz(&u, true);
        zl_frame_t q = ramka(ZL_BUS_BMS, 0x18DADBF1, T, "021003FFFFFFFFFF", ZL_FLAG_EXT);
        zl_silnik_odbior(&u, &q);
        CHECK_EQ(ue.n, 1); CHECK_EQ(ue.ev, ZL_SE_OBCY_TLUMACZ); CHECK_EQ(ue.a, 0x18DADBF1); CHECK_EQ(ue.b, 1);
        q.t_us = T + 400000; zl_silnik_odbior(&u, &q);
        q.t_us = T + 800000; zl_silnik_odbior(&u, &q);
        CHECK_EQ(ue.n, 1);                                   // w tej sekundzie bez nowego wpisu
        q.t_us = T + 1000000; zl_silnik_odbior(&u, &q);
        CHECK_EQ(ue.n, 2); CHECK_EQ(ue.b, 3);                // 0,4 / 0,8 / 1,0 s - zadne nie zginelo
        q.t_us = T + 5000000; zl_silnik_odbior(&u, &q);
        CHECK_EQ(ue.n, 3); CHECK_EQ(ue.b, 1);                // kilka sekund pozniej: od razu nowy wpis
        q.t_us = T + 5300000; zl_silnik_odbior(&u, &q);
        zl_frame_t o[16];
        zl_silnik_tick(&u, T + 5900000, o, 16);
        CHECK_EQ(ue.n, 3);
        zl_silnik_tick(&u, T + 6000000, o, 16);              // ogon po sekundzie
        CHECK_EQ(ue.n, 4); CHECK_EQ(ue.ev, ZL_SE_OBCY_TLUMACZ); CHECK_EQ(ue.b, 1);
        zl_silnik_tick(&u, T + 9000000, o, 16);
        CHECK_EQ(ue.n, 4);
        CHECK_EQ(u.obcy_uds, 6); CHECK_EQ(zl_silnik_konflikty(&u), 6);
    }
    zl_frame_t krotka = BMSF(0x373, T + 1450000, "00005D5D");
    zl_silnik_odbior(&s, &krotka);
    CHECK_EQ(ev.ev, ZL_SE_OBCY_373_PUSTE);
    CHECK_EQ(ev.b, 0x00005D5D);
    CHECK_EQ(s.last_obcy373_us, -1);
    // Puste 373 co 100 ms nie zalewa zdarzeniami/ntfy: w tym wejsciu w NASZ juz zgloszone.
    ev.n = 0;
    for (int k = 0; k < 20; k++) zl_silnik_odbior(&s, &krotka);
    CHECK_EQ(ev.n, 0);
    zl_silnik_nadawanie(&s, false, true, false);
    w.t_us = T + 1450000;
    zl_silnik_odbior(&s, &w);
    n = zl_silnik_tick(&s, T + 1450001, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);

}

// Karencja po budzeniu: BMS wstaje ~40 ms po 0x423 -> zadnego alarmu "BMS milczy"; do auta nadajemy
// dopiero z zywym BMS. Brak BMS dluzej niz bms_cisza_ms od budzenia -> dokladnie jedno zdarzenie.
static void test_karencja_bms(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_parametry(&s, 500, 50, 150, 200);
    zl_frame_t out[16];
    const int64_t T = 20000000;
    // "poprzednia sesja": BMS zyl dawno temu
    zl_frame_t stary = BMSF(0x0F8, T - 100000000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &stary);
    zl_silnik_nadawanie(&s, true, true, false);
    zl_frame_t w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK_EQ(ev.n, 0);                                   // zadnego BMS_CISZA na pierwszym ticku
    CHECK(znajdz(out, n, 0x373) != NULL);                // budzimy BMS
    CHECK(znajdz(out, n, 0x155) == NULL);                // do auta jeszcze nic (BMS spi)
    CHECK(!s.tx_aktywne_auto);
    for (int k = 1; k <= 3; k++) {
        zl_silnik_tick(&s, T + k * 10000, out, 16);
    }
    CHECK_EQ(ev.n, 0);
    // BMS odzywa sie po 40 ms -> bez zdarzen, nadawanie do auta rusza
    sygnaly_testowe(&s, T + 40000);
    n = zl_silnik_tick(&s, T + 40000, out, 16);
    CHECK_EQ(ev.n, 0);
    CHECK(s.tx_aktywne_auto);
    CHECK(znajdz(out, n, 0x155) != NULL);
    for (int k = 5; k <= 45; k++) {                       // 0,4 s dalszej pracy z zywym BMS (381 wazne 500 ms)
        zl_frame_t f8 = BMSF(0x0F8, T + k * 10000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f8);
        if (k % 10 == 0) { w = AUTOF(0x423, T + k * 10000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w); }
        zl_silnik_tick(&s, T + k * 10000, out, 16);
    }
    CHECK_EQ(ev.n, 0);

    // Drugie budzenie po dlugim snie: BMS wcale nie wstaje -> jedno zdarzenie po bms_cisza_ms od 0x423
    zl_silnik_t s2; ost_ev_t ev2 = {0};
    zl_silnik_init(&s2, &ZL_SLOWNIK, cb_test, &ev2);
    zl_silnik_parametry(&s2, 500, 50, 150, 200);
    zl_silnik_nadawanie(&s2, true, true, false);
    for (int k = 0; k <= 120; k++) {                      // 1,2 s samych 0x423 co 100 ms, cisza na BMS
        if (k % 10 == 0) { w = AUTOF(0x423, T + k * 10000, "071E00065D805DCC"); zl_silnik_odbior(&s2, &w); }
        zl_silnik_tick(&s2, T + k * 10000, out, 16);
        if (k * 10000 < 500000) {
            CHECK_EQ(ev2.n, 0);                           // w karencji cisza
        }
    }
    CHECK_EQ(ev2.n, 1); CHECK_EQ(ev2.ev, ZL_SE_BMS_CISZA); CHECK(s2.bms_cicho);
    CHECK(!s2.tx_aktywne_auto);
    // BMS wraca -> BMS_WROCIL i nadawanie do auta
    sygnaly_testowe(&s2, T + 1300000);
    CHECK_EQ(ev2.ev, ZL_SE_BMS_WROCIL);
    zl_silnik_tick(&s2, T + 1300000, out, 16);
    CHECK(s2.tx_aktywne_auto);
}

static void test_uds_aktywny(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_frame_t out[16];
    const int64_t T = 1000000;
    zl_silnik_nadawanie(&s, false, false, true);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 0);  // bez 0x423 nie pytamy
    zl_frame_t w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK_EQ(n, 1); CHECK_EQ(out[0].id, 0x18DADBF1); CHECK(out[0].flags & ZL_FLAG_EXT);
    CHECK_EQ(out[0].data[2], 0x90); CHECK_EQ(out[0].data[3], 0x03);  // pierwszy DID = 0x9003 (SOH)
    CHECK_EQ(s.tx[ZL_BUS_BMS], 1);
    // Odpowiedz wieloramkowa na nasze zapytanie (DID 9003) -> flow control na nastepnym ticku
    zl_frame_t ff = UDSF(T + 5000, "100B629003264813");
    zl_silnik_odbior(&s, &ff);
    n = zl_silnik_tick(&s, T + 10000, out, 16);
    CHECK_EQ(n, 1); CHECK_EQ(out[0].data[0], 0x30);
    zl_frame_t cf = UDSF(T + 15000, "21AAAAAAAAAAAAAA");
    zl_silnik_odbior(&s, &cf);
    float v; uint32_t wiek; bool p;
    CHECK(zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "soh"), T + 15000, &v, &wiek, &p));
    CHECK_NEAR(v, 98.0, 0.01);  // 0x2648 = 9800 -> 98,00 %
    CHECK_EQ(s.uds.odpowiedzi, 1);
    n = zl_silnik_tick(&s, T + 200000, out, 16);
    CHECK_EQ(n, 1); CHECK_EQ(out[0].data[2], 0x90); CHECK_EQ(out[0].data[3], 0x12);  // drugi DID = 0x9012
}

static void test_krotkie_ramki_i_fc(void)
{
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    const int64_t T = 1000000;
    float v; uint32_t wiek; bool p;
    int im = zl_silnik_sygnal_idx(&ZL_SLOWNIK, "u_ogn_max");
    zl_frame_t db = BMSF(0x4DB, T, "A63A560000000000"); zl_silnik_odbior(&s, &db);
    // Za krotka ramka (DLC 1) nie moze wyzerowac sygnalu ani odswiezyc jego czasu
    zl_frame_t krotka = BMSF(0x4DB, T + 50000, "A6"); zl_silnik_odbior(&s, &krotka);
    CHECK(zl_silnik_sygnal(&s, im, T + 50000, &v, &wiek, &p));
    CHECK_NEAR(v, 3659, 0.01); CHECK_EQ(wiek, 50);
    // RTR tez nie
    zl_frame_t rtr = ramka(ZL_BUS_BMS, 0x4DB, T + 60000, "", ZL_FLAG_RTR); rtr.dlc = 8; zl_silnik_odbior(&s, &rtr);
    CHECK(zl_silnik_sygnal(&s, im, T + 60000, &v, &wiek, &p)); CHECK_EQ(wiek, 60);
    // Ramka 29-bit 0x000004DB to inne ID niz 0x4DB
    zl_frame_t ext = ramka(ZL_BUS_BMS, 0x4DB, T + 65000, "FFFF000000000000", ZL_FLAG_EXT); zl_silnik_odbior(&s, &ext);
    CHECK(zl_silnik_sygnal(&s, im, T + 65000, &v, &wiek, &p)); CHECK_NEAR(v, 3659, 0.01); CHECK_EQ(wiek, 65);
    // Odpowiedz UDS z uciętymi danymi (62 92 5D 80 = 1 bajt danych, pole ma 16) nie ustawia pradu
    zl_frame_t ucieta = UDSF(T + 70000, "0462925D80AAAAAA"); zl_silnik_odbior(&s, &ucieta);
    CHECK(!zl_silnik_sygnal(&s, zl_silnik_sygnal_idx(&ZL_SLOWNIK, "i_pak_uds"), T + 70000, &v, &wiek, &p));
    // Flow control tylko dla aktywnej, wlaczonej transakcji
    zl_frame_t out[16];
    zl_silnik_nadawanie(&s, false, false, true);
    zl_frame_t w = AUTOF(0x423, T + 100000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_tick(&s, T + 100000, out, 16), 1);              // pierwsze zapytanie (DID 9003)
    zl_frame_t ff = UDSF(T + 105000, "100B62925D80C0AA"); zl_silnik_odbior(&s, &ff);
    zl_silnik_nadawanie(&s, false, false, false);                       // UDS wylaczony miedzy FF a tickiem
    CHECK_EQ(zl_silnik_tick(&s, T + 110000, out, 16), 0);              // zadnego 0x30
    CHECK(!s.czeka_fc);
    zl_silnik_nadawanie(&s, false, false, true);
    CHECK_EQ(zl_silnik_tick(&s, T + 110000, out, 16), 1);              // nowe zapytanie, nie FC
    CHECK_EQ(out[0].data[0], 0x03);
    // FF naszej transakcji, ale auto przestalo budzic -> FC nie wychodzi
    ff = UDSF(T + 115000, "100B62900116EEAA"); zl_silnik_odbior(&s, &ff);
    CHECK_EQ(zl_silnik_tick(&s, T + 1200000, out, 16), 0);
    CHECK(!s.czeka_fc);
    // RTR 0x423 ani krotka 0x423 nie budza (bramka zamknieta)
    zl_silnik_nadawanie(&s, false, true, false);
    zl_frame_t rtr423 = ramka(ZL_BUS_AUTO, 0x423, T + 3000000, "", ZL_FLAG_RTR); rtr423.dlc = 8;
    zl_silnik_odbior(&s, &rtr423);
    CHECK_EQ(zl_silnik_tick(&s, T + 3000000, out, 16), 0);
    zl_frame_t k423 = AUTOF(0x423, T + 3000000, "071E");
    zl_silnik_odbior(&s, &k423);
    CHECK_EQ(zl_silnik_tick(&s, T + 3000000, out, 16), 0);
    zl_frame_t d423 = AUTOF(0x423, T + 3000000, "071E0005B2A0B2BF");
    zl_silnik_odbior(&s, &d423);
    CHECK(zl_silnik_tick(&s, T + 3000000, out, 16) > 0);
}

static void test_markery_i_powrot(void)
{
    const uint32_t ids[] = {0x0F8, 0x0F8, 0x381, 0x381, 0x382, 0x612, 0x612, 0x4AE};
    const char *dane[] = {"0000FFFF00000000", "00000000FFFF0000", "00000000001FFF00",
                          "0000000FFC000000", "00FF000000000000", "007F000000000000",
                          "00007F0000000000", "FEFEFEFEFEFEFEFE"};
    for (unsigned j = 0; j < sizeof(ids) / sizeof(ids[0]); j++) {
        zl_silnik_t s;
        zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
        zl_silnik_nadawanie(&s, true, false, false);
        zl_frame_t f = BMSF(ids[j], 1000000, dane[j]);
        if (j == 2) zl_bity_pisz(f.data, 8, 38, 14, ZL_KOL_MSB, 0x3FFF);  // SOC 14 b: brak danych
        zl_silnik_odbior(&s, &f);
        CHECK_EQ(s.last_bms_rx_us, -1);
        for (int k = 0; k < s.n_kopie; k++) CHECK_EQ(s.kopie[k].t_us, -1);
        for (int k = 0; k < ZL_SLOWNIK.n_sygnalow; k++) CHECK_EQ(s.syg[k].t_us, -1);
    }
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t f = AUTOF(0x423, 1000000, "000000005D005D00");
    zl_silnik_odbior(&s, &f);
    for (int j = 0; j < 5; j++) {
        f = BMSF(ids[j], 1000000, "FFFFFFFFFFFFFFFF");
        zl_silnik_odbior(&s, &f);
    }
    zl_frame_t out[16];
    CHECK_EQ(zl_silnik_tick(&s, 1000000, out, 16), 0);
}

// Reguly slownika v3 potwierdzone na nagraniach 10-12.12 (s18/s24/s27/s28).
static void test_reguly_v3(void)
{
    const int64_t T = 1000000;
    int i424 = idx_ramki(0x424), i425 = idx_ramki(0x425), i445 = idx_ramki(0x445);
    uint8_t d[8];
    zl_frame_t f;
    // --- 425.B0[7:1] = stan z 426.B1 & E0, 425.B0[0]:B1 = 381 bity 52..60 (energia) ---
    struct { const char *b1; uint8_t b0; } stany[] = {
        {"00", 0x25}, {"08", 0x25}, {"10", 0x25},  // uspienie / wylaczanie -> 24
        {"60", 0x2B}, {"68", 0x2B}, {"70", 0x2B},  // czuwanie / jazda -> 2A
        {"A0", 0x0B}, {"A8", 0x0B},                // ladowanie -> 0A
        {"20", 0x2B}, {"C0", 0x2B},                // nie widziane w nagraniach -> domyslnie 2A
    };
    for (unsigned k = 0; k < sizeof(stany) / sizeof(stany[0]); k++) {
        zl_silnik_t s;
        zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
        f = AUTOF(0x423, T, "071D00065D805DD9"); zl_silnik_odbior(&s, &f);
        char h426[17];
        snprintf(h426, sizeof(h426), "00%s0101466B0040", stany[k].b1);
        f = AUTOF(0x426, T, h426); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, T, "0000000000000000");
        ustaw_bity(&f, 38, 14, 7796);   // SOC 77,96 % (wazne)
        ustaw_bity(&f, 52, 9, 0x181);   // energia 38,5 kWh
        zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i425, T, d);
        CHECK_EQ(d[0], stany[k].b0);
        CHECK_EQ(d[1], 0x81);
        CHECK_EQ(d[2], 0x44); CHECK_EQ(d[7], 0x12);
    }
    // --- 425 przed waznym 0x381: 1FE (jak stary), nieswieze 381 tez 1FE; 426 wymagane do nadania ---
    {
        zl_silnik_t s;
        zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
        zl_silnik_nadawanie(&s, true, false, false);
        f = AUTOF(0x423, T, "071D00065D805DD9"); zl_silnik_odbior(&s, &f);
        f = AUTOF(0x426, T, "00600101466B0040"); zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i425, T, d);
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0xFE);                    // brak 381 -> 2BFE
        f = BMSF(0x381, T, "FFFFFFFFFFFFFFFF"); zl_silnik_odbior(&s, &f); // znacznik "brak danych"
        zl_silnik_zbuduj(&s, i425, T, d);
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0xFE);
        f = BMSF(0x381, T + 50000, "0000000000000000");
        ustaw_bity(&f, 38, 14, 9000); ustaw_bity(&f, 52, 9, 0x1D3);   // 90 %, 46,7 kWh
        zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i425, T + 50000, d);
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0xD3);
        zl_silnik_zbuduj(&s, i425, T + 50000 + 600000, d);              // 381 starsze niz 500 ms
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0xFE);
    }
    {
        // fw 0.6.0: bez 0x426 ramka 425 wychodzi w fazie startu ze stanem 24 (stary: 25 FE..); z 426 dostaje
        // wlasciwy stan; po pierwszej pelnej ramce 426 nieswieze > 1 s -> 425 nie wychodzi.
        zl_silnik_t s; ost_ev_t ev = {0};
        zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
        zl_silnik_nadawanie(&s, true, false, false);
        zl_frame_t out[16];
        f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x0F8, T, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, T, "000000064157C000"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x382, T, "50227F1651110053"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x612, T, "3C29281F"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x4DB, T, "A63A56"); zl_silnik_odbior(&s, &f);
        int n = zl_silnik_tick(&s, T, out, 16);
        CHECK(znajdz(out, n, 0x424) && znajdz(out, n, 0x445) && znajdz(out, n, 0x425));
        CHECK(znajdz(out, n, 0x425) && (znajdz(out, n, 0x425)->data[0] & 0xFE) == 0x24);
        f = AUTOF(0x426, T + 10000, "00A00101463D0080"); zl_silnik_odbior(&s, &f);  // ladowanie
        n = zl_silnik_tick(&s, T + 100000, out, 16);
        check_dane(znajdz(out, n, 0x425), "0A00449C3E272D12");
        for (int k = 2; k <= 13; k++) {   // 1,2 s bez 426, reszta plynie
            int64_t t = T + k * 100000;
            f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
            f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
            f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(&s, &f);
            f = BMSF(0x382, t, "50227F1651110053"); zl_silnik_odbior(&s, &f);
            n = zl_silnik_tick(&s, t, out, 16);
        }
        CHECK(znajdz(out, n, 0x424) && !znajdz(out, n, 0x425));
    }
    // --- 0x381 z DLC 7: SOC (bity 38..51) jest, energii (52..60) brak. Ramka ma odswiezac SOC i 155,
    //     a 425 dostaje 1FE (recenzja Astry 12.12: energia nie moze blokowac SOC). Od startu i po DLC 8. ---
    {
        zl_silnik_t s; ost_ev_t ev = {0};
        zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
        zl_silnik_nadawanie(&s, true, false, false);
        int i155 = idx_ramki(0x155);
        zl_frame_t out[16];
        f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = AUTOF(0x426, T, "00600101466B0040"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x0F8, T, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x382, T, "50227F1651110053"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x612, T, "3C29281F"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, T, "000000064157C0");  // DLC 7, SOC 55 %
        zl_silnik_odbior(&s, &f);
        int n = zl_silnik_tick(&s, T, out, 16);
        check_dane(znajdz(out, n, 0x155), "3387F85455F002D0");      // SOC 55 % mimo DLC 7
        check_dane(znajdz(out, n, 0x425), "2BFE449C3E272D12");      // energii brak -> 1FE
        // DLC 8 z energia 0x181, potem znowu DLC 7 z innym SOC: SOC sie zmienia, energia wraca do 1FE
        f = BMSF(0x381, T + 100000, "0000000000000000");
        ustaw_bity(&f, 38, 14, 5500); ustaw_bity(&f, 52, 9, 0x181);
        zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i155, T + 100000, d);
        CHECK_EQ(((uint32_t)d[4] << 8) | d[5], 22000);
        zl_silnik_zbuduj(&s, i425, T + 100000, d);
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0x81);
        f = BMSF(0x381, T + 200000, "00000000000000");
        ustaw_bity(&f, 38, 14, 6000);
        zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i155, T + 200000, d);
        CHECK_EQ(((uint32_t)d[4] << 8) | d[5], 24000);
        CHECK(zl_silnik_gotowa(&s, i155, T + 200000));
        zl_silnik_zbuduj(&s, i425, T + 200000, d);
        CHECK_EQ(d[0], 0x2B); CHECK_EQ(d[1], 0xFE);
        // 0x381 krotsza niz SOC (DLC 6) dalej nie wchodzi do cache: SOC zostaje 60 %
        f = BMSF(0x381, T + 300000, "000000064157");
        zl_silnik_odbior(&s, &f);
        zl_silnik_zbuduj(&s, i155, T + 300000, d);
        CHECK_EQ(((uint32_t)d[4] << 8) | d[5], 24000);
    }
    // --- heartbeat: 424.B6 = 445.B2 = f(423.B4): 5D -> 55, B2 -> AA, inne -> 55; niezalezny od zegara ---
    {
        zl_silnik_t s;
        zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
        struct { const char *h423; uint8_t hb; } hb[] = {
            {"071D00065D805DD9", 0x55}, {"071D0006B280B2D9", 0xAA}, {"071D000600800000", 0x55},
            {"071D0006B280B2D9", 0xAA}, {"071D00065D805DD9", 0x55}};
        for (unsigned k = 0; k < sizeof(hb) / sizeof(hb[0]); k++) {
            int64_t t = T + (int64_t)k * 500000;
            f = AUTOF(0x423, t, hb[k].h423); zl_silnik_odbior(&s, &f);
            zl_silnik_zbuduj(&s, i424, t + 250000, d);   // polowa okresu: stary HB z zegara by sie zmienil
            CHECK_EQ(d[6], hb[k].hb);
            zl_silnik_zbuduj(&s, i445, t + 250000, d);
            CHECK_EQ(d[2], hb[k].hb);
        }
    }
}

// MAPA z zr_dlugosc = 0: wejscie ma dlugosc pola (kontrakt slownik.h), takze dla wymogu DLC zrodla.
static void test_mapa_domyslna_dlugosc(void)
{
    static const uint8_t pary[] = {0xA, 0x1, 0x3, 0x2};
    static const zl_ramka_wy_t ramki[] = {
        {ZL_BUS_AUTO, 0x7AA, 100, 1, ZL_ZESTAW_AUTO, 1, {
            {.bit = 0, .dlugosc = 4, .kolejnosc = ZL_KOL_MSB, .zrodlo = ZL_ZR_MAPA, .sygnal = -1, .skala = 1.0f,
             .max = 0xFFFFFFFFu, .zr_id = 0x7AB, .zr_bit = 4, .zr_bus = ZL_BUS_AUTO, .zr_dlugosc = 0,
             .zr_wazne_ms = 1000, .zr_mapa = pary, .zr_n_mapa = 2, .param = 0xF},
        }, .grupa = 0},
    };
    const zl_slownik_t sl = {.wersja = "t", .data = "t", .ramki = ramki, .n_ramek = 1};
    zl_silnik_t s;
    zl_silnik_init(&s, &sl, NULL, NULL);
    CHECK_EQ(s.n_kopie, 1);
    CHECK_EQ(s.kopie[0].wymagane_bity, 8);  // zr_bit 4 + dlugosc 4
    uint8_t d[1];
    zl_frame_t f = AUTOF(0x7AB, 1000000, "5A");   // bity 4..7 = 0xA -> 1
    zl_silnik_odbior(&s, &f);
    zl_silnik_zbuduj(&s, 0, 1000000, d);
    CHECK_EQ(d[0] >> 4, 0x1);
    f = AUTOF(0x7AB, 1100000, "F3");             // 0x3 -> 2
    zl_silnik_odbior(&s, &f);
    zl_silnik_zbuduj(&s, 0, 1100000, d);
    CHECK_EQ(d[0] >> 4, 0x2);
    f = AUTOF(0x7AB, 1200000, "07");             // brak pary -> param 0xF
    zl_silnik_odbior(&s, &f);
    zl_silnik_zbuduj(&s, 0, 1200000, d);
    CHECK_EQ(d[0] >> 4, 0xF);
    zl_silnik_zbuduj(&s, 0, 1200000 + 1100000, d);  // zrodlo starsze niz 1 s -> param
    CHECK_EQ(d[0] >> 4, 0xF);
}

// Dziennik zdarzen do testow kolizji i wstrzymanych ramek (czyta stan silnika w chwili zdarzenia).
typedef struct {
    zl_silnik_t *s;
    int n_kol, n_brak, n_wroc;
    uint32_t od_zgl[8], ids[8], brak_a, brak_b;
    uint32_t brak_ids[16];  // ramki z alarmem ZRODLO_BRAK, w kolejnosci
} log_ev_t;
static void cb_log(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    log_ev_t *l = ctx;
    if (ev == ZL_SE_KOLIZJA && l->n_kol < 8) {
        l->od_zgl[l->n_kol] = l->s->kol_od_zgl[a];
        l->ids[l->n_kol] = b;
        l->n_kol++;
    }
    if (ev == ZL_SE_ZRODLO_BRAK) {
        if (l->n_brak < 16) l->brak_ids[l->n_brak] = a;
        l->n_brak++; l->brak_a = a; l->brak_b = b;
    }
    if (ev == ZL_SE_ZRODLO_WROCILO) l->n_wroc++;
}

// Astra HIGH 1 (06.12): znacznik "brak danych" po waznej wartosci kasuje ja od razu (nie po waznosci).
static void test_marker_uniewaznia(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    zl_frame_t o[16];
    zl_silnik_tick(&s, T, o, 16);  // pierwsza pelna ramka konczy faze startu (dalej: brak zrodla = ramka stoi)
    int i155 = idx_ramki(0x155), i424 = idx_ramki(0x424);
    CHECK(zl_silnik_gotowa(&s, i155, T) && zl_silnik_gotowa(&s, i424, T));
    // 382.B1 = FF po waznej: 155 i 424 od razu niegotowe (wczesniej stara wartosc zylaby jeszcze 1 s)
    zl_frame_t f = BMSF(0x382, T + 10000, "50FF7F1651110053"); zl_silnik_odbior(&s, &f);
    CHECK(!zl_silnik_gotowa(&s, i155, T + 10000) && !zl_silnik_gotowa(&s, i424, T + 10000));
    f = BMSF(0x382, T + 20000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    CHECK(zl_silnik_gotowa(&s, i155, T + 20000) && zl_silnik_gotowa(&s, i424, T + 20000));
    // Za krotka 382 (uszkodzona ramka, nie znacznik) nie kasuje ostatniej dobrej
    f = BMSF(0x382, T + 30000, "50"); zl_silnik_odbior(&s, &f);
    CHECK(zl_silnik_gotowa(&s, i155, T + 30000) && zl_silnik_gotowa(&s, i424, T + 30000));
    // 612 z 7F (temperatura niedostepna): stoi 424, 155 (bez 612) dalej idzie; wraca z wazna 612
    float v; uint32_t wiek; bool p;
    CHECK(zl_silnik_sygnal(&s, syg_idx("t_max_612"), T + 30000, &v, &wiek, &p));
    CHECK_NEAR(v, 1.0, 0.001);                                  // 612.B1 = 0x29 -> 1 C
    CHECK(zl_silnik_sygnal(&s, syg_idx("t_min_612"), T + 30000, &v, &wiek, &p));
    CHECK_NEAR(v, 0.0, 0.001);                                  // 612.B2 = 0x28 -> 0 C
    f = BMSF(0x612, T + 40000, "3C7F281F"); zl_silnik_odbior(&s, &f);
    CHECK(!zl_silnik_gotowa(&s, i424, T + 40000) && zl_silnik_gotowa(&s, i155, T + 40000));
    CHECK(!zl_silnik_sygnal(&s, syg_idx("t_max_612"), T + 40000, &v, &wiek, &p));  // znacznik kasuje sygnal
    f = BMSF(0x612, T + 50000, "3CA9101F"); zl_silnik_odbior(&s, &f);
    CHECK(zl_silnik_gotowa(&s, i424, T + 50000));
    CHECK(zl_silnik_sygnal(&s, syg_idx("t_max_612"), T + 50000, &v, &wiek, &p) && fabs(v - 129.0) < 0.001);
    CHECK(zl_silnik_sygnal(&s, syg_idx("t_min_612"), T + 50000, &v, &wiek, &p) && fabs(v + 24.0) < 0.001);
    // 0F8 z FFFF w napieciu: cala ramka niewazna -> u_pak i i_pak skasowane, 155 stoi do nastepnej 0F8
    f = BMSF(0x0F8, T + 60000, "FFFEFFFFBFC0BFFF"); zl_silnik_odbior(&s, &f);
    CHECK(!zl_silnik_sygnal(&s, syg_idx("u_pak"), T + 60000, &v, &wiek, &p));
    CHECK(!zl_silnik_sygnal(&s, syg_idx("i_pak"), T + 60000, &v, &wiek, &p));
    CHECK(!zl_silnik_gotowa(&s, i155, T + 60000));
    f = BMSF(0x0F8, T + 70000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    CHECK(zl_silnik_gotowa(&s, i155, T + 70000));
    // 381 z SOC = 3FFF: SOC skasowany od razu, 155 stoi
    f = BMSF(0x381, T + 80000, "000000064157C000");
    zl_bity_pisz(f.data, 8, 38, 14, ZL_KOL_MSB, 0x3FFF);
    zl_silnik_odbior(&s, &f);
    CHECK(!zl_silnik_sygnal(&s, syg_idx("soc"), T + 80000, &v, &wiek, &p));
    CHECK(!zl_silnik_gotowa(&s, i155, T + 80000));
}

// Astra HIGH 2 (06.12): zanik samego zrodla kopii (382) przy zywym BMS = alarm, a nie cicha przerwa w 155/424.
static void test_zanik_zrodla(void)
{
    zl_silnik_t s; log_ev_t l = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_log, &l);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    int i155 = idx_ramki(0x155), i424 = idx_ramki(0x424), i4ae = idx_ramki(0x4AE);
    sygnaly_testowe(&s, T);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK(znajdz(out, n, 0x155) && znajdz(out, n, 0x424));
    int cofniec = 0;  // ticki z cofnieciem zgody na AUTO (zanik zrodla pojedynczych ramek)
    for (int k = 1; k <= 200; k++) {  // 2 s: 382 milczy, reszta BMS i auto zyje
        int64_t t = T + k * 10000;
        if (k % 4 == 0) { f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f); }
        if (k % 10 == 0) {
            f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(&s, &f);
            f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
            f = AUTOF(0x426, t, "00600101466B0040"); zl_silnik_odbior(&s, &f);
        }
        if (k % 100 == 0) { f = BMSF(0x612, t, "3C29281F"); zl_silnik_odbior(&s, &f); }
        zl_silnik_tick(&s, t, out, 16);
        if (k * 10000 < 1500000) CHECK_EQ(l.n_brak, 0);  // 382 wazne 1 s + 0,5 s zanim alarm
        if (s.cofniete) {
            CHECK_EQ(s.cofniete, 1u << ZL_BUS_AUTO);
            CHECK(k * 10000 > 1000000);  // dopiero gdy 382 przestalo byc swieze
            cofniec++;
        }
    }
    CHECK(cofniec >= 1 && cofniec <= 2);  // raz na ramke (155/424 tracą zrodlo w tym samym albo kolejnym ticku)
    CHECK_EQ(l.n_brak, 2);  // 155 i 424, kazda dokladnie raz
    CHECK_EQ(l.brak_b, 0x382);
    CHECK(s.wstrzymana[i155] && s.wstrzymana[i424]);
    CHECK(!s.wstrzymana[i4ae]);  // 4AE nigdy nie wyszla (brak 4AE z BMS) - to nie zanik
    CHECK_EQ(s.zrodlo_braki, 2);
    // 382 wraca: obie ramki znow wychodza, po jednym zdarzeniu powrotu
    f = BMSF(0x382, T + 2010000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 2010000, out, 16);
    CHECK(znajdz(out, n, 0x155) && znajdz(out, n, 0x424));
    CHECK_EQ(l.n_wroc, 2);
    CHECK(!s.wstrzymana[i155] && !s.wstrzymana[i424]);
    CHECK(!s.bez_zrodla[i155] && !s.bez_zrodla[i424]);
    // Wylaczenie nadawania zeruje stan: wstrzymana/nadana nie przechodza do nastepnej aktywacji
    zl_silnik_nadawanie(&s, false, false, false);
    zl_silnik_tick(&s, T + 2020000, out, 16);
    CHECK(!s.nadana[i155] && s.niegotowa_od_us[i155] == -1);
}

// Kazda kolizja liczona; do logu najwyzej 1/s na magistrale z liczba od poprzedniego wpisu, reszte dopisuje tick.
static void test_kolizje_logowanie(void)
{
    zl_silnik_t s; log_ev_t l = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_log, &l);
    zl_silnik_w_nasz(&s, true);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16];
    const int64_t T = 1000000;
    for (int k = 0; k < 100; k++) {  // 100 obcych 155 w 0,5 s
        zl_frame_t f = AUTOF(0x155, T + k * 5000, "3387F85455F002D0");
        zl_silnik_odbior(&s, &f);
    }
    CHECK_EQ(l.n_kol, 1); CHECK_EQ(l.od_zgl[0], 1); CHECK_EQ(l.ids[0], 0x155);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], 100);
    CHECK_EQ(s.kol_od_zgl[ZL_BUS_AUTO], 99);
    CHECK_EQ(s.kol_ost[ZL_BUS_AUTO].t_us, T + 99 * 5000);
    zl_silnik_tick(&s, T + 900000, out, 16);
    CHECK_EQ(l.n_kol, 1);
    zl_silnik_tick(&s, T + 1000000, out, 16);   // sekunda od wpisu: dopisane pozostale 99
    CHECK_EQ(l.n_kol, 2); CHECK_EQ(l.od_zgl[1], 99); CHECK_EQ(l.ids[1], 0x155);
    CHECK_EQ(s.kol_od_zgl[ZL_BUS_AUTO], 0);
    zl_silnik_tick(&s, T + 3000000, out, 16);   // nic nowego = nic do logu
    CHECK_EQ(l.n_kol, 2);
    zl_frame_t f = AUTOF(0x424, T + 3000000, "114022C828665529"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(l.n_kol, 3); CHECK_EQ(l.od_zgl[2], 1); CHECK_EQ(l.ids[2], 0x424);
    CHECK_EQ(zl_silnik_konflikty(&s), 101);
}

// Kontrolka "na czym jade": SEN / NIKT / STARY / NASZ / KONFLIKT.
static void test_kto_tlumaczy(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_frame_t out[16];
    const int64_t T = 1000000;
    CHECK_EQ(zl_silnik_kto(&s, T), ZL_KTO_SEN);
    zl_frame_t w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_kto(&s, T), ZL_KTO_NIKT);                  // auto budzi, nikt nie odpowiada
    zl_frame_t zla = AUTOF(0x155, T + 5000, "3387F854");           // krotka 155: nie dowod
    zl_silnik_odbior(&s, &zla);
    CHECK_EQ(zl_silnik_kto(&s, T + 5000), ZL_KTO_NIKT);
    zla = AUTOF(0x155, T + 6000, "0000000000000000");
    zla.flags = ZL_FLAG_RTR;                                       // RTR 155 (dlc 8): nie dowod
    zl_silnik_odbior(&s, &zla);
    CHECK_EQ(zl_silnik_kto(&s, T + 6000), ZL_KTO_NIKT);
    zl_frame_t st = AUTOF(0x155, T + 10000, "3387F85455F002D0"); zl_silnik_odbior(&s, &st);
    CHECK_EQ(zl_silnik_kto(&s, T + 20000), ZL_KTO_STARY);         // NAGRYWARKA: 155 od starego
    CHECK_EQ(zl_silnik_kto(&s, T + 1020000), ZL_KTO_SEN);         // 0x423 zamilklo
    w.t_us = T + 1100000; zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_kto(&s, T + 1100000), ZL_KTO_NIKT);        // stary milczy > 1 s
    zl_silnik_w_nasz(&s, true);
    zl_silnik_nadawanie(&s, true, true, false);
    sygnaly_testowe(&s, T + 1200000);
    zl_silnik_tick(&s, T + 1200000, out, 16);
    CHECK_EQ(zl_silnik_kto(&s, T + 1200000), ZL_KTO_NASZ);
    st.t_us = T + 1300000; zl_silnik_odbior(&s, &st);             // obca 155 przy naszym nadawaniu
    CHECK_EQ(zl_silnik_kto(&s, T + 1300000), ZL_KTO_KONFLIKT);
    sygnaly_testowe(&s, T + 3400000);                             // konflikt sprzed > 2 s
    zl_silnik_tick(&s, T + 3400000, out, 16);
    CHECK_EQ(zl_silnik_kto(&s, T + 3400000), ZL_KTO_NASZ);
    zl_frame_t ob = BMSF(0x373, T + 3500000, "C1405D5D00000020"); zl_silnik_odbior(&s, &ob);  // stary na U2
    CHECK_EQ(zl_silnik_kto(&s, T + 3500000), ZL_KTO_KONFLIKT);
    CHECK(zl_silnik_konflikty(&s) >= 2);
    CHECK(!strcmp(zl_kto_nazwa(ZL_KTO_KONFLIKT), "konflikt") && !strcmp(zl_kto_nazwa(ZL_KTO_SEN), "sen"));
    CHECK(!strcmp(zl_kto_nazwa(ZL_KTO_STARY), "stary") && !strcmp(zl_kto_nazwa(ZL_KTO_NASZ), "nasz"));
    CHECK(!strcmp(zl_kto_nazwa(ZL_KTO_NIKT), "nikt"));
    // NASZ bez nadawania (bez_nadawania=1): nikt nie tlumaczy
    zl_silnik_nadawanie(&s, false, false, false);
    sygnaly_testowe(&s, T + 5600000);
    zl_silnik_tick(&s, T + 5600000, out, 16);
    CHECK_EQ(zl_silnik_kto(&s, T + 5600000), ZL_KTO_NIKT);
    // ...a obca pelna 155 do auta w tym trybie = stary dociera do auta mimo K1: KONFLIKT, nie STARY (Astra 12.12)
    uint32_t kol = s.kolizje[ZL_BUS_AUTO];
    zla = AUTOF(0x155, T + 5650000, "3387F854");                  // krotka / RTR dalej nie sa dowodem
    zl_silnik_odbior(&s, &zla);
    zla = AUTOF(0x155, T + 5660000, "0000000000000000"); zla.flags = ZL_FLAG_RTR;
    zl_silnik_odbior(&s, &zla);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], kol);
    CHECK_EQ(zl_silnik_kto(&s, T + 5660000), ZL_KTO_NIKT);
    st.t_us = T + 5700000; zl_silnik_odbior(&s, &st);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], kol + 1);
    CHECK_EQ(zl_silnik_kto(&s, T + 5700000), ZL_KTO_KONFLIKT);
    // poza NASZ ta sama ramka to zwykly cien starego (NAGRYWARKA), bez konfliktu
    zl_silnik_w_nasz(&s, false);
    st.t_us = T + 8000000; zl_silnik_odbior(&s, &st);
    CHECK_EQ(s.kolizje[ZL_BUS_AUTO], kol + 1);
}

// Astra 12.12: jedna obca 0x373 w NASZ przy nadawaniu budzenia = jeden konflikt (nie obcy_373 + kolizja).
static void test_obca_373_liczona_raz(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    const int64_t T = 1000000;
    zl_silnik_w_nasz(&s, true);
    zl_silnik_nadawanie(&s, false, true, false);
    zl_frame_t wazna = BMSF(0x373, T, "C1405D5D00000020"); zl_silnik_odbior(&s, &wazna);
    zl_frame_t pusta = BMSF(0x373, T + 100000, "C140FFFF00000020"); zl_silnik_odbior(&s, &pusta);
    CHECK_EQ(s.obcy_373, 1); CHECK_EQ(s.obcy_373_puste, 1);
    CHECK_EQ(s.kolizje[ZL_BUS_BMS], 0);
    CHECK_EQ(zl_silnik_konflikty(&s), 2);
    zl_frame_t w = AUTOF(0x423, T + 100000, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_kto(&s, T + 100000), ZL_KTO_KONFLIKT);   // konflikt dalej widoczny
}

// fw 0.5.0: utrata zgody na nadawanie przez zestaw = maska magistral do wyczyszczenia kolejki TX.
static void test_cofniecie_zgody(void)
{
    zl_frame_t out[16];
    const int64_t T = 1000000;
    // AUTO: 0x423 milknie (bramka 1 s) -> cofniete AUTO, tylko w ticku przejscia
    zl_silnik_t s; ost_ev_t ev = {0};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_nadawanie(&s, true, false, false);
    sygnaly_testowe(&s, T);
    CHECK(zl_silnik_tick(&s, T, out, 16) > 0);
    CHECK_EQ(s.cofniete, 0);
    zl_silnik_tick(&s, T + ZL_BRAMKA_423_US + 10000, out, 16);
    CHECK_EQ(s.cofniete, 1u << ZL_BUS_AUTO);
    zl_silnik_tick(&s, T + ZL_BRAMKA_423_US + 20000, out, 16);
    CHECK_EQ(s.cofniete, 0);
    // AUTO: nadawanie wylaczone (zmiana trybu/cfg bez zmiany wezla)
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_nadawanie(&s, true, false, false);
    sygnaly_testowe(&s, T);
    zl_silnik_tick(&s, T, out, 16);
    zl_silnik_nadawanie(&s, false, false, false);
    CHECK_EQ(zl_silnik_tick(&s, T + 10000, out, 16), 0);
    CHECK_EQ(s.cofniete, 1u << ZL_BUS_AUTO);
    // BUDZENIE: ustepujemy staremu z 373 (obce 373 w NASZ), UDS nadal wolno - i tak czyscimy U2
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_nadawanie(&s, false, true, true);
    zl_frame_t w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    int n = zl_silnik_tick(&s, T, out, 16);
    CHECK(znajdz(out, n, 0x373) != NULL);
    CHECK_EQ(s.cofniete, 0);
    zl_silnik_w_nasz(&s, true);
    zl_frame_t t373 = BMSF(0x373, T + 5000, "C1405D5D00000020"); zl_silnik_odbior(&s, &t373);
    n = zl_silnik_tick(&s, T + 10000, out, 16);
    CHECK(znajdz(out, n, 0x373) == NULL);
    CHECK_EQ(s.cofniete, 1u << ZL_BUS_BMS);
    // UDS: wylaczenie odpytywania
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_nadawanie(&s, false, false, true);
    w = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &w);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 1);
    CHECK_EQ(s.cofniete, 0);
    zl_silnik_nadawanie(&s, false, false, false);
    zl_silnik_tick(&s, T + 10000, out, 16);
    CHECK_EQ(s.cofniete, 1u << ZL_BUS_BMS);
    // Bez wczesniejszej zgody nic nie jest cofane
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_test, &ev);
    zl_silnik_tick(&s, T, out, 16);
    CHECK_EQ(s.cofniete, 0);
}

// fw 0.6.0: start jak stary tlumacz. 155 rusza od pierwszej ramki zywego BMS, pola bez danych = znaczniki
// (55 budzen 06-19.12: FF CF FF 54 FF F8 0C CC). 424/425/445 ruszaja RAZEM (grupa startu), gdy 424 jest gotowa:
// B2/B3 = FF do pierwszych 382/381, temperatura czeka na wazne 612 (7F auto czytaloby jako 87 C).
// Po pierwszej pelnej ramce zanik zrodla znow wstrzymuje ramke (alarm jak w 0.5.0).
static void test_start_znaczniki(void)
{
    zl_silnik_t s; log_ev_t l = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_log, &l);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 0);  // BMS jeszcze milczy: nic (nie nadajemy bez zywego BMS)
    f = BMSF(0x4DB, T + 5000, "A63A56"); zl_silnik_odbior(&s, &f);  // pierwsza telemetria BMS (ogniwa)
    int n = zl_silnik_tick(&s, T + 10000, out, 16);
    CHECK_EQ(n, 1);  // tylko 155 (grupa 1 czeka na 612, grupa 2 na 4AE z BMS)
    check_dane(znajdz(out, n, 0x155), "FFCFFF54FFF80CCC");
    CHECK(!znajdz(out, n, 0x424) && !znajdz(out, n, 0x425) && !znajdz(out, n, 0x445));  // grupa czeka na 612
    // Prad i napiecie (0F8): nibble C -> 8, B1-2 i B6-7 prawdziwe; reszta dalej znaczniki
    f = BMSF(0x0F8, T + 15000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 20000, out, 16);
    check_dane(znajdz(out, n, 0x155), "FF87F854FFF802D0");
    // Wazne 612: cala grupa rusza w jednym ticku; 382/381 jeszcze brak -> 424.B2/B3 = FF, 425 stan 24 bez 426
    f = BMSF(0x612, T + 25000, "3C29281F"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 30000, out, 16);
    check_dane(znajdz(out, n, 0x424), "1140FFFF28665529");
    check_dane(znajdz(out, n, 0x425), "25FE449C3E272D12");
    check_dane(znajdz(out, n, 0x445), "80555565048200");
    // 382 (regen) i 381 (SOC, limit rozladowania): 155 pelna -> koniec fazy startu dla 155
    f = BMSF(0x382, T + 35000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x381, T + 35000, "000000064157C000"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 40000, out, 16);
    check_dane(znajdz(out, n, 0x155), "3387F85455F002D0");
    // Koniec fazy startu zatrzaskuje sie przy nadaniu pelnej ramki: 155 wyszla pelna; 424 ma juz komplet, ale jej
    // termin dopiero w T+130 ms - do tego czasu nadal faza startu (Astra 19.12).
    CHECK(s.pelna[idx_ramki(0x155)] && !s.pelna[idx_ramki(0x424)] && !s.pelna[idx_ramki(0x425)]);
    f = AUTOF(0x426, T + 50000, "00600101466B0040"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x423, T + 50000, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 130000, out, 16);
    check_dane(znajdz(out, n, 0x424), "114022C828665529");
    CHECK(znajdz(out, n, 0x425) && (znajdz(out, n, 0x425)->data[0] & 0xFE) == 0x2A);
    CHECK(s.pelna[idx_ramki(0x425)] && s.pelna[idx_ramki(0x424)]);
    // Po starcie: 382.B1 = FF (znacznik) -> 155 i 424 stoja (nie wracaja do znacznikow startu); 445 dalej
    f = BMSF(0x382, T + 220000, "50FF7F1651110053"); zl_silnik_odbior(&s, &f);
    CHECK(!zl_silnik_gotowa(&s, idx_ramki(0x155), T + 220000) && !zl_silnik_gotowa(&s, idx_ramki(0x424), T + 220000));
    CHECK(zl_silnik_gotowa(&s, idx_ramki(0x445), T + 220000));
    // Nowe budzenie (sen > 1 s): faza startu i grupa od nowa
    f = AUTOF(0x423, T + 2000000, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    CHECK(!s.pelna[idx_ramki(0x155)] && !s.pelna[idx_ramki(0x424)] && !s.grupa_ruszyla[1]);
    f = BMSF(0x4DB, T + 2005000, "A63A56"); zl_silnik_odbior(&s, &f);
    n = zl_silnik_tick(&s, T + 2010000, out, 16);
    check_dane(znajdz(out, n, 0x155), "FFCFFF54FFF80CCC");
    CHECK(!znajdz(out, n, 0x424) && !znajdz(out, n, 0x445));
    // Wejscie w NASZ w trakcie budzenia: zrodla kasowane, faza startu i grupa od nowa
    f = BMSF(0x0F8, T + 2020000, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x382, T + 2020000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x381, T + 2020000, "000000064157C000"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x612, T + 2020000, "3C29281F"); zl_silnik_odbior(&s, &f);
    zl_silnik_tick(&s, T + 2030000, out, 16);
    CHECK(s.pelna[idx_ramki(0x155)] && s.grupa_ruszyla[1]);
    zl_silnik_w_nasz(&s, true);
    CHECK(!s.pelna[idx_ramki(0x155)] && !s.grupa_ruszyla[1]);
    zl_silnik_tick(&s, T + 2040000, out, 16);
    uint8_t d[8];
    zl_silnik_zbuduj(&s, idx_ramki(0x155), T + 2040000, d);
    CHECK_EQ(d[0], 0xFF);  // 382 z NAGRYWARKI nie liczy sie w NASZ - znacznik do nastepnej 382
    CHECK(!zl_silnik_gotowa(&s, idx_ramki(0x445), T + 2040000));  // grupa czeka na swieze 612
    CHECK_EQ(l.n_brak, 0);  // faza startu ani czekanie na grupe nie podnosza alarmu "wstrzymana"
}

// fw 0.6.0: 424.B0 = 12, gdy BMS daje zerowy limit ladowania (382.B1 == 0), a auto laduje (426.B1&E0 == A0);
// inaczej 11. Nieswieze ktorekolwiek zrodlo = 11 (warunek nie wstrzymuje ramki).
static void test_424_koniec_ladowania(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);  // 382.B1 = 22, 426 = 60
    int i424 = idx_ramki(0x424);
    uint8_t d[8];
    zl_frame_t f;
    zl_silnik_zbuduj(&s, i424, T, d);
    CHECK_EQ(d[0], 0x11);
    f = AUTOF(0x426, T + 10000, "00A00101463D0080"); zl_silnik_odbior(&s, &f);  // ladowanie, limit 22
    zl_silnik_zbuduj(&s, i424, T + 10000, d);
    CHECK_EQ(d[0], 0x11);
    f = BMSF(0x382, T + 20000, "50007F1651110053"); zl_silnik_odbior(&s, &f);  // limit 0 -> koniec
    zl_silnik_zbuduj(&s, i424, T + 20000, d);
    CHECK_EQ(d[0], 0x12);
    CHECK_EQ(d[2], 0x00);  // regen = 0 z tego samego 382.B1
    f = AUTOF(0x426, T + 30000, "00A80101463D0080"); zl_silnik_odbior(&s, &f);  // A8: maska E0 -> A0
    zl_silnik_zbuduj(&s, i424, T + 30000, d);
    CHECK_EQ(d[0], 0x12);
    zl_silnik_zbuduj(&s, i424, T + 30000 + 1100000, d);  // 426 i 382 nieswieze (> 1 s)
    CHECK_EQ(d[0], 0x11);
    f = AUTOF(0x426, T + 1200000, "00000101463D0080"); zl_silnik_odbior(&s, &f);  // auto zeszlo z ladowania
    f = BMSF(0x382, T + 1200000, "50007F1651110053"); zl_silnik_odbior(&s, &f);
    zl_silnik_zbuduj(&s, i424, T + 1200000, d);
    CHECK_EQ(d[0], 0x11);
    f = AUTOF(0x426, T + 1300000, "00600101463D0080"); zl_silnik_odbior(&s, &f);  // czuwanie (60) + limit 0
    zl_silnik_zbuduj(&s, i424, T + 1300000, d);
    CHECK_EQ(d[0], 0x11);
    f = AUTOF(0x426, T + 1400000, "00A00101463D0080"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x382, T + 1400000, "50017F1651110053"); zl_silnik_odbior(&s, &f);  // limit 1 (nie zero)
    zl_silnik_zbuduj(&s, i424, T + 1400000, d);
    CHECK_EQ(d[0], 0x11);
    f = BMSF(0x382, T + 1500000, "50FF7F1651110053"); zl_silnik_odbior(&s, &f);  // znacznik FF: brak danych
    zl_silnik_zbuduj(&s, i424, T + 1500000, d);
    CHECK_EQ(d[0], 0x11);
}

// Astra 19.12: po wejsciu w NASZ cala 155 ze znacznikow (takze prad/napiecie z 0F8 odebranej w NAGRYWARCE).
static void test_nasz_bez_sygnalow_nagrywarki(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    zl_silnik_tick(&s, T, out, 16);
    zl_silnik_w_nasz(&s, true);  // 50 ms po 0F8 - prad i napiecie bylyby jeszcze "swieze"
    f = BMSF(0x4DB, T + 50000, "A63A56"); zl_silnik_odbior(&s, &f);
    int n = zl_silnik_tick(&s, T + 50000, out, 16);
    check_dane(znajdz(out, n, 0x155), "FFCFFF54FFF80CCC");
    CHECK(!znajdz(out, n, 0x424));  // grupa czeka na nowe 612
}

// Astra 19.12: faza startu ma limit ZL_START_MAX_US. Bez 0x381 155 idzie ze znacznikami do limitu; potem brak
// zrodla = ramka stoi i alarm ZRODLO_BRAK (jak w 0.5.0), zamiast znacznikow bez konca.
static void test_limit_fazy_startu(void)
{
    zl_silnik_t s; log_ev_t l = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_log, &l);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    int i155 = idx_ramki(0x155);
    int64_t t = T;
    for (; t < T + ZL_START_MAX_US + 1000000; t += 10000) {
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x382, t, "50227F1651110053"); zl_silnik_odbior(&s, &f);  // 381 nigdy nie przychodzi
        int n = zl_silnik_tick(&s, t, out, 16);
        if (t < T + ZL_START_MAX_US - 20000) {
            const zl_frame_t *r = znajdz(out, n, 0x155);
            CHECK(r && r->data[4] == 0xFF && r->data[5] == 0xF8);  // SOC = znacznik
        }
    }
    CHECK(s.pelna[i155]);                      // limit minal: koniec fazy startu
    CHECK(!zl_silnik_gotowa(&s, i155, t));      // bez 381 155 stoi
    // i jest alarm: 155 (brak 381), a grupa 424/425/445 przestaje czekac i bez 612/426 tez ma alarm,
    // choc nigdy nie wyszla
    bool a155 = false, a424 = false;
    for (int k = 0; k < l.n_brak && k < 16; k++) {
        a155 |= l.brak_ids[k] == 0x155;
        a424 |= l.brak_ids[k] == 0x424;
    }
    CHECK(a155 && a424);
    CHECK(s.grupa_ruszyla[1] && s.grupa_ruszyla[2]);
}

// Astra 19.12: faza startu konczy sie dopiero, gdy ramka moze wyjsc (grupa ruszyla). 426 widoczne chwile, gdy
// grupa czeka na 612, a potem znika: 425 zachowuje znacznik startu i nie blokuje 424/445.
static void test_pelna_dopiero_po_grupie(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x426, T, "00600101466B0040"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x4DB, T, "A63A56"); zl_silnik_odbior(&s, &f);
    zl_silnik_tick(&s, T, out, 16);
    CHECK(!s.pelna[idx_ramki(0x425)]);  // grupa jeszcze nie ruszyla
    int n = 0;
    for (int64_t t = T + 100000; t <= T + 1600000; t += 100000) {  // 426 milknie, 612 przychodzi po 1,6 s
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x4DB, t, "A63A56"); zl_silnik_odbior(&s, &f);
        if (t == T + 1600000) { f = BMSF(0x612, t, "3C29281F"); zl_silnik_odbior(&s, &f); }
        n = zl_silnik_tick(&s, t, out, 16);
    }
    CHECK(znajdz(out, n, 0x424) && znajdz(out, n, 0x445));
    const zl_frame_t *r = znajdz(out, n, 0x425);
    CHECK(r && (r->data[0] & 0xFE) == 0x24);  // 426 nieswieze: znacznik startu 24
}

// Astra 19.12: pierwsze 612 dokladnie na granicy limitu startu, bez 426. Gotowosc grupy liczona po limicie:
// znacznikow juz nie ma, grupy nie czekaja - 424/445 wychodza, 425 stoi (brak 426) z alarmem, bez znacznika 24.
static void test_granica_startu(void)
{
    zl_silnik_t s; log_ev_t l = {.s = &s};
    zl_silnik_init(&s, &ZL_SLOWNIK, cb_log, &l);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    int n = 0;
    for (int64_t t = T; t <= T + ZL_START_MAX_US; t += 10000) {
        f = AUTOF(0x423, t, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x0F8, t, "FFFE7080BFC0BFFF"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x382, t, "50227F1651110053"); zl_silnik_odbior(&s, &f);
        f = BMSF(0x381, t, "000000064157C000"); zl_silnik_odbior(&s, &f);
        if (t == T + ZL_START_MAX_US) { f = BMSF(0x612, t, "3C29281F"); zl_silnik_odbior(&s, &f); }
        n = zl_silnik_tick(&s, t, out, 16);
        if (t < T + ZL_START_MAX_US) CHECK(!znajdz(out, n, 0x424) && !znajdz(out, n, 0x425));
    }
    CHECK(znajdz(out, n, 0x424) && znajdz(out, n, 0x445));
    CHECK(!znajdz(out, n, 0x425));
}

// Astra 19.12: zatrzask konca fazy startu przy wpisaniu pelnej ramki do out. Przy out na 1 ramke 425 nie wyszla,
// wiec zachowuje faze startu (i znacznik, gdy 426 potem zniknie).
static void test_pelna_tylko_wyslana(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    f = AUTOF(0x426, T, "00600101466B0040"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 1), 1);
    CHECK(out[0].id == 0x155 && s.pelna[idx_ramki(0x155)]);
    CHECK(!s.pelna[idx_ramki(0x425)] && !s.pelna[idx_ramki(0x424)]);
    int n = zl_silnik_tick(&s, T + 10000, out, 16);  // 426 w ciagu 1 s nadal swieze: reszta wychodzi pelna
    CHECK(znajdz(out, n, 0x425) && s.pelna[idx_ramki(0x425)]);
}

// Astra 19.12 (r4): cien NAGRYWARKI ma wlasny harmonogram. Chwilowy komplet zrodel miedzy terminami 424 (382/381
// po 20 ms, znacznik FF w 382 po 40 ms) nie konczy fazy startu - nadajnik nie wyslalby wtedy pelnej 424.
static void test_cien_harmonogram(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);  // bez nadawania = cien
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    int i424 = idx_ramki(0x424);
    f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x4DB, T, "A63A56"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x612, T, "3C29281F"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(zl_silnik_tick(&s, T, out, 16), 0);  // cien nic nie nadaje
    CHECK(s.grupa_ruszyla[1] && !s.pelna[i424]);  // symulowane nadanie 424 ze znacznikami w T
    f = BMSF(0x382, T + 20000, "50227F1651110053"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x381, T + 20000, "000000064157C000"); zl_silnik_odbior(&s, &f);
    zl_silnik_tick(&s, T + 20000, out, 16);
    CHECK(!s.pelna[i424]);  // komplet, ale termin 424 dopiero w T+100 ms
    f = BMSF(0x382, T + 40000, "50FF7F1651110053"); zl_silnik_odbior(&s, &f);
    zl_silnik_tick(&s, T + 40000, out, 16);
    f = AUTOF(0x423, T + 100000, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    f = BMSF(0x4DB, T + 100000, "A63A56"); zl_silnik_odbior(&s, &f);
    zl_silnik_tick(&s, T + 100000, out, 16);
    CHECK(!s.pelna[i424]);  // w terminie 382 nieswieze: 424 wyszlaby znow ze znacznikiem
    CHECK(zl_silnik_gotowa(&s, i424, T + 100000));
    // ten sam przebieg przy nadawaniu: identyczny stan fazy startu
    zl_silnik_t a;
    zl_silnik_init(&a, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&a, true, false, false);
    f = AUTOF(0x423, T, "071E00065D805DCC"); zl_silnik_odbior(&a, &f);
    f = BMSF(0x4DB, T, "A63A56"); zl_silnik_odbior(&a, &f);
    f = BMSF(0x612, T, "3C29281F"); zl_silnik_odbior(&a, &f);
    int n = zl_silnik_tick(&a, T, out, 16);
    CHECK(znajdz(out, n, 0x424) != NULL);
    f = BMSF(0x382, T + 20000, "50227F1651110053"); zl_silnik_odbior(&a, &f);
    f = BMSF(0x381, T + 20000, "000000064157C000"); zl_silnik_odbior(&a, &f);
    zl_silnik_tick(&a, T + 20000, out, 16);
    f = BMSF(0x382, T + 40000, "50FF7F1651110053"); zl_silnik_odbior(&a, &f);
    zl_silnik_tick(&a, T + 40000, out, 16);
    f = AUTOF(0x423, T + 100000, "071E00065D805DCC"); zl_silnik_odbior(&a, &f);
    f = BMSF(0x4DB, T + 100000, "A63A56"); zl_silnik_odbior(&a, &f);
    n = zl_silnik_tick(&a, T + 100000, out, 16);
    const zl_frame_t *r = znajdz(out, n, 0x424);
    CHECK(r && r->data[2] == 0xFF && !a.pelna[i424]);  // 424 ze znacznikiem w B2, faza startu trwa
}

// Astra 19.12 (r4): bufor mniejszy niz liczba ramek - grupa startu nie rusza (nie moze wyjsc w czesci).
static void test_grupa_maly_bufor(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    f = AUTOF(0x426, T, "00600101466B0040"); zl_silnik_odbior(&s, &f);
    for (int max = 1; max <= 3; max++) {
        int n = zl_silnik_tick(&s, T + (max - 1) * 10000, out, max);
        CHECK(n <= max);
        CHECK(!znajdz(out, n, 0x424) && !znajdz(out, n, 0x425) && !znajdz(out, n, 0x445));
        CHECK(!s.grupa_ruszyla[1]);
    }
    int n = zl_silnik_tick(&s, T + 30000, out, 16);
    CHECK(znajdz(out, n, 0x424) && znajdz(out, n, 0x425) && znajdz(out, n, 0x445));
}

// Astra 19.12 (r5): nowe budzenie zeruje zywotnosc BMS - telemetria sprzed nowej 0x423 nie otwiera nadawania
// (155 ze znacznikami wyszlaby bez odpowiedzi baterii w tym budzeniu).
static void test_nowe_budzenie_bez_starej_zywotnosci(void)
{
    zl_silnik_t s;
    zl_silnik_init(&s, &ZL_SLOWNIK, NULL, NULL);
    zl_silnik_nadawanie(&s, true, false, false);
    zl_frame_t out[16], f;
    const int64_t T = 1000000;
    sygnaly_testowe(&s, T);
    CHECK(zl_silnik_tick(&s, T, out, 16) > 0);
    // 423 milknie na 1,5 s; BMS nadaje jeszcze 20 ms przed nowa 0x423, potem cisza
    const int64_t T2 = T + 1500000;
    f = BMSF(0x4DB, T2 - 20000, "A63A56"); zl_silnik_odbior(&s, &f);
    f = AUTOF(0x423, T2, "071E00065D805DCC"); zl_silnik_odbior(&s, &f);
    CHECK_EQ(s.last_bms_rx_us, -1);
    CHECK_EQ(zl_silnik_tick(&s, T2, out, 16), 0);  // nic do auta, dopoki BMS nie odpowie w tym budzeniu
    f = BMSF(0x4DB, T2 + 30000, "A63A56"); zl_silnik_odbior(&s, &f);
    int n = zl_silnik_tick(&s, T2 + 30000, out, 16);
    check_dane(znajdz(out, n, 0x155), "FFCFFF54FFF80CCC");  // teraz start ze znacznikami
}

int main(void)
{
    test_bity();
    test_crc8();
    test_slownik_spojnosc();
    test_isotp();
    test_uds_harmonogram();
    test_dekodowanie();
    test_tick_auto();
    test_cisza_bms_i_opoznienie();
    test_budzenie_bms();
    test_cien_kolizje_nieznane();
    test_obcy_tlumacz();
    test_ogony_przy_wyjsciu_z_nasz();
    test_markery_i_powrot();
    test_karencja_bms();
    test_kopie_swiezosc_dlc();
    test_bms_zywy_tylko_telemetria();
    test_kodowanie_wyczerpujace();
    test_limit_regen();
    test_uds_aktywny();
    test_krotkie_ramki_i_fc();
    test_reguly_v3();
    test_mapa_domyslna_dlugosc();
    test_marker_uniewaznia();
    test_zanik_zrodla();
    test_kolizje_logowanie();
    test_kto_tlumaczy();
    test_obca_373_liczona_raz();
    test_cofniecie_zgody();
    test_start_znaczniki();
    test_424_koniec_ladowania();
    test_nasz_bez_sygnalow_nagrywarki();
    test_limit_fazy_startu();
    test_pelna_dopiero_po_grupie();
    test_granica_startu();
    test_pelna_tylko_wyslana();
    test_cien_harmonogram();
    test_grupa_maly_bufor();
    test_nowe_budzenie_bez_starej_zywotnosci();
    printf("test_silnik: %d sprawdzen, %d bledow\n", checks, failures);
    return failures ? 1 : 0;
}
