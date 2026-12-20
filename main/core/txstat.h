// Diagnostyka nadawania CAN (fw 0.5.0, pkt A2): statystyki per ID i rejestr bledow magistrali.
//
// Wolane z przerwania TWAI (CONFIG_TWAI_ISR_CACHE_SAFE) - dlatego wszystko jest inline w naglowku,
// jak ring.h, i trafia do IRAM razem z callbackiem. KAZDE wywolanie na ESP musi byc w tej samej sekcji
// krytycznej (przerwanie vs zadania) - struktura nie ma wlasnej synchronizacji; na PC testy wolaja wprost.
//
// Model kolejki: sterownik ESP32-C6 (TWAI v1) ma JEDEN bufor nadawczy i kolejke FIFO, wiec ramka
// w nadawaniu = najstarsza zlecona, jeszcze niepotwierdzona (glowa). Bledy z on_error przypisujemy
// glowie; gdy nic nie czeka, blad dotyczy odbioru (id = ZL_TXS_ODBIOR).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define ZL_TXS_BUSY        2
#define ZL_TXS_SLOTY       16                    // = TX_SLOTS w can_wejscie.c
#define ZL_TXS_MAX_ID      24                    // tyle roznych (magistrala, ID) sledzimy
#define ZL_TXS_REJ         32                    // rejestr bledow (potega dwojki)
#define ZL_TXS_PRZERWA_US  (10 * 1000000LL)      // dluzsza przerwa = nowa aktywacja, nie dziura
#define ZL_TXS_ODBIOR      0xFFFFFFFFu           // blad, gdy nic nie nadawalismy

// Rodzaje bledow (kolejnosc jak w twai_error_flags_t)
enum { ZL_TXB_ARB = 0, ZL_TXB_BIT, ZL_TXB_FORM, ZL_TXB_STUFF, ZL_TXB_ACK, ZL_TXB_N };

#define ZL_TXF_ARB   (1u << ZL_TXB_ARB)
#define ZL_TXF_BIT   (1u << ZL_TXB_BIT)
#define ZL_TXF_FORM  (1u << ZL_TXB_FORM)
#define ZL_TXF_STUFF (1u << ZL_TXB_STUFF)
#define ZL_TXF_ACK   (1u << ZL_TXB_ACK)

typedef struct {
    uint32_t id;
    uint8_t  bus;
    bool     uzyte;
    // liczniki okna (zerowane przy zrzucie co minute)
    uint32_t ok;              // potwierdzone przez sterownik
    uint32_t utracone;        // sterownik zglosil porazke albo ramka przepadla przy restarcie wezla
    uint32_t ponowione;       // potwierdzone, ale po >= 1 bledzie w trakcie nadawania
    uint32_t odrzucone;       // zl_can_tx: kolejka pelna / wezel zajety
    uint32_t bledy[ZL_TXB_N]; // bledy magistrali w trakcie nadawania tej ramki
    uint32_t opoz_max_us;     // zlecenie -> potwierdzenie (kolejka + ponowienia)
    uint32_t przerwa_max_us;  // najdluzszy odstep miedzy kolejnymi sukcesami (<= ZL_TXS_PRZERWA_US)
    uint32_t seria_max;       // najdluzsza seria utraconych z rzedu
    // stan ciagly
    int64_t  ost_ok_us;       // -1 = jeszcze nie bylo
    uint32_t seria;
} zl_txs_id_t;

typedef struct {
    int64_t  t_us;
    uint32_t id;              // ZL_TXS_ODBIOR = nic nie nadawalismy
    uint8_t  bus;
    uint8_t  flagi;           // ZL_TXF_*
    uint8_t  wst_slot;        // 0 = przypisanie pewne; slot+1 = wstepne (ramka jeszcze nieprzyjeta przez sterownik)
} zl_txs_blad_t;

