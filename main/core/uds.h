// ISO-TP (ISO 15765-2) i zapytania UDS 22 DD DD do BMS ZE50.
// Skladanie odpowiedzi jest BIERNE: dziala takze, gdy pyta ktos inny (stary tlumacz).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ramka.h"
#include "slownik.h"

#define ZL_ISOTP_MAX 64

typedef struct {
    uint32_t id;           // ID odpowiedzi, ktorego sluchamy
    uint8_t  buf[ZL_ISOTP_MAX];
    uint16_t len;          // zebrane bajty
    uint16_t oczekiwane;   // dlugosc calej wiadomosci
    uint8_t  nast_sn;      // oczekiwany numer sekwencji CF
    bool     w_toku;
    int64_t  t_us;         // czas FF (porzucenie po 1 s)
} zl_isotp_rx_t;

void zl_isotp_init(zl_isotp_rx_t *r, uint32_t id);
// Kazda ramka z magistrali. 0 = nic; 1 = kompletna wiadomosc w *msg/*len;
// 2 = odebrano First Frame (nadawca zapytania powinien wyslac flow control), *msg = 2 bajty po SID
int  zl_isotp_odbior(zl_isotp_rx_t *r, const zl_frame_t *f, const uint8_t **msg, uint16_t *len);

typedef struct {
    const zl_uds_lista_t *l;
    uint8_t  idx;
    bool     czeka;
    int64_t  t_wyslano_us;
    int64_t  t_nastepne_us;
    int64_t  okres_us, timeout_us;
    uint32_t wyslane, odpowiedzi, bez_odp;
    bool     wlaczone;
} zl_uds_t;

void zl_uds_init(zl_uds_t *u, const zl_uds_lista_t *l, uint32_t okres_ms);
void zl_uds_wlacz(zl_uds_t *u, bool on);
// Na tick: 1 = zapytanie w *out, 0 = nic. Kolejne zapytanie po odpowiedzi albo po 100 ms bez niej.
int  zl_uds_tick(zl_uds_t *u, int64_t now_us, zl_frame_t *out);
// Odebrana odpowiedz na DID. true = to odpowiedz na NASZE zapytanie.
bool zl_uds_odpowiedz(zl_uds_t *u, uint16_t did, int64_t now_us);
uint16_t zl_uds_czeka_na(const zl_uds_t *u);  // 0 = nie czekamy
void zl_uds_flow_control(const zl_uds_lista_t *l, zl_frame_t *out);  // 30 00 00 + AA
