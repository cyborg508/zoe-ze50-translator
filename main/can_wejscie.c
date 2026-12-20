#include "can_wejscie.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "stan.h"
#include "txstat.h"

#define RING_SIZE 256   // ~170 ms przy 1500 ramek/s; opróżnia go zadanie TLUMACZ (prio 20, budzone z ISR)
#define TX_SLOTS  16    // bufor ramki musi żyć do on_tx_done — sloty rotacyjne
#define TX_KOLEJKA 8    // glebokosc kolejki sterownika
// fw 0.5.0 (A1): ramka ponawiana bez limitu (fail_retry_cnt = -1). Jesli mimo to wisi dluzej, nikt jej
// nie potwierdza (auto zasnelo, bateria milczy) albo magistrala jest uszkodzona - wtedy restart wezla
// czysci kolejke, zeby nie zalewac magistrali w nieskonczonosc. Na zdrowej magistrali ponowienia
// po przegranym arbitrazu trwaja pojedyncze ms.
#define TX_ZAWIESZ_US (200 * 1000LL)
#define TX_ZAWIESZ_LOG_US (10 * 1000000LL)  // zdarzenie o restarcie: pierwsze, potem najwyzej co 10 s
_Static_assert(TX_SLOTS == ZL_TXS_SLOTY, "txstat: tyle samo slotow");
_Static_assert(ZL_BUS_COUNT == ZL_TXS_BUSY, "txstat: tyle samo magistral");

static const char *TAG = "can";

static DRAM_ATTR zl_frame_t s_storage[ZL_BUS_COUNT][RING_SIZE];
static DRAM_ATTR zl_ring_t s_ring[ZL_BUS_COUNT];
static DRAM_ATTR volatile uint32_t s_rx[ZL_BUS_COUNT];
static DRAM_ATTR volatile uint32_t s_err[ZL_BUS_COUNT];
static DRAM_ATTR volatile uint32_t s_state[ZL_BUS_COUNT];
static DRAM_ATTR volatile uint32_t s_tx_ok[ZL_BUS_COUNT];
static DRAM_ATTR volatile uint32_t s_tx_fail[ZL_BUS_COUNT];
static DRAM_ATTR volatile int64_t s_last_rx[ZL_BUS_COUNT] = {-1, -1};
static twai_node_handle_t s_node[ZL_BUS_COUNT];
static uint32_t s_bitrate[ZL_BUS_COUNT];
static bool s_listen[ZL_BUS_COUNT];
static TaskHandle_t s_waiter;
typedef struct {
    zl_frame_t   f;   // dane musza zyc do on_tx_done
    twai_frame_t tx;  // deskryptor tez (API asynchroniczne)
} tx_slot_t;
static tx_slot_t s_txbuf[ZL_BUS_COUNT][TX_SLOTS];
static uint8_t s_txidx[ZL_BUS_COUNT];
// Diagnostyka nadawania: pisze przerwanie i zadania, zawsze pod s_txs_mux.
static DRAM_ATTR zl_txstat_t s_txs;
static portMUX_TYPE s_txs_mux = portMUX_INITIALIZER_UNLOCKED;
static DRAM_ATTR volatile uint32_t s_tx_ponowione[ZL_BUS_COUNT];
static uint32_t s_tx_restart[ZL_BUS_COUNT];
static uint32_t s_tx_anul[ZL_BUS_COUNT];     // restarty po cofnieciu zgody (czekajace ramki wyrzucone)
static volatile uint32_t s_anuluj;            // bity magistral od zl_can_anuluj (TLUMACZ), odbiera zadanie trybu
static uint32_t s_tx_restart_od_logu[ZL_BUS_COUNT];
static int64_t s_tx_restart_log_us[ZL_BUS_COUNT] = {-1, -1};
// Cykl zycia wezla (usun/utworz) kontra nadawanie z zadania TLUMACZ: zl_can_tx nie czeka na zamek.
static SemaphoreHandle_t s_wezel_lock[ZL_BUS_COUNT];

static bool tx_locked(int bus, const zl_frame_t *f);

static const char *bus_nazwa(int b)
{
    return b == ZL_BUS_AUTO ? "auto" : "bms";
}

