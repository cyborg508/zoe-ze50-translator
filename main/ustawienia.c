#include "ustawienia.h"

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "nvs.h"
#include "stan.h"
#include "zapis.h"

static char s_tekst[ZL_CFG_MAX];
static nvs_handle_t s_nvs;
static bool s_nvs_ok;

// 0 = ok, >0 = numer pierwszej blednej linii (nieznane klucze przepuszczamy)
static int parsuj(const char *tekst, zl_config_t *cfg)
{
    zl_cfg_defaults(cfg);
    char line[256];
    int no = 0;
    const char *p = tekst;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        no++;
        if (n >= sizeof(line)) {
            return no;
        }
        memcpy(line, p, n);
        line[n] = '\0';
        if (zl_cfg_line(cfg, line) < 0) {
            return no;
        }
        p = e ? e + 1 : p + n;
    }
    return 0;
}

static bool linia_wersji(const char *q)
{
    while (*q == ' ' || *q == '\t') {
        q++;
    }
    return !strncmp(q, "wersja", 6) && (q[6] == ' ' || q[6] == '=' || q[6] == '\t');
}

// Podmienia linie "wersja = N" (gdziekolwiek jest) albo dopisuje ja na poczatku.
static void podbij_wersje(char *tekst, size_t cap, uint32_t nowa)
{
    char linia[32];
    int n = snprintf(linia, sizeof(linia), "wersja = %lu", (unsigned long)nowa);
    char *p = tekst;
    while (*p) {
        char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (linia_wersji(p)) {
            size_t reszta = strlen(p + len);
            if (strlen(tekst) - len + (size_t)n + 1 > cap) {
                return;
            }
            memmove(p + n, p + len, reszta + 1);
            memcpy(p, linia, (size_t)n);
            return;
        }
        if (!e) {
            break;
        }
        p = e + 1;
    }
    size_t total = strlen(tekst);
    if (total + (size_t)n + 2 > cap) {
        return;
    }
    memmove(tekst + n + 1, tekst, total + 1);
    memcpy(tekst, linia, (size_t)n);
    tekst[n] = '\n';
}

static bool nvs_pusty(void)
{
    size_t n = 0;
    return !s_nvs_ok || nvs_get_str(s_nvs, "cfg", NULL, &n) != ESP_OK;
}

static bool nvs_zapisz(const char *tekst)
{
    return s_nvs_ok && nvs_set_str(s_nvs, "cfg", tekst) == ESP_OK && nvs_commit(s_nvs) == ESP_OK;
}

void zl_ust_init(void)
{
    s_nvs_ok = nvs_open("zoe", NVS_READWRITE, &s_nvs) == ESP_OK;
    if (!s_nvs_ok) {
        zl_event("CFG NVS niedostepny - konfiguracja tylko z karty, bez zapisu");
    }
}

void zl_ust_load(zl_config_t *cfg)
{
    size_t n = sizeof(s_tekst);
    if (nvs_pusty() || nvs_get_str(s_nvs, "cfg", s_tekst, &n) != ESP_OK) {
        strlcpy(s_tekst, ZL_CFG_WZOR, sizeof(s_tekst));
        zl_cfg_defaults(cfg);
        cfg->wersja = 0;
        g_zl.cfg_wersja = 0;
        zl_event("CFG NVS pusty - wartosci domyslne (czekam na zoe.cfg z karty albo zapis z WWW)");
        return;
    }
    int r = parsuj(s_tekst, cfg);
    if (r) {
        zl_event("CFG NVS linia %d bledna - pominieta", r);
    }
    g_zl.cfg_wersja = cfg->wersja;
}

