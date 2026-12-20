// Wspólny stan rejestratora: liczniki, flagi dla diod i strony WWW, dziennik zdarzeń.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ramka.h"

#define ZL_FW_VERSION "0.6.0"

typedef struct {
    // flagi (zapis: jedno zadanie, odczyt: wszyscy)
    volatile bool sd_ok;
    volatile bool sd_full;
    volatile bool session_active;
    volatile bool wake_alarm;
    volatile bool kl15;
    volatile bool switch_ours;
    volatile bool relay_fault;
    volatile bool time_valid;
    volatile bool wifi_up;
    volatile bool biurko;          // AUTO potwierdza ramki (tryb testu na biurku)
    // liczniki
    volatile uint32_t session_no;
    volatile uint32_t part_no;
    volatile uint32_t rx[ZL_BUS_COUNT];
    volatile uint32_t dropped[ZL_BUS_COUNT];
    volatile uint32_t ring_peak[ZL_BUS_COUNT];
    volatile uint32_t bus_errors[ZL_BUS_COUNT];
    volatile uint32_t bus_state[ZL_BUS_COUNT];  // twai_error_state_t
    volatile uint32_t wake_attempts;
    volatile uint32_t wake_fails;
    volatile uint64_t session_bytes;
    volatile uint64_t sd_free;
    volatile uint64_t sd_total;
    volatile int8_t   rssi;
    // tryb / tlumacz (fw 0.2.0)
    volatile uint8_t  tryb;            // zl_tryb_stan_t
    volatile bool     tryb_czeka;      // zadanie S1 czeka na sen auta
    volatile bool     tryb_usterka;    // styk nie potwierdzil / puscil / przyklejony
    volatile bool     styki;           // K2b: styki zalaczone
    volatile bool     nadawanie;       // silnik nadaje do auta
    volatile bool     bms_cicho;
    volatile bool     kolizja;         // obca ramka z naszym ID (czerwona ciagla do zmiany trybu)
    volatile bool     obcy_tlumacz;    // stary tlumacz zywy na U2 w trybie NASZ (373/UDS)
    volatile bool     radio;           // Wi-Fi wlaczone
    volatile bool     ap_aktywny;
    volatile bool     auto_spi;
    volatile uint32_t tx_ok[ZL_BUS_COUNT];
    volatile uint32_t tx_fail[ZL_BUS_COUNT];
    volatile uint32_t tx_odrzucone[ZL_BUS_COUNT];  // zl_can_tx zwrocil false
    volatile uint32_t cfg_wersja;
    // fw 0.4.0: sterowanie PUSZKA/AUTOMAT, kontrolka "kto tlumaczy", radio wg pobierania
    volatile bool     bateria_milczy;      // w tym budzeniu minelo alarm_s bez 0x0F8 (zl_wake_bateria_milczy)
    volatile bool     zadanie_nasz;        // czego chce maszyna trybu (po regulach sterowania)
    volatile bool     sterowanie_automat;  // cfg `sterowanie` (false = PUSZKA)
    volatile uint32_t alarm_s;             // cfg `alarm_s`
    volatile uint8_t  kto;                 // zl_kto_t: kto faktycznie tlumaczy
    volatile uint8_t  wstrzymane;          // ile ramek do auta wstrzymanych przez brak zrodla (zywy BMS)
    volatile uint32_t ost_pobranie_s;      // sekunda od startu (+1) ostatniego pobierania plikow; 0 = nie bylo
    // fw 0.5.0: ponawianie nadawania (A1/A2) i diagnostyka karty SD (A3)
    volatile uint32_t tx_ponowione[ZL_BUS_COUNT];  // potwierdzone po >= 1 bledzie w trakcie nadawania
    volatile uint32_t tx_restart[ZL_BUS_COUNT];    // restarty wezla przez zawieszone nadawanie
    volatile uint32_t tx_anul[ZL_BUS_COUNT];       // restarty wezla po cofnieciu zgody (czekajace ramki wyrzucone)
    volatile uint32_t sd_bledy;            // bledy zapisu (kazdy = odmontowanie karty)
    volatile uint32_t sd_remonty;          // udane ponowne zamontowania
    volatile uint32_t sd_dziura_max_ms;    // najdluzszy czas bez karty (od bledu do zamontowania)
    volatile uint32_t sd_ramki_bez_pliku;  // linie logu sesji (rx i nasze tx) utracone albo niepewne (brak fsync)
    volatile uint32_t sd_ponowienia;       // fw 0.6.0: ponowne otwarcia pliku po bledzie karty (bez odmontowania)
    volatile uint32_t sd_ponowienia_ok;    // operacje (fopen/fwrite/fsync) udane po ponowieniu - zapis poszedl dalej w
                                           // tym samym pliku; linie sprzed ostatniego fsync i tak w sd_ramki_bez_pliku
    volatile uint32_t zdarzenia_zgubione;  // zdarzenia, ktore nie trafia na karte: pelna kolejka albo pelna
                                           // paczka w czasie bez karty (linia tylko w pamieci/konsoli)
} zl_status_t;

extern zl_status_t g_zl;

// Pierwsze wywołanie w app_main, przed jakimkolwiek zl_event.
void zl_stan_init(void);

// Zdarzenie do /sd/zdarzenia.txt + konsola + ostatnie 24 w pamięci (strona WWW).
// Bezpieczne z dowolnego zadania (nie z przerwania).
void zl_event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Ostatnie zdarzenia od najstarszego; callback dostaje kolejne linie.
void zl_events_recent(void (*cb)(const char *line, void *ctx), void *ctx);

// Ustawiane przez moduł zapisu, gdy karta jest gotowa (NULL = brak karty).
void zl_event_set_file(const char *path);

// Bieżący czas lokalny "2026-11-20 08:15:03" albo kreski, gdy brak synchronizacji.
void zl_time_str(char *out, size_t cap);
