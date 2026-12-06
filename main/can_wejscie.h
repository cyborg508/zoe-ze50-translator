// Odbiór z obu magistral CAN (dwa kontrolery TWAI ESP32-C6) do buforów pierścieniowych,
// nadawanie z kolejki sprzętowej, przełączanie węzłów nasłuch/normalny, Rs transceiverów.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "konfig.h"
#include "ring.h"

#define ZL_NOTIFY_RX   (1u << 0)  // bit powiadomienia: odebrano ramkę
#define ZL_NOTIFY_TICK (1u << 1)  // bit powiadomienia: tick nadawania

// Startuje oba węzły. AUTO w trybie listen-only, chyba że cfg->biurko (wtedy potwierdza ACK).
// BMS zawsze startuje w listen-only. Nadawanie dopiero po zl_can_set_listen_only(bus, false).
esp_err_t zl_can_start(const zl_config_t *cfg);

// Koniec trybu biurkowego: AUTO z powrotem na listen-only, Rs wysoko.
esp_err_t zl_can_auto_listen_only(void);

zl_ring_t *zl_can_ring(int bus);

// Przepisuje liczniki sterownika do g_zl (tylko kopia, bezpieczne z kazdego zadania).
void zl_can_update_stats(void);

// Odzyskiwanie z bus-off. Wolac WYLACZNIE z zadania-wlasciciela wezlow (wejscia.c), nigdy rownolegle
// z zl_can_set_listen_only.
void zl_can_odzyskaj_busoff(void);

// Zadanie budzone z przerwania po każdej odebranej ramce (xTaskNotify bit ZL_NOTIFY_RX).
void zl_can_set_waiter(TaskHandle_t t);

// Czas ostatniej ODEBRANEJ ramki (esp_timer), -1 = jeszcze nic.
int64_t zl_can_last_rx_us(int bus);

// Przełącza węzeł: listen_only=false = normalny (TX, ACK). Wołać tylko, gdy nic nie nadajemy.
esp_err_t zl_can_set_listen_only(int bus, bool listen_only);
bool zl_can_is_listen_only(int bus);

// Rs obu SN65HVD230: nisko = nadajniki włączone.
void zl_can_rs(bool nisko);

// Nadanie bez czekania (kolejka sprzętowa, 8 ramek). false = kolejka pełna albo węzeł w nasłuchu.
bool zl_can_tx(const zl_frame_t *f);
