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

static void cb(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    (void)ctx;
    static const char *const N[] = {"", "BMS_CISZA", "BMS_WROCIL", "KOLIZJA", "PRZETERM", "POZA_ZAKRESEM",
                                    "NIEZNANE_ID", "DIAG_BEZ_ODP", "OBCY_TLUMACZ", "OBCY_373_PUSTE"};
    const char *nazwa = (unsigned)ev < sizeof(N) / sizeof(N[0]) ? N[ev] : "?";
    printf("zdarzenie %s a=%u b=0x%X\n", nazwa, (unsigned)a, (unsigned)b);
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

// Cien "efektywny": porownanie naszej ramki ze stara, pomijajac okno startu (BMS niegotowy)
// i bajty-wyjatki (HB i nierozszyfrowane 425.B0/B1) - tak liczymy, czy slownik jest poprawny.
#define OKNO_STARTU_US 3000000LL
static int64_t s_wake_us = -1;     // poczatek ostatniego budzenia (pierwsza 0x423 po przerwie)
static int64_t s_last423_us = -1;  // czas poprzedniej 0x423 (do wykrycia przerwy)
typedef struct { uint32_t id; uint8_t maska; } wyjatek_t;  // maska: bity bajtow do pominiecia
static const wyjatek_t WYJATKI[] = {
    {0x424, 1 << 6},            // B6 = heartbeat 55/AA (faza nieznana w nasluchu)
    {0x445, 1 << 2},            // B2 = heartbeat
    {0x425, (1 << 0) | (1 << 1)}, // B0/B1 = nierozszyfrowany licznik/stan
};
static uint8_t maska_wyjatku(uint32_t id)
{
    for (size_t i = 0; i < sizeof(WYJATKI) / sizeof(WYJATKI[0]); i++) {
        if (WYJATKI[i].id == id) {
            return WYJATKI[i].maska;
        }
    }
    return 0;
}
static uint32_t s_ef_porown[ZL_RAMKI_MAX], s_ef_rozjazd[ZL_RAMKI_MAX];

static void efektywny_cien(zl_silnik_t *s, const zl_frame_t *f)
{
    if (f->bus != ZL_BUS_AUTO || s_wake_us < 0 || f->t_us - s_wake_us < OKNO_STARTU_US) {
        return;  // poza oknem startu albo nie strona auta
    }
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        if (r->zestaw != ZL_ZESTAW_AUTO || r->id != f->id || r->dlc != f->dlc) {
            continue;
        }
        uint8_t nasza[8] = {0};
        zl_silnik_zbuduj(s, i, f->t_us, nasza);
        uint8_t m = maska_wyjatku(f->id);
        s_ef_porown[i]++;
        for (int b = 0; b < r->dlc; b++) {
            if (!(m & (1 << b)) && nasza[b] != f->data[b]) {
                s_ef_rozjazd[i]++;
                break;
            }
        }
        return;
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
    zl_silnik_t *s = calloc(1, sizeof(*s));
    zl_silnik_init(s, &ZL_SLOWNIK, cb, NULL);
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
            if (wy) {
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
            nastepny_tick += 10000;
        }
        // Slad budzenia: pierwsza 0x423 (8 bajtow) po przerwie > 3 s miedzy kolejnymi 0x423.
        if (f.bus == ZL_BUS_AUTO && f.id == 0x423 && f.dlc == 8) {
            if (s_last423_us < 0 || f.t_us - s_last423_us > 3000000) {
                s_wake_us = f.t_us;
            }
            s_last423_us = f.t_us;
        }
        efektywny_cien(s, &f);
        zl_silnik_odbior(s, &f);
    }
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
    printf("\nCIEN EFEKTYWNY (poza oknem startu %llds, bez bajtow-wyjatkow HB/425.B0-1):\n",
           (long long)(OKNO_STARTU_US / 1000000));
    uint32_t suma_p = 0, suma_r = 0;
    for (int i = 0; i < ZL_SLOWNIK.n_ramek; i++) {
        if (!s_ef_porown[i]) {
            continue;
        }
        const zl_ramka_wy_t *r = &ZL_SLOWNIK.ramki[i];
        printf("  %03X: %u porownan, rozjazdow %u (%.3f%%)\n", r->id, s_ef_porown[i], s_ef_rozjazd[i],
               100.0 * s_ef_rozjazd[i] / s_ef_porown[i]);
        suma_p += s_ef_porown[i];
        suma_r += s_ef_rozjazd[i];
    }
    printf("  RAZEM: %u porownan, %u rozjazdow (%.4f%%)\n", suma_p, suma_r,
           suma_p ? 100.0 * suma_r / suma_p : 0.0);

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
