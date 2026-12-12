// Zadanie TŁUMACZ: konsumuje ringi ISR obu magistral, karmi silnik słownika i strażnika budzenia,
// nadaje ramki na tick 10 ms, produkuje ring logu dla zadania ZAPIS. Najwyższy priorytet.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "konfig.h"
#include "ring.h"
#include "silnik.h"

void zl_tlumacz_start(const zl_config_t *cfg);                        // po zl_can_start
zl_ring_t *zl_tlumacz_log_ring(void);                                  // konsument: zapis.c
void zl_tlumacz_w_nasz(bool w_nasz, bool auto_on, bool budz_on, bool uds_on);
void zl_tlumacz_parametry(const zl_config_t *cfg);                     // na żywo po zapisie cfg
void zl_tlumacz_czas_unix(int64_t unix_s);                             // po NTP (ramka 0x376)
// Kopia stanu silnika sprzed ≤500 ms (bezpieczna z innego zadania: WWW, STAT).
void zl_tlumacz_migawka(zl_silnik_t *kopia);
// Liczniki tłumacza do linii STAT.
void zl_tlumacz_stat(char *out, size_t cap);
// Ostatni konflikt "<czas> <auto|bms> <ID>#<dane>" ("" = nie bylo) i surowa ostatnia 0x388 z BMS (hex, "" = brak).
void zl_tlumacz_konflikt_ost(char *out, size_t cap);
void zl_tlumacz_r388(char *out, size_t cap);
