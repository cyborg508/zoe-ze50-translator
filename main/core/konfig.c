#include "konfig.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

const char ZL_CFG_WZOR[] =
    "# Rejestrator/tlumacz CAN Zoe - ustawienia. Linie z # to komentarze (tylko cale linie).\n"
    "# Zrodlem prawdy jest pamiec ESP (NVS). Ten plik z karty jest importowany tylko,\n"
    "# gdy ma WIEKSZA wersje niz zapisana w ESP. Zapis przez WWW podnosi wersje sam.\n"
    "# Po zmianie przez WWW: ustawienia sieci, AP i CAN dzialaja po restarcie, reszta od razu.\n"
    "wersja = 1\n"
    "\n"
    "# Wi-Fi domowe (klient). Puste wifi_ssid = tylko wlasny punkt dostepowy.\n"
    "wifi_ssid =\n"
    "wifi_haslo =\n"
    "# Druga siec, np. hotspot telefonu (opcjonalnie; laczy sie po DHCP).\n"
    "wifi2_ssid =\n"
    "wifi2_haslo =\n"
    "# Staly adres w sieci domowej (puste ip = DHCP).\n"
    "ip = 192.168.0.190\n"
    "maska = 255.255.255.0\n"
    "brama = 192.168.0.1\n"
    "dns = 192.168.0.1\n"
    "# Wlasny punkt dostepowy poza domem: zawsze http://192.168.4.1/ (haslo min. 8 znakow).\n"
    "ap_ssid = Zoe-tlumacz\n"
    "ap_haslo =\n"
    "# Radio gasnie tyle minut po usnieciu auta (0 = zawsze wlaczone).\n"
    "wifi_po_usnieciu_min = 5\n"
    "ntp = pool.ntp.org\n"
    "\n"
    "# Haslo do konfiguracji, usuwania plikow, firmware i restartu przez przegladarke. Puste = wylaczone.\n"
    "http_haslo =\n"
    "\n"
    "# Powiadomienia ntfy (puste ntfy_url = wylaczone). Token ma pierwszenstwo przed loginem.\n"
    "ntfy_url =\n"
    "ntfy_token =\n"
    "ntfy_login =\n"
    "ntfy_haslo =\n"
    "\n"
    "# Tlumacz (tryb NASZ, przelacznik S1).\n"
    "# uds_bms: 1 = sami pytamy BMS po UDS (SOC, temperatury, limity).\n"
    "uds_bms = 0\n"
    "# uds_okres_ms: odstep miedzy zapytaniami.\n"
    "uds_okres_ms = 200\n"
    "# budz_bms: 1 = w trybie NASZ sami budzimy ZE50 ramka 0x373 (kopia budzenia z 0x423 auta).\n"
    "# Domyslnie 1: glowny scenariusz to martwy stary tlumacz - bez tego nikt nie obudzi BMS.\n"
    "budz_bms = 1\n"
    "# budz_ustap: 1 = gdy stary tlumacz nadaje 0x373 na U2, nie nadajemy swojego (unikamy kolizji).\n"
    "budz_ustap = 1\n"
    "# bez_nadawania: 1 = NASZ bez nadawania do auta (test starego tlumacza).\n"
    "bez_nadawania = 0\n"
    "# bms_cisza_ms: BMS milczy dluzej => stop nadawania do auta + alarm.\n"
    "bms_cisza_ms = 500\n"
    "# Uciecie limitow mocy przekazywanych autu [kW] (ZE50 podaje do ~106 kW rozladowania).\n"
    "max_regen_kw = 50\n"
    "max_rozlad_kw = 150\n"
    "\n"
    "# Sesja konczy sie po tylu sekundach ciszy na obu magistralach (przy wylaczonym KL15).\n"
    "cisza_s = 30\n"
    "# Dlugi plik sesji dzielony na czesci co tyle MB.\n"
    "max_mb = 64\n"
    "# Tyle sekund od budzenia (0x423) czekamy na LBC (0x0F8), potem alarm.\n"
    "alarm_s = 5\n"
    "bitrate_auto = 500000\n"
    "bitrate_bms = 500000\n"
    "\n"
    "# 1 = test na biurku: magistrala AUTO potwierdza ramki (ACK) przez 30 min od startu.\n"
    "# W AUCIE ZAWSZE 0.\n"
    "biurko = 0\n";

