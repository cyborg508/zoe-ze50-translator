// KL15, przełącznik S1, styk stanu przekaźnika, maszyna trybu, sterowanie REL/Rs/węzłami, kontrolki, radio.
#pragma once

#include "konfig.h"

// Najwcześniej w app_main: przekaźnik wyłączony, kontrolki zgaszone.
void zl_io_early_init(void);

// Zadanie 10 ms: wejścia z filtrem drgań, maszyna trybu (S1=NASZ przy starcie => NASZ od razu),
// REL/Rs/węzły/nadawanie, usterki przekaźnika, miganie, gaszenie radia po uśnięciu.
void zl_io_start(const zl_config_t *cfg);

// Na żywo po zapisie cfg: cisza_s, wifi_po_usnieciu_min, wifi_po_pobraniu_min, sterowanie, uds_bms,
// budz_bms, bez_nadawania.
void zl_io_parametry(const zl_config_t *cfg);
