// Testy diagnostyki nadawania (core/txstat.h) na PC: make -C test test_txstat
#include <stdio.h>
#include <string.h>

#include "txstat.h"

static int failures;
static int checks;

#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            failures++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while (0)

static zl_txstat_t s;

static const zl_txs_id_t *wpis(uint8_t bus, uint32_t id)
{
    for (int i = 0; i < ZL_TXS_MAX_ID; i++) {
        if (s.ids[i].uzyte && s.ids[i].bus == bus && s.ids[i].id == id) {
            return &s.ids[i];
        }
    }
    return NULL;
}

// Zlecenie przyjete przez sterownik (jak tx_locked po udanym twai_node_transmit).
static void zlec(uint8_t bus, uint8_t slot, uint32_t id, int64_t t)
{
    zl_txs_zlec(&s, bus, slot, id, t);
    zl_txs_przyjeta(&s, bus, slot);
}

// Jedno nadanie: zlecenie w t0, potwierdzenie w t1.
static void nadaj(uint8_t bus, uint8_t *slot, uint32_t id, int64_t t0, int64_t t1, bool ok)
{
    zlec(bus, *slot, id, t0);
    zl_txs_koniec(&s, bus, *slot, ok, t1);
    *slot = (uint8_t)((*slot + 1) % ZL_TXS_SLOTY);
}

static void test_sukces_opoznienie_przerwa(void)
{
    zl_txs_init(&s);
    uint8_t slot = 0;
    nadaj(0, &slot, 0x155, 1000, 1300, true);
    nadaj(0, &slot, 0x155, 11000, 11200, true);
    nadaj(0, &slot, 0x155, 31000, 31900, true);
    const zl_txs_id_t *e = wpis(0, 0x155);
    CHECK(e && e->ok == 3);
    CHECK(e && e->opoz_max_us == 900);
    CHECK(e && e->przerwa_max_us == 31900 - 11200);
    CHECK(e && e->utracone == 0 && e->ponowione == 0);
    CHECK(s.kol[0].oczekuje == 0 && s.kol[0].glowa == 3);
}

static void test_blad_przypisany_ramce_w_nadawaniu(void)
{
    zl_txs_init(&s);
    zlec(0, 0, 0x155, 0);
    zlec(0, 1, 0x424, 10);
    // Glowa = 0x155 (FIFO, jeden bufor sprzetowy): bledy ida do niej.
    CHECK(zl_txs_blad(&s, 0, ZL_TXF_ACK, 50) == 0x155);
    CHECK(zl_txs_blad(&s, 0, ZL_TXF_ARB, 60) == 0x155);
    zl_txs_koniec(&s, 0, 0, true, 100);
    // Teraz glowa = 0x424.
    CHECK(zl_txs_blad(&s, 0, ZL_TXF_BIT | ZL_TXF_ARB, 120) == 0x424);
    zl_txs_koniec(&s, 0, 1, true, 200);
    const zl_txs_id_t *a = wpis(0, 0x155), *b = wpis(0, 0x424);
    CHECK(a && a->ponowione == 1 && a->bledy[ZL_TXB_ACK] == 1 && a->bledy[ZL_TXB_ARB] == 1);
    CHECK(b && b->ponowione == 1 && b->bledy[ZL_TXB_BIT] == 1 && b->bledy[ZL_TXB_ARB] == 1);
    // Do rejestru trafiaja bledy elektryczne, sam arbitraz nie.
    zl_txs_blad_t r;
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == 0x155 && r.flagi == ZL_TXF_ACK && r.t_us == 50);
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == 0x424 && r.flagi == (ZL_TXF_BIT | ZL_TXF_ARB));
    CHECK(!zl_txs_pobierz_blad(&s, &r));
}

static void test_blad_odbioru(void)
{
    zl_txs_init(&s);
    CHECK(zl_txs_blad(&s, 1, ZL_TXF_FORM, 5) == ZL_TXS_ODBIOR);
    CHECK(s.bledy_odbioru[1][ZL_TXB_FORM] == 1);
    zl_txs_blad_t r;
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == ZL_TXS_ODBIOR && r.bus == 1);
}