typedef struct {
    int64_t  t_zlec[ZL_TXS_SLOTY];
    uint32_t id[ZL_TXS_SLOTY];       // ID ramki (takze gdy nie ma jej w tablicy statystyk)
    int8_t   idx[ZL_TXS_SLOTY];      // indeks w tablicy ID, -1 = poza tablica
    uint8_t  nbl[ZL_TXS_SLOTY];      // bledy w trakcie nadawania tej ramki (nasycane)
    bool     przyjeta[ZL_TXS_SLOTY]; // sterownik przyjal ramke (twai_node_transmit == ESP_OK)
    uint8_t  wst[ZL_TXS_SLOTY][ZL_TXB_N];  // bledy wstepne: przyszly, gdy ramka byla glowa, ale przed
                                           // potwierdzeniem przyjecia - rozliczane przy przyjeciu/koncu/cofnieciu
    uint8_t  glowa;                  // najstarsza zlecona, niepotwierdzona
    uint8_t  oczekuje;               // ile zleconych czeka na on_tx_done
} zl_txs_kolejka_t;

typedef struct {
    zl_txs_id_t      ids[ZL_TXS_MAX_ID];
    zl_txs_kolejka_t kol[ZL_TXS_BUSY];
    zl_txs_blad_t    rej[ZL_TXS_REJ];
    uint32_t         rej_glowa;      // pisze zl_txs_blad
    uint32_t         rej_ogon;       // pisze zl_txs_pobierz_blad
    uint32_t         rej_zgubione;   // rejestr pelny
    uint32_t         bez_miejsca;    // zlecenia ID spoza tablicy (pelna)
    uint32_t         bledy_odbioru[ZL_TXS_BUSY][ZL_TXB_N];  // okno: bledy, gdy nic nie nadawalismy
} zl_txstat_t;

#define ZL_TXS_INLINE static inline __attribute__((always_inline))

ZL_TXS_INLINE void zl_txs_init(zl_txstat_t *s)
{
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < ZL_TXS_MAX_ID; i++) {
        s->ids[i].ost_ok_us = -1;
    }
}

// Indeks (bus, id) w tablicy; dopisuje nowy, -1 = tablica pelna.
ZL_TXS_INLINE int zl_txs_indeks(zl_txstat_t *s, uint8_t bus, uint32_t id)
{
    for (int i = 0; i < ZL_TXS_MAX_ID; i++) {
        zl_txs_id_t *e = &s->ids[i];
        if (!e->uzyte) {
            e->uzyte = true;
            e->bus = bus;
            e->id = id;
            return i;
        }
        if (e->bus == bus && e->id == id) {
            return i;
        }
    }
    s->bez_miejsca++;
    return -1;
}

// Przed twai_node_transmit: ramka trafi do slotu `slot` (kolejny po ostatnio zleconym). Liczy sie od razu
// do oczekujacych, bo on_tx_done moze przyjsc, zanim twai_node_transmit wroci.
ZL_TXS_INLINE void zl_txs_zlec(zl_txstat_t *s, uint8_t bus, uint8_t slot, uint32_t id, int64_t now_us)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    k->t_zlec[slot] = now_us;
    k->id[slot] = id;
    k->idx[slot] = (int8_t)zl_txs_indeks(s, bus, id);
    k->nbl[slot] = 0;
    k->przyjeta[slot] = false;
    memset(k->wst[slot], 0, sizeof(k->wst[slot]));
    k->oczekuje++;
}

