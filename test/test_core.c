// Testy logiki rejestratora na PC: make -C test
#include <stdio.h>
#include <string.h>

#include "budzenie.h"
#include "diody.h"
#include "format.h"
#include "konfig.h"
#include "ring.h"
#include "sesja.h"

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

#define CHECK_STR(got, want)                                                 \
    do {                                                                     \
        checks++;                                                            \
        if (strcmp((got), (want))) {                                         \
            failures++;                                                      \
            printf("FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__,     \
                   (got), (want));                                           \
        }                                                                    \
    } while (0)

static zl_frame_t fr(uint8_t bus, uint32_t id, int64_t t_us)
{
    zl_frame_t f = {.t_us = t_us, .id = id, .bus = bus, .dlc = 0};
    return f;
}

static void test_format(void)
{
    char line[ZL_LINE_MAX];
    zl_frame_t f = {.t_us = 12345678901LL, .id = 0x423, .bus = ZL_BUS_AUTO, .dlc = 8,
                    .data = {0x07, 0x1E, 0x00, 0x05, 0xB2, 0xA0, 0xB2, 0xBF}};
    size_t n = zl_format_candump(line, sizeof(line), &f);
    line[n] = '\0';
    CHECK_STR(line, "(12345.678901) can0 423#071E0005B2A0B2BF\n");

    zl_frame_t e = {.t_us = 5, .id = 0x18DADBF1, .bus = ZL_BUS_BMS, .dlc = 3,
                    .flags = ZL_FLAG_EXT, .data = {0x22, 0xF1, 0x87}};
    n = zl_format_candump(line, sizeof(line), &e);
    line[n] = '\0';
    CHECK_STR(line, "(0.000005) can1 18DADBF1#22F187\n");

    zl_frame_t r = {.t_us = 1000000, .id = 0x7BB, .bus = ZL_BUS_AUTO, .dlc = 4, .flags = ZL_FLAG_RTR};
    n = zl_format_candump(line, sizeof(line), &r);
    line[n] = '\0';
    CHECK_STR(line, "(1.000000) can0 7BB#R4\n");

    zl_frame_t z = {.t_us = 0, .id = 0x0F8, .bus = ZL_BUS_BMS, .dlc = 0};
    n = zl_format_candump(line, sizeof(line), &z);
    line[n] = '\0';
    CHECK_STR(line, "(0.000000) can1 0F8#\n");

    // Najdłuższa możliwa linia mieści się w ZL_LINE_MAX.
    zl_frame_t big = {.t_us = INT64_MAX, .id = 0x1FFFFFFF, .bus = 1, .dlc = 15, .flags = ZL_FLAG_EXT};
    n = zl_format_candump(line, sizeof(line), &big);
    CHECK(n > 0 && n < ZL_LINE_MAX);
    CHECK(zl_format_candump(line, ZL_LINE_MAX - 1, &f) == 0);

    zl_frame_t tx = {.t_us = 12345912, .id = 0x155, .bus = ZL_BUS_TX_AUTO, .dlc = 8,
                     .data = {0x78, 0x07, 0xF8, 0x00, 0x57, 0x08, 0, 0}};
    n = zl_format_candump(line, sizeof(line), &tx);
    line[n] = '\0';
    CHECK_STR(line, "(12.345912) tx0 155#7807F80057080000\n");
    zl_frame_t tx1 = {.t_us = 1, .id = 0x18DADBF1, .bus = ZL_BUS_TX_BMS, .dlc = 3, .flags = ZL_FLAG_EXT,
                      .data = {0x03, 0x22, 0x92}};
    n = zl_format_candump(line, sizeof(line), &tx1);
    line[n] = '\0';
    CHECK_STR(line, "(0.000001) tx1 18DADBF1#032292\n");
}

static void test_ring(void)
{
    zl_frame_t storage[4];
    zl_ring_t r;
    zl_ring_init(&r, storage, 4);
    CHECK(zl_ring_peek(&r) == NULL);
    for (int i = 0; i < 4; i++) {
        zl_frame_t f = fr(0, (uint32_t)i, i);
        CHECK(zl_ring_push(&r, &f));
    }
    zl_frame_t extra = fr(0, 99, 99);
    CHECK(!zl_ring_push(&r, &extra));
    CHECK(r.dropped == 1);
    CHECK(r.peak == 4);
    CHECK(zl_ring_count(&r) == 4);
    for (int i = 0; i < 4; i++) {
        const zl_frame_t *p = zl_ring_peek(&r);
        CHECK(p && p->id == (uint32_t)i);
        zl_ring_pop(&r);
    }
    CHECK(zl_ring_peek(&r) == NULL);
    // Przewinięcie licznika: indeksy rosną dalej, maska trzyma pozycję.
    for (int i = 0; i < 10; i++) {
        zl_frame_t f = fr(0, (uint32_t)(100 + i), i);
        CHECK(zl_ring_push(&r, &f));
        CHECK(zl_ring_peek(&r)->id == (uint32_t)(100 + i));
        zl_ring_pop(&r);
    }
}

static void test_session(void)
{
    zl_sess_t s;
    zl_sess_init(&s, 30, 1);
    const int64_t S = 1000000;

    CHECK(zl_sess_activity(&s, 1 * S) == ZL_SESS_OPEN);
    CHECK(zl_sess_activity(&s, 2 * S) == ZL_SESS_NONE);
    CHECK(zl_sess_tick(&s, 31 * S) == ZL_SESS_NONE);
    CHECK(zl_sess_tick(&s, 32 * S) == ZL_SESS_CLOSE);
    CHECK(!s.active);
    CHECK(zl_sess_tick(&s, 100 * S) == ZL_SESS_NONE);

    // KL15 trzyma sesję mimo ciszy na magistralach.
    CHECK(zl_sess_kl15(&s, true, 200 * S) == ZL_SESS_OPEN);
    CHECK(zl_sess_tick(&s, 500 * S) == ZL_SESS_NONE);
    CHECK(zl_sess_kl15(&s, false, 600 * S) == ZL_SESS_NONE);
    CHECK(zl_sess_tick(&s, 629 * S) == ZL_SESS_NONE);
    CHECK(zl_sess_tick(&s, 630 * S) == ZL_SESS_CLOSE);

    // Rotacja co 1 MB.
    CHECK(zl_sess_activity(&s, 700 * S) == ZL_SESS_OPEN);
    CHECK(zl_sess_written(&s, 1024 * 1024 - 1) == ZL_SESS_NONE);
    CHECK(zl_sess_written(&s, 1) == ZL_SESS_ROTATE);
    CHECK(zl_sess_written(&s, 10) == ZL_SESS_NONE);
}

static zl_wake_ev_t feed(zl_wake_t *w, uint8_t bus, uint32_t id, int64_t t)
{
    zl_frame_t f = fr(bus, id, t);
    f.dlc = 8;
    return zl_wake_frame(w, &f);
}

// 0x423 co 100 ms w [od, do] (auto budzi bez przerwy)
static void feed423(zl_wake_t *w, int64_t od_ms, int64_t do_ms)
{
    for (int64_t t = od_ms; t <= do_ms; t += 100) {
        feed(w, ZL_BUS_AUTO, 0x423, t * 1000);
    }
}

static void test_sesja_ponowienie(void)
{
    // Start bez karty: numer z karty dokladnie raz, potem nieudane proby nie zmieniaja numeru sesji.
    CHECK(zl_sess_ponowienie(false, false) == ZL_PONOW_NOWY_NUMER);
    CHECK(zl_sess_ponowienie(true, false) == ZL_PONOW_TA_SAMA);     // proba nie utworzyla pliku
    CHECK(zl_sess_ponowienie(true, true) == ZL_PONOW_NOWA_CZESC);   // czesc ma plik: nastepna czesc
    CHECK(zl_sess_ponowienie(false, true) == ZL_PONOW_NOWY_NUMER);
}

static void test_wake_ok(void)
{
    zl_wake_t w;
    zl_wake_init(&w, 5000);
    const int64_t MS = 1000;

    CHECK(feed(&w, ZL_BUS_AUTO, 0x423, 1000 * MS) == ZL_WAKE_START);
    CHECK(feed(&w, ZL_BUS_AUTO, 0x423, 1100 * MS) == ZL_WAKE_NONE);
    CHECK(feed(&w, ZL_BUS_BMS, 0x373, 1640 * MS) == ZL_WAKE_NONE);
    CHECK(feed(&w, ZL_BUS_BMS, 0x0F8, 1812 * MS) == ZL_WAKE_NONE);
    CHECK(feed(&w, ZL_BUS_AUTO, 0x155, 1900 * MS) == ZL_WAKE_NONE);
    // 0x0F8 na stronie auta nie liczy się jako LBC.
    CHECK(w.dt_lbc_us == 812 * MS);
    for (int64_t t = 1200; t < 6000; t += 100) {
        feed(&w, ZL_BUS_AUTO, 0x423, t * MS);
    }
    CHECK(zl_wake_tick(&w, 5999 * MS) == ZL_WAKE_NONE);  // termin = start 1000 + 5000
    CHECK(zl_wake_tick(&w, 6000 * MS) == ZL_WAKE_OK);
    CHECK(!w.alarm);

    char d[96];
    zl_wake_describe(&w, d, sizeof(d));
    CHECK_STR(d, "lbc=812ms tlum_bms=640ms auto_bat=900ms");

    CHECK(zl_wake_tick(&w, 7000 * MS) == ZL_WAKE_NONE);
    CHECK(zl_wake_tick(&w, 8900 * MS) == ZL_WAKE_SLEEP);
    CHECK(!w.awake);
    CHECK(w.attempts == 1 && w.fails == 0);
}

static void test_wake_fail_then_late(void)
{
    zl_wake_t w;
    zl_wake_init(&w, 5000);
    const int64_t MS = 1000;

    zl_frame_t lbc_on_auto = fr(ZL_BUS_AUTO, 0x0F8, 0);
    lbc_on_auto.dlc = 8;
    CHECK(feed(&w, ZL_BUS_AUTO, 0x423, 0) == ZL_WAKE_START);
    for (int64_t t = 100; t <= 5000; t += 100) {
        feed(&w, ZL_BUS_AUTO, 0x423, t * MS);
        lbc_on_auto.t_us = t * MS;
        zl_wake_frame(&w, &lbc_on_auto);
    }
    CHECK(zl_wake_tick(&w, 5000 * MS) == ZL_WAKE_FAIL);
    CHECK(w.alarm && w.fails == 1);

    char d[96];
    zl_wake_describe(&w, d, sizeof(d));
    CHECK_STR(d, "lbc=brak tlum_bms=brak auto_bat=brak");

    CHECK(feed(&w, ZL_BUS_BMS, 0x0F8, 9000 * MS) == ZL_WAKE_LATE);
    CHECK(!w.alarm);
    CHECK(w.dt_lbc_us == 9000 * MS);
}

static void test_wake_alarm_persists_until_success(void)
{
    zl_wake_t w;
    zl_wake_init(&w, 5000);
    const int64_t MS = 1000;

    feed(&w, ZL_BUS_AUTO, 0x423, 0);
    CHECK(zl_wake_tick(&w, 5000 * MS) == ZL_WAKE_FAIL);
    CHECK(zl_wake_tick(&w, 8000 * MS) == ZL_WAKE_SLEEP);
    CHECK(w.alarm);  // auto zasnęło, alarm zostaje

    CHECK(feed(&w, ZL_BUS_AUTO, 0x423, 60000 * MS) == ZL_WAKE_START);
    CHECK(w.alarm);
    CHECK(w.dt_lbc_us == -1);
    feed(&w, ZL_BUS_BMS, 0x0F8, 60500 * MS);
    for (int64_t t = 60100; t <= 65000; t += 100) {
        feed(&w, ZL_BUS_AUTO, 0x423, t * MS);
    }
    CHECK(zl_wake_tick(&w, 65000 * MS) == ZL_WAKE_OK);
    CHECK(!w.alarm);
    CHECK(w.attempts == 2 && w.fails == 1);
}

static void test_leds(void)
{
    CHECK(zl_led_on(ZL_LED_IDLE, 0) && !zl_led_on(ZL_LED_IDLE, 100) && zl_led_on(ZL_LED_IDLE, 3010));
    CHECK(zl_led_on(ZL_LED_REC, 50) && !zl_led_on(ZL_LED_REC, 200));
    // 2 błyski: 0-150, 300-450, potem cisza do 2000.
    CHECK(zl_led_on(ZL_LED_BLINK2, 10) && !zl_led_on(ZL_LED_BLINK2, 200) &&
          zl_led_on(ZL_LED_BLINK2, 310) && !zl_led_on(ZL_LED_BLINK2, 610) &&
          !zl_led_on(ZL_LED_BLINK2, 1900) && zl_led_on(ZL_LED_BLINK2, 2010));
    CHECK(zl_led_on(ZL_LED_BLINK3, 610) && !zl_led_on(ZL_LED_BLINK3, 910));

    zl_led_state_t s = {.sd_ok = true};
    CHECK(zl_led_green(&s) == ZL_LED_IDLE && zl_led_red(&s) == ZL_LED_OFF);
    s.session_active = true;
    CHECK(zl_led_green(&s) == ZL_LED_REC);
    s.wake_alarm = true;
    CHECK(zl_led_red(&s) == ZL_LED_BLINK3);
    s.sd_full = true;
    CHECK(zl_led_red(&s) == ZL_LED_BLINK2);
    s.relay_fault = true;
    CHECK(zl_led_red(&s) == ZL_LED_ON);
    s.tryb_czeka = true;
    CHECK(zl_led_green(&s) == ZL_LED_FAST);
    zl_led_state_t nosd = {0};
    CHECK(zl_led_green(&nosd) == ZL_LED_OFF && zl_led_red(&nosd) == ZL_LED_BLINK2);
}

static void test_config(void)
{
    zl_config_t c;
    zl_cfg_defaults(&c);
    CHECK(c.cisza_s == 30 && c.max_mb == 64 && c.alarm_s == 3 && !c.biurko);
    CHECK(c.bitrate_auto == 500000 && c.bitrate_bms == 500000);
    CHECK_STR(c.ntp, "pool.ntp.org");

    CHECK(zl_cfg_line(&c, "") == 0);
    CHECK(zl_cfg_line(&c, "   # komentarz") == 0);
    CHECK(zl_cfg_line(&c, "wifi_ssid = Moja Siec ") == 0);
    CHECK_STR(c.wifi_ssid, "Moja Siec");
    CHECK(zl_cfg_line(&c, "wifi_haslo=a=b c") == 0);
    CHECK_STR(c.wifi_pass, "a=b c");
    CHECK(zl_cfg_line(&c, "cisza_s = 45\r") == 0);
    CHECK(c.cisza_s == 45);
    CHECK(zl_cfg_line(&c, "cisza_s = 2") == -1);
    CHECK(zl_cfg_line(&c, "cisza_s = 10x") == -1);
    CHECK(c.cisza_s == 45);
    CHECK(zl_cfg_line(&c, "biurko = tak") == 0 && c.biurko);
    CHECK(zl_cfg_line(&c, "biurko = moze") == -1);
    CHECK(zl_cfg_line(&c, "nieznany = 1") == 1);
    CHECK(zl_cfg_line(&c, "bez znaku rownosci") == -1);
    CHECK(zl_cfg_line(&c, "wifi_ssid = 123456789012345678901234567890123") == -1);

    zl_cfg_defaults(&c);
    CHECK(c.wersja == 0 && c.wifi_po_usnieciu_min == 5 && c.uds_okres_ms == 200 && c.bms_cisza_ms == 500);
    CHECK(c.max_regen_kw == 50 && c.max_rozlad_kw == 150 && !c.uds_bms && !c.bez_nadawania);
    CHECK(c.budz_bms);    // domyslnie budzimy BMS sami (glowny scenariusz: martwy stary tlumacz)
    CHECK(c.budz_ustap);  // ...ale ustepujemy staremu, gdy nadaje wazne 0x373
    CHECK_STR(c.ap_ssid, "Zoe-tlumacz");
    CHECK(zl_cfg_line(&c, "wersja = 7") == 0 && c.wersja == 7);
    CHECK(zl_cfg_line(&c, "ip = 192.168.0.190") == 0);
    CHECK_STR(c.ip, "192.168.0.190");
    CHECK(zl_cfg_line(&c, "ip = 192.168.100.1900") == -1);  // 16 znakow = za dlugie
    CHECK(zl_cfg_line(&c, "ap_haslo = krotkie") == -1);
    CHECK(zl_cfg_line(&c, "ap_haslo = osiemzna") == 0);
    CHECK(zl_cfg_line(&c, "ap_haslo = 123456789012345678901234567890123456789012345678901234567890123") == 0);   // 63
    CHECK(zl_cfg_line(&c, "ap_haslo = 1234567890123456789012345678901234567890123456789012345678901234") == -1);  // 64
    CHECK(strlen(c.ap_haslo) == 63);
    CHECK(zl_cfg_line(&c, "uds_bms = 1") == 0 && c.uds_bms);
    CHECK(zl_cfg_line(&c, "budz_bms = tak") == 0 && c.budz_bms);
    CHECK(zl_cfg_line(&c, "budz_ustap = 0") == 0 && !c.budz_ustap);
    CHECK(zl_cfg_line(&c, "bez_nadawania = 1") == 0 && c.bez_nadawania);
    CHECK(zl_cfg_line(&c, "bms_cisza_ms = 50") == -1);
    CHECK(zl_cfg_line(&c, "bms_cisza_ms = 800") == 0 && c.bms_cisza_ms == 800);
    CHECK(zl_cfg_line(&c, "max_regen_kw = 35") == 0 && c.max_regen_kw == 35);
    CHECK(zl_cfg_line(&c, "max_rozlad_kw = 300") == -1);
    CHECK(zl_cfg_line(&c, "wifi_po_usnieciu_min = 0") == 0 && c.wifi_po_usnieciu_min == 0);
    CHECK(zl_cfg_line(&c, "uds_okres_ms = 100") == 0 && c.uds_okres_ms == 100);
    CHECK(zl_cfg_line(&c, "wifi2_ssid = Telefon") == 0);
    CHECK_STR(c.wifi2_ssid, "Telefon");

    // Wzor zapisywany na karte musi przechodzic przez wlasny parser co do linii (0 = ok, 1 = nieznany klucz!)
    zl_cfg_defaults(&c);
    const char *p = ZL_CFG_WZOR;
    int linia = 0;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char buf[256];
        memcpy(buf, p, n);
        buf[n] = '\0';
        linia++;
        int r = zl_cfg_line(&c, buf);
        if (r != 0) {
            printf("WZOR linia %d: '%s' -> %d\n", linia, buf, r);
        }
        CHECK(r == 0);
        p = e ? e + 1 : p + n;
    }
    CHECK(c.wersja == 1 && c.uds_okres_ms == 200 && !c.biurko);
    CHECK_STR(c.ip, "192.168.0.190");
    // fw 0.4.0: prog alarmu 3 s, sterowanie PUSZKA, radio 10 min po pobieraniu - we wzorze i domyslnie
    CHECK(c.alarm_s == 3 && !c.sterowanie_automat && c.wifi_po_pobraniu_min == 10);
    zl_cfg_defaults(&c);
    CHECK(c.alarm_s == 3 && !c.sterowanie_automat && c.wifi_po_pobraniu_min == 10);
    CHECK(zl_cfg_line(&c, "sterowanie = automat") == 0 && c.sterowanie_automat);
    CHECK(zl_cfg_line(&c, "sterowanie = puszka") == 0 && !c.sterowanie_automat);
    CHECK(zl_cfg_line(&c, "sterowanie = auto") == -1 && !c.sterowanie_automat);
    CHECK(zl_cfg_line(&c, "wifi_po_pobraniu_min = 0") == 0 && c.wifi_po_pobraniu_min == 0);
    CHECK(zl_cfg_line(&c, "wifi_po_pobraniu_min = 1441") == -1);
    CHECK(zl_cfg_line(&c, "alarm_s = 0") == -1 && zl_cfg_line(&c, "alarm_s = 121") == -1);
}

// /api/ustaw: podmiana jednej linii cfg z telefonu
static void test_cfg_podmien(void)
{
    char wy[256];
    CHECK(zl_cfg_podmien("wersja = 4\nalarm_s = 5\n# alarm_s = 9\nsterowanie = puszka\n", "alarm_s", "3", wy, sizeof(wy)));
    CHECK_STR(wy, "wersja = 4\nalarm_s = 3\n# alarm_s = 9\nsterowanie = puszka\n");
    // kazda linia z kluczem (ostatnia wygrywa w parserze), spacje/taby wokol klucza, CRLF
    CHECK(zl_cfg_podmien("  alarm_s\t= 5\r\nx = 1\nalarm_s=7", "alarm_s", "4", wy, sizeof(wy)));
    CHECK_STR(wy, "alarm_s = 4\nx = 1\nalarm_s = 4");
    // klucz bedacy przedrostkiem innego nie lapie (alarm_s vs alarm_sx)
    CHECK(zl_cfg_podmien("alarm_sx = 1\n", "alarm_s", "3", wy, sizeof(wy)));
    CHECK_STR(wy, "alarm_sx = 1\nalarm_s = 3\n");
    // brak linii: dopisana na koncu (takze po tekscie bez koncowego \n i po pustym)
    CHECK(zl_cfg_podmien("wersja = 2", "sterowanie", "automat", wy, sizeof(wy)));
    CHECK_STR(wy, "wersja = 2\nsterowanie = automat\n");
    CHECK(zl_cfg_podmien("", "sterowanie", "automat", wy, sizeof(wy)));
    CHECK_STR(wy, "sterowanie = automat\n");
    // wstrzykniecie linii albo zly klucz: odmowa
    CHECK(!zl_cfg_podmien("a = 1\n", "alarm_s", "3\nhttp_haslo = x", wy, sizeof(wy)));
    CHECK(!zl_cfg_podmien("a = 1\n", "alarm_s", "3\r", wy, sizeof(wy)));
    CHECK(!zl_cfg_podmien("a = 1\n", "alarm s", "3", wy, sizeof(wy)));
    CHECK(!zl_cfg_podmien("a = 1\n", "a=b", "3", wy, sizeof(wy)));
    CHECK(!zl_cfg_podmien("a = 1\n", "", "3", wy, sizeof(wy)));
    // za maly bufor: false, bez przepelnienia
    char maly[12];
    CHECK(!zl_cfg_podmien("wersja = 2\n", "sterowanie", "automat", maly, sizeof(maly)));
    CHECK(zl_cfg_podmien("ab\n", "x", "1", maly, sizeof(maly)));
    CHECK_STR(maly, "ab\nx = 1\n");
}

static void test_parsuj_u32(void)
{
    uint32_t v = 77;
    CHECK(zl_parsuj_u32("0", 0, 10, &v) && v == 0);
    CHECK(zl_parsuj_u32("4194304", 1, 4194304, &v) && v == 4194304);
    CHECK(!zl_parsuj_u32("4194305", 1, 4194304, &v) && v == 4194304);
    CHECK(!zl_parsuj_u32("0", 1, 10, &v));
    CHECK(zl_parsuj_u32("4294967295", 0, 4294967295u, &v) && v == 4294967295u);
    CHECK(!zl_parsuj_u32("4294967296", 0, 4294967295u, &v));
    CHECK(!zl_parsuj_u32("99999999999999999999999", 0, 4294967295u, &v));
    CHECK(!zl_parsuj_u32("", 0, 10, &v) && !zl_parsuj_u32("-1", 0, 10, &v) && !zl_parsuj_u32("1 ", 0, 10, &v));
    CHECK(!zl_parsuj_u32("+1", 0, 10, &v) && !zl_parsuj_u32("0x1", 0, 10, &v) && !zl_parsuj_u32(NULL, 0, 10, &v));
}

// Radio po pobieraniu: 10 min od ostatniego; znacznik nowszy niz zegar petli = trwa (bez zawiniecia u32).
static void test_radio_po_pobraniu(void)
{
    CHECK(!zl_radio_po_pobraniu(0, 1000, 10));        // nigdy nie pobierano
    CHECK(!zl_radio_po_pobraniu(500, 1000, 0));       // wylaczone w cfg
    CHECK(zl_radio_po_pobraniu(500, 1000, 10));       // 500 s temu < 600 s
    CHECK(zl_radio_po_pobraniu(401, 1000, 10));
    CHECK(!zl_radio_po_pobraniu(400, 1000, 10));      // rowno 10 min
    CHECK(zl_radio_po_pobraniu(1000, 1000, 10));
    CHECK(zl_radio_po_pobraniu(602, 601, 10));        // Astra: HTTP zapisal pozniej niz zegar io_task
    CHECK(zl_radio_po_pobraniu(UINT32_MAX, 5, 1));
}

// "Bateria milczy" (wejscie w NASZ bez czekania na sen): tylko w biezacym budzeniu, po terminie, bez 0x0F8.
static void test_wake_bateria_milczy(void)
{
    const int64_t MS = 1000;
    zl_wake_t w;
    zl_wake_init(&w, 3000);
    CHECK(!zl_wake_bateria_milczy(&w, 0));
    feed423(&w, 1000, 3990);
    CHECK(zl_wake_tick(&w, 3999 * MS) == ZL_WAKE_NONE);
    CHECK(!zl_wake_bateria_milczy(&w, 3999 * MS));       // przed terminem
    feed423(&w, 4000, 4000);
    CHECK(zl_wake_tick(&w, 4000 * MS) == ZL_WAKE_FAIL);
    CHECK(zl_wake_bateria_milczy(&w, 4000 * MS));
    feed(&w, ZL_BUS_AUTO, 0x423, 4100 * MS);
    CHECK(zl_wake_bateria_milczy(&w, 4100 * MS));        // trwa, dopoki 0x0F8 nie przyjdzie
    CHECK(feed(&w, ZL_BUS_BMS, 0x0F8, 4200 * MS) == ZL_WAKE_LATE);
    CHECK(!zl_wake_bateria_milczy(&w, 4200 * MS));
    // nowe budzenie po snie: alarm z poprzedniego trzyma sie (w.alarm), ale milczenie liczy sie od nowa
    feed(&w, ZL_BUS_AUTO, 0x423, 4300 * MS);
    CHECK(zl_wake_tick(&w, 7400 * MS) == ZL_WAKE_SLEEP);
    CHECK(!zl_wake_bateria_milczy(&w, 7400 * MS));
    zl_wake_tick(&w, 9000 * MS);
    feed423(&w, 10000, 12000);
    CHECK(!zl_wake_bateria_milczy(&w, 10000 * MS));
    CHECK(zl_wake_tick(&w, 12000 * MS) == ZL_WAKE_NONE);
    CHECK(!zl_wake_bateria_milczy(&w, 12000 * MS));      // w terminie, mimo w.alarm z poprzedniego
    feed423(&w, 12100, 13000);
    CHECK(zl_wake_tick(&w, 13000 * MS) == ZL_WAKE_FAIL);
    CHECK(zl_wake_bateria_milczy(&w, 13000 * MS));
    // 0x423 ustaje: po 1 s milczenie gasnie, zanim auto zostanie uznane za spiace (3 s)
    CHECK(zl_wake_bateria_milczy(&w, 13999 * MS));
    CHECK(!zl_wake_bateria_milczy(&w, 14000 * MS));
    CHECK(zl_wake_tick(&w, 14000 * MS) == ZL_WAKE_NONE);
    CHECK(w.awake);
    // auto zasnelo bez 0x0F8: milczenie gasnie
    CHECK(zl_wake_tick(&w, 16000 * MS) == ZL_WAKE_SLEEP);
    CHECK(!zl_wake_bateria_milczy(&w, 16000 * MS));
}

// Astra 12.12: termin (alarm_s = 3 s) i przerwa snu (3 s) w tym samym ticku. Jedna 0x423 i cisza:
// FAIL liczy sie do statystyki, ale przejecie (milczy) nie moze ruszyc, bo auto juz nie budzi.
static void test_wake_milczy_tylko_przy_zywym_budzeniu(void)
{
    const int64_t MS = 1000;
    zl_wake_t w;
    zl_wake_init(&w, 3000);
    feed(&w, ZL_BUS_AUTO, 0x423, 1000 * MS);
    CHECK(zl_wake_tick(&w, 4000 * MS) == ZL_WAKE_FAIL);
    CHECK(w.awake);
    CHECK(!zl_wake_bateria_milczy(&w, 4000 * MS));
    CHECK(zl_wake_tick(&w, 4010 * MS) == ZL_WAKE_SLEEP);
    CHECK(!zl_wake_bateria_milczy(&w, 4010 * MS));
}

// Astra 12.12: RTR i krotkie ramki nie sa dowodem ani budzenia, ani zycia baterii.
static void test_wake_tylko_pelne_ramki(void)
{
    const int64_t MS = 1000;
    zl_wake_t w;
    zl_wake_init(&w, 3000);
    zl_frame_t f = fr(ZL_BUS_AUTO, 0x423, 1000 * MS);
    f.dlc = 8;
    f.flags = ZL_FLAG_RTR;
    CHECK(zl_wake_frame(&w, &f) == ZL_WAKE_NONE);
    f.flags = 0;
    f.dlc = 7;
    CHECK(zl_wake_frame(&w, &f) == ZL_WAKE_NONE);
    CHECK(!w.awake && w.attempts == 0);
    // pelne 0x423 budza; RTR / krotka 0x0F8 nie gasi milczenia
    feed423(&w, 1000, 4000);
    zl_frame_t lbc = fr(ZL_BUS_BMS, 0x0F8, 1500 * MS);
    lbc.dlc = 8;
    lbc.flags = ZL_FLAG_RTR;
    zl_wake_frame(&w, &lbc);
    lbc.flags = 0;
    lbc.dlc = 5;
    zl_wake_frame(&w, &lbc);
    CHECK(w.dt_lbc_us < 0);
    CHECK(zl_wake_tick(&w, 4000 * MS) == ZL_WAKE_FAIL);
    CHECK(zl_wake_bateria_milczy(&w, 4000 * MS));
    lbc.dlc = 6;
    lbc.t_us = 4050 * MS;
    CHECK(zl_wake_frame(&w, &lbc) == ZL_WAKE_LATE);
    CHECK(!zl_wake_bateria_milczy(&w, 4050 * MS));
}

static void test_kl15_wifi(void)
{
    zl_kl15_wifi_t w = {0};
    // bez zaplonu nic; zaplon + dobry sygnal (garaz -68) nic
    CHECK(!zl_kl15_wifi_krok(&w, false, true, -95, 80, 3));
    for (int i = 0; i < 10; i++) CHECK(!zl_kl15_wifi_krok(&w, true, true, -68, 80, 3));
    // slaby sygnal 2 s, potem lepszy: licznik od nowa
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -81, 80, 3));
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -80, 80, 3));  // rowny progowi = slaby
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -79, 80, 3));
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -85, 80, 3));
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -85, 80, 3));
    CHECK(zl_kl15_wifi_krok(&w, true, true, -85, 80, 3));   // 3. kolejna slaba probka: odpusc
    CHECK(w.odpuszczone);
    CHECK(!zl_kl15_wifi_krok(&w, true, true, -90, 80, 3));  // juz odpuszczone: jedno zgloszenie
    // brak pomiaru (0) i rozlaczone STA nie licza sie jako slabe
    zl_kl15_wifi_t v = {0};
    CHECK(!zl_kl15_wifi_krok(&v, true, true, -85, 80, 2));
    CHECK(!zl_kl15_wifi_krok(&v, true, true, 0, 80, 2));
    CHECK(!zl_kl15_wifi_krok(&v, true, true, -85, 80, 2));
    CHECK(!zl_kl15_wifi_krok(&v, true, false, -85, 80, 2));
    CHECK(v.slabe == 0 && !v.odpuszczone);
    // prog 0 = nigdy
    for (int i = 0; i < 10; i++) CHECK(!zl_kl15_wifi_krok(&v, true, true, -99, 0, 1));
    // zgaszenie zaplonu: od nowa (przy nastepnym zaplonie znow mozna odpuscic)
    CHECK(!zl_kl15_wifi_krok(&w, false, false, 0, 80, 3));
    CHECK(!w.odpuszczone && w.slabe == 0);
    CHECK(zl_kl15_wifi_krok(&w, true, true, -90, 80, 1));
    zl_config_t c;
    zl_cfg_defaults(&c);
    CHECK(c.wifi_kl15_odpusc_dbm == 80 && c.wifi_kl15_odpusc_s == 3);
    CHECK(zl_cfg_line(&c, "wifi_kl15_odpusc_dbm = 0") == 0 && c.wifi_kl15_odpusc_dbm == 0);
    CHECK(zl_cfg_line(&c, "wifi_kl15_odpusc_dbm = 101") == -1);
    CHECK(zl_cfg_line(&c, "wifi_kl15_odpusc_s = 0") == -1);
    CHECK(zl_cfg_line(&c, "wifi_kl15_odpusc_s = 5") == 0 && c.wifi_kl15_odpusc_s == 5);
}

int main(void)
{
    test_format();
    test_ring();
    test_session();
    test_sesja_ponowienie();
    test_wake_ok();
    test_wake_fail_then_late();
    test_wake_alarm_persists_until_success();
    test_leds();
    test_config();
    test_cfg_podmien();
    test_parsuj_u32();
    test_radio_po_pobraniu();
    test_wake_bateria_milczy();
    test_wake_milczy_tylko_przy_zywym_budzeniu();
    test_wake_tylko_pelne_ramki();
    test_kl15_wifi();
    printf("%d/%d sprawdzeń OK\n", checks - failures, checks);
    return failures ? 1 : 0;
}