static void test_porazka_i_seria(void)
{
    zl_txs_init(&s);
    uint8_t slot = 0;
    nadaj(1, &slot, 0x373, 0, 10, false);
    nadaj(1, &slot, 0x373, 100, 110, false);
    nadaj(1, &slot, 0x373, 200, 210, false);
    nadaj(1, &slot, 0x373, 300, 310, true);
    nadaj(1, &slot, 0x373, 400, 410, false);
    const zl_txs_id_t *e = wpis(1, 0x373);
    CHECK(e && e->utracone == 4 && e->ok == 1 && e->seria_max == 3 && e->seria == 1);
}

static void test_reset_kolejki(void)
{
    zl_txs_init(&s);
    zlec(0, 0, 0x155, 0);
    zl_txs_koniec(&s, 0, 0, true, 10);
    zlec(0, 1, 0x155, 20);
    zlec(0, 2, 0x425, 25);
    uint32_t id = 0;
    uint8_t nbl = 9;
    zl_txs_blad(&s, 0, ZL_TXF_ACK, 30);
    CHECK(zl_txs_najstarsza(&s, 0, 220, &id, &nbl) == 200 && id == 0x155 && nbl == 1);
    CHECK(zl_txs_reset_kolejki(&s, 0) == 2);
    CHECK(wpis(0, 0x155)->utracone == 1 && wpis(0, 0x425)->utracone == 1);
    CHECK(s.kol[0].oczekuje == 0 && s.kol[0].glowa == 0);
    CHECK(zl_txs_najstarsza(&s, 0, 300, NULL, NULL) == -1);
    // Spoznione on_tx_done po resecie nie psuje licznikow.
    zl_txs_koniec(&s, 0, 2, true, 400);
    CHECK(wpis(0, 0x425)->ok == 0 && s.kol[0].oczekuje == 0);
    // Po resecie kolejka startuje od slotu 0.
    uint8_t slot = 0;
    nadaj(0, &slot, 0x425, 500, 520, true);
    CHECK(wpis(0, 0x425)->ok == 1 && wpis(0, 0x425)->seria == 0);
}

static void test_trzeba_czyscic(void)
{
    zl_txs_init(&s);
    CHECK(!zl_txs_trzeba_czyscic(&s, 0, 1000, 200000, true));   // pusta kolejka: nic, nawet przy cofnieciu
    zlec(0, 0, 0x155, 5000);
    CHECK(!zl_txs_trzeba_czyscic(&s, 0, 100000, 200000, false));  // czeka krotko
    CHECK(zl_txs_trzeba_czyscic(&s, 0, 205000, 200000, false));   // zawieszona
    // Zlecenie PO odczycie czasu przez zadanie trybu (ujemny wiek): cofniecie i tak czysci.
    CHECK(zl_txs_trzeba_czyscic(&s, 0, 1000, 200000, true));
    CHECK(!zl_txs_trzeba_czyscic(&s, 0, 1000, 200000, false));
    CHECK(!zl_txs_trzeba_czyscic(&s, 1, 1000, 200000, true));    // inna magistrala pusta
}

static void test_cofnij_i_odrzuc(void)
{
    zl_txs_init(&s);
    zl_txs_zlec(&s, 0, 0, 0x155, 0);
    // Blad, zanim wiadomo, czy sterownik przyjal ramke: czeka przy slocie (wstepny).
    CHECK(zl_txs_blad(&s, 0, ZL_TXF_FORM, 1) == 0x155);
    CHECK(s.bledy_odbioru[0][ZL_TXB_FORM] == 0 && wpis(0, 0x155)->bledy[ZL_TXB_FORM] == 0);
    // Sterownik odrzucil ramke: ten blad byl bledem odbioru.
    zl_txs_cofnij(&s, 0, 0);
    zl_txs_odrzuc(&s, 0, 0x155);
    CHECK(s.kol[0].oczekuje == 0);
    CHECK(wpis(0, 0x155)->odrzucone == 2);
    CHECK(wpis(0, 0x155)->utracone == 0);
    CHECK(wpis(0, 0x155)->bledy[ZL_TXB_FORM] == 0);
    CHECK(s.bledy_odbioru[0][ZL_TXB_FORM] == 1);
    // ...i wpis rejestru tez: odbior, przypisanie ostateczne
    zl_txs_blad_t r;
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == ZL_TXS_ODBIOR && r.wst_slot == 0 && r.flagi == ZL_TXF_FORM);
}

