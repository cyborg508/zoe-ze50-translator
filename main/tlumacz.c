#include "tlumacz.h"

#include <stdio.h>
#include <stdatomic.h>
#include <string.h>

#include "budzenie.h"
#include "can_wejscie.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "siec.h"
#include "slownik.h"
#include "stan.h"

#define LOG_RING 2048  // ~1 s obu magistral dla zapisu na SD; większy nie zostawia RAM-u na Wi-Fi
#define TICK_US  10000
#define SNAP_US  500000
// Kontrakt zl_silnik_tick: kazda ramka slownika (najwyzej ZL_RAMKI_MAX) + UDS + FC w jednym ticku - cala grupa
// startu zawsze naraz (Astra 19.12; slownik Zoe ma 8 ramek).
#define MAX_TX   (ZL_RAMKI_MAX + 2)

static DRAM_ATTR zl_frame_t s_log_storage[LOG_RING];
static zl_ring_t s_log;
static zl_silnik_t s_silnik, s_snap;
static zl_wake_t s_wake;
static SemaphoreHandle_t s_snap_lock;
static TaskHandle_t s_task;
static esp_timer_handle_t s_tick;
static zl_config_t s_cfg, s_cfg_pending;
static volatile bool s_cfg_nowa;
static int64_t s_last_snap;
static atomic_uint s_tryb_pending;
// Ostatni konflikt i 0x388: pisze zadanie TLUMACZ, czyta WWW (krotka sekcja krytyczna na kopie).
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static char s_konflikt[80];
static uint8_t s_r388[8], s_r388_dlc;
static bool s_r388_jest;
static int64_t s_zrodlo_ntfy_us = -1;

static void hex_dane(const uint8_t *d, int n, char *out)  // out >= 2*n+1
{
    static const char H[] = "0123456789ABCDEF";
    for (int i = 0; i < n; i++) {
        out[2 * i] = H[d[i] >> 4];
        out[2 * i + 1] = H[d[i] & 15];
    }
    out[2 * n] = '\0';
}

static void zapisz_konflikt(const char *magistrala, uint32_t id, const char *dane)
{
    char czas[24], linia[sizeof(s_konflikt)];
    zl_time_str(czas, sizeof(czas));
    snprintf(linia, sizeof(linia), "%s %s %03lX#%s", czas, magistrala, (unsigned long)id, dane);
    taskENTER_CRITICAL(&s_mux);
    memcpy(s_konflikt, linia, sizeof(s_konflikt));
    taskEXIT_CRITICAL(&s_mux);
}

/* ---------------------------------------------------------- strażnik budzenia */

