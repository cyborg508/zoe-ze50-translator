// Karta SD: montowanie, ustawienia, pliki sesji i zadanie zapisu ramek.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "konfig.h"

#define ZL_SD_ROOT "/sd"
#define ZL_LOG_DIR ZL_SD_ROOT "/log"

// Montuje kartę (bez formatowania). true = karta gotowa.
bool zl_sd_mount(void);

// Czyta /sd/zoe.cfg do bufora: 1 = ok, 0 = brak pliku, -1 = plik za duzy (>= cap) albo blad odczytu.
int zl_sd_czytaj_cfg(char *buf, size_t cap);
bool zl_sd_zapisz_cfg(const char *tekst);

// Startuje zadanie zapisu (sesje z ringu logu TŁUMACZA, statystyki, tryb biurkowy).
void zl_storage_start(const zl_config_t *cfg);

// Na żywo po zapisie cfg: cisza_s, max_mb (sesja), ntfy w komunikatach.
void zl_storage_parametry(const zl_config_t *cfg);

// Domyka bieżącą sesję (przed restartem po aktualizacji firmware).
void zl_storage_shutdown(void);

// Nazwa pliku jest bezpieczna do użycia w ścieżce (tylko [a-z0-9_.-], bez "..").
bool zl_safe_name(const char *name);