static void test_blad_przed_przyjeciem_nalezy_do_ramki(void)
{
    // Kolejka pusta: sterownik zaczyna nadawac, zanim twai_node_transmit wroci. Blad w tym oknie
    // nalezy do ramki - po przyjeciu i sukcesie ramka jest "ponowiona".
    zl_txs_init(&s);
    zl_txs_zlec(&s, 0, 0, 0x155, 0);
    zl_txs_blad(&s, 0, ZL_TXF_ACK, 5);
    uint8_t nbl = 0;
    CHECK(zl_txs_najstarsza(&s, 0, 6, NULL, &nbl) == 6 && nbl == 1);
    zl_txs_przyjeta(&s, 0, 0);
    zl_txs_koniec(&s, 0, 0, true, 50);
    const zl_txs_id_t *e = wpis(0, 0x155);
    CHECK(e->ok == 1 && e->ponowione == 1 && e->bledy[ZL_TXB_ACK] == 1);
    CHECK(s.bledy_odbioru[0][ZL_TXB_ACK] == 0);
    zl_txs_blad_t r;
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == 0x155 && r.flagi == ZL_TXF_ACK && r.wst_slot == 0);
}

static void test_wpis_wstepny_odebrany_przed_rozliczeniem(void)
{
    // Zadanie odebralo wpis, zanim slot rozliczono: widac, ze przypisanie jest wstepne (wst_slot != 0),
    // a pozniejsze rozliczenie nie dotyka juz odebranego miejsca w rejestrze.
    zl_txs_init(&s);
    zl_txs_zlec(&s, 0, 3, 0x424, 0);
    s.kol[0].glowa = 3;
    zl_txs_blad(&s, 0, ZL_TXF_BIT, 1);
    zl_txs_blad_t r;
    CHECK(zl_txs_pobierz_blad(&s, &r) && r.id == 0x424 && r.wst_slot == 4);
    zl_txs_blad(&s, 0, ZL_TXF_ARB, 2);  // sam arbitraz: bez wpisu
    zl_txs_cofnij(&s, 0, 3);
    CHECK(!zl_txs_pobierz_blad(&s, &r));
    CHECK(s.bledy_odbioru[0][ZL_TXB_BIT] == 1 && s.bledy_odbioru[0][ZL_TXB_ARB] == 1);
}

static void test_blad_i_koniec_przed_przyjeciem(void)
{
    // Blad i potwierdzenie przyszly, zanim zadanie oznaczylo przyjecie: liczone raz, przy koncu.
    zl_txs_init(&s);
    zl_txs_zlec(&s, 0, 0, 0x155, 0);
    zl_txs_blad(&s, 0, ZL_TXF_BIT, 5);
    zl_txs_koniec(&s, 0, 0, true, 50);
    zl_txs_przyjeta(&s, 0, 0);
    const zl_txs_id_t *e = wpis(0, 0x155);
    CHECK(e->ok == 1 && e->ponowione == 1 && e->bledy[ZL_TXB_BIT] == 1);
    CHECK(s.bledy_odbioru[0][ZL_TXB_BIT] == 0);
}

static void test_blad_wstepny_przy_resecie(void)
{
    zl_txs_init(&s);
    zl_txs_zlec(&s, 1, 0, 0x373, 0);
    zl_txs_blad(&s, 1, ZL_TXF_ACK, 5);
    CHECK(zl_txs_reset_kolejki(&s, 1) == 1);
    const zl_txs_id_t *e = wpis(1, 0x373);
    CHECK(e->utracone == 1 && e->bledy[ZL_TXB_ACK] == 1);
    zl_txs_zlec(&s, 1, 0, 0x373, 10);  // nowy slot 0 bez starych bledow
    CHECK(s.kol[1].wst[0][ZL_TXB_ACK] == 0);
}