static bool IRAM_ATTR on_rx(twai_node_handle_t node, const twai_rx_done_event_data_t *ev, void *ctx)
{
    (void)ev;
    uint32_t bus = (uint32_t)(uintptr_t)ctx;
    zl_frame_t f = {.bus = (uint8_t)bus};
    twai_frame_t rx = {.buffer = f.data, .buffer_len = sizeof(f.data)};
    if (twai_node_receive_from_isr(node, &rx) != ESP_OK) {
        return false;
    }
    uint16_t len = twaifd_dlc2len(rx.header.dlc);
    // ESP32-C6 nie znakuje ramek sprzętowo; esp_timer jest w IRAM i daje ten sam zegar,
    // którym zadania mierzą ciszę i terminy budzenia.
    f.t_us = esp_timer_get_time();
    f.id = rx.header.id;
    f.dlc = (uint8_t)(len > 8 ? 8 : len);
    f.flags = (rx.header.ide ? ZL_FLAG_EXT : 0) | (rx.header.rtr ? ZL_FLAG_RTR : 0);
    s_rx[bus]++;
    s_last_rx[bus] = f.t_us;
    zl_ring_push(&s_ring[bus], &f);
    BaseType_t hp = pdFALSE;
    if (s_waiter) {
        xTaskNotifyFromISR(s_waiter, ZL_NOTIFY_RX, eSetBits, &hp);
    }
    return hp == pdTRUE;
}

static bool IRAM_ATTR on_tx_done(twai_node_handle_t node, const twai_tx_done_event_data_t *ev, void *ctx)
{
    (void)node;
    uint32_t bus = (uint32_t)(uintptr_t)ctx;
    if (ev->is_tx_success) {
        s_tx_ok[bus]++;
    } else {
        s_tx_fail[bus]++;
    }
    // Ktory slot: deskryptor twai_frame_t lezy w naszym tx_slot_t - porownanie z 16 adresami (bez arytmetyki
    // wskaznikow miedzy roznymi obiektami). Obcy wskaznik (nie powinno sie zdarzyc) = bez rozliczenia.
    const twai_frame_t *done = ev->done_tx_frame;
    for (uint32_t slot = 0; slot < TX_SLOTS; slot++) {
        if (done != &s_txbuf[bus][slot].tx) {
            continue;
        }
        int64_t now = esp_timer_get_time();
        portENTER_CRITICAL_ISR(&s_txs_mux);
        bool ponowiona = zl_txs_koniec(&s_txs, (uint8_t)bus, (uint8_t)slot, ev->is_tx_success, now);
        portEXIT_CRITICAL_ISR(&s_txs_mux);
        if (ponowiona) {
            s_tx_ponowione[bus]++;
        }
        break;
    }
    return false;
}

static bool IRAM_ATTR on_error(twai_node_handle_t node, const twai_error_event_data_t *ev, void *ctx)
{
    (void)node;
    uint32_t bus = (uint32_t)(uintptr_t)ctx;
    s_err[bus]++;
    // Kolejnosc bitow twai_error_flags_t = ZL_TXB_* (arb, bit, form, stuff, ack).
    uint8_t flagi = (uint8_t)((ev->err_flags.arb_lost ? ZL_TXF_ARB : 0) | (ev->err_flags.bit_err ? ZL_TXF_BIT : 0) |
                              (ev->err_flags.form_err ? ZL_TXF_FORM : 0) |
                              (ev->err_flags.stuff_err ? ZL_TXF_STUFF : 0) | (ev->err_flags.ack_err ? ZL_TXF_ACK : 0));
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&s_txs_mux);
    zl_txs_blad(&s_txs, (uint8_t)bus, flagi, now);
    portEXIT_CRITICAL_ISR(&s_txs_mux);
    return false;
}

static bool IRAM_ATTR on_state(twai_node_handle_t node, const twai_state_change_event_data_t *ev, void *ctx)
{
    (void)node;
    s_state[(uint32_t)(uintptr_t)ctx] = ev->new_sta;
    return false;
}

static int pin_tx(int bus)
{
    return bus == ZL_BUS_AUTO ? CONFIG_ZL_PIN_CAN_AUTO_TX : CONFIG_ZL_PIN_CAN_BMS_TX;
}

static int pin_rx(int bus)
{
    return bus == ZL_BUS_AUTO ? CONFIG_ZL_PIN_CAN_AUTO_RX : CONFIG_ZL_PIN_CAN_BMS_RX;
}

