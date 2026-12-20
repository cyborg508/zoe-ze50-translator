#include "konfig.h"

#include <ctype.h>
#include <stdio.h>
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
    "# Przy wlaczonym zaplonie (KL15) AP dziala zawsze, takze obok sieci domowej (panel w telefonie).\n"
    "ap_ssid = Zoe-tlumacz\n"
    "ap_haslo =\n"
    "# Radio gasnie tyle minut po usnieciu auta (0 = zawsze wlaczone).\n"
    "wifi_po_usnieciu_min = 5\n"
    "# ...ale nie wczesniej niz tyle minut po ostatnim pobieraniu plikow (0 = nie czekaj na pobieranie).\n"
    "wifi_po_pobraniu_min = 10\n"
    "# Przy zaplonie: sygnal sieci domowej rowny albo slabszy niz -N dBm przez S sekund = puszka rozlacza sie z\n"
    "# siecia domowa do zgaszenia auta (AP Zoe-tlumacz zostaje). Walka o slaby sygnal psuje zapis karty SD.\n"
    "# 0 = nigdy nie odpuszczaj. RSSI przy zaplonie trafia do zdarzen co 10 s - do dobrania progu.\n"
    "wifi_kl15_odpusc_dbm = 80\n"
    "wifi_kl15_odpusc_s = 3\n"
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
    "# sterowanie: puszka = tryb wybiera przelacznik S1. automat = S1 ignorowany; start w NAGRYWARCE, a gdy\n"
    "# bateria nie wstanie w alarm_s sekund od budzenia, przelaczamy na NASZ do uspienia auta. Tez z telefonu.\n"
    "sterowanie = puszka\n"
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
    "# Tyle sekund od budzenia (0x423) czekamy na LBC (0x0F8), potem alarm. Ten sam prog: S1=NASZ\n"
    "# dziala od razu (bez czekania na sen auta), a AUTOMAT przelacza na NASZ. Tez z telefonu.\n"
    "alarm_s = 3\n"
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
    c->alarm_s = 3;
    c->bitrate_auto = 500000;
    c->bitrate_bms = 500000;
    strcpy(c->ap_ssid, "Zoe-tlumacz");
    c->wifi_po_usnieciu_min = 5;
    c->wifi_po_pobraniu_min = 10;
    c->wifi_kl15_odpusc_dbm = 80;
    c->wifi_kl15_odpusc_s = 3;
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
    if (!strcmp(key, "wifi_po_pobraniu_min")) return set_u32(&c->wifi_po_pobraniu_min, val, 0, 1440);
    if (!strcmp(key, "wifi_kl15_odpusc_dbm")) return set_u32(&c->wifi_kl15_odpusc_dbm, val, 0, 100);
    if (!strcmp(key, "wifi_kl15_odpusc_s")) return set_u32(&c->wifi_kl15_odpusc_s, val, 1, 60);
    if (!strcmp(key, "sterowanie")) {
        if (!strcmp(val, "puszka")) c->sterowanie_automat = false;
        else if (!strcmp(val, "automat")) c->sterowanie_automat = true;
        else return -1;
        return 0;
    }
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

bool zl_parsuj_u32(const char *s, uint32_t lo, uint32_t hi, uint32_t *out)
{
    if (!s || !*s) {
        return false;
    }
    uint64_t x = 0;
    for (const char *c = s; *c; c++) {
        if (*c < '0' || *c > '9') {
            return false;
        }
        x = x * 10 + (uint64_t)(*c - '0');
        if (x > hi) {
            return false;
        }
    }
    if (x < lo) {
        return false;
    }
    *out = (uint32_t)x;
    return true;
}

// Linia [p, p+len) to `klucz = ...` (spacje/taby przed i po kluczu dozwolone).
static bool linia_klucza(const char *p, size_t len, const char *klucz)
{
    size_t i = 0, k = strlen(klucz);
    while (i < len && (p[i] == ' ' || p[i] == '\t')) {
        i++;
    }
    if (len - i < k || strncmp(p + i, klucz, k) != 0) {
        return false;
    }
    i += k;
    while (i < len && (p[i] == ' ' || p[i] == '\t')) {
        i++;
    }
    return i < len && p[i] == '=';
}

static bool dopisz(char *wy, size_t cap, size_t *n, const char *src, size_t len)
{
    if (*n + len >= cap) {
        return false;
    }
    memcpy(wy + *n, src, len);
    *n += len;
    return true;
}

bool zl_cfg_podmien(const char *tekst, const char *klucz, const char *wartosc, char *wy, size_t cap)
{
    if (!klucz[0] || cap == 0) {
        return false;
    }
    for (const char *c = klucz; *c; c++) {
        if ((unsigned char)*c <= ' ' || *c == '=' || *c == '#') {
            return false;
        }
    }
    for (const char *c = wartosc; *c; c++) {
        if ((unsigned char)*c < 0x20 || *c == 0x7F) {
            return false;
        }
    }
    char linia[192];
    int ll = snprintf(linia, sizeof(linia), "%s = %s", klucz, wartosc);
    if (ll < 0 || (size_t)ll >= sizeof(linia)) {
        return false;
    }
    size_t n = 0;
    bool byla = false;
    const char *p = tekst;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        bool ok = linia_klucza(p, len, klucz) ? (byla = true, dopisz(wy, cap, &n, linia, (size_t)ll))
                                              : dopisz(wy, cap, &n, p, len);
        if (!ok || (e && !dopisz(wy, cap, &n, "\n", 1))) {
            return false;
        }
        p = e ? e + 1 : p + len;
    }
    if (!byla) {
        if (n > 0 && wy[n - 1] != '\n' && !dopisz(wy, cap, &n, "\n", 1)) {
            return false;
        }
        if (!dopisz(wy, cap, &n, linia, (size_t)ll) || !dopisz(wy, cap, &n, "\n", 1)) {
            return false;
        }
    }
    wy[n] = '\0';
    return true;
}

bool zl_radio_po_pobraniu(uint32_t ost_s, uint32_t teraz_s, uint32_t po_min)
{
    if (!po_min || !ost_s) {
        return false;
    }
    return ost_s >= teraz_s || teraz_s - ost_s < po_min * 60u;
}

bool zl_kl15_wifi_krok(zl_kl15_wifi_t *w, bool kl15, bool sta_polaczone, int rssi, uint32_t prog_dbm,
                       uint32_t probek)
{
    if (!kl15) {
        w->slabe = 0;
        w->odpuszczone = false;  // zgaszony zaplon: siec domowa znow dozwolona
        return false;
    }
    if (w->odpuszczone || !prog_dbm || !sta_polaczone || rssi >= 0) {
        w->slabe = 0;  // rssi 0 = brak pomiaru; rozlaczone STA nie ma czego odpuszczac
        return false;
    }
    if (rssi <= -(int)prog_dbm) {
        w->slabe++;
    } else {
        w->slabe = 0;
    }
    if (w->slabe >= (probek ? probek : 1)) {
        w->odpuszczone = true;
        w->slabe = 0;
        return true;
    }
    return false;
}
