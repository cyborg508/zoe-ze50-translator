// Konfiguracja: NVS (flash) jest źródłem prawdy. /sd/zoe.cfg importowany przy starcie tylko,
// gdy NVS pusty albo `wersja` w pliku większa. Zapis z WWW: wersja+1, NVS + karta.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "konfig.h"

#define ZL_CFG_MAX 4096

void        zl_ust_init(void);                       // otwiera NVS (po nvs_flash_init)
void        zl_ust_load(zl_config_t *cfg);           // NVS -> cfg; brak = domyślne + wzór
bool        zl_ust_import_z_karty(zl_config_t *cfg); // po zl_sd_mount; true = zaimportowano (nowsza wersja)
const char *zl_ust_tekst(void);                      // bieżący tekst (do WWW)
// Zapis z WWW. 0 = OK (cfg_out = nowa konfiguracja); >0 = numer błędnej linii; -1 = za długie/błąd NVS.
int         zl_ust_zapisz(const char *tekst, zl_config_t *cfg_out);
// fw 0.6.0: ostatni numer sesji nagrania w NVS (trwaly - pusta albo inna karta nie zeruje numeracji).
// false = blad odczytu (NVS niedostepny albo inny blad niz brak klucza) - numer nieznany, nie nadpisywac.
// true: *n = numer (0 = jeszcze nie zapisany). Zapis tylko poza nadawaniem (koniec sesji): zapis do flash
// wstrzymuje kod spoza IRAM.
bool        zl_ust_numer_sesji(uint32_t *n);
bool        zl_ust_zapisz_numer_sesji(uint32_t n);
// Czy zmiana ze `stara` na `nowa` wymaga restartu (Wi-Fi, IP, AP, bitrate, http_haslo, ntp, biurko).
bool        zl_ust_wymaga_restartu(const zl_config_t *stara, const zl_config_t *nowa);
