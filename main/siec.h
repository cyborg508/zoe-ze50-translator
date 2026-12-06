// Wi-Fi w garażu: czas z NTP, strona WWW (stan, pobieranie logów, aktualizacja), ntfy.
#pragma once

#include <stdbool.h>
#include "konfig.h"

// Nic nie robi, gdy cfg->wifi_ssid jest puste.
void zl_net_start(const zl_config_t *cfg);

// Kolejkuje powiadomienie ntfy (wyśle po połączeniu z Wi-Fi). Bez ntfy_url — nic nie robi.
// Tytuł tylko ASCII (nagłówek HTTP).
void zl_net_notify(const char *title, const char *body);

// Włącza/wyłącza radio Wi-Fi (po uśnięciu auta gasimy, by nie ciągnąć akumulatora).
void zl_net_radio(bool on);

// Ustawienia działające bez restartu (ntfy, http_haslo nie).
void zl_net_parametry(const zl_config_t *cfg);
