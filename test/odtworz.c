// Odtwarza nagranie candump z nagrywarki przez silnik slownika (jak w aucie w trybie NAGRYWARKA)
// i drukuje cien: zgodnosc naszych ramek z ramkami starego tlumacza, nieznane ID, przeterminowania.
//   make -C test odtworz && ./test/odtworz s00042.log [nasz.log]
// Drugi argument: zapis ramek, ktore BYSMY nadali (kanal tx0/tx1), do porownania w SavvyCAN.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "format.h"
#include "silnik.h"
#include "slownik.h"

static int64_t s_teraz_us;  // czas biezacej ramki/ticku (do zdarzen)
static int s_tryb_nasz;     // ODTWORZ_NASZ=1: nadawanie do auta wlaczone przez cale nagranie (alarmy jak w NASZ)

static void cb(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    (void)ctx;
    static const char *const N[] = {"", "BMS_CISZA", "BMS_WROCIL", "KOLIZJA", "PRZETERM", "POZA_ZAKRESEM",
                                    "NIEZNANE_ID", "DIAG_BEZ_ODP", "OBCY_TLUMACZ", "OBCY_373_PUSTE",
                                    "ZRODLO_BRAK", "ZRODLO_WROCILO"};
    if (s_tryb_nasz && (ev == ZL_SE_KOLIZJA || ev == ZL_SE_PRZETERM)) {
        return;  // w nagraniu nadawal stary: jego ramki to "kolizje" - nieistotne dla tej symulacji
    }
    const char *nazwa = (unsigned)ev < sizeof(N) / sizeof(N[0]) ? N[ev] : "?";
    printf("zdarzenie %.3f %s a=%X b=0x%X\n", (double)s_teraz_us / 1e6, nazwa, (unsigned)a, (unsigned)b);
}

static int parsuj(const char *line, zl_frame_t *f)
{
    double t;
    char kanal[16], reszta[40];
    if (sscanf(line, "(%lf) %15s %39s", &t, kanal, reszta) != 3) {
        return 0;
    }
    char *hash = strchr(reszta, '#');
    if (!hash) {
        return 0;
    }
    *hash = '\0';
    memset(f, 0, sizeof(*f));
    f->t_us = (int64_t)(t * 1e6);
    f->bus = !strcmp(kanal, "can0") ? ZL_BUS_AUTO : !strcmp(kanal, "can1") ? ZL_BUS_BMS : 255;
    if (f->bus == 255) {
        return 0;  // tx0/tx1 z poprzedniego przebiegu pomijamy
    }
    f->id = (uint32_t)strtoul(reszta, NULL, 16);
    if (strlen(reszta) > 3) {
        f->flags |= ZL_FLAG_EXT;
    }
    const char *d = hash + 1;
    if (*d == 'R') {
        return 0;
    }
    size_t n = strlen(d) / 2;
    f->dlc = (uint8_t)(n > 8 ? 8 : n);
    for (int i = 0; i < f->dlc; i++) {
        unsigned b;
        sscanf(d + 2 * i, "%2x", &b);
        f->data[i] = (uint8_t)b;
    }
    return 1;
}

// Cien "efektywny": porownanie naszej ramki ze stara bajt w bajt, pomijajac tylko okno startu
// (pierwsze 3 s po budzeniu, BMS niegotowy). Od slownika v3 bez bajtow-wyjatkow: HB i 425.B0/B1 maja reguly.
// ODTWORZ_PRZYKLADY=N (zmienna srodowiska): wypisz N pierwszych rozjazdow kazdej ramki.
#define OKNO_STARTU_US 3000000LL
static int64_t s_wake_us = -1;     // poczatek ostatniego budzenia (pierwsza 0x423 po przerwie)
static int64_t s_last423_us = -1;  // czas poprzedniej 0x423 (do wykrycia przerwy)
static uint32_t s_ef_porown[ZL_RAMKI_MAX], s_ef_rozjazd[ZL_RAMKI_MAX], s_ef_bajt[ZL_RAMKI_MAX][8];
static uint32_t s_ef_milczy[ZL_RAMKI_MAX];  // stary nadal, nasz by milczal (brak BMS / nieswieze zrodlo)
// To samo w oknie startu (pierwsze 3 s po budzeniu) - osobno, zeby bylo widac zachowanie przy budzeniu.
static uint32_t s_st_porown[ZL_RAMKI_MAX], s_st_rozjazd[ZL_RAMKI_MAX], s_st_bajt[ZL_RAMKI_MAX][8];
static uint32_t s_st_milczy[ZL_RAMKI_MAX];
static int s_przyklady;
static int s_przyklady_startu;  // ODTWORZ_PRZYKLADY_STARTU=N: N pierwszych rozjazdow w oknie startu
// Pierwsza ramka po budzeniu: kiedy nadalby nasz (pierwszy tick z gotowa ramka), kiedy nadal stary.
static int64_t s_nasz_pierwsza[ZL_RAMKI_MAX], s_stary_pierwsza[ZL_RAMKI_MAX];
static int s_pokaz_start;       // ODTWORZ_START=1: linia na kazde budzenie