// Bledy wstepne slotu: do ramki (nadawala sie) albo do bledow odbioru (sterownik jej nie przyjal).
// Wpisy rejestru z tego slotu, jeszcze nieodebrane przez zadanie, dostaja ostateczne ID.
ZL_TXS_INLINE void zl_txs__rozlicz_wst(zl_txstat_t *s, uint8_t bus, uint8_t slot, bool do_ramki)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    int i = k->idx[slot];
    bool byly = false;
    for (int b = 0; b < ZL_TXB_N; b++) {
        byly |= k->wst[slot][b] != 0;
    }
    if (!byly) {
        return;  // zwykle: nic wstepnego (przerwanie nie przeszukuje rejestru)
    }
    for (uint32_t r = s->rej_ogon; r != s->rej_glowa; r++) {
        zl_txs_blad_t *w = &s->rej[r & (ZL_TXS_REJ - 1)];
        if (w->bus == bus && w->wst_slot == slot + 1) {
            if (!do_ramki) {
                w->id = ZL_TXS_ODBIOR;
            }
            w->wst_slot = 0;
        }
    }
    for (int b = 0; b < ZL_TXB_N; b++) {
        uint8_t n = k->wst[slot][b];
        if (!n) {
            continue;
        }
        if (!do_ramki) {
            s->bledy_odbioru[bus][b] += n;
            continue;
        }
        k->nbl[slot] = (uint8_t)((k->nbl[slot] + n) > 255 ? 255 : k->nbl[slot] + n);
        if (i >= 0) {
            s->ids[i].bledy[b] += n;
        }
    }
    memset(k->wst[slot], 0, sizeof(k->wst[slot]));
}

// twai_node_transmit przyjal ramke ze slotu: bledy wstepne naleza do niej.
ZL_TXS_INLINE void zl_txs_przyjeta(zl_txstat_t *s, uint8_t bus, uint8_t slot)
{
    s->kol[bus].przyjeta[slot] = true;
    zl_txs__rozlicz_wst(s, bus, slot, true);
}

// Sterownik nie przyjal ramki: cofnij zlecenie, policz odrzucenie; bledy wstepne byly bledami odbioru.
ZL_TXS_INLINE void zl_txs_cofnij(zl_txstat_t *s, uint8_t bus, uint8_t slot)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    if (k->oczekuje) {
        k->oczekuje--;
    }
    zl_txs__rozlicz_wst(s, bus, slot, false);
    int i = k->idx[slot];
    if (i >= 0) {
        s->ids[i].odrzucone++;
    }
}

// Odrzucenie bez zlecenia (wezel w nasluchu/zajety) - tylko licznik ID.
ZL_TXS_INLINE void zl_txs_odrzuc(zl_txstat_t *s, uint8_t bus, uint32_t id)
{
    int i = zl_txs_indeks(s, bus, id);
    if (i >= 0) {
        s->ids[i].odrzucone++;
    }
}

ZL_TXS_INLINE void zl_txs__utrata(zl_txs_id_t *e)
{
    e->utracone++;
    e->seria++;
    if (e->seria > e->seria_max) {
        e->seria_max = e->seria;
    }
}

// on_tx_done (przerwanie): slot potwierdzony (ok albo porazka). true = sukces po >= 1 bledzie (ponowiona).
ZL_TXS_INLINE bool zl_txs_koniec(zl_txstat_t *s, uint8_t bus, uint8_t slot, bool ok, int64_t now_us)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    if (!k->oczekuje) {
        return false;  // po restarcie wezla - nic juz nie czeka
    }
    k->oczekuje--;
    k->glowa = (uint8_t)((slot + 1) % ZL_TXS_SLOTY);
    zl_txs__rozlicz_wst(s, bus, slot, true);  // potwierdzenie przed przyjeciem: ramka na pewno sie nadawala
    bool ponowiona = ok && k->nbl[slot];
    int i = k->idx[slot];
    if (i < 0) {
        return ponowiona;
    }
    zl_txs_id_t *e = &s->ids[i];
    if (!ok) {
        zl_txs__utrata(e);
        return false;
    }
    e->ok++;
    if (ponowiona) {
        e->ponowione++;
    }
    int64_t opoz = now_us - k->t_zlec[slot];
    if (opoz > 0 && (uint64_t)opoz > e->opoz_max_us) {
        e->opoz_max_us = opoz > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)opoz;
    }
    if (e->ost_ok_us >= 0) {
        int64_t przerwa = now_us - e->ost_ok_us;
        if (przerwa > 0 && przerwa <= ZL_TXS_PRZERWA_US && (uint32_t)przerwa > e->przerwa_max_us) {
            e->przerwa_max_us = (uint32_t)przerwa;
        }
    }
    e->ost_ok_us = now_us;
    e->seria = 0;
    return ponowiona;
}

