#include "wejscia.h"

#include <string.h>

#include "can_wejscie.h"
#include "diody.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "siec.h"
#include "stan.h"
#include "tlumacz.h"
#include "tryb.h"

#define TICK_MS          10
#define DEBOUNCE_TICKS   5    // 50 ms stabilnego stanu
#define RELAY_FAULT_TICK 20   // 200 ms styków załączonych bez polecenia
#define BIURKO_US        (30 * 60 * 1000000LL)  // tryb biurkowy (ACK na AUTO) wygasa po 30 min od startu

typedef struct {
    int  pin;
    bool active_low;
    bool state;
    int  count;
} input_t;

static input_t s_kl15 = {.pin = CONFIG_ZL_PIN_KL15, .active_low = false};
static input_t s_s1 = {.pin = CONFIG_ZL_PIN_S1, .active_low = true};       // zwarty do masy = NASZ
static input_t s_stan = {.pin = CONFIG_ZL_PIN_STAN, .active_low = true};   // K2b zwiera do masy = styki załączone

static zl_tryb_t s_tryb;
static zl_tryb_wy_t s_prev;
static zl_config_t s_cfg, s_cfg_pending;
static volatile bool s_cfg_nowa;
static int64_t s_spi_od_us = -1;
static bool s_radio = true;
static bool s_zadanie;  // ostatnie zadanie trybu (do zdarzen AUTOMATU)

static bool read_raw(const input_t *in)
{
    int lvl = gpio_get_level(in->pin);
    return in->active_low ? lvl == 0 : lvl != 0;
}

// true, gdy stan się zmienił (po filtrze drgań)
static bool debounce(input_t *in)
{
    bool raw = read_raw(in);
    if (raw == in->state) {
        in->count = 0;
        return false;
    }
    if (++in->count < DEBOUNCE_TICKS) {
        return false;
    }
    in->state = raw;
    in->count = 0;
    return true;
}

void zl_io_early_init(void)
{
    // Przekaźnik wyłączony, zanim cokolwiek wystartuje (przelot fabryczny).
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << CONFIG_ZL_PIN_REL) | (1ULL << CONFIG_ZL_PIN_LED_GREEN) |
                        (1ULL << CONFIG_ZL_PIN_LED_RED),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_set_level(CONFIG_ZL_PIN_REL, 0);
    gpio_config(&out);
    gpio_set_level(CONFIG_ZL_PIN_REL, 0);
    gpio_set_level(CONFIG_ZL_PIN_LED_GREEN, 0);
    gpio_set_level(CONFIG_ZL_PIN_LED_RED, 0);

    // KL15: dzielnik 27k/10k + Zener 3,3 V z zewnątrz (12 V -> 3,2 V, próg ESP 2,5 V);
    // wewnętrzne ściąganie w dół, żeby niepodłączone wejście na biurku nie pływało.
    // S1 i STAN: zwierane do masy.
    gpio_config_t kl15 = {
        .pin_bit_mask = 1ULL << CONFIG_ZL_PIN_KL15,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
    };
    gpio_config(&kl15);
    gpio_config_t pulled = {
        .pin_bit_mask = (1ULL << CONFIG_ZL_PIN_S1) | (1ULL << CONFIG_ZL_PIN_STAN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&pulled);

    s_kl15.state = read_raw(&s_kl15);
    s_s1.state = read_raw(&s_s1);
    s_stan.state = read_raw(&s_stan);
    g_zl.kl15 = s_kl15.state;
    g_zl.switch_ours = s_s1.state;
    g_zl.styki = s_stan.state;
}

// Nadawanie wg biezacej konfiguracji i tego, czy wezel BMS jest w trybie normalnym.
static void nadawanie_wg_cfg(const zl_tryb_wy_t *wy)
{
    bool tx = wy->nadawaj && !s_cfg.bez_nadawania;
    zl_tlumacz_w_nasz(wy->nadawaj, tx, tx && wy->bms_normal && s_cfg.budz_bms,
                      tx && wy->bms_normal && s_cfg.uds_bms);
}

// Awaryjny przelot: zatrzymaj nadawanie, oba wezly na nasluch, Rs wysoko, cewki puszczone.
static void przelot_awaryjny(const char *powod)
{
    zl_tlumacz_w_nasz(false, false, false, false);
    vTaskDelay(pdMS_TO_TICKS(30));  // TLUMACZ konczy biezacy tick zanim usuniemy wezly
    zl_can_set_listen_only(ZL_BUS_AUTO, true);
    zl_can_set_listen_only(ZL_BUS_BMS, true);
    zl_can_rs(false);
    gpio_set_level(CONFIG_ZL_PIN_REL, 0);
    memset(&s_prev, 0, sizeof(s_prev));
    zl_tryb_awaria(&s_tryb);
    zl_event("ALARM %s - przelot awaryjny, zmien S1 by ponowic", powod);
    zl_net_notify("Zoe: przelot awaryjny", powod);
}