// Wezel usuniety: ramki czekajace w jego kolejce przepadly, numeracja slotow od nowa.
static void tx_kolejka_od_nowa(int bus)
{
    portENTER_CRITICAL(&s_txs_mux);
    zl_txs_reset_kolejki(&s_txs, (uint8_t)bus);
    portEXIT_CRITICAL(&s_txs_mux);
    s_txidx[bus] = 0;
}

static esp_err_t start_node(int bus, bool listen_only)
{
    twai_onchip_node_config_t cfg = {
        .io_cfg = {
            .tx = pin_tx(bus),
            .rx = pin_rx(bus),
            .quanta_clk_out = -1,
            .bus_off_indicator = -1,
        },
        .bit_timing = {.bitrate = s_bitrate[bus], .sp_permill = 800},  // punkt próbkowania 80 % jak w aucie
        .timestamp_resolution_hz = 0,
        // -1 = ponawianie bez limitu. W ESP-IDF 6.1.1 dla ESP32-C6 (TWAI v1, twai_hal_v1.c) kazda inna
        // wartosc, takze 1..15, wlacza tryb jednorazowy (.ss = retry_cnt != -1): ramka po przegranym
        // arbitrazu albo bledzie przepadala (fw <= 0.4.0, zanik zasiegu w NASZ 14.12).
        // Zawieszenia pilnuje zl_can_pilnuj_tx.
        .fail_retry_cnt = -1,
        .tx_queue_depth = listen_only ? 0 : TX_KOLEJKA,
        .flags = {.enable_listen_only = listen_only},
    };
    // Uchwyt publikujemy dopiero po udanym starcie: po bledzie s_node zostaje NULL (zl_can_tx nic nie nada,
    // a zl_can_set_listen_only sprobuje od nowa), zamiast wiszacego, niewlaczonego wezla.
    twai_node_handle_t node = NULL;
    ESP_RETURN_ON_ERROR(twai_new_node_onchip(&cfg, &node), TAG, "węzeł %d", bus);
    twai_event_callbacks_t cbs = {
        .on_rx_done = on_rx,
        .on_tx_done = on_tx_done,
        .on_error = on_error,
        .on_state_change = on_state,
    };
    esp_err_t err = twai_node_register_event_callbacks(node, &cbs, (void *)(uintptr_t)bus);
    if (err == ESP_OK) {
        s_state[bus] = TWAI_ERROR_ACTIVE;  // przed enable: on_state moze przyjsc od razu
        err = twai_node_enable(node);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start wezla %d: %s", bus, esp_err_to_name(err));
        twai_node_delete(node);
        return err;
    }
    s_listen[bus] = listen_only;
    s_node[bus] = node;
    return ESP_OK;
}

esp_err_t zl_can_start(const zl_config_t *cfg)
{
    zl_txs_init(&s_txs);
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        zl_ring_init(&s_ring[b], s_storage[b], RING_SIZE);
        s_wezel_lock[b] = xSemaphoreCreateMutex();
        if (!s_wezel_lock[b]) {
            return ESP_ERR_NO_MEM;
        }
    }
#if CONFIG_ZL_PIN_CAN_STBY >= 0
    // Rs SN65HVD230: wysoko = listen-only (nadajnik odcięty SPRZĘTOWO, odbiornik działa),
    // nisko = pełna praca. Nisko w trybie biurkowym i w trybie NASZ (maszyna trybu).
    gpio_set_level(CONFIG_ZL_PIN_CAN_STBY, 1);
    gpio_config_t stby = {.pin_bit_mask = 1ULL << CONFIG_ZL_PIN_CAN_STBY, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&stby);
    gpio_set_level(CONFIG_ZL_PIN_CAN_STBY, cfg->biurko ? 0 : 1);
#endif
    s_bitrate[ZL_BUS_AUTO] = cfg->bitrate_auto;
    s_bitrate[ZL_BUS_BMS] = cfg->bitrate_bms;
    ESP_RETURN_ON_ERROR(start_node(ZL_BUS_AUTO, !cfg->biurko), TAG, "AUTO");
    ESP_RETURN_ON_ERROR(start_node(ZL_BUS_BMS, true), TAG, "BMS");
    g_zl.biurko = cfg->biurko;
    return ESP_OK;
}