static void test_nastepny_do_pokazania(void)
{
    zl_txs_init(&s);
    zl_txs_indeks(&s, 0, 0x100);  // wpis bez ruchu
    uint8_t slot = 0;
    nadaj(0, &slot, 0x155, 0, 10, true);
    nadaj(1, &slot, 0x373, 20, 30, false);
    CHECK(zl_txs_nastepny(&s, 0) == 1);
    CHECK(zl_txs_nastepny(&s, 2) == 2);
    CHECK(zl_txs_nastepny(&s, 3) == ZL_TXS_MAX_ID);
    zl_txstat_t z;
    zl_txs_zrzut(&s, &z);
    CHECK(zl_txs_nastepny(&s, 0) == ZL_TXS_MAX_ID);  // po zrzucie okno puste
}

static void test_tx_done_przed_przyjeciem(void)
{
    // on_tx_done moze przyjsc, zanim twai_node_transmit wroci (zadanie wywlaszczone przez przerwanie).
    zl_txs_init(&s);
    zl_txs_zlec(&s, 0, 0, 0x155, 0);
    zl_txs_koniec(&s, 0, 0, true, 300);
    zl_txs_przyjeta(&s, 0, 0);
    CHECK(wpis(0, 0x155)->ok == 1 && s.kol[0].oczekuje == 0 && s.kol[0].glowa == 1);
    CHECK(zl_txs_najstarsza(&s, 0, 1000, NULL, NULL) == -1);
}

static void test_zrzut_zeruje_okno(void)
{
    zl_txs_init(&s);
    uint8_t slot = 0;
    nadaj(0, &slot, 0x155, 0, 50, true);
    nadaj(0, &slot, 0x155, 100, 150, false);
    zl_txs_blad(&s, 0, ZL_TXF_STUFF, 160);
    zl_txstat_t z;
    zl_txs_zrzut(&s, &z);
    CHECK(z.ids[0].ok == 1 && z.ids[0].utracone == 1 && z.ids[0].opoz_max_us == 50);
    CHECK(z.bledy_odbioru[0][ZL_TXB_STUFF] == 1);
    const zl_txs_id_t *e = wpis(0, 0x155);
    CHECK(e->ok == 0 && e->utracone == 0 && e->opoz_max_us == 0 && e->przerwa_max_us == 0);
    CHECK(s.bledy_odbioru[0][ZL_TXB_STUFF] == 0);
    // Stan ciagly zostaje: przerwa liczona od sukcesu z poprzedniego okna, trwajaca seria przechodzi.
    CHECK(e->ost_ok_us == 50 && e->seria == 1 && e->seria_max == 1);
    nadaj(0, &slot, 0x155, 1000, 1050, true);
    CHECK(e->przerwa_max_us == 1000);
}

static void test_granica_okna_w_trakcie_nadawania(void)
{
    zl_txs_init(&s);
    zlec(0, 0, 0x155, 0);
    zl_txs_blad(&s, 0, ZL_TXF_ARB, 10);
    zl_txs_blad(&s, 0, ZL_TXF_ACK, 20);
    zl_txstat_t z;
    zl_txs_zrzut(&s, &z);  // ramka wciaz w nadawaniu
    CHECK(zl_txs_jest_co_pokazac(&z.ids[0]));  // same bledy tez trafiaja do linii TXID
    CHECK(z.ids[0].bledy[ZL_TXB_ARB] == 1 && z.ids[0].bledy[ZL_TXB_ACK] == 1 && z.ids[0].ok == 0);
    zl_txs_koniec(&s, 0, 0, true, 30);
    zl_txs_zrzut(&s, &z);
    // Nastepne okno: sukces po ponowieniu, bledy nie liczone drugi raz.
    CHECK(z.ids[0].ok == 1 && z.ids[0].ponowione == 1 && z.ids[0].bledy[ZL_TXB_ACK] == 0);
    zl_txs_zrzut(&s, &z);
    CHECK(!zl_txs_jest_co_pokazac(&z.ids[0]));  // puste okno - bez linii
}