void zl_cfg_defaults(zl_config_t *c)
{
    memset(c, 0, sizeof(*c));
    strcpy(c->ntp, "pool.ntp.org");
    c->cisza_s = 30;
    c->max_mb = 64;
    c->alarm_s = 5;
    c->bitrate_auto = 500000;
    c->bitrate_bms = 500000;
    strcpy(c->ap_ssid, "Zoe-tlumacz");
    c->wifi_po_usnieciu_min = 5;
    c->uds_okres_ms = 200;
    c->bms_cisza_ms = 500;
    c->max_regen_kw = 50;
    c->max_rozlad_kw = 150;
    c->budz_bms = true;
    c->budz_ustap = true;
}

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) {
        s[--n] = '\0';
    }
    size_t lead = 0;
    while (isspace((unsigned char)s[lead])) {
        lead++;
    }
    memmove(s, s + lead, n - lead + 1);
}

static int set_str(char *dst, size_t cap, const char *v)
{
    if (strlen(v) >= cap) {
        return -1;
    }
    strcpy(dst, v);
    return 0;
}

static int set_u32(uint32_t *dst, const char *v, uint32_t lo, uint32_t hi)
{
    char *end;
    unsigned long x = strtoul(v, &end, 10);
    if (*v == '\0' || *end != '\0' || x < lo || x > hi) {
        return -1;
    }
    *dst = (uint32_t)x;
    return 0;
}

static int set_bool(bool *dst, const char *v)
{
    if (!strcmp(v, "1") || !strcmp(v, "tak")) {
        *dst = true;
    } else if (!strcmp(v, "0") || !strcmp(v, "nie")) {
        *dst = false;
    } else {
        return -1;
    }
    return 0;
}

int zl_cfg_line(zl_config_t *c, const char *line)
{
    char buf[256];
    if (strlen(line) >= sizeof(buf)) {
        return -1;
    }
    strcpy(buf, line);
    trim(buf);
    if (buf[0] == '\0' || buf[0] == '#') {
        return 0;
    }
    char *eq = strchr(buf, '=');
    if (!eq) {
        return -1;
    }
    *eq = '\0';
    char *key = buf;
    char *val = eq + 1;
    trim(key);
    trim(val);

#define STR(k, field) if (!strcmp(key, k)) return set_str(c->field, sizeof(c->field), val)
    STR("wifi_ssid", wifi_ssid);
    STR("wifi_haslo", wifi_pass);
    STR("ntp", ntp);
    STR("ntfy_url", ntfy_url);
    STR("ntfy_token", ntfy_token);
    STR("ntfy_login", ntfy_user);
    STR("ntfy_haslo", ntfy_pass);
    STR("http_haslo", http_haslo);
    STR("wifi2_ssid", wifi2_ssid);
    STR("wifi2_haslo", wifi2_pass);
    STR("ip", ip);
    STR("maska", maska);
    STR("brama", brama);
    STR("dns", dns);
    STR("ap_ssid", ap_ssid);
#undef STR
    if (!strcmp(key, "ap_haslo")) {
        // WPA2: 8-63 znaki; 64-znakowego PSK hex nie przyjmujemy (bufor sterownika AP ma 64 B z '\0')
        if (val[0] && (strlen(val) < 8 || strlen(val) > 63)) return -1;
        return set_str(c->ap_haslo, sizeof(c->ap_haslo), val);
    }
    if (!strcmp(key, "wersja")) return set_u32(&c->wersja, val, 0, 1000000000);
    if (!strcmp(key, "wifi_po_usnieciu_min")) return set_u32(&c->wifi_po_usnieciu_min, val, 0, 1440);
    if (!strcmp(key, "uds_okres_ms")) return set_u32(&c->uds_okres_ms, val, 50, 5000);
    if (!strcmp(key, "bms_cisza_ms")) return set_u32(&c->bms_cisza_ms, val, 100, 10000);
    if (!strcmp(key, "max_regen_kw")) return set_u32(&c->max_regen_kw, val, 1, 200);
    if (!strcmp(key, "max_rozlad_kw")) return set_u32(&c->max_rozlad_kw, val, 1, 200);
    if (!strcmp(key, "uds_bms")) return set_bool(&c->uds_bms, val);
    if (!strcmp(key, "budz_bms")) return set_bool(&c->budz_bms, val);
    if (!strcmp(key, "budz_ustap")) return set_bool(&c->budz_ustap, val);
    if (!strcmp(key, "bez_nadawania")) return set_bool(&c->bez_nadawania, val);
    if (!strcmp(key, "cisza_s")) return set_u32(&c->cisza_s, val, 5, 3600);
    if (!strcmp(key, "max_mb")) return set_u32(&c->max_mb, val, 1, 1024);
    if (!strcmp(key, "alarm_s")) return set_u32(&c->alarm_s, val, 1, 120);
    if (!strcmp(key, "bitrate_auto")) return set_u32(&c->bitrate_auto, val, 50000, 1000000);
    if (!strcmp(key, "bitrate_bms")) return set_u32(&c->bitrate_bms, val, 50000, 1000000);
    if (!strcmp(key, "biurko")) return set_bool(&c->biurko, val);
    return 1;
}