// Usuwa wezel (jesli jest) i tworzy go od nowa w podanym trybie. Wolajacy trzyma s_wezel_lock[bus].
static esp_err_t restart_node_locked(int bus, bool listen_only)
{
    if (s_node[bus]) {
        // Węzeł w bus-off sterownik traktuje jak już zatrzymany: disable zgłasza błąd, delete przechodzi.
        twai_node_disable(s_node[bus]);
        ESP_RETURN_ON_ERROR(twai_node_delete(s_node[bus]), TAG, "usuń %d", bus);
        s_node[bus] = NULL;
    }
    tx_kolejka_od_nowa(bus);
    return start_node(bus, listen_only);
}

esp_err_t zl_can_set_listen_only(int bus, bool listen_only)
{
    if (bus < 0 || bus >= ZL_BUS_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(s_wezel_lock[bus], portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (!(s_node[bus] && s_listen[bus] == listen_only)) {
        err = restart_node_locked(bus, listen_only);
    }
    xSemaphoreGive(s_wezel_lock[bus]);
    return err;
}

bool zl_can_is_listen_only(int bus)
{
    return bus < 0 || bus >= ZL_BUS_COUNT || s_listen[bus];
}

void zl_can_rs(bool nisko)
{
#if CONFIG_ZL_PIN_CAN_STBY >= 0
    gpio_set_level(CONFIG_ZL_PIN_CAN_STBY, nisko ? 0 : 1);
#else
    (void)nisko;
#endif
}

esp_err_t zl_can_auto_listen_only(void)
{
    esp_err_t err = zl_can_set_listen_only(ZL_BUS_AUTO, true);
    zl_can_rs(false);
    g_zl.biurko = false;
    return err;
}

void zl_can_set_waiter(TaskHandle_t t)
{
    s_waiter = t;
}

int64_t zl_can_last_rx_us(int bus)
{
    return (bus >= 0 && bus < ZL_BUS_COUNT) ? s_last_rx[bus] : -1;
}

bool zl_can_tx(const zl_frame_t *f)
{
    int bus = f->bus;
    if (bus < 0 || bus >= ZL_BUS_COUNT || !s_wezel_lock[bus]) {
        return false;
    }
    // Nie czekamy: zamek trzyma tylko usuwanie/tworzenie wezla (restart, zmiana trybu).
    if (xSemaphoreTake(s_wezel_lock[bus], 0) != pdTRUE) {
        portENTER_CRITICAL(&s_txs_mux);
        zl_txs_odrzuc(&s_txs, (uint8_t)bus, f->id);
        portEXIT_CRITICAL(&s_txs_mux);
        return false;
    }
    bool ok = tx_locked(bus, f);
    xSemaphoreGive(s_wezel_lock[bus]);
    return ok;
}

static bool tx_locked(int bus, const zl_frame_t *f)
{
    if (s_listen[bus] || !s_node[bus]) {
        return false;
    }
    // Kolejka sterownika ma 8 miejsc (+1 ramka w buforze sprzetowym), slotow jest 16: slot jest zajmowany
    // tylko po przyjeciu ramki przez sterownik, wiec nigdy nie nadpiszemy ramki, ktora jeszcze czeka.
    uint8_t idx = s_txidx[bus];
    portENTER_CRITICAL(&s_txs_mux);
    bool pelno = s_txs.kol[bus].oczekuje >= TX_SLOTS - 1;
    if (pelno) {
        zl_txs_odrzuc(&s_txs, (uint8_t)bus, f->id);
    } else {
        zl_txs_zlec(&s_txs, (uint8_t)bus, idx, f->id, esp_timer_get_time());
    }
    portEXIT_CRITICAL(&s_txs_mux);
    if (pelno) {
        return false;
    }
    tx_slot_t *slot = &s_txbuf[bus][idx];
    slot->f = *f;
    slot->tx = (twai_frame_t){
        .header = {
            .id = f->id,
            .dlc = f->dlc,
            .ide = (f->flags & ZL_FLAG_EXT) != 0,
            .rtr = (f->flags & ZL_FLAG_RTR) != 0,
        },
        .buffer = slot->f.data,
        .buffer_len = f->dlc,
    };
    if (twai_node_transmit(s_node[bus], &slot->tx, 0) != ESP_OK) {
        portENTER_CRITICAL(&s_txs_mux);
        zl_txs_cofnij(&s_txs, (uint8_t)bus, idx);
        portEXIT_CRITICAL(&s_txs_mux);
        return false;  // slot nieuzyty, indeks stoi
    }
    portENTER_CRITICAL(&s_txs_mux);
    zl_txs_przyjeta(&s_txs, (uint8_t)bus, idx);
    portEXIT_CRITICAL(&s_txs_mux);
    s_txidx[bus] = (uint8_t)((idx + 1) % TX_SLOTS);
    return true;
}

zl_ring_t *zl_can_ring(int bus)
{
    return &s_ring[bus];
}

void zl_can_odzyskaj_busoff(void)
{
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        // Zamek tylko przy faktycznym bus-off: brany co tick na zdrowej magistrali odrzucalby ramki
        // TLUMACZA (zl_can_tx nie czeka). s_node/s_listen zmienia tylko to zadanie, wiec odczyt bez zamka jest
        // spojny; stan sprawdzamy ponownie pod zamkiem.
        if (!(s_node[b] && !s_listen[b] && s_state[b] == TWAI_ERROR_BUS_OFF)) {
            continue;
        }
        xSemaphoreTake(s_wezel_lock[b], portMAX_DELAY);
        // Bus-off możliwy tylko, gdy węzeł nadaje/potwierdza; listen-only nigdy tam nie trafia.
        if (s_node[b] && !s_listen[b] && s_state[b] == TWAI_ERROR_BUS_OFF) {
            twai_node_recover(s_node[b]);
        }
        xSemaphoreGive(s_wezel_lock[b]);
    }
}

void zl_can_anuluj(uint8_t maska)
{
    __atomic_fetch_or(&s_anuluj, (uint32_t)maska, __ATOMIC_RELAXED);
}

esp_err_t zl_can_pilnuj_tx(void)
{
    esp_err_t wynik = ESP_OK;
    uint32_t anuluj = __atomic_exchange_n(&s_anuluj, 0, __ATOMIC_RELAXED);
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        bool cofnieta = (anuluj >> b) & 1u;
        // Swiezy czas, nie ten z poczatku petli zadania trybu: zastosuj() mogl w miedzyczasie spac,
        // a TLUMACZ zlecic nowe ramki (inaczej ich wiek bylby ujemny).
        portENTER_CRITICAL(&s_txs_mux);
        bool czysc = zl_txs_trzeba_czyscic(&s_txs, (uint8_t)b, esp_timer_get_time(), TX_ZAWIESZ_US, cofnieta);
        portEXIT_CRITICAL(&s_txs_mux);
        if (!czysc) {
            continue;  // zwykle: zdrowa magistrala, przy cofnieciu zgody kolejka juz pusta
        }
        // Ostateczna decyzja pod zamkiem wezla: TLUMACZ nie dolozy juz ramki, a glowa mogla w miedzyczasie
        // przejsc (on_tx_done) - wtedy nie restartujemy. Zostaje okno rzedu us miedzy ponownym sprawdzeniem
        // a twai_node_disable; przegrana w nim kosztuje tylko ramki, ktore i tak juz czekaly.
        xSemaphoreTake(s_wezel_lock[b], portMAX_DELAY);
        uint32_t id = ZL_TXS_ODBIOR;
        uint8_t nbl = 0;
        portENTER_CRITICAL(&s_txs_mux);
        int64_t t = esp_timer_get_time();
        czysc = zl_txs_trzeba_czyscic(&s_txs, (uint8_t)b, t, TX_ZAWIESZ_US, cofnieta);
        int64_t wiek = zl_txs_najstarsza(&s_txs, (uint8_t)b, t, &id, &nbl);
        uint32_t czeka = s_txs.kol[b].oczekuje;
        portEXIT_CRITICAL(&s_txs_mux);
        if (!czysc) {
            xSemaphoreGive(s_wezel_lock[b]);
            continue;
        }
        bool zawieszone = wiek >= TX_ZAWIESZ_US;
        esp_err_t err = ESP_OK;
        uint32_t stan = s_state[b];
        if (s_node[b] && !s_listen[b]) {  // w nasluchu nie ma czego przerywac
            err = restart_node_locked(b, false);
            if (zawieszone) {
                s_tx_restart[b]++;
            } else {
                s_tx_anul[b]++;
            }
            s_tx_restart_od_logu[b]++;
        } else {
            tx_kolejka_od_nowa(b);
        }
        xSemaphoreGive(s_wezel_lock[b]);
        if (err != ESP_OK) {
            zl_event("TX %s restart wezla NIEUDANY (%s)", bus_nazwa(b), esp_err_to_name(err));
            wynik = err;
            continue;
        }
        if (s_tx_restart_log_us[b] < 0 || t - s_tx_restart_log_us[b] >= TX_ZAWIESZ_LOG_US) {
            s_tx_restart_log_us[b] = t;
            zl_event("TX %s %s: %03lX czeka %lld ms (w kolejce %lu), bledow %u, stan %lu - restart wezla (%lu od ost.)",
                     bus_nazwa(b), zawieszone ? "zawieszone" : "cofnieta zgoda", (unsigned long)id,
                     (long long)(wiek > 0 ? wiek / 1000 : 0), (unsigned long)czeka, (unsigned)nbl, (unsigned long)stan,
                     (unsigned long)s_tx_restart_od_logu[b]);
            s_tx_restart_od_logu[b] = 0;
        }
    }
    return wynik;
}


