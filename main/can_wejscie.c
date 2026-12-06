#include "can_wejscie.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "sdkconfig.h"
#include "stan.h"

#define RING_SIZE 256   // ~170 ms przy 1500 ramek/s; opróżnia go zadanie TLUMACZ (prio 20, budzone z ISR)
#define TX_SLOTS  16    // bufor ramki musi żyć do on_tx_done — sloty rotacyjne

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
    return false;
}

static bool IRAM_ATTR on_error(twai_node_handle_t node, const twai_error_event_data_t *ev, void *ctx)
{
    (void)node;
    (void)ev;
    s_err[(uint32_t)(uintptr_t)ctx]++;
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
        .fail_retry_cnt = 0,
        .tx_queue_depth = listen_only ? 0 : 8,
        .flags = {.enable_listen_only = listen_only},
    };
    ESP_RETURN_ON_ERROR(twai_new_node_onchip(&cfg, &s_node[bus]), TAG, "węzeł %d", bus);
    twai_event_callbacks_t cbs = {
        .on_rx_done = on_rx,
        .on_tx_done = on_tx_done,
        .on_error = on_error,
        .on_state_change = on_state,
    };
    ESP_RETURN_ON_ERROR(twai_node_register_event_callbacks(s_node[bus], &cbs, (void *)(uintptr_t)bus), TAG,
                        "callbacki %d", bus);
    ESP_RETURN_ON_ERROR(twai_node_enable(s_node[bus]), TAG, "start %d", bus);
    s_state[bus] = TWAI_ERROR_ACTIVE;
    s_listen[bus] = listen_only;
    return ESP_OK;
}

esp_err_t zl_can_start(const zl_config_t *cfg)
{
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        zl_ring_init(&s_ring[b], s_storage[b], RING_SIZE);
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

esp_err_t zl_can_set_listen_only(int bus, bool listen_only)
{
    if (bus < 0 || bus >= ZL_BUS_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_node[bus] && s_listen[bus] == listen_only) {
        return ESP_OK;
    }
    // Węzeł w bus-off sterownik traktuje jak już zatrzymany: disable zgłasza błąd, delete przechodzi.
    twai_node_disable(s_node[bus]);
    ESP_RETURN_ON_ERROR(twai_node_delete(s_node[bus]), TAG, "usuń %d", bus);
    s_node[bus] = NULL;
    return start_node(bus, listen_only);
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
    if (bus < 0 || bus >= ZL_BUS_COUNT || s_listen[bus] || !s_node[bus]) {
        return false;
    }
    // Kolejka ma 8 miejsc, slotow jest 16: slot jest zajmowany tylko po przyjeciu ramki przez sterownik,
    // wiec nigdy nie nadpiszemy ramki, ktora jeszcze czeka na nadanie.
    tx_slot_t *slot = &s_txbuf[bus][s_txidx[bus]];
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
        return false;  // slot nieuzyty, indeks stoi
    }
    s_txidx[bus] = (uint8_t)((s_txidx[bus] + 1) % TX_SLOTS);
    return true;
}

zl_ring_t *zl_can_ring(int bus)
{
    return &s_ring[bus];
}

void zl_can_odzyskaj_busoff(void)
{
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        // Bus-off możliwy tylko, gdy węzeł nadaje/potwierdza; listen-only nigdy tam nie trafia.
        if (s_node[b] && !s_listen[b] && s_state[b] == TWAI_ERROR_BUS_OFF) {
            twai_node_recover(s_node[b]);
        }
    }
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
    }
}