bool zl_ust_import_z_karty(zl_config_t *cfg)
{
    static char buf[ZL_CFG_MAX];
    int rc = zl_sd_czytaj_cfg(buf, sizeof(buf));
    if (rc < 0) {
        zl_event("CFG zoe.cfg za duzy (>= %d B) albo blad odczytu - plik pominiety, nie nadpisany", ZL_CFG_MAX);
        return false;
    }
    if (rc == 0) {
        zl_sd_zapisz_cfg(s_tekst);  // brak pliku: zostaw kopie biezacej konfiguracji (wzor)
        zl_event("CFG brak zoe.cfg na karcie - zapisany wzor");
        return false;
    }
    zl_config_t z;
    int r = parsuj(buf, &z);
    if (r) {
        zl_event("CFG zoe.cfg linia %d bledna - plik pominiety", r);
        return false;
    }
    if (!nvs_pusty() && z.wersja <= cfg->wersja) {
        return false;
    }
    strlcpy(s_tekst, buf, sizeof(s_tekst));
    if (!nvs_zapisz(s_tekst)) {
        zl_event("CFG blad zapisu NVS - konfiguracja z karty tylko do restartu");
    }
    *cfg = z;
    g_zl.cfg_wersja = z.wersja;
    zl_event("CFG zaimportowano z karty (wersja %lu); siec/CAN po restarcie", (unsigned long)z.wersja);
    return true;
}

const char *zl_ust_tekst(void)
{
    return s_tekst;
}

int zl_ust_zapisz(const char *tekst, zl_config_t *cfg_out)
{
    if (strlen(tekst) >= ZL_CFG_MAX - 40) {
        return -1;
    }
    zl_config_t z;
    int r = parsuj(tekst, &z);
    if (r) {
        return r;
    }
    static char buf[ZL_CFG_MAX];
    strlcpy(buf, tekst, sizeof(buf));
    podbij_wersje(buf, sizeof(buf), g_zl.cfg_wersja + 1);
    if (parsuj(buf, &z)) {
        return -1;
    }
    if (!nvs_zapisz(buf)) {
        return -1;
    }
    strlcpy(s_tekst, buf, sizeof(s_tekst));
    zl_sd_zapisz_cfg(s_tekst);
    *cfg_out = z;
    g_zl.cfg_wersja = z.wersja;
    zl_event("CFG zapisana z WWW, wersja %lu", (unsigned long)z.wersja);
    return 0;
}

bool zl_ust_numer_sesji(uint32_t *n)
{
    *n = 0;
    if (!s_nvs_ok) {
        return false;
    }
    esp_err_t e = nvs_get_u32(s_nvs, "sesja", n);
    if (e == ESP_ERR_NVS_NOT_FOUND) {
        *n = 0;
        return true;  // pierwszy start z tym firmware
    }
    if (e != ESP_OK) {
        *n = 0;
        zl_event("SD blad odczytu numeru sesji z NVS (%s)", esp_err_to_name(e));
        return false;
    }
    return true;
}

bool zl_ust_zapisz_numer_sesji(uint32_t n)
{
    return s_nvs_ok && nvs_set_u32(s_nvs, "sesja", n) == ESP_OK && nvs_commit(s_nvs) == ESP_OK;
}

bool zl_ust_wymaga_restartu(const zl_config_t *a, const zl_config_t *b)
{
    return strcmp(a->wifi_ssid, b->wifi_ssid) || strcmp(a->wifi_pass, b->wifi_pass) ||
           strcmp(a->wifi2_ssid, b->wifi2_ssid) || strcmp(a->wifi2_pass, b->wifi2_pass) ||
           strcmp(a->ip, b->ip) || strcmp(a->maska, b->maska) || strcmp(a->brama, b->brama) ||
           strcmp(a->dns, b->dns) || strcmp(a->ap_ssid, b->ap_ssid) || strcmp(a->ap_haslo, b->ap_haslo) ||
           strcmp(a->http_haslo, b->http_haslo) || strcmp(a->ntp, b->ntp) ||
           a->bitrate_auto != b->bitrate_auto || a->bitrate_bms != b->bitrate_bms || a->biurko != b->biurko;
}