void zl_can_loguj_bledy(int max_linii)
{
    zl_txs_blad_t r[8];
    int n = 0;
    uint32_t pominiete = 0;
    uint8_t flagi_pominietych = 0;
    for (;;) {
        zl_txs_blad_t x;
        portENTER_CRITICAL(&s_txs_mux);
        bool jest = zl_txs_pobierz_blad(&s_txs, &x);
        portEXIT_CRITICAL(&s_txs_mux);
        if (!jest) {
            break;
        }
        if (n < max_linii && n < (int)(sizeof(r) / sizeof(r[0]))) {
            r[n++] = x;
        } else {
            pominiete++;
            flagi_pominietych |= x.flagi;
        }
    }
    portENTER_CRITICAL(&s_txs_mux);
    uint32_t zgubione = s_txs.rej_zgubione;
    s_txs.rej_zgubione = 0;
    portEXIT_CRITICAL(&s_txs_mux);
    for (int i = 0; i < n; i++) {
        char id[12];
        if (r[i].id == ZL_TXS_ODBIOR) {
            snprintf(id, sizeof(id), "odbior");
        } else {
            // "?" = przypisanie wstepne (wpis odebrany, zanim wiadomo, czy sterownik przyjal ramke)
            snprintf(id, sizeof(id), "%03lX%s", (unsigned long)r[i].id, r[i].wst_slot ? "?" : "");
        }
        zl_event("TXERR %s %s t=%lld.%06lld%s%s%s%s%s", bus_nazwa(r[i].bus), id, (long long)(r[i].t_us / 1000000),
                 (long long)(r[i].t_us % 1000000), (r[i].flagi & ZL_TXF_ARB) ? " arb" : "",
                 (r[i].flagi & ZL_TXF_BIT) ? " bit" : "", (r[i].flagi & ZL_TXF_FORM) ? " form" : "",
                 (r[i].flagi & ZL_TXF_STUFF) ? " stuff" : "", (r[i].flagi & ZL_TXF_ACK) ? " ack" : "");
    }
    if (pominiete || zgubione) {
        zl_event("TXERR +%lu pominietych +%lu zgubionych (rodzaje:%s%s%s%s%s)", (unsigned long)pominiete,
                 (unsigned long)zgubione, (flagi_pominietych & ZL_TXF_ARB) ? " arb" : "",
                 (flagi_pominietych & ZL_TXF_BIT) ? " bit" : "", (flagi_pominietych & ZL_TXF_FORM) ? " form" : "",
                 (flagi_pominietych & ZL_TXF_STUFF) ? " stuff" : "", (flagi_pominietych & ZL_TXF_ACK) ? " ack" : "");
    }
}