static void efektywny_cien(zl_silnik_t *s, const zl_frame_t *f)
{
    if (f->bus != ZL_BUS_AUTO || s_wake_us < 0) {
        return;  // przed pierwszym budzeniem albo nie strona auta
    }
    bool start = f->t_us - s_wake_us < OKNO_STARTU_US;
    uint32_t *porown = start ? s_st_porown : s_ef_porown, *rozjazd = start ? s_st_rozjazd : s_ef_rozjazd;
    uint32_t *milczy = start ? s_st_milczy : s_ef_milczy;
    uint32_t (*bajt)[8] = start ? s_st_bajt : s_ef_bajt;
    int przyklady = start ? s_przyklady_startu : s_przyklady;
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        if (r->zestaw != ZL_ZESTAW_AUTO || r->id != f->id || r->dlc != f->dlc) {
            continue;
        }
        if (s_stary_pierwsza[i] < 0) {
            s_stary_pierwsza[i] = f->t_us;
        }
        if (!zl_silnik_gotowa(s, i, f->t_us)) {
            milczy[i]++;  // nie porownujemy: w aucie nasza ramka by nie wyszla
            return;
        }
        uint8_t nasza[8] = {0};
        zl_silnik_zbuduj(s, i, f->t_us, nasza);
        porown[i]++;
        bool zle = false;
        for (int b = 0; b < r->dlc; b++) {
            if (nasza[b] != f->data[b]) {
                bajt[i][b]++;
                zle = true;
            }
        }
        if (zle) {
            if ((int)rozjazd[i] < przyklady) {
                printf("  rozjazd%s %03X t=%.3f (+%.3f) nasza:", start ? " START" : "", r->id, f->t_us / 1e6,
                       (f->t_us - s_wake_us) / 1e6);
                for (int b = 0; b < r->dlc; b++) {
                    printf(" %02X", nasza[b]);
                }
                printf("  ich:");
                for (int b = 0; b < r->dlc; b++) {
                    printf(" %02X", f->data[b]);
                }
                printf("\n");
            }
            rozjazd[i]++;
        }
        return;
    }
}

// Linia o poprzednim budzeniu: pierwsze ramki naszego (gdyby nadawal) i starego, wzgledem 1. 0x423.
static void pokaz_budzenie(void)
{
    if (!s_pokaz_start || s_wake_us < 0) {
        return;
    }
    printf("budzenie t=%.3f  nasz/stary [s]:", s_wake_us / 1e6);
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        if (r->zestaw != ZL_ZESTAW_AUTO) {
            continue;
        }
        printf(" %03X ", r->id);
        if (s_nasz_pierwsza[i] >= 0) printf("%.2f", (s_nasz_pierwsza[i] - s_wake_us) / 1e6); else printf("-");
        printf("/");
        if (s_stary_pierwsza[i] >= 0) printf("%.2f", (s_stary_pierwsza[i] - s_wake_us) / 1e6); else printf("-");
    }
    printf("\n");
}