// Polecenia maszyny trybu -> sprzęt. Najpierw wyłączenia (nadawanie -> węzły -> Rs -> cewki),
// potem włączenia w odwrotnej kolejności. Kazdy blad wezla TWAI = przelot awaryjny.
static void zastosuj(const zl_tryb_wy_t *wy)
{
    esp_err_t err = ESP_OK;
    bool wylaczam_wezel = (s_prev.auto_normal && !wy->auto_normal) || (s_prev.bms_normal && !wy->bms_normal);
    if ((s_prev.nadawaj && !wy->nadawaj) || wylaczam_wezel) {
        nadawanie_wg_cfg(wy);  // najpierw silnik przestaje slac na wylaczany wezel
        if (wylaczam_wezel) {
            vTaskDelay(pdMS_TO_TICKS(30));  // TLUMACZ (wyzszy priorytet) konczy tick, kolejka TX sie oproznia
        }
    }
    if (s_prev.auto_normal && !wy->auto_normal) err |= zl_can_set_listen_only(ZL_BUS_AUTO, true);
    if (s_prev.bms_normal && !wy->bms_normal) err |= zl_can_set_listen_only(ZL_BUS_BMS, true);
    if (s_prev.rs_nisko && !wy->rs_nisko) zl_can_rs(false);
    if (s_prev.rel && !wy->rel) gpio_set_level(CONFIG_ZL_PIN_REL, 0);
    if (!s_prev.rel && wy->rel) gpio_set_level(CONFIG_ZL_PIN_REL, 1);
    if (!s_prev.rs_nisko && wy->rs_nisko) zl_can_rs(true);
    if (!s_prev.auto_normal && wy->auto_normal) err |= zl_can_set_listen_only(ZL_BUS_AUTO, false);
    if (!s_prev.bms_normal && wy->bms_normal) err |= zl_can_set_listen_only(ZL_BUS_BMS, false);
    if (err != ESP_OK) {
        przelot_awaryjny("wezel CAN nie wstal");
        return;
    }
    if ((!s_prev.nadawaj && wy->nadawaj) || (wy->nadawaj && s_prev.bms_normal != wy->bms_normal)) {
        nadawanie_wg_cfg(wy);  // wezly gotowe, dopiero teraz nadawanie
    }
    s_prev = *wy;
}

// Auto śpi = KL15 wyłączone i brak ODEBRANYCH ramek przez cisza_s (nasze TX się nie liczą).
static bool auto_spi(int64_t now)
{
    if (g_zl.kl15) {
        return false;
    }
    int64_t a = zl_can_last_rx_us(ZL_BUS_AUTO), b = zl_can_last_rx_us(ZL_BUS_BMS);
    int64_t last = a > b ? a : b;
    if (last < 0) {
        last = 0;
    }
    return now - last >= (int64_t)s_cfg.cisza_s * 1000000;
}

static void tryb_zdarzenie(zl_tryb_ev_t ev)
{
    switch (ev) {
    case ZL_TE_NASZ:
        g_zl.kolizja = false;
        zl_event("TRYB NASZ - stary tlumacz odciety, nadajemy%s%s", s_cfg.bez_nadawania ? " (bez_nadawania=1: milczymy)" : "",
                 g_zl.bateria_milczy ? " (bateria nie wstala: bez czekania na sen auta)" : "");
        zl_net_notify("Zoe: tryb NASZ", "Przekazniki zalaczone, nasz tlumacz pracuje.");
        break;
    case ZL_TE_NAGRYWARKA:
        g_zl.kolizja = false;
        zl_event("TRYB NAGRYWARKA - przelot fabryczny");
        zl_net_notify("Zoe: tryb NAGRYWARKA", "Przekazniki wylaczone, stary tlumacz pracuje.");
        break;
    case ZL_TE_USTERKA_ZAL:
        zl_event("ALARM przekaznik nie potwierdzil zalaczenia (STAN) - przelot, zmien S1 by ponowic");
        zl_net_notify("Zoe: usterka przekaznika", "K1/K2 nie zalaczyly sie w 200 ms.");
        break;
    case ZL_TE_USTERKA_WYL:
        zl_event("ALARM przekaznik puscil w trybie NASZ - przelot");
        zl_net_notify("Zoe: przekaznik puscil", "Styki K2b rozwarte w trybie NASZ. Tlumacz zatrzymany.");
        break;
    case ZL_TE_PRZYKLEJONY:
        zl_event("ALARM przekaznik przyklejony - styki nie puscily po wylaczeniu cewki");
        zl_net_notify("Zoe: przekaznik przyklejony", "Sprawdz K1/K2.");
        break;
    case ZL_TE_CZEKA:
        zl_event("TRYB zadanie %s (%s) czeka: auto nie spi", s_zadanie ? "NASZ" : "NAGRYWARKA",
                 s_cfg.sterowanie_automat ? "AUTOMAT" : "S1");
        break;
    default:
        break;
    }
}