// Okno minutowe wypisywane krokami (zl_can_minuta_krok), zeby seria linii nie przepelnila kolejki zdarzen
// (32 miejsca): zadanie zapisu ma wyzszy priorytet niz zadanie "zdarzenia" i miedzy krokami oddaje procesor.
static zl_txstat_t s_okno;   // ~3 KB, tylko zadanie zapisu
static int s_okno_krok = -1; // -1 = nic do wypisania; 0..MAX_ID-1 = ID; MAX_ID = bledy odbioru; MAX_ID+1 = TXSTAT

void zl_can_minuta_start(bool loguj)
{
    portENTER_CRITICAL(&s_txs_mux);
    zl_txs_zrzut(&s_txs, &s_okno);
    portEXIT_CRITICAL(&s_txs_mux);
    // loguj=false: samo wyzerowanie okna (poza sesja). Niedokonczone poprzednie okno (nie powinno sie zdarzyc
    // - krokow jest najwyzej 26, a okno trwa minute) zastepujemy nowym.
    s_okno_krok = loguj ? 0 : -1;
}

bool zl_can_minuta_krok(void)
{
    if (s_okno_krok < 0) {
        return false;
    }
    if (s_okno_krok < ZL_TXS_MAX_ID) {
        int i = zl_txs_nastepny(&s_okno, s_okno_krok);
        if (i < ZL_TXS_MAX_ID) {
            const zl_txs_id_t *e = &s_okno.ids[i];
            // Dwie linie, zeby nawet przy maksymalnych licznikach zmiescily sie w zdarzeniu.
            zl_event("TXID %s %03lX ok=%lu pon=%lu utr=%lu odrz=%lu seria=%lu", bus_nazwa(e->bus),
                     (unsigned long)e->id, (unsigned long)e->ok, (unsigned long)e->ponowione,
                     (unsigned long)e->utracone, (unsigned long)e->odrzucone, (unsigned long)e->seria_max);
            zl_event("TXBL %s %03lX a/b/f/s/k=%lu/%lu/%lu/%lu/%lu opoz=%luus przerwa=%lums", bus_nazwa(e->bus),
                     (unsigned long)e->id, (unsigned long)e->bledy[ZL_TXB_ARB], (unsigned long)e->bledy[ZL_TXB_BIT],
                     (unsigned long)e->bledy[ZL_TXB_FORM], (unsigned long)e->bledy[ZL_TXB_STUFF],
                     (unsigned long)e->bledy[ZL_TXB_ACK], (unsigned long)e->opoz_max_us,
                     (unsigned long)(e->przerwa_max_us / 1000));
            s_okno_krok = i + 1;
            return true;
        }
        s_okno_krok = ZL_TXS_MAX_ID;
    }
    if (s_okno_krok == ZL_TXS_MAX_ID) {  // najwyzej 2 linie
        for (int b = 0; b < ZL_BUS_COUNT; b++) {
            const uint32_t *o = s_okno.bledy_odbioru[b];
            if (o[0] || o[1] || o[2] || o[3] || o[4]) {
                zl_event("TXBL %s odbior a/b/f/s/k=%lu/%lu/%lu/%lu/%lu", bus_nazwa(b), (unsigned long)o[0],
                         (unsigned long)o[1], (unsigned long)o[2], (unsigned long)o[3], (unsigned long)o[4]);
            }
        }
        s_okno_krok = ZL_TXS_MAX_ID + 1;
        return true;
    }
    for (int b = 0; b < ZL_BUS_COUNT; b++) {  // narastajaco od startu, linia na magistrale
        zl_event("TXSTAT %s ok=%lu fail=%lu pon=%lu odrz=%lu restart=%lu anul=%lu%s", bus_nazwa(b),
                 (unsigned long)s_tx_ok[b], (unsigned long)s_tx_fail[b], (unsigned long)s_tx_ponowione[b],
                 (unsigned long)g_zl.tx_odrzucone[b], (unsigned long)s_tx_restart[b], (unsigned long)s_tx_anul[b],
                 (b == ZL_BUS_COUNT - 1 && s_okno.bez_miejsca) ? " bez_miejsca!" : "");
    }
    s_okno_krok = -1;
    return false;
}

void zl_can_update_stats(void)
{
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        g_zl.rx[b] = s_rx[b];
        g_zl.dropped[b] = s_ring[b].dropped;
        g_zl.ring_peak[b] = s_ring[b].peak;
        g_zl.bus_errors[b] = s_err[b];
        g_zl.bus_state[b] = s_state[b];
        g_zl.tx_ok[b] = s_tx_ok[b];
        g_zl.tx_fail[b] = s_tx_fail[b];
        g_zl.tx_ponowione[b] = s_tx_ponowione[b];
        g_zl.tx_restart[b] = s_tx_restart[b];
        g_zl.tx_anul[b] = s_tx_anul[b];
    }
}