// on_error (przerwanie). Zwraca ID ramki w nadawaniu albo ZL_TXS_ODBIOR.
// Do rejestru trafia kazdy blad poza samym przegranym arbitrazem (ten jest normalny przy ponawianiu).
// Glowa jeszcze niepotwierdzona (kolejka byla pusta, twai_node_transmit nie wrocil): sterownik mogl juz
// zaczac nadawac, wiec blad czeka przy slocie (wst) i rozlicza go przyjecie, koniec albo cofniecie.
// W rejestrze dostaje wstepnie ID tej ramki; cofniecie zmienia je na ZL_TXS_ODBIOR.
ZL_TXS_INLINE uint32_t zl_txs_blad(zl_txstat_t *s, uint8_t bus, uint8_t flagi, int64_t now_us)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    uint32_t id = ZL_TXS_ODBIOR;
    uint8_t wst_slot = 0;
    if (k->oczekuje && !k->przyjeta[k->glowa]) {
        uint8_t g = k->glowa;
        id = k->id[g];
        wst_slot = (uint8_t)(g + 1);
        for (int b = 0; b < ZL_TXB_N; b++) {
            if ((flagi & (1u << b)) && k->wst[g][b] < 255) {
                k->wst[g][b]++;
            }
        }
    } else if (k->oczekuje) {
        uint8_t g = k->glowa;
        id = k->id[g];
        if (k->nbl[g] < 255) {
            k->nbl[g]++;
        }
        int i = k->idx[g];
        if (i >= 0) {
            zl_txs_id_t *e = &s->ids[i];
            for (int b = 0; b < ZL_TXB_N; b++) {
                if (flagi & (1u << b)) {
                    e->bledy[b]++;
                }
            }
        }
    } else {
        for (int b = 0; b < ZL_TXB_N; b++) {
            if (flagi & (1u << b)) {
                s->bledy_odbioru[bus][b]++;
            }
        }
    }
    if (flagi & ~ZL_TXF_ARB) {
        if (s->rej_glowa - s->rej_ogon >= ZL_TXS_REJ) {
            s->rej_zgubione++;
        } else {
            s->rej[s->rej_glowa & (ZL_TXS_REJ - 1)] =
                (zl_txs_blad_t){.t_us = now_us, .id = id, .bus = bus, .flagi = flagi, .wst_slot = wst_slot};
            s->rej_glowa++;
        }
    }
    return id;
}

// Wiek najstarszej czekajacej ramki [us], -1 = nic nie czeka. *id_out = jej ID,
// *nbl_out = bledy w trakcie jej nadawania.
ZL_TXS_INLINE int64_t zl_txs_najstarsza(const zl_txstat_t *s, uint8_t bus, int64_t now_us, uint32_t *id_out,
                                       uint8_t *nbl_out)
{
    const zl_txs_kolejka_t *k = &s->kol[bus];
    if (!k->oczekuje) {
        return -1;
    }
    if (id_out) {
        *id_out = k->id[k->glowa];
    }
    if (nbl_out) {
        uint32_t n = k->nbl[k->glowa];
        for (int b = 0; b < ZL_TXB_N; b++) {
            n += k->wst[k->glowa][b];
        }
        *nbl_out = (uint8_t)(n > 255 ? 255 : n);
    }
    return now_us - k->t_zlec[k->glowa];
}