static void io_task(void *arg)
{
    (void)arg;
    int styki_bez_polecenia = 0;
    zl_event("WEJSCIA kl15=%d s1=%s styki=%s sterowanie=%s", s_kl15.state, s_s1.state ? "NASZ" : "NAGRYWARKA",
             s_stan.state ? "ZALACZONE" : "przelot", s_cfg.sterowanie_automat ? "AUTOMAT" : "PUSZKA");
    zl_net_kl15(s_kl15.state);

    for (;;) {
        int64_t now = esp_timer_get_time();
        if (s_cfg_nowa) {  // nowa konfiguracja z WWW/karty: stosujemy tutaj, w zadaniu-wlascicielu trybu
            s_cfg_nowa = false;
            if (s_cfg.sterowanie_automat != s_cfg_pending.sterowanie_automat) {
                zl_event("STEROWANIE %s%s", s_cfg_pending.sterowanie_automat ? "AUTOMAT" : "PUSZKA (S1)",
                         s_tryb.stan == ZL_TS_NAGRYWARKA ? "" : " - tryb zmieni sie dopiero w snie auta");
            }
            s_cfg = s_cfg_pending;
            zl_tryb_bms_tx(&s_tryb, s_cfg.uds_bms || s_cfg.budz_bms);
            if (s_tryb.stan == ZL_TS_NASZ && s_tryb.wy.bms_normal == s_prev.bms_normal) {
                nadawanie_wg_cfg(&s_tryb.wy);  // zmiana flag bez zmiany wezla; zmiane wezla zalatwi zastosuj()
            }
        }
        if (debounce(&s_kl15)) {
            g_zl.kl15 = s_kl15.state;
            zl_event("KL15 %s", s_kl15.state ? "ZAL" : "wyl");
            zl_net_kl15(s_kl15.state);  // przy zaplonie wlasny AP zawsze (panel w telefonie)
        }
        if (debounce(&s_s1)) {
            g_zl.switch_ours = s_s1.state;
            zl_event("S1 %s", s_s1.state ? "NASZ" : "NAGRYWARKA");
        }
        debounce(&s_stan);
        g_zl.styki = s_stan.state;

        bool spi = auto_spi(now);
        if (spi && s_spi_od_us < 0) {
            s_spi_od_us = now;
        }
        if (!spi) {
            s_spi_od_us = -1;
        }
        g_zl.auto_spi = spi;

        // Sterowanie: PUSZKA = S1; AUTOMAT = S1 ignorowany, NASZ gdy bateria nie wstala (do snu auta).
        // "Bateria milczy" (alarm w tym budzeniu) pozwala wejsc w NASZ bez czekania na sen auta.
        bool milczy = g_zl.bateria_milczy;
        bool zadanie = zl_tryb_zadanie(&s_tryb, s_cfg.sterowanie_automat, s_s1.state, milczy, spi);
        if (s_cfg.sterowanie_automat && zadanie && !s_zadanie) {
            zl_event("AUTOMAT bateria nie wstala w %lus - przelaczam na NASZ", (unsigned long)s_cfg.alarm_s);
            zl_net_notify("Zoe: AUTOMAT przelacza na NASZ", "Stary tlumacz nie obudzil baterii. Przejmuje nasz.");
        }
        s_zadanie = zadanie;
        g_zl.zadanie_nasz = zadanie;
        g_zl.sterowanie_automat = s_cfg.sterowanie_automat;
        g_zl.alarm_s = s_cfg.alarm_s;
        zl_tryb_ev_t ev = zl_tryb_tick(&s_tryb, now, zadanie, spi, s_stan.state, milczy);
        zastosuj(&s_tryb.wy);
        // Najpierw czyszczenie kolejek TX (zawieszone / cofnieta zgoda), potem bus-off. Oba tylko tu: to zadanie
        // jest wlascicielem cyklu zycia wezlow.
        if (zl_can_pilnuj_tx() != ESP_OK) {  // restart wezla nie wyszedl
            przelot_awaryjny("restart wezla CAN po zawieszonym nadawaniu nie wyszedl");
        }
        zl_can_odzyskaj_busoff();
        // Koniec trybu biurkowego — tez tylko tu, zeby nie scigac sie z zastosuj() o ten sam wezel.
        if (g_zl.biurko && now >= BIURKO_US) {
            if (s_tryb.stan == ZL_TS_NAGRYWARKA && !s_prev.auto_normal) {
                esp_err_t err = zl_can_auto_listen_only();
                zl_event("BIURKO koniec: AUTO w listen-only (%s)", esp_err_to_name(err));
            } else {  // NASZ: wezly i Rs naleza do maszyny trybu; ACK i tak jest czescia trybu normalnego
                g_zl.biurko = false;
                zl_event("BIURKO koniec: tryb NASZ, AUTO zostaje normalny do wyjscia z NASZ");
            }
        }
        tryb_zdarzenie(ev);
        g_zl.tryb = (uint8_t)s_tryb.stan;
        g_zl.tryb_czeka = s_tryb.czeka;
        g_zl.tryb_usterka = s_tryb.usterka;

        // W przelocie styki załączone bez polecenia = usterka (przyklejony przekaźnik, zwarcie tranzystora).
        styki_bez_polecenia = (s_tryb.stan == ZL_TS_NAGRYWARKA && s_stan.state) ? styki_bez_polecenia + 1 : 0;
        if (styki_bez_polecenia == RELAY_FAULT_TICK && !g_zl.relay_fault) {
            g_zl.relay_fault = true;
            zl_event("ALARM przekaznik zalaczony bez polecenia (STAN=0 przy REL=0)");
            zl_net_notify("Zoe: usterka przekaznika",
                          "Styki przekaznika zalaczone, choc firmware ich nie zalacza. Sprawdz K1/K2 i tranzystor.");
        } else if (styki_bez_polecenia == 0 && g_zl.relay_fault) {
            g_zl.relay_fault = false;
            zl_event("Przekaznik wrocil do przelotu");
        }

        // Radio: gaśnie wifi_po_usnieciu_min po uśnięciu auta, ale nie wcześniej niż wifi_po_pobraniu_min
        // po ostatnim pobieraniu plików (zgrywanie nagrań po zaparkowaniu); wraca przy pierwszym ruchu.
        bool pobiera = zl_radio_po_pobraniu(g_zl.ost_pobranie_s, (uint32_t)(now / 1000000) + 1,
                                            s_cfg.wifi_po_pobraniu_min);
        if (s_cfg.wifi_po_usnieciu_min && spi && s_radio && !pobiera &&
            now - s_spi_od_us >= (int64_t)s_cfg.wifi_po_usnieciu_min * 60000000LL) {
            s_radio = false;
            zl_net_radio(false);
        } else if (!spi && !s_radio) {
            s_radio = true;
            zl_net_radio(true);
        }

        zl_led_state_t st = {
            .sd_ok = g_zl.sd_ok,
            .sd_full = g_zl.sd_full,
            .session_active = g_zl.session_active,
            .wake_alarm = g_zl.wake_alarm || g_zl.bms_cicho ||
                          g_zl.wstrzymane,   // 3 blyski: bateria nie wstala / BMS milczy / brak zrodla ramki
            .tryb_czeka = s_tryb.czeka,
            .relay_fault = g_zl.relay_fault || s_tryb.usterka || g_zl.kolizja ||
                           g_zl.obcy_tlumacz,  // ciagla: przekaznik / kolizja / stary tlumacz zywy
        };
        uint32_t t_ms = (uint32_t)(now / 1000);
        gpio_set_level(CONFIG_ZL_PIN_LED_GREEN, zl_led_on(zl_led_green(&st), t_ms));
        gpio_set_level(CONFIG_ZL_PIN_LED_RED, zl_led_on(zl_led_red(&st), t_ms));

        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}

void zl_io_start(const zl_config_t *cfg)
{
    s_cfg = *cfg;
    zl_tryb_init(&s_tryb, cfg->uds_bms || cfg->budz_bms);
    xTaskCreate(io_task, "wejscia", 4096, NULL, 6, NULL);
}

void zl_io_parametry(const zl_config_t *cfg)
{
    s_cfg_pending = *cfg;
    s_cfg_nowa = true;  // zastosuje io_task (jedyny wlasciciel s_tryb/s_prev i sterowania CAN)
}