static void on_wake_event(zl_wake_ev_t ev)
{
    if (ev == ZL_WAKE_NONE) {
        return;
    }
    char d[96];
    zl_wake_describe(&s_wake, d, sizeof(d));
    g_zl.wake_attempts = s_wake.attempts;
    g_zl.wake_fails = s_wake.fails;
    g_zl.wake_alarm = s_wake.alarm;

    switch (ev) {
    case ZL_WAKE_START:
        zl_event("BUDZENIE start (0x423) nr=%lu", (unsigned long)s_wake.attempts);
        break;
    case ZL_WAKE_OK:
        zl_event("BUDZENIE OK %s", d);
        break;
    case ZL_WAKE_FAIL: {
        zl_event("ALARM bateria nie wstala po %lus: %s", (unsigned long)s_cfg.alarm_s, d);
        char body[256];
        snprintf(body, sizeof(body), "Auto budzi (0x423) od %lus, LBC milczy (brak 0x0F8). %s. Sesja s%05u.",
                 (unsigned long)s_cfg.alarm_s, d, (unsigned)g_zl.session_no);
        zl_net_notify("Zoe: bateria NIE wstala", body);
        break;
    }
    case ZL_WAKE_LATE: {
        zl_event("BUDZENIE spoznione %s", d);
        char body[256];
        snprintf(body, sizeof(body), "LBC odezwal sie z opoznieniem: %s. Sesja s%05u.", d,
                 (unsigned)g_zl.session_no);
        zl_net_notify("Zoe: bateria wstala z opoznieniem", body);
        break;
    }
    case ZL_WAKE_SLEEP:
        zl_event("BUDZENIE koniec (brak 0x423) %s", d);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------ zdarzenia silnika */

static void cb_silnik(zl_silnik_ev_t ev, uint32_t a, uint32_t b, void *ctx)
{
    const zl_silnik_t *s = ctx;  // &s_silnik (zl_tlumacz_start): dane obcej ramki przy kolizji
    const zl_slownik_t *sl = &ZL_SLOWNIK;
    char hex[17];
    switch (ev) {
    case ZL_SE_BMS_CISZA:
        g_zl.bms_cicho = true;
        zl_event("ALARM BMS milczy %lu ms - stop nadawania do auta", (unsigned long)a);
        zl_net_notify("Zoe: BMS milczy", "Brak ramek z baterii w trybie NASZ. Tlumacz przestal nadawac do auta.");
        break;
    case ZL_SE_BMS_WROCIL:
        g_zl.bms_cicho = false;
        zl_event("BMS wrocil - nadawanie wznowione");
        break;
    case ZL_SE_KOLIZJA: {
        // Najwyzej 1/s na magistrale (silnik), z liczba kolizji od poprzedniego wpisu - zadna nie ginie.
        // ogon_wyjscia: kolizje sprzed wyjscia z NASZ - tylko log, alarm zgasila zmiana trybu.
        bool ogon = s && s->ogon_wyjscia;
        const zl_frame_t *k = (s && a < ZL_BUS_COUNT) ? &s->kol_ost[a] : NULL;
        hex_dane(k ? k->data : (const uint8_t *)"", k ? (k->dlc > 8 ? 8 : k->dlc) : 0, hex);
        zapisz_konflikt(a == ZL_BUS_AUTO ? "auto" : "bms", b, hex);
        zl_event("KOLIZJA %s %03lX#%s x%lu (razem %lu) - ktos inny nadaje nasza ramke (K1? stary tlumacz?)",
                 a == ZL_BUS_AUTO ? "auto" : "bms", (unsigned long)b, hex,
                 (unsigned long)(s && a < ZL_BUS_COUNT ? s->kol_od_zgl[a] : 0),
                 (unsigned long)(s && a < ZL_BUS_COUNT ? s->kolizje[a] : 0));
        if (ogon) {
            break;
        }
        if (!g_zl.kolizja) {  // ntfy raz na wejscie w tryb (flage zeruje zmiana trybu), log co sekunde
            zl_net_notify("Zoe: kolizja CAN", "Obca ramka z naszym ID. Sprawdz przekaznik K1.");
        }
        g_zl.kolizja = true;
        break;
    }
    case ZL_SE_PRZETERM:
        zl_event("PRZETERM %s bez odswiezenia > %lu ms", sl->sygnaly[a].nazwa, (unsigned long)sl->sygnaly[a].wazne_ms);
        break;
    case ZL_SE_POZA_ZAKRESEM:
        zl_event("ZAKRES %s surowe=0x%lX poza [%g,%g] - uciete", sl->sygnaly[a].nazwa, (unsigned long)b,
                 (double)sl->sygnaly[a].min, (double)sl->sygnaly[a].max);
        break;
    case ZL_SE_NIEZNANE_ID:
        zl_event("NIEZNANE ID od auta %03lX", (unsigned long)a);
        break;
    case ZL_SE_DIAG_BEZ_ODP:
        zl_event("DIAG auto pyta LBC ph1 (%03lX) - nie odpowiadamy (poza zakresem v1)", (unsigned long)a);
        break;
    case ZL_SE_OBCY_TLUMACZ: {
        bool ogon = s && s->ogon_wyjscia;    // obce UDS sprzed wyjscia z NASZ: tylko log
        bool pierwszy = !g_zl.obcy_tlumacz;  // flage zeruje wyjscie z NASZ
        if (!ogon) {
            g_zl.obcy_tlumacz = true;
        }
        if (a == 0x373) {
            snprintf(hex, sizeof(hex), "%08lX..", (unsigned long)b);
            zapisz_konflikt("bms", a, hex);
        } else {
            zapisz_konflikt("bms", a, "UDS");
        }
        if (a == 0x373) {
            zl_event("OBCY TLUMACZ na U2: 373 %08lX... z waznym budzeniem - ustepujemy mu z 373 (budz_ustap=%d)",
                     (unsigned long)b, s_cfg.budz_ustap);
        } else {
            zl_event("OBCY TLUMACZ na U2: UDS %08lX od starego tlumacza mimo trybu NASZ (K1?) x%lu (razem %lu)",
                     (unsigned long)a, (unsigned long)b, (unsigned long)(s ? s->obcy_uds : 0));
        }
        if (!ogon && (a == 0x373 || pierwszy)) {  // UDS: log co sekunde, ntfy raz na wejscie w NASZ
            zl_net_notify("Zoe: stary tlumacz zywy", "W trybie NASZ slychac 0x373/UDS od starego tlumacza na X/Y. Sprawdz K1.");
        }
        break;
    }
    case ZL_SE_OBCY_373_PUSTE:
        g_zl.obcy_tlumacz = true;
        snprintf(hex, sizeof(hex), "%08lX..", (unsigned long)b);
        zapisz_konflikt("bms", a, hex);
        zl_event("OBCY TLUMACZ na U2: 373 %08lX... BEZ budzenia (niepoprawny format) - nadajemy swoje 373",
                 (unsigned long)b);
        zl_net_notify("Zoe: stary tlumacz zywy (puste 373)", "Stary nadaje 373 bez budzenia na X/Y. Nasze 373 idzie dalej.");
        break;
    case ZL_SE_ZRODLO_BRAK: {
        zl_event("ALARM ramka %03lX do auta wstrzymana: BMS zyje, ale brak %03lX (zrodlo kopii/sygnalu)",
                 (unsigned long)a, (unsigned long)b);
        int64_t teraz = esp_timer_get_time();
        if (s_zrodlo_ntfy_us < 0 || teraz - s_zrodlo_ntfy_us >= 60000000LL) {  // ntfy najwyzej raz na minute
            s_zrodlo_ntfy_us = teraz;
            char body[128];
            snprintf(body, sizeof(body), "Ramka %03lX do auta wstrzymana: BMS nie przysyla %03lX.", (unsigned long)a,
                     (unsigned long)b);
            zl_net_notify("Zoe: brak danych z baterii", body);
        }
        break;
    }
    case ZL_SE_ZRODLO_WROCILO:
        zl_event("Ramka %03lX znow wychodzi (zrodlo wrocilo)", (unsigned long)a);
        break;
    }
}

/* ------------------------------------------------------------------- zadanie */

static const zl_frame_t *next_frame(int *bus_out)
{
    const zl_frame_t *a = zl_ring_peek(zl_can_ring(ZL_BUS_AUTO));
    const zl_frame_t *b = zl_ring_peek(zl_can_ring(ZL_BUS_BMS));
    if (!a && !b) {
        return NULL;
    }
    if (a && (!b || a->t_us <= b->t_us)) {
        *bus_out = ZL_BUS_AUTO;
        return a;
    }
    *bus_out = ZL_BUS_BMS;
    return b;
}

static void tick_cb(void *arg)
{
    (void)arg;
    if (s_task) {
        xTaskNotify(s_task, ZL_NOTIFY_TICK, eSetBits);
    }
}

static void tlumacz_task(void *arg)
{
    (void)arg;
    zl_frame_t out[MAX_TX];
    for (;;) {
        uint32_t bits = 0;
        xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(10));
        int64_t now = esp_timer_get_time();
        if (s_cfg_nowa) {  // parametry zmieniane tylko tutaj, w zadaniu-wlascicielu silnika
            s_cfg_nowa = false;
            s_cfg = s_cfg_pending;
            zl_silnik_parametry(&s_silnik, s_cfg.bms_cisza_ms, (float)s_cfg.max_regen_kw, (float)s_cfg.max_rozlad_kw,
                                s_cfg.uds_okres_ms);
            zl_silnik_polityka(&s_silnik, s_cfg.budz_ustap);
            s_wake.deadline_us = (int64_t)s_cfg.alarm_s * 1000000;
        }
        unsigned tryb = atomic_exchange(&s_tryb_pending, 0);
        if (tryb) {
            zl_silnik_w_nasz(&s_silnik, (tryb & 1) != 0);
            zl_silnik_nadawanie(&s_silnik, (tryb & 2) != 0, (tryb & 4) != 0, (tryb & 8) != 0);
            if (!(tryb & 1)) g_zl.obcy_tlumacz = false;
        }
        int bus;
        const zl_frame_t *f;
        while ((f = next_frame(&bus)) != NULL) {
            zl_silnik_odbior(&s_silnik, f);
            on_wake_event(zl_wake_frame(&s_wake, f));
            if (f->bus == ZL_BUS_BMS && f->id == 0x388 && !(f->flags & (ZL_FLAG_EXT | ZL_FLAG_RTR))) {
                taskENTER_CRITICAL(&s_mux);
                s_r388_dlc = f->dlc > 8 ? 8 : f->dlc;
                memcpy(s_r388, f->data, 8);
                s_r388_jest = true;
                taskEXIT_CRITICAL(&s_mux);
            }
            zl_ring_push(&s_log, f);
            zl_ring_pop(zl_can_ring(bus));
        }
        if ((bits & ZL_NOTIFY_TICK) || bits == 0) {
            int n = zl_silnik_tick(&s_silnik, now, out, MAX_TX);
            if (s_silnik.cofniete) {  // zestaw stracil zgode: czekajace (ponawiane) ramki nie moga wyjsc pozniej
                zl_can_anuluj(s_silnik.cofniete);
            }
            for (int i = 0; i < n; i++) {
                if (zl_can_tx(&out[i])) {
                    zl_frame_t l = out[i];
                    l.bus = (uint8_t)(l.bus + 2);  // tx0 / tx1 w logu
                    zl_ring_push(&s_log, &l);
                } else {
                    g_zl.tx_odrzucone[out[i].bus]++;
                }
            }
            g_zl.nadawanie = s_silnik.tx_aktywne_auto;
            on_wake_event(zl_wake_tick(&s_wake, now));
            g_zl.bateria_milczy = zl_wake_bateria_milczy(&s_wake, now);
            g_zl.kto = (uint8_t)zl_silnik_kto(&s_silnik, now);
            uint8_t wstrz = 0;
            for (int i = 0; i < s_silnik.sl->n_ramek; i++) {
                wstrz += s_silnik.wstrzymana[i];
            }
            g_zl.wstrzymane = wstrz;
        }
        if (now - s_last_snap >= SNAP_US) {
            s_last_snap = now;
            if (xSemaphoreTake(s_snap_lock, 0) == pdTRUE) {
                s_snap = s_silnik;
                xSemaphoreGive(s_snap_lock);
            }
        }
    }
}

void zl_tlumacz_start(const zl_config_t *cfg)
{
    s_cfg = *cfg;
    zl_ring_init(&s_log, s_log_storage, LOG_RING);
    zl_silnik_init(&s_silnik, &ZL_SLOWNIK, cb_silnik, &s_silnik);
    zl_silnik_parametry(&s_silnik, cfg->bms_cisza_ms, (float)cfg->max_regen_kw, (float)cfg->max_rozlad_kw,
                        cfg->uds_okres_ms);
    zl_silnik_polityka(&s_silnik, cfg->budz_ustap);
    zl_wake_init(&s_wake, cfg->alarm_s * 1000);
    s_snap_lock = xSemaphoreCreateMutex();
    s_snap = s_silnik;
    xTaskCreate(tlumacz_task, "tlumacz", 8192, NULL, 20, &s_task);
    zl_can_set_waiter(s_task);
    const esp_timer_create_args_t t = {.callback = tick_cb, .name = "tick"};
    ESP_ERROR_CHECK(esp_timer_create(&t, &s_tick));
    ESP_ERROR_CHECK(esp_timer_start_periodic(s_tick, TICK_US));
    zl_event("TLUMACZ gotowy, slownik v%s (%s), %u sygnalow, %u ramek", ZL_SLOWNIK.wersja, ZL_SLOWNIK.data,
             (unsigned)ZL_SLOWNIK.n_sygnalow, (unsigned)ZL_SLOWNIK.n_ramek);
}

zl_ring_t *zl_tlumacz_log_ring(void)
{
    return &s_log;
}

void zl_tlumacz_w_nasz(bool w_nasz, bool auto_on, bool budz_on, bool uds_on)
{
    // Jedno polecenie: reset cache i tryb przed wlaczeniem TX w zadaniu TLUMACZ.
    atomic_store(&s_tryb_pending, 16u | (w_nasz ? 1u : 0u) | (auto_on ? 2u : 0u) |
                 (budz_on ? 4u : 0u) | (uds_on ? 8u : 0u));
    zl_event("NADAWANIE auto=%d budzenie_bms=%d uds=%d", auto_on, budz_on, uds_on);
}

void zl_tlumacz_parametry(const zl_config_t *cfg)
{
    s_cfg_pending = *cfg;
    s_cfg_nowa = true;  // zastosuje zadanie TLUMACZ na najblizszym obiegu
}

void zl_tlumacz_czas_unix(int64_t unix_s)
{
    zl_silnik_czas_unix(&s_silnik, unix_s, esp_timer_get_time());
}

void zl_tlumacz_migawka(zl_silnik_t *kopia)
{
    xSemaphoreTake(s_snap_lock, portMAX_DELAY);
    *kopia = s_snap;
    xSemaphoreGive(s_snap_lock);
}

void zl_tlumacz_stat(char *out, size_t cap)
{
    xSemaphoreTake(s_snap_lock, portMAX_DELAY);
    const zl_silnik_t *m = &s_snap;
    uint32_t sr = m->op_n ? (uint32_t)(m->op_suma_us / m->op_n) : 0;
    snprintf(out, cap, "log=%lu/%lu tx=%lu/%lu op_sr=%luus op_max=%lluus kolizje=%lu/%lu nieznane=%u przeterm=%lu uds=%lu/%lu/%lu",
             (unsigned long)s_log.dropped, (unsigned long)s_log.peak, (unsigned long)m->tx[0],
             (unsigned long)m->tx[1], (unsigned long)sr, (unsigned long long)m->op_max_us,
             (unsigned long)m->kolizje[0], (unsigned long)m->kolizje[1], (unsigned)m->n_nieznane,
             (unsigned long)m->przeterminowane, (unsigned long)m->uds.wyslane, (unsigned long)m->uds.odpowiedzi,
             (unsigned long)m->uds.bez_odp);
    xSemaphoreGive(s_snap_lock);
}

void zl_tlumacz_konflikt_ost(char *out, size_t cap)
{
    char k[sizeof(s_konflikt)];
    taskENTER_CRITICAL(&s_mux);
    memcpy(k, s_konflikt, sizeof(k));
    taskEXIT_CRITICAL(&s_mux);
    k[sizeof(k) - 1] = '\0';
    snprintf(out, cap, "%s", k);
}

void zl_tlumacz_r388(char *out, size_t cap)
{
    uint8_t d[8], n;
    bool jest;
    taskENTER_CRITICAL(&s_mux);
    memcpy(d, s_r388, sizeof(d));
    n = s_r388_dlc;
    jest = s_r388_jest;
    taskEXIT_CRITICAL(&s_mux);
    if (!jest || cap < 2u * n + 1) {
        if (cap) out[0] = '\0';
        return;
    }
    hex_dane(d, n, out);
}