// Czy czyscic kolejke magistrali (restart wezla): cos czeka i albo cofnieto zgode, albo najstarsza ramka
// czeka >= prog_us. Przy cofnieciu wiek nie gra roli - ramka zlecona po odczycie `now_us` (ujemny wiek)
// tez musi zniknac, bo bit anulowania jest jednorazowy.
ZL_TXS_INLINE bool zl_txs_trzeba_czyscic(const zl_txstat_t *s, uint8_t bus, int64_t now_us, int64_t prog_us,
                                        bool cofnieta)
{
    const zl_txs_kolejka_t *k = &s->kol[bus];
    if (!k->oczekuje) {
        return false;
    }
    return cofnieta || now_us - k->t_zlec[k->glowa] >= prog_us;
}

// Wezel usuniety/odtworzony: wszystko, co czekalo, przepadlo. Kolejka startuje od slotu 0.
// Zwraca liczbe utraconych ramek.
ZL_TXS_INLINE uint32_t zl_txs_reset_kolejki(zl_txstat_t *s, uint8_t bus)
{
    zl_txs_kolejka_t *k = &s->kol[bus];
    uint32_t n = k->oczekuje;
    uint8_t g = k->glowa;
    for (uint32_t j = 0; j < n; j++) {
        uint8_t slot = (uint8_t)((g + j) % ZL_TXS_SLOTY);
        zl_txs__rozlicz_wst(s, bus, slot, true);
        int i = k->idx[slot];
        if (i >= 0) {
            zl_txs__utrata(&s->ids[i]);
        }
    }
    k->oczekuje = 0;
    k->glowa = 0;
    return n;
}

// Zadanie: kopia liczb okna do *out i wyzerowanie okna w *s (stan ciagly zostaje).
// Na ESP wolac w sekcji krytycznej (memcpy ~2 KB - krotko).
ZL_TXS_INLINE void zl_txs_zrzut(zl_txstat_t *s, zl_txstat_t *out)
{
    memcpy(out, s, sizeof(*s));
    for (int i = 0; i < ZL_TXS_MAX_ID; i++) {
        zl_txs_id_t *e = &s->ids[i];
        e->ok = e->utracone = e->ponowione = e->odrzucone = 0;
        memset(e->bledy, 0, sizeof(e->bledy));
        e->opoz_max_us = e->przerwa_max_us = 0;
        e->seria_max = e->seria;  // trwajaca seria przechodzi do nowego okna
    }
    memset(s->bledy_odbioru, 0, sizeof(s->bledy_odbioru));
}

// Czy wpis okna ma cos do pokazania (takze same bledy ramki, ktora na granicy okna jeszcze sie nadaje).
ZL_TXS_INLINE bool zl_txs_jest_co_pokazac(const zl_txs_id_t *e)
{
    if (!e->uzyte) {
        return false;
    }
    for (int b = 0; b < ZL_TXB_N; b++) {
        if (e->bledy[b]) {
            return true;
        }
    }
    return e->ok || e->utracone || e->odrzucone || e->ponowione;
}

// Pierwszy indeks >= od w tablicy okna, ktory ma cos do pokazania; ZL_TXS_MAX_ID = koniec.
ZL_TXS_INLINE int zl_txs_nastepny(const zl_txstat_t *z, int od)
{
    for (int i = od < 0 ? 0 : od; i < ZL_TXS_MAX_ID; i++) {
        if (zl_txs_jest_co_pokazac(&z->ids[i])) {
            return i;
        }
    }
    return ZL_TXS_MAX_ID;
}

// Zadanie: kolejny wpis z rejestru bledow. false = pusty.
ZL_TXS_INLINE bool zl_txs_pobierz_blad(zl_txstat_t *s, zl_txs_blad_t *out)
{
    if (s->rej_ogon == s->rej_glowa) {
        return false;
    }
    *out = s->rej[s->rej_ogon & (ZL_TXS_REJ - 1)];
    s->rej_ogon++;
    return true;
}