static void nowe_budzenie(int64_t t_us)
{
    pokaz_budzenie();
    s_wake_us = t_us;
    for (int i = 0; i < ZL_RAMKI_MAX; i++) {
        s_nasz_pierwsza[i] = s_stary_pierwsza[i] = -1;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uzycie: odtworz nagranie.log [nasz.log]\n");
        return 2;
    }
    FILE *in = fopen(argv[1], "r");
    if (!in) {
        perror(argv[1]);
        return 1;
    }
    FILE *wy = argc > 2 ? fopen(argv[2], "w") : NULL;
    const char *px = getenv("ODTWORZ_PRZYKLADY");
    s_przyklady = px ? atoi(px) : 0;
    const char *pxs = getenv("ODTWORZ_PRZYKLADY_STARTU");
    s_przyklady_startu = pxs ? atoi(pxs) : 0;
    const char *ps = getenv("ODTWORZ_START");
    s_pokaz_start = ps && atoi(ps);
    for (int i = 0; i < ZL_RAMKI_MAX; i++) {
        s_nasz_pierwsza[i] = s_stary_pierwsza[i] = -1;
    }
    const char *nz = getenv("ODTWORZ_NASZ");
    s_tryb_nasz = nz && atoi(nz);
    zl_silnik_t *s = calloc(1, sizeof(*s));
    zl_silnik_init(s, &ZL_SLOWNIK, cb, NULL);
    if (s_tryb_nasz) {
        zl_silnik_nadawanie(s, true, false, false);
    }
    // Jak w aucie w NAGRYWARCE: nie nadajemy, ale liczymy, co bysmy nadali (nasz.log).
    char line[128];
    zl_frame_t f, out[16];
    int64_t nastepny_tick = -1;
    long ramek = 0;
    while (fgets(line, sizeof(line), in)) {
        if (!parsuj(line, &f)) {
            continue;
        }
        ramek++;
        if (nastepny_tick < 0) {
            nastepny_tick = f.t_us;
        }
        while (nastepny_tick <= f.t_us) {
            s_teraz_us = nastepny_tick;
            if (s_tryb_nasz) {
                zl_silnik_tick(s, nastepny_tick, out, 16);
            } else if (wy) {
                zl_silnik_nadawanie(s, true, false, false);
                int n = zl_silnik_tick(s, nastepny_tick, out, 16);
                zl_silnik_nadawanie(s, false, false, false);
                for (int i = 0; i < n; i++) {
                    char l[ZL_LINE_MAX];
                    out[i].bus = (uint8_t)(out[i].bus + 2);
                    size_t k = zl_format_candump(l, sizeof(l), &out[i]);
                    fwrite(l, 1, k, wy);
                }
            } else {
                zl_silnik_tick(s, nastepny_tick, out, 16);
            }
            // Pierwszy tick po budzeniu, w ktorym nasza ramka by wyszla - przez cale budzenie, jak dla starego
            // (faza startu trwa do 5 s; okno 3 s dzieli tylko statystyki porownan).
            if (s_wake_us >= 0 && nastepny_tick >= s_wake_us) {
                for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
                    if (s_nasz_pierwsza[i] < 0 && ZL_SLOWNIK.ramki[i].zestaw == ZL_ZESTAW_AUTO &&
                        zl_silnik_gotowa(s, i, nastepny_tick)) {
                        s_nasz_pierwsza[i] = nastepny_tick;
                    }
                }
            }
            nastepny_tick += 10000;
        }
        // Slad budzenia: pierwsza 0x423 (8 bajtow) po przerwie > 3 s miedzy kolejnymi 0x423.
        if (f.bus == ZL_BUS_AUTO && f.id == 0x423 && f.dlc == 8) {
            if (s_last423_us < 0 || f.t_us - s_last423_us > 3000000) {
                nowe_budzenie(f.t_us);
            }
            s_last423_us = f.t_us;
        }
        efektywny_cien(s, &f);
        s_teraz_us = f.t_us;
        zl_silnik_odbior(s, &f);
    }
    pokaz_budzenie();
    fclose(in);
    if (wy) {
        fclose(wy);
    }

    printf("ramek: %ld (auto %u, bms %u)\n", ramek, s->rx[0], s->rx[1]);
    printf("\nCIEN (nasza ramka vs stary tlumacz):\n");
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        zl_cien_t *c = &s->cien[i];
        if (r->zestaw != ZL_ZESTAW_AUTO || !c->porownania) {
            continue;
        }
        printf("  %03X: %u porownan, cale %.1f%%, bajty:", r->id, c->porownania, 100.0 * c->zgodne / c->porownania);
        for (int b = 0; b < r->dlc; b++) {
            printf(" B%d=%.0f%%", b, 100.0 * c->zgodne_bajt[b] / c->porownania);
        }
        printf("\n        ostatnia nasza:");
        for (int b = 0; b < r->dlc; b++) {
            printf(" %02X", c->nasza[b]);
        }
        printf("  ich:");
        for (int b = 0; b < r->dlc; b++) {
            printf(" %02X", c->ich[b]);
        }
        printf("\n");
    }
    printf("\nCIEN EFEKTYWNY (poza oknem startu %llds, wszystkie bajty; tylko gdy nasza ramka by wyszla):\n",
           (long long)(OKNO_STARTU_US / 1000000));
    uint32_t suma_p = 0, suma_r = 0, suma_m = 0;
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        if (!s_ef_porown[i] && !s_ef_milczy[i]) {
            continue;
        }
        suma_m += s_ef_milczy[i];
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        printf("  %03X: %u porownan, rozjazdow %u (%.3f%%), nasz milczalby %u, zle bajty:", r->id, s_ef_porown[i],
               s_ef_rozjazd[i], s_ef_porown[i] ? 100.0 * s_ef_rozjazd[i] / s_ef_porown[i] : 0.0, s_ef_milczy[i]);
        for (int b = 0; b < r->dlc; b++) {
            printf(" B%d=%u", b, s_ef_bajt[i][b]);
        }
        printf("\n");
        suma_p += s_ef_porown[i];
        suma_r += s_ef_rozjazd[i];
    }
    printf("  RAZEM: %u porownan, %u rozjazdow (%.4f%%), nasz milczalby %u\n", suma_p, suma_r,
           suma_p ? 100.0 * suma_r / suma_p : 0.0, suma_m);

    printf("\nCIEN STARTU (pierwsze %llds po budzeniu; tylko gdy nasza ramka by wyszla):\n",
           (long long)(OKNO_STARTU_US / 1000000));
    uint32_t st_p = 0, st_r = 0, st_m = 0;
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        if (!s_st_porown[i] && !s_st_milczy[i]) {
            continue;
        }
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        printf("  %03X: %u porownan, rozjazdow %u (%.3f%%), nasz milczalby %u, zle bajty:", r->id, s_st_porown[i],
               s_st_rozjazd[i], s_st_porown[i] ? 100.0 * s_st_rozjazd[i] / s_st_porown[i] : 0.0, s_st_milczy[i]);
        for (int b = 0; b < r->dlc; b++) {
            printf(" B%d=%u", b, s_st_bajt[i][b]);
        }
        printf("\n");
        st_p += s_st_porown[i];
        st_r += s_st_rozjazd[i];
        st_m += s_st_milczy[i];
    }
    printf("  RAZEM START: %u porownan, %u rozjazdow (%.4f%%), nasz milczalby %u\n", st_p, st_r,
           st_p ? 100.0 * st_r / st_p : 0.0, st_m);

    printf("\nSYGNALY (ostatnie wartosci):\n");
    for (int i = 0; i < ZL_SLOWNIK.n_sygnalow; i++) {
        const zl_sygnal_t *g = &ZL_SLOWNIK.sygnaly[i];
        if (s->syg[i].t_us < 0) {
            printf("  %-14s brak\n", g->nazwa);
            continue;
        }
        printf("  %-14s %10.3f %-3s (surowe 0x%X)\n", g->nazwa, s->syg[i].wartosc, g->jednostka, s->syg[i].surowe);
    }
    printf("\nnieznane ID od auta:");
    for (int k = 0; k < s->n_nieznane; k++) {
        printf(" %03X(%u)", s->nieznane[k].id, s->nieznane[k].n);
    }
    printf("\nprzeterminowania: %u, diag 79B bez odpowiedzi: %u\n", s->przeterminowane, s->diag_bez_odp);
    free(s);
    return 0;
}