static void test_dluga_przerwa_to_nowa_aktywacja(void)
{
    zl_txs_init(&s);
    uint8_t slot = 0;
    nadaj(0, &slot, 0x155, 0, 10, true);
    nadaj(0, &slot, 0x155, ZL_TXS_PRZERWA_US + 100, ZL_TXS_PRZERWA_US + 110, true);
    CHECK(wpis(0, 0x155)->przerwa_max_us == 0);
}

static void test_zawijanie_slotow(void)
{
    zl_txs_init(&s);
    uint8_t slot = 0;
    for (int i = 0; i < 40; i++) {
        nadaj(0, &slot, 0x155 + (uint32_t)(i % 3), i * 100, i * 100 + 5, true);
    }
    CHECK(wpis(0, 0x155)->ok == 14 && wpis(0, 0x156)->ok == 13 && wpis(0, 0x157)->ok == 13);
    CHECK(s.kol[0].glowa == 40 % ZL_TXS_SLOTY && s.kol[0].oczekuje == 0);
}

static void test_pelna_tablica_id(void)
{
    zl_txs_init(&s);
    for (uint32_t i = 0; i < ZL_TXS_MAX_ID; i++) {
        CHECK(zl_txs_indeks(&s, 0, 0x100 + i) == (int)i);
    }
    zlec(0, 0, 0x7FF, 0);
    CHECK(s.bez_miejsca == 1 && s.kol[0].idx[0] == -1);
    // Poza tablica statystyk, ale to nadal blad TEJ ramki (nie odbioru).
    CHECK(zl_txs_blad(&s, 0, ZL_TXF_ACK, 1) == 0x7FF);
    CHECK(s.bledy_odbioru[0][ZL_TXB_ACK] == 0);
    uint32_t id = 0;
    CHECK(zl_txs_najstarsza(&s, 0, 2, &id, NULL) == 2 && id == 0x7FF);
    zl_txs_koniec(&s, 0, 0, true, 5);
    CHECK(s.kol[0].oczekuje == 0);
}

static void test_rejestr_pelny(void)
{
    zl_txs_init(&s);
    for (int i = 0; i < ZL_TXS_REJ + 5; i++) {
        zl_txs_blad(&s, 0, ZL_TXF_BIT, i);
    }
    CHECK(s.rej_zgubione == 5);
    zl_txs_blad_t r;
    int n = 0;
    int64_t pierwszy = -1;
    while (zl_txs_pobierz_blad(&s, &r)) {
        if (pierwszy < 0) pierwszy = r.t_us;
        n++;
    }
    CHECK(n == ZL_TXS_REJ && pierwszy == 0);
}

int main(void)
{
    test_sukces_opoznienie_przerwa();
    test_blad_przypisany_ramce_w_nadawaniu();
    test_blad_odbioru();
    test_porazka_i_seria();
    test_reset_kolejki();
    test_trzeba_czyscic();
    test_cofnij_i_odrzuc();
    test_tx_done_przed_przyjeciem();
    test_blad_przed_przyjeciem_nalezy_do_ramki();
    test_blad_i_koniec_przed_przyjeciem();
    test_wpis_wstepny_odebrany_przed_rozliczeniem();
    test_blad_wstepny_przy_resecie();
    test_nastepny_do_pokazania();
    test_zrzut_zeruje_okno();
    test_granica_okna_w_trakcie_nadawania();
    test_dluga_przerwa_to_nowa_aktywacja();
    test_zawijanie_slotow();
    test_pelna_tablica_id();
    test_rejestr_pelny();
    printf("%d/%d sprawdzeń OK\n", checks - failures, checks);
    return failures ? 1 : 0;
}
