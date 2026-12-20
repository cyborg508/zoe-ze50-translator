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

// Odzyskiwanie z bus-off. Wolac WYLACZNIE z zadania-wlasciciela wezlow (wejscia.c) - tylko ono zmienia
// s_node/s_listen. Zamek wezla (wspolny z zl_can_tx) brany jest tylko przy faktycznym bus-off.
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

// Nadanie bez czekania (kolejka sprzętowa, 8 ramek). false = kolejka pełna, węzeł w nasłuchu
// albo właśnie restartowany. Ramka jest ponawiana przez sterownik bez limitu (fw 0.5.0).
bool zl_can_tx(const zl_frame_t *f);

// Bezpiecznik ponawiania: ramka czekajaca > 200 ms (brak ACK, uszkodzona magistrala) albo cofnieta zgoda
// na nadawanie (zl_can_anuluj) przy niepustej kolejce = restart wezla, ktory czysci kolejke.
// Wolac WYLACZNIE z zadania-wlasciciela wezlow (wejscia.c). Blad = wezel nie wstal.
esp_err_t zl_can_pilnuj_tx(void);  // czas czyta sam (swiezy, pod sekcja krytyczna)

// TLUMACZ: zestaw albo ramka stracily zgode na nadawanie (maska 1 << ZL_BUS_*, zl_silnik_t.cofniete). Ramki juz
// zlecone sterownikowi nie moga wyjsc pozniej - zadanie trybu wyczysci kolejke w nastepnym zl_can_pilnuj_tx
// (zwykle <= 10 ms). Wyjatek: zmiana trybu wylaczajaca wezel (zastosuj/przelot_awaryjny w wejscia.c) czeka
// 30 ms, az TLUMACZ skonczy tick, i usuwa wezel - kolejka znika wtedy razem z nim (<= ~30 ms).
// Restart wezla wyrzuca cala kolejke tej magistrali, takze ramki innych zestawow (np. zapytanie UDS).
void zl_can_anuluj(uint8_t maska);

// Rejestr bledow magistrali -> zdarzenia "TXERR" (najwyzej max_linii, reszta jedna linia zbiorcza).
// Wolac z zadania (nie z przerwania), np. raz na sekunde.
void zl_can_loguj_bledy(int max_linii);

// Okno minutowe statystyk nadawania: zrzut i wyzerowanie okna. loguj=true: linie "TXID"/"TXBL" (per ID)
// i "TXSTAT" wypisuje potem zl_can_minuta_krok - wolac raz na petle zadania zapisu (najwyzej 2 linie na krok).
void zl_can_minuta_start(bool loguj);
bool zl_can_minuta_krok(void);  // true = zostalo jeszcze cos do wypisania
