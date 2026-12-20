#include "siec.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mdns.h"
#include "can_wejscie.h"
#include "stan.h"
#include "tlumacz.h"
#include "ustawienia.h"
#include "wejscia.h"
#include "zapis.h"

#define NTFY_QUEUE   8
#define NTFY_TRIES   5
#define CHUNK        4096
#define AP_PO_S      30   // bez sieci domowej przez tyle sekund -> wlasny AP
#define POBIERZ_MAX  (4u * 1024 * 1024)  // najwiekszy kawalek /pobierz?od=&ile=
#define KL15_AP_US   1000                // AP przy zaplonie: decyzja w zadaniu timera, od razu

static const char *TAG = "siec";

typedef struct {
    char title[48];
    char body[256];
} ntfy_msg_t;

static zl_config_t s_cfg;
static QueueHandle_t s_ntfy_q;
static httpd_handle_t s_http;
static esp_timer_handle_t s_reconnect, s_ap_timer, s_rssi_timer;
static SemaphoreHandle_t s_ap_mux;  // stop+start timera AP wola io_task (KL15) i petla zdarzen Wi-Fi
// Tryb Wi-Fi i s_ap_on zmieniaja: timer AP, GOT_IP i radio - kazde pod tym zamkiem, zeby flaga zgadzala sie ze
// sterownikiem (Astra 12.12). Kolejnosc: s_ap_stan przed s_ap_mux. Bez esp_wifi_start/stop pod zamkiem.
static SemaphoreHandle_t s_ap_stan;
static esp_netif_t *s_sta, *s_ap;
static bool s_sntp_started, s_wifi_init, s_ap_on, s_uzywam_wifi2;
static volatile bool s_ap_kl15;  // zaplon wlaczony: AP zawsze (zl_net_kl15)
static char s_cfg_buf[ZL_CFG_MAX];  // /cfg i /api/ustaw (jedno zadanie serwera HTTP)
static int s_backoff_s = 5;
static int s_rozlaczenia;
// fw 0.6.0: przy zaplonie i slabym sygnale sieci domowej odpuszczamy STA do zgaszenia (zl_kl15_wifi_krok).
// Zmienia tylko zegar RSSI (zadanie esp_timer); czytaja: zdarzenia Wi-Fi i zegar ponownego laczenia.
static volatile bool s_sta_odpuszczone;
static zl_kl15_wifi_t s_kl15_wifi;
static portMUX_TYPE s_rssi_mux = portMUX_INITIALIZER_UNLOCKED;  // prog + liczba probek zmieniane razem (HTTP)
static uint32_t s_rssi_prog, s_rssi_probek;
static bool s_rssi_zmiana;  // nowe parametry: licznik slabych probek od zera
static volatile bool s_kl15_zgaszony;  // zbocze wylaczenia KL15 od ostatniego rssi_cb (krotkie zgaszenie <1 s)
#define RSSI_LOG_CO  10  // RSSI przy zaplonie do zdarzen co tyle sekund (dane do progu)

extern const uint8_t strona_start[] asm("_binary_strona_html_start");
extern const uint8_t strona_end[] asm("_binary_strona_html_end");

/* ---------------------------------------------------------------------- ntfy */

void zl_net_notify(const char *title, const char *body)
{
    if (!s_ntfy_q) {
        return;
    }
    ntfy_msg_t m;
    snprintf(m.title, sizeof(m.title), "%s", title);
    snprintf(m.body, sizeof(m.body), "%s", body);
    if (xQueueSend(s_ntfy_q, &m, 0) != pdTRUE) {
        ESP_LOGW(TAG, "kolejka ntfy pełna, pomijam: %s", title);
    }
}

static bool ntfy_send(const ntfy_msg_t *m)
{
    esp_http_client_config_t c = {
        .url = s_cfg.ntfy_url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };
    if (!s_cfg.ntfy_token[0] && s_cfg.ntfy_user[0]) {
        c.username = s_cfg.ntfy_user;
        c.password = s_cfg.ntfy_pass;
        c.auth_type = HTTP_AUTH_TYPE_BASIC;
    }
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) {
        return false;
    }
    char auth[112];
    if (s_cfg.ntfy_token[0]) {
        snprintf(auth, sizeof(auth), "Bearer %s", s_cfg.ntfy_token);
        esp_http_client_set_header(h, "Authorization", auth);
    }
    esp_http_client_set_header(h, "Title", m->title);
    esp_http_client_set_header(h, "Priority", "high");
    esp_http_client_set_header(h, "Tags", "car,warning");
    esp_http_client_set_post_field(h, m->body, (int)strlen(m->body));
    esp_err_t err = esp_http_client_perform(h);
    int status = esp_http_client_get_status_code(h);
    esp_http_client_cleanup(h);
    if (err != ESP_OK || status / 100 != 2) {
        ESP_LOGW(TAG, "ntfy: %s, HTTP %d", esp_err_to_name(err), status);
        return false;
    }
    return true;
}

static void ntfy_task(void *arg)
{
    (void)arg;
    ntfy_msg_t m;
    for (;;) {
        xQueueReceive(s_ntfy_q, &m, portMAX_DELAY);
        if (!s_cfg.ntfy_url[0]) {
            continue;
        }
        bool sent = false;
        for (int i = 0; i < NTFY_TRIES && !sent; i++) {
            while (!g_zl.wifi_up) {
                vTaskDelay(pdMS_TO_TICKS(5000));
            }
            sent = ntfy_send(&m);
            if (!sent) {
                vTaskDelay(pdMS_TO_TICKS(30000));
            }
        }
        zl_event("NTFY %s: %s", sent ? "wyslane" : "NIE wyslane", m.title);
    }
}

/* ------------------------------------------------------------------ pomocnicze */

static void json_str(httpd_req_t *r, const char *s)
{
    char buf[200];
    size_t n = 0;
    buf[n++] = '"';
    for (; *s && n < sizeof(buf) - 8; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            buf[n++] = '\\';
            buf[n++] = (char)c;
        } else if (c < 0x20) {
            n += (size_t)snprintf(buf + n, sizeof(buf) - n, "\\u%04x", c);
        } else {
            buf[n++] = (char)c;
        }
    }
    buf[n++] = '"';
    buf[n] = '\0';
    httpd_resp_sendstr_chunk(r, buf);
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Strona wysyła parametry przez encodeURIComponent (np. '#' -> %23) — bez dekodowania
// hasło ze znakami specjalnymi nigdy by się nie zgadzało.
static void url_dekoduj(char *s)
{
    char *o = s;
    for (; *s; s++) {
        int h, l;
        if (*s == '%' && (h = hex_val(s[1])) >= 0 && (l = hex_val(s[2])) >= 0) {
            *o++ = (char)(h * 16 + l);
            s += 2;
        } else {
            *o++ = (*s == '+') ? ' ' : *s;
        }
    }
    *o = '\0';
}

static bool query_param(httpd_req_t *r, const char *key, char *out, size_t cap)
{
    char q[256], v[192];
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, key, v, sizeof(v)) != ESP_OK) {
        return false;
    }
    url_dekoduj(v);
    if (strlen(v) >= cap) {
        return false;
    }
    strcpy(out, v);
    return true;
}

// Liczba z zapytania: 1 = jest (w out), 0 = brak klucza, -1 = jest, ale zla (za dluga, poza [lo, hi]).
static int query_liczba(httpd_req_t *r, const char *key, uint32_t lo, uint32_t hi, uint32_t *out)
{
    char q[256], v[24];
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK) {
        return 0;
    }
    esp_err_t e = httpd_query_key_value(q, key, v, sizeof(v));
    if (e == ESP_ERR_NOT_FOUND) {
        return 0;
    }
    if (e != ESP_OK) {
        return -1;
    }
    url_dekoduj(v);
    return zl_parsuj_u32(v, lo, hi, out) ? 1 : -1;
}

static void pobieranie_teraz(void)
{
    g_zl.ost_pobranie_s = (uint32_t)(esp_timer_get_time() / 1000000) + 1;  // radio nie gasnie w trakcie
}

static bool password_ok(httpd_req_t *r)
{
    char pass[sizeof(s_cfg.http_haslo)];
    if (!s_cfg.http_haslo[0]) {
        httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "Ustaw http_haslo w zoe.cfg (na karcie), potem restart");
        return false;
    }
    if (!query_param(r, "haslo", pass, sizeof(pass)) || strcmp(pass, s_cfg.http_haslo) != 0) {
        httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "Zle haslo");
        return false;
    }
    return true;
}

// "zdarzenia.txt" w katalogu głównym karty, reszta w /sd/log. zoe.cfg (hasła) tylko przez /api/cfg z hasłem.
static bool file_path(const char *name, char *out, size_t cap)
{
    if (!zl_safe_name(name)) {
        return false;
    }
    if (!strcmp(name, "zdarzenia.txt")) {
        snprintf(out, cap, ZL_SD_ROOT "/%s", name);
    } else {
        snprintf(out, cap, ZL_LOG_DIR "/%s", name);
    }
    return true;
}

static bool is_current_session(const char *name)
{
    char prefix[8];
    snprintf(prefix, sizeof(prefix), "s%05u", (unsigned)g_zl.session_no);
    return g_zl.session_active && !strncmp(name, prefix, strlen(prefix));
}

static bool auto_nie_spi(httpd_req_t *r)
{
    if (!g_zl.auto_spi || g_zl.session_active) {
        httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Auto nie spi - ta operacja tylko na uspionym aucie");
        return true;
    }
    return false;
}

/* -------------------------------------------------------------------- handlery */

static esp_err_t h_root(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_send(r, (const char *)strona_start, strona_end - strona_start);
}

typedef struct {
    httpd_req_t *r;
    bool first;
} json_list_t;

static void recent_cb(const char *line, void *ctx)
{
    json_list_t *l = ctx;
    if (!l->first) {
        httpd_resp_sendstr_chunk(l->r, ",");
    }
    l->first = false;
    json_str(l->r, line);
}

static const char *b(bool v)
{
    return v ? "true" : "false";
}

static esp_err_t h_stan(httpd_req_t *r)
{
    wifi_ap_record_t ap;
    if (g_zl.wifi_up && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        g_zl.rssi = ap.rssi;
    }
    zl_can_update_stats();
    char now[24];
    zl_time_str(now, sizeof(now));
    char ip[16] = "";
    esp_netif_ip_info_t info;
    if (g_zl.wifi_up && s_sta && esp_netif_get_ip_info(s_sta, &info) == ESP_OK) {
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&info.ip));
    }
    static char buf[1400];  // jedno zadanie HTTP
    snprintf(buf, sizeof(buf),
             "{\"fw\":\"%s\",\"slownik\":\"v%s %s\",\"czas\":\"%s\",\"uptime_s\":%lld,\"sd\":%s,\"sd_pelna\":%s,"
             "\"sd_wolne_mb\":%llu,\"sd_razem_mb\":%llu,\"sesja\":%s,\"sesja_nr\":%u,\"czesc\":%u,"
             "\"sesja_mb\":%.1f,\"kl15\":%s,\"s1_nasz\":%s,\"przekaznik_usterka\":%s,"
             "\"alarm_budzenia\":%s,\"budzenia\":%u,\"nieudane\":%u,\"biurko\":%s,\"rssi\":%d,\"ram_min_kb\":%u,"
             "\"rx\":[%u,%u],\"utracone\":[%u,%u],\"szczyt\":[%u,%u],\"bledy\":[%u,%u],\"stan_magistrali\":[%u,%u],"
             "\"tryb\":%u,\"tryb_czeka\":%s,\"tryb_usterka\":%s,\"styki\":%s,\"nadawanie\":%s,\"bms_cicho\":%s,"
             "\"obcy_tlumacz\":%s,\"radio\":%s,\"ap\":%s,\"auto_spi\":%s,\"cfg_wersja\":%u,\"ip\":\"%s\","
             "\"tx_ok\":[%u,%u],\"tx_fail\":[%u,%u],\"tx_odrz\":[%u,%u],",
             ZL_FW_VERSION, ZL_SLOWNIK.wersja, ZL_SLOWNIK.data, now, (long long)(esp_timer_get_time() / 1000000),
             b(g_zl.sd_ok), b(g_zl.sd_full), (unsigned long long)(g_zl.sd_free >> 20),
             (unsigned long long)(g_zl.sd_total >> 20), b(g_zl.session_active), (unsigned)g_zl.session_no,
             (unsigned)g_zl.part_no, g_zl.session_bytes / 1048576.0, b(g_zl.kl15), b(g_zl.switch_ours),
             b(g_zl.relay_fault), b(g_zl.wake_alarm), (unsigned)g_zl.wake_attempts, (unsigned)g_zl.wake_fails,
             b(g_zl.biurko), g_zl.rssi, (unsigned)(esp_get_minimum_free_heap_size() / 1024), (unsigned)g_zl.rx[0],
             (unsigned)g_zl.rx[1], (unsigned)g_zl.dropped[0], (unsigned)g_zl.dropped[1], (unsigned)g_zl.ring_peak[0],
             (unsigned)g_zl.ring_peak[1], (unsigned)g_zl.bus_errors[0], (unsigned)g_zl.bus_errors[1],
             (unsigned)g_zl.bus_state[0], (unsigned)g_zl.bus_state[1], (unsigned)g_zl.tryb, b(g_zl.tryb_czeka),
             b(g_zl.tryb_usterka), b(g_zl.styki), b(g_zl.nadawanie), b(g_zl.bms_cicho), b(g_zl.obcy_tlumacz),
             b(g_zl.radio), b(g_zl.ap_aktywny), b(g_zl.auto_spi), (unsigned)g_zl.cfg_wersja, ip, (unsigned)g_zl.tx_ok[0],
             (unsigned)g_zl.tx_ok[1], (unsigned)g_zl.tx_fail[0], (unsigned)g_zl.tx_fail[1],
             (unsigned)g_zl.tx_odrzucone[0], (unsigned)g_zl.tx_odrzucone[1]);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(r, buf);
    // fw 0.5.0: ponawianie nadawania i diagnostyka karty SD
    snprintf(buf, sizeof(buf),
             "\"tx_pon\":[%u,%u],\"tx_restart\":[%u,%u],\"tx_anul\":[%u,%u],\"sd_bledy\":%u,\"sd_remonty\":%u,"
             "\"sd_dziura_max_ms\":%u,\"sd_bez_pliku\":%u,\"zdarz_zgub\":%u,\"sd_ponowienia\":[%u,%u],",
             (unsigned)g_zl.tx_ponowione[0], (unsigned)g_zl.tx_ponowione[1], (unsigned)g_zl.tx_restart[0],
             (unsigned)g_zl.tx_restart[1], (unsigned)g_zl.tx_anul[0], (unsigned)g_zl.tx_anul[1],
             (unsigned)g_zl.sd_bledy, (unsigned)g_zl.sd_remonty,
             (unsigned)g_zl.sd_dziura_max_ms, (unsigned)g_zl.sd_ramki_bez_pliku,
             (unsigned)g_zl.zdarzenia_zgubione, (unsigned)g_zl.sd_ponowienia_ok, (unsigned)g_zl.sd_ponowienia);
    httpd_resp_sendstr_chunk(r, buf);

    static zl_silnik_t m;
    zl_tlumacz_migawka(&m);
    int64_t t_now = esp_timer_get_time();
    // fw 0.4.0: sterowanie, kto tlumaczy, konflikty, wstrzymane ramki, pobieranie zakresami
    char r388[17], konf[96];
    zl_tlumacz_r388(r388, sizeof(r388));
    zl_tlumacz_konflikt_ost(konf, sizeof(konf));
    snprintf(buf, sizeof(buf),
             "\"sterowanie\":\"%s\",\"zadanie_nasz\":%s,\"bateria_milczy\":%s,\"alarm_s\":%u,\"tlumaczy\":\"%s\","
             "\"konflikty\":%lu,\"pobierz_zakres\":true,\"r388\":\"%s\",\"konflikt_ost\":",
             g_zl.sterowanie_automat ? "automat" : "puszka", b(g_zl.zadanie_nasz), b(g_zl.bateria_milczy),
             (unsigned)g_zl.alarm_s, zl_kto_nazwa((zl_kto_t)g_zl.kto), (unsigned long)zl_silnik_konflikty(&m), r388);
    httpd_resp_sendstr_chunk(r, buf);
    json_str(r, konf);
    httpd_resp_sendstr_chunk(r, ",\"wstrzymane\":[");
    bool pierwsza = true;
    for (int i = 0; i < m.sl->n_ramek; i++) {
        if (m.wstrzymana[i]) {
            snprintf(buf, sizeof(buf), "%s\"%03lX\"", pierwsza ? "" : ",", (unsigned long)m.sl->ramki[i].id);
            httpd_resp_sendstr_chunk(r, buf);
            pierwsza = false;
        }
    }
    httpd_resp_sendstr_chunk(r, "],\"bateria\":[");
    for (int i = 0; i < m.sl->n_sygnalow; i++) {
        float v;
        uint32_t wiek;
        bool p;
        const zl_sygnal_t *g = &m.sl->sygnaly[i];
        if (zl_silnik_sygnal(&m, i, t_now, &v, &wiek, &p)) {
            snprintf(buf, sizeof(buf), "%s{\"n\":\"%s\",\"j\":\"%s\",\"v\":%.3f,\"wiek\":%lu,\"przeterm\":%s}",
                     i ? "," : "", g->nazwa, g->jednostka, (double)v, (unsigned long)wiek, b(p));
        } else {
            snprintf(buf, sizeof(buf), "%s{\"n\":\"%s\",\"j\":\"%s\",\"v\":null,\"wiek\":0,\"przeterm\":false}",
                     i ? "," : "", g->nazwa, g->jednostka);
        }
        httpd_resp_sendstr_chunk(r, buf);
    }
    uint32_t sr = m.op_n ? (uint32_t)(m.op_suma_us / m.op_n) : 0;
    snprintf(buf, sizeof(buf),
             "],\"tlumacz\":{\"rx\":[%lu,%lu],\"tx\":[%lu,%lu],\"op_sr_us\":%lu,\"op_max_us\":%llu,"
             "\"kolizje\":[%lu,%lu],\"obcy\":[%lu,%lu,%lu],\"diag_bez_odp\":%lu,\"przeterm\":%lu,"
             "\"uds\":[%lu,%lu,%lu],\"nieznane\":[",
             (unsigned long)m.rx[0], (unsigned long)m.rx[1], (unsigned long)m.tx[0], (unsigned long)m.tx[1],
             (unsigned long)sr, (unsigned long long)m.op_max_us, (unsigned long)m.kolizje[0],
             (unsigned long)m.kolizje[1], (unsigned long)m.obcy_373, (unsigned long)m.obcy_uds,
             (unsigned long)m.obcy_373_puste, (unsigned long)m.diag_bez_odp, (unsigned long)m.przeterminowane,
             (unsigned long)m.uds.wyslane, (unsigned long)m.uds.odpowiedzi, (unsigned long)m.uds.bez_odp);
    httpd_resp_sendstr_chunk(r, buf);
    for (int k = 0; k < m.n_nieznane; k++) {
        snprintf(buf, sizeof(buf), "%s{\"id\":\"%03lX\",\"n\":%lu}", k ? "," : "", (unsigned long)m.nieznane[k].id,
                 (unsigned long)m.nieznane[k].n);
        httpd_resp_sendstr_chunk(r, buf);
    }
    httpd_resp_sendstr_chunk(r, "]},\"cien\":[");
    bool first = true;
    for (int i = 0; i < m.sl->n_ramek; i++) {
        const zl_ramka_wy_t *rr = &m.sl->ramki[i];
        if (rr->zestaw != ZL_ZESTAW_AUTO) {
            continue;
        }
        const zl_cien_t *c = &m.cien[i];
        char nasza[17], ich[17];
        for (int k = 0; k < 8; k++) {
            sprintf(nasza + 2 * k, "%02X", c->nasza[k]);
            sprintf(ich + 2 * k, "%02X", c->ich[k]);
        }
        snprintf(buf, sizeof(buf),
                 "%s{\"id\":\"%03lX\",\"n\":%lu,\"cale\":%lu,\"bajty\":[%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu],"
                 "\"nasza\":\"%.*s\",\"ich\":\"%.*s\"}",
                 first ? "" : ",", (unsigned long)rr->id, (unsigned long)c->porownania, (unsigned long)c->zgodne,
                 (unsigned long)c->zgodne_bajt[0], (unsigned long)c->zgodne_bajt[1], (unsigned long)c->zgodne_bajt[2],
                 (unsigned long)c->zgodne_bajt[3], (unsigned long)c->zgodne_bajt[4], (unsigned long)c->zgodne_bajt[5],
                 (unsigned long)c->zgodne_bajt[6], (unsigned long)c->zgodne_bajt[7], rr->dlc * 2, nasza, rr->dlc * 2,
                 ich);
        httpd_resp_sendstr_chunk(r, buf);
        first = false;
    }
    httpd_resp_sendstr_chunk(r, "],\"zdarzenia\":[");
    json_list_t list = {.r = r, .first = true};
    zl_events_recent(recent_cb, &list);
    httpd_resp_sendstr_chunk(r, "]}");
    return httpd_resp_sendstr_chunk(r, NULL);
}

static void send_file_entry(httpd_req_t *r, const char *name, const char *path, bool *first)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        return;
    }
    char buf[48];
    httpd_resp_sendstr_chunk(r, *first ? "{\"n\":" : ",{\"n\":");
    *first = false;
    json_str(r, name);
    snprintf(buf, sizeof(buf), ",\"b\":%ld}", (long)st.st_size);
    httpd_resp_sendstr_chunk(r, buf);
}

static esp_err_t h_pliki(httpd_req_t *r)
{
    pobieranie_teraz();
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(r, "{\"pliki\":[");
    bool first = true;
    if (g_zl.sd_ok) {
        send_file_entry(r, "zdarzenia.txt", ZL_SD_ROOT "/zdarzenia.txt", &first);
        DIR *d = opendir(ZL_LOG_DIR);
        if (d) {
            struct dirent *e;
            char path[300];
            while ((e = readdir(d)) != NULL) {
                if (!zl_safe_name(e->d_name)) {
                    continue;
                }
                snprintf(path, sizeof(path), ZL_LOG_DIR "/%s", e->d_name);
                send_file_entry(r, e->d_name, path, &first);
            }
            closedir(d);
        }
    }
    httpd_resp_sendstr_chunk(r, "]}");
    return httpd_resp_sendstr_chunk(r, NULL);
}

static esp_err_t h_pobierz(httpd_req_t *r)
{
    char name[72], path[96];
    if (!query_param(r, "n", name, sizeof(name)) || !file_path(name, path, sizeof(path))) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Zla nazwa pliku");
    }
    // Zakres (fw 0.4.0): od = bajt poczatkowy, ile = 1..4 MiB. Bez obu = caly plik jak dotad.
    uint32_t od = 0, ile = 0;
    int jest_od = query_liczba(r, "od", 0, UINT32_MAX, &od);
    int jest_ile = query_liczba(r, "ile", 1, POBIERZ_MAX, &ile);
    bool zakres = jest_od != 0 || jest_ile != 0;
    if (jest_od < 0 || jest_ile < 0 || (zakres && jest_ile != 1)) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Zle od/ile (od >= 0, ile 1..4194304)");
    }
    pobieranie_teraz();
    FILE *f = fopen(path, "r");
    if (!f) {
        return httpd_resp_send_err(r, HTTPD_404_NOT_FOUND, "Nie ma takiego pliku");
    }
    struct stat st;
    if (fstat(fileno(f), &st) != 0) {
        fclose(f);
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Blad odczytu rozmiaru");
    }
    uint64_t rozmiar = (uint64_t)st.st_size;  // migawka: biezaca sesja rosnie, oddajemy co bylo przy otwarciu
    uint64_t reszta = rozmiar;
    if (zakres) {
        if (od > rozmiar) {
            fclose(f);
            httpd_resp_set_status(r, "416 Range Not Satisfiable");
            return httpd_resp_sendstr(r, "od poza plikiem");
        }
        reszta = MIN((uint64_t)ile, rozmiar - od);
        if (od && fseek(f, (long)od, SEEK_SET) != 0) {
            fclose(f);
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Blad przewijania");
        }
    }
    static char rozmiar_hdr[24];  // naglowek musi zyc do konca odpowiedzi
    snprintf(rozmiar_hdr, sizeof(rozmiar_hdr), "%llu", (unsigned long long)rozmiar);
    char disp[112];
    snprintf(disp, sizeof(disp), "attachment; filename=\"%s\"", name);
    httpd_resp_set_type(r, zakres ? "application/octet-stream" : "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Content-Disposition", disp);
    httpd_resp_set_hdr(r, "X-Rozmiar", rozmiar_hdr);
    static char chunk[CHUNK];  // jedno zadanie serwera HTTP -> bufor może być statyczny
    size_t n;
    esp_err_t err = ESP_OK;
    // Caly plik: do konca (takze to, co dopisano w trakcie). Zakres: dokladnie `reszta` bajtow.
    while ((!zakres || reszta > 0) &&
           (n = fread(chunk, 1, zakres ? (size_t)MIN((uint64_t)sizeof(chunk), reszta) : sizeof(chunk), f)) > 0) {
        err = httpd_resp_send_chunk(r, chunk, (ssize_t)n);
        if (err != ESP_OK) {
            break;
        }
        if (zakres) {
            reszta -= n;
        }
        pobieranie_teraz();
    }
    bool blad_odczytu = ferror(f) != 0;
    fclose(f);
    if (err != ESP_OK) {
        return err;
    }
    if (blad_odczytu || (zakres && reszta > 0)) {
        // Naglowki juz poszly: bez konczacego kawalka, ESP_FAIL zamyka gniazdo -> klient widzi przerwana
        // odpowiedz, a nie krotszy "poprawny" plik (Astra 12.12).
        ESP_LOGW(TAG, "pobierz %s: blad odczytu / koniec pliku przed zakresem (brakuje %llu B)", name,
                 (unsigned long long)reszta);
        return ESP_FAIL;
    }
    return httpd_resp_send_chunk(r, NULL, 0);
}

static esp_err_t h_usun(httpd_req_t *r)
{
    if (!password_ok(r)) {
        return ESP_OK;
    }
    char name[72], path[96];
    if (!query_param(r, "n", name, sizeof(name)) || !file_path(name, path, sizeof(path))) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Zla nazwa pliku");
    }
    if (is_current_session(name)) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "To biezaca sesja - poczekaj na jej koniec");
    }
    if (unlink(path) != 0) {
        return httpd_resp_send_err(r, HTTPD_404_NOT_FOUND, "Nie udalo sie usunac");
    }
    zl_event("WWW usuniety %s", name);
    return httpd_resp_sendstr(r, "usuniety");
}

static esp_err_t h_ota(httpd_req_t *r)
{
    if (!password_ok(r) || auto_nie_spi(r)) {
        return ESP_OK;
    }
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    esp_ota_handle_t ota;
    if (!part || esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) {
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Brak partycji OTA");
    }
    zl_event("OTA start, %d bajtow", (int)r->content_len);
    static char buf[CHUNK];
    size_t left = r->content_len;
    while (left > 0) {
        int n = httpd_req_recv(r, buf, MIN(left, sizeof(buf)));
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0 || esp_ota_write(ota, buf, (size_t)n) != ESP_OK) {
            esp_ota_abort(ota);
            zl_event("OTA przerwane");
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Blad przesylania");
        }
        left -= (size_t)n;
    }
    if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK) {
        zl_event("OTA obraz odrzucony");
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Obraz firmware niepoprawny");
    }
    zl_event("OTA OK - restart na nowy firmware");
    httpd_resp_sendstr(r, "OK, restart za 2 s");
    zl_storage_shutdown();
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
    return ESP_OK;
}

static esp_err_t h_cfg_get(httpd_req_t *r)
{
    if (!password_ok(r)) {
        return ESP_OK;
    }
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_sendstr(r, zl_ust_tekst());
}

// Zapis tekstu cfg (NVS + karta, wersja+1) i zastosowanie od razu tam, gdzie mozna.
static esp_err_t zapisz_cfg(httpd_req_t *r, const char *tekst)
{
    zl_config_t stara = s_cfg, nowa;
    int res = zl_ust_zapisz(tekst, &nowa);
    if (res > 0) {
        char m[48];
        snprintf(m, sizeof(m), "Linia %d: zla wartosc", res);
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, m);
    }
    if (res < 0) {
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Nie zapisano (NVS/rozmiar)");
    }
    zl_tlumacz_parametry(&nowa);
    zl_io_parametry(&nowa);
    zl_net_parametry(&nowa);
    zl_storage_parametry(&nowa);
    bool restart = zl_ust_wymaga_restartu(&stara, &nowa);
    char odp[120];
    snprintf(odp, sizeof(odp), "Zapisane, wersja %lu.%s", (unsigned long)nowa.wersja,
             restart ? " Ustawienia sieci/CAN/hasla zadzialaja po restarcie." : "");
    return httpd_resp_sendstr(r, odp);
}

static esp_err_t h_cfg_post(httpd_req_t *r)
{
    if (!password_ok(r)) {
        return ESP_OK;
    }
    char *buf = s_cfg_buf;
    if (r->content_len >= sizeof(s_cfg_buf) - 1) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Za dlugie (max 4 kB)");
    }
    size_t got = 0;
    while (got < r->content_len) {
        int n = httpd_req_recv(r, buf + got, r->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0) {
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Blad odbioru");
        }
        got += (size_t)n;
    }
    buf[got] = '\0';
    return zapisz_cfg(r, buf);
}

// Telefon (fw 0.4.0): jedna linia cfg z bialej listy, np. /api/ustaw?klucz=sterowanie&wartosc=automat.
static esp_err_t h_ustaw(httpd_req_t *r)
{
    if (!password_ok(r)) {
        return ESP_OK;
    }
    char klucz[24], wartosc[24];
    if (!query_param(r, "klucz", klucz, sizeof(klucz)) || !query_param(r, "wartosc", wartosc, sizeof(wartosc))) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Brak klucz/wartosc");
    }
    if (strcmp(klucz, "sterowanie") != 0 && strcmp(klucz, "alarm_s") != 0) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Z telefonu tylko: sterowanie, alarm_s");
    }
    zl_config_t proba;
    zl_cfg_defaults(&proba);
    char linia[64];
    snprintf(linia, sizeof(linia), "%s = %s", klucz, wartosc);
    if (strpbrk(wartosc, "\r\n") || zl_cfg_line(&proba, linia) != 0) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Zla wartosc (sterowanie: puszka/automat, alarm_s: 1..120)");
    }
    if (!zl_cfg_podmien(zl_ust_tekst(), klucz, wartosc, s_cfg_buf, sizeof(s_cfg_buf))) {
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Konfiguracja za dluga");
    }
    zl_event("CFG z telefonu: %s = %s", klucz, wartosc);
    return zapisz_cfg(r, s_cfg_buf);
}

static esp_err_t h_restart(httpd_req_t *r)
{
    if (!password_ok(r) || auto_nie_spi(r)) {
        return ESP_OK;
    }
    zl_event("RESTART z WWW");
    httpd_resp_sendstr(r, "Restart za 2 s");
    zl_storage_shutdown();
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
    return ESP_OK;
}

static void start_http(void)
{
    if (s_http) {
        return;
    }
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 10240;
    c.max_uri_handlers = 12;
    c.recv_wait_timeout = 10;
    c.send_wait_timeout = 10;
    if (httpd_start(&s_http, &c) != ESP_OK) {
        ESP_LOGE(TAG, "serwer HTTP nie wstał");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_root},
        {.uri = "/api/stan", .method = HTTP_GET, .handler = h_stan},
        {.uri = "/api/pliki", .method = HTTP_GET, .handler = h_pliki},
        {.uri = "/api/cfg", .method = HTTP_GET, .handler = h_cfg_get},
        {.uri = "/pobierz", .method = HTTP_GET, .handler = h_pobierz},
        {.uri = "/usun", .method = HTTP_POST, .handler = h_usun},
        {.uri = "/ota", .method = HTTP_POST, .handler = h_ota},
        {.uri = "/cfg", .method = HTTP_POST, .handler = h_cfg_post},
        {.uri = "/api/ustaw", .method = HTTP_POST, .handler = h_ustaw},
        {.uri = "/restart", .method = HTTP_POST, .handler = h_restart},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_http, &uris[i]);
    }
}

/* ----------------------------------------------------------------- Wi-Fi, czas */

static void on_time_sync(struct timeval *tv)
{
    bool first = !g_zl.time_valid;
    g_zl.time_valid = true;
    zl_tlumacz_czas_unix(tv->tv_sec);
    if (first) {
        zl_event("CZAS zsynchronizowany z NTP");
    }
}

static void start_sntp(void)
{
    if (s_sntp_started) {
        return;
    }
    s_sntp_started = true;
    esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG(s_cfg.ntp);
    c.sync_cb = on_time_sync;
    esp_netif_sntp_init(&c);
}

static void staly_adres(void);

// Profil adresu dla biezacej sieci: dom = staly IP (gdy ustawiony), druga siec (hotspot) = zawsze DHCP.
static void adres_dla_sieci(void)
{
    if (s_uzywam_wifi2 || !s_cfg.ip[0]) {
        esp_netif_dhcpc_start(s_sta);
    } else {
        staly_adres();
    }
}

static void ustaw_sta(void)
{
    adres_dla_sieci();
    wifi_config_t wc = {0};
    const char *ssid = s_uzywam_wifi2 ? s_cfg.wifi2_ssid : s_cfg.wifi_ssid;
    const char *pass = s_uzywam_wifi2 ? s_cfg.wifi2_pass : s_cfg.wifi_pass;
    memcpy(wc.sta.ssid, ssid, strlen(ssid));
    memcpy(wc.sta.password, pass, strlen(pass));
    esp_wifi_set_config(WIFI_IF_STA, &wc);
}

static void ap_wlacz(bool on)
{
    if (!on) {
        if (!s_ap_on) {
            return;
        }
        s_ap_on = false;
        g_zl.ap_aktywny = false;
        esp_wifi_set_mode(WIFI_MODE_STA);
        zl_event("WIFI AP wylaczony (siec domowa polaczona)");
        return;
    }
    // Wlaczenie: konfiguracja AP idzie do sterownika ZAWSZE (start tylko-AP, wznowienie radia,
    // timer bez sieci domowej) — flaga nie moze pominac esp_wifi_set_config.
    wifi_config_t ac = {0};
    strlcpy((char *)ac.ap.ssid, s_cfg.ap_ssid, sizeof(ac.ap.ssid));
    strlcpy((char *)ac.ap.password, s_cfg.ap_haslo, sizeof(ac.ap.password));
    ac.ap.max_connection = 4;
    ac.ap.authmode = s_cfg.ap_haslo[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    ac.ap.channel = 1;
    esp_err_t e1 = esp_wifi_set_mode(s_cfg.wifi_ssid[0] ? WIFI_MODE_APSTA : WIFI_MODE_AP);
    esp_err_t e2 = esp_wifi_set_config(WIFI_IF_AP, &ac);
    if (e1 != ESP_OK || e2 != ESP_OK) {
        zl_event("WIFI AP blad konfiguracji (%s/%s)", esp_err_to_name(e1), esp_err_to_name(e2));
        return;  // flagi zostaja jak byly: nie raportujemy AP, ktorego nie ma
    }
    if (!s_ap_on) {
        zl_event("WIFI AP %s wlaczony: http://192.168.4.1/", s_cfg.ap_ssid);
    }
    s_ap_on = true;
    g_zl.ap_aktywny = true;
}

// Decyzja o AP w zadaniu timera: zaplon albo brak sieci domowej (po AP_PO_S) = AP; inaczej tylko STA.
static void ap_timer_cb(void *arg)
{
    (void)arg;
    xSemaphoreTake(s_ap_stan, portMAX_DELAY);
    if (g_zl.radio) {
        if (s_ap_kl15 || !g_zl.wifi_up || !s_cfg.wifi_ssid[0]) {
            if (!s_ap_on) {
                ap_wlacz(true);  // konfiguracja do sterownika tylko przy wlaczaniu: ponowna rozlaczylaby klientow
            }
        } else if (s_ap_on) {
            ap_wlacz(false);
            esp_wifi_set_mode(WIFI_MODE_STA);
        }
    }
    xSemaphoreGive(s_ap_stan);
}

static void ap_za(uint64_t us)
{
    xSemaphoreTake(s_ap_mux, portMAX_DELAY);
    esp_timer_stop(s_ap_timer);  // ESP_ERR_INVALID_STATE = nie chodzil; to w porzadku
    esp_err_t e = esp_timer_start_once(s_ap_timer, us);
    xSemaphoreGive(s_ap_mux);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "timer AP nie wystartowal: %s", esp_err_to_name(e));
    }
}

static void ap_stop(void)
{
    xSemaphoreTake(s_ap_mux, portMAX_DELAY);
    esp_timer_stop(s_ap_timer);
    xSemaphoreGive(s_ap_mux);
}

static void reconnect_cb(void *arg)
{
    (void)arg;
    if (g_zl.radio && s_cfg.wifi_ssid[0] && !s_sta_odpuszczone) {
        esp_err_t e = esp_wifi_connect();
        if (e != ESP_OK && e != ESP_ERR_WIFI_STATE) {  // STATE = juz sie laczy: wynik przyjdzie zdarzeniem
            // Blad bez zdarzenia STA_DISCONNECTED: inaczej nikt nie zaplanuje kolejnej proby (Astra 19.12).
            s_backoff_s = MIN(s_backoff_s * 2, 60);
            esp_timer_start_once(s_reconnect, (uint64_t)s_backoff_s * 1000000ULL);
        }
    }
}

// Co sekunde (zadanie esp_timer): RSSI sieci domowej przy zaplonie - log co RSSI_LOG_CO s i decyzja o odpuszczeniu
// STA (bledy karty SD przy walce o slaby sygnal, 13-18.12). Po zgaszeniu zaplonu wracamy do sieci domowej
// (OTA i sciagacz bez zmian: oba dzialaja przy uspionym aucie).
static void rssi_cb(void *arg)
{
    (void)arg;
    static uint32_t s_licznik;
    if (!g_zl.radio || !s_cfg.wifi_ssid[0]) {
        return;
    }
    // Zgaszenie zaplonu miedzy probkami (nawet gdy zaplon juz znow wlaczony) zwalnia odpuszczone STA (Astra 19.12).
    // Odczyt i skasowanie zbocza razem pod zamkiem: zl_net_kl15 ustawia je z innego zadania.
    taskENTER_CRITICAL(&s_rssi_mux);
    bool kl15 = s_ap_kl15 && !s_kl15_zgaszony;
    s_kl15_zgaszony = false;
    taskEXIT_CRITICAL(&s_rssi_mux);
    bool sta = g_zl.wifi_up;
    int rssi = 0;
    wifi_ap_record_t ap;
    if (sta && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        rssi = ap.rssi;
        g_zl.rssi = ap.rssi;
    }
    if (kl15 && sta && rssi && ++s_licznik % RSSI_LOG_CO == 0) {
        zl_event("WIFI rssi %d dBm (zaplon)", rssi);
    }
    taskENTER_CRITICAL(&s_rssi_mux);
    uint32_t prog = s_rssi_prog, probek = s_rssi_probek;
    bool zmiana = s_rssi_zmiana;
    s_rssi_zmiana = false;
    taskEXIT_CRITICAL(&s_rssi_mux);
    if (zmiana) {
        s_kl15_wifi.slabe = 0;
    }
    if (zl_kl15_wifi_krok(&s_kl15_wifi, kl15, sta, rssi, prog, probek)) {
        s_sta_odpuszczone = true;
        esp_timer_stop(s_reconnect);
        esp_err_t e = esp_wifi_disconnect();
        if (e != ESP_OK) {
            // Nie rozlaczylo: nie zatrzaskujemy stanu - kolejne slabe probki sprobuja znowu (Astra 19.12). Jesli
            // sterownik zdazyl sam zerwac polaczenie (a my zatrzymalismy jego reconnect), planujemy probe.
            s_sta_odpuszczone = false;
            s_kl15_wifi.odpuszczone = false;
            if (!g_zl.wifi_up) {
                esp_timer_start_once(s_reconnect, (uint64_t)s_backoff_s * 1000000ULL);
            }
            zl_event("WIFI zaplon i slaby sygnal %d dBm - rozlaczenie nieudane (%s), ponowie", rssi, esp_err_to_name(e));
        } else {
            zl_event("WIFI zaplon i slaby sygnal %d dBm (prog -%lu przez %lu s) - odpuszczam siec domowa do "
                     "zgaszenia, AP zostaje", rssi, (unsigned long)prog, (unsigned long)probek);
        }
    } else if (!s_kl15_wifi.odpuszczone && s_sta_odpuszczone) {
        // Zaplon zgaszony (krok wyzerowal stan): siec domowa znow dozwolona.
        s_sta_odpuszczone = false;
        s_backoff_s = 5;
        esp_err_t e = esp_wifi_connect();
        zl_event("WIFI zaplon wylaczony - wracam do sieci domowej%s", e == ESP_OK ? "" : " (blad, ponowie za 5 s)");
        if (e != ESP_OK) {
            esp_timer_stop(s_reconnect);
            esp_timer_start_once(s_reconnect, 5000000ULL);  // inaczej bez sieci domowej do nastepnego rozlaczenia
        }
    }
    if (!kl15) {
        s_licznik = 0;
    }
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_cfg.wifi_ssid[0] && !s_sta_odpuszczone) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (g_zl.wifi_up) {
            zl_event("WIFI rozlaczone");
        }
        g_zl.wifi_up = false;
        if (s_cfg.wifi2_ssid[0] && ++s_rozlaczenia % 2 == 0) {
            s_uzywam_wifi2 = !s_uzywam_wifi2;  // co dwie nieudane proby zmiana sieci
            ustaw_sta();
        }
        if (g_zl.radio) {
            if (!s_sta_odpuszczone) {  // odpuszczone przy zaplonie: bez prob do zgaszenia (rssi_cb)
                esp_timer_start_once(s_reconnect, (uint64_t)s_backoff_s * 1000000ULL);
            }
            if (!s_ap_on) {  // wyjechalismy z zasiegu domu: po 30 s bez sieci wlasny AP (przy zaplonie od razu)
                ap_za(s_ap_kl15 ? KL15_AP_US : AP_PO_S * 1000000ULL);
            }
        }
        s_backoff_s = MIN(s_backoff_s * 2, 60);  // poza domem szukamy sieci coraz rzadziej
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        zl_event("WIFI klient polaczyl sie z AP");
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        g_zl.wifi_up = true;
        s_backoff_s = 5;
        s_rozlaczenia = 0;
        ap_stop();
        zl_event("WIFI %s polaczone, strona: http://" IPSTR "/ (zoe.local)",
                 s_uzywam_wifi2 ? s_cfg.wifi2_ssid : s_cfg.wifi_ssid, IP2STR(&e->ip_info.ip));
        // Pod zamkiem: zaplon wlaczony w trakcie = timer AP czeka i decyduje po nas, ze swiezym s_ap_kl15.
        xSemaphoreTake(s_ap_stan, portMAX_DELAY);
        if (s_ap_kl15) {
            ap_za(KL15_AP_US);  // zaplon: AP zostaje obok sieci domowej (APSTA)
        } else {
            ap_wlacz(false);
            esp_wifi_set_mode(WIFI_MODE_STA);  // niezaleznie od flagi: siec domowa jest, AP ma nie byc
        }
        xSemaphoreGive(s_ap_stan);
        start_sntp();
    }
}

static void staly_adres(void)
{
    if (!s_cfg.ip[0]) {
        return;
    }
    esp_netif_ip_info_t ip = {0};
    ip.ip.addr = esp_ip4addr_aton(s_cfg.ip);
    ip.netmask.addr = esp_ip4addr_aton(s_cfg.maska[0] ? s_cfg.maska : "255.255.255.0");
    ip.gw.addr = esp_ip4addr_aton(s_cfg.brama[0] ? s_cfg.brama : s_cfg.ip);
    esp_netif_dhcpc_stop(s_sta);
    esp_netif_set_ip_info(s_sta, &ip);
    esp_netif_dns_info_t dns = {0};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = esp_ip4addr_aton(s_cfg.dns[0] ? s_cfg.dns : (s_cfg.brama[0] ? s_cfg.brama : s_cfg.ip));
    esp_netif_set_dns_info(s_sta, ESP_NETIF_DNS_MAIN, &dns);
}

void zl_net_radio(bool on)
{
    if (!s_wifi_init || on == g_zl.radio) {
        return;
    }
    g_zl.radio = on;
    if (on) {
        // esp_wifi_stop nie zmienia trybu: po APSTA wrocilby AP przy wyzerowanej fladze,
        // wiec tryb i konfiguracje ustawiamy jawnie przed kazdym startem radia.
        bool tylko_ap = !s_cfg.wifi_ssid[0];
        xSemaphoreTake(s_ap_stan, portMAX_DELAY);
        s_ap_on = false;
        g_zl.ap_aktywny = false;
        if (tylko_ap) {
            ap_wlacz(true);  // SSID/haslo/WPA2 do sterownika PRZED esp_wifi_start
        } else {
            esp_wifi_set_mode(WIFI_MODE_STA);
        }
        xSemaphoreGive(s_ap_stan);
        esp_wifi_start();
        if (!tylko_ap) {
            ap_za(s_ap_kl15 ? KL15_AP_US : AP_PO_S * 1000000ULL);
        }
        zl_event("WIFI radio wlaczone");
    } else {
        ap_stop();
        esp_timer_stop(s_reconnect);
        xSemaphoreTake(s_ap_stan, portMAX_DELAY);  // trwajacy ap_timer_cb konczy; nastepny zobaczy radio=false
        s_ap_on = false;
        g_zl.ap_aktywny = false;
        xSemaphoreGive(s_ap_stan);
        g_zl.wifi_up = false;
        esp_wifi_stop();
        zl_event("WIFI radio wylaczone (auto spi %lu min, bez pobierania %lu min)",
                 (unsigned long)s_cfg.wifi_po_usnieciu_min, (unsigned long)s_cfg.wifi_po_pobraniu_min);
    }
}

void zl_net_parametry(const zl_config_t *cfg)
{
    strcpy(s_cfg.ntfy_url, cfg->ntfy_url);
    strcpy(s_cfg.ntfy_token, cfg->ntfy_token);
    strcpy(s_cfg.ntfy_user, cfg->ntfy_user);
    strcpy(s_cfg.ntfy_pass, cfg->ntfy_pass);
    s_cfg.wifi_po_usnieciu_min = cfg->wifi_po_usnieciu_min;
    s_cfg.wifi_po_pobraniu_min = cfg->wifi_po_pobraniu_min;
    taskENTER_CRITICAL(&s_rssi_mux);
    s_rssi_prog = cfg->wifi_kl15_odpusc_dbm;
    s_rssi_probek = cfg->wifi_kl15_odpusc_s;
    s_rssi_zmiana = true;
    taskEXIT_CRITICAL(&s_rssi_mux);
}

void zl_net_kl15(bool on)
{
    taskENTER_CRITICAL(&s_rssi_mux);
    if (!on) {
        s_kl15_zgaszony = true;  // rssi_cb zobaczy zgaszenie nawet przy szybkim ponownym wlaczeniu
    }
    s_ap_kl15 = on;
    taskEXIT_CRITICAL(&s_rssi_mux);
    if (s_wifi_init && g_zl.radio && s_cfg.wifi_ssid[0]) {
        ap_za(KL15_AP_US);  // decyzja w ap_timer_cb (jedno miejsce dla AP poza startem radia)
    }
}

void zl_net_start(const zl_config_t *cfg)
{
    s_cfg = *cfg;
    s_ntfy_q = xQueueCreate(NTFY_QUEUE, sizeof(ntfy_msg_t));
    xTaskCreate(ntfy_task, "ntfy", 8192, NULL, 4, NULL);  // TLS do ntfy

    s_sta = esp_netif_create_default_wifi_sta();
    s_ap = esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(s_sta, "zoe");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    s_ap_mux = xSemaphoreCreateMutex();  // przed rejestracja zdarzen i timerami: oba zamki uzywane w nich
    s_ap_stan = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(s_ap_mux && s_ap_stan ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL));
    const esp_timer_create_args_t t = {.callback = reconnect_cb, .name = "wifi"};
    ESP_ERROR_CHECK(esp_timer_create(&t, &s_reconnect));
    const esp_timer_create_args_t ta = {.callback = ap_timer_cb, .name = "ap"};
    ESP_ERROR_CHECK(esp_timer_create(&ta, &s_ap_timer));
    s_rssi_prog = cfg->wifi_kl15_odpusc_dbm;  // przed startem zegara RSSI - bez zamka
    s_rssi_probek = cfg->wifi_kl15_odpusc_s;
    const esp_timer_create_args_t tr = {.callback = rssi_cb, .name = "rssi"};
    ESP_ERROR_CHECK(esp_timer_create(&tr, &s_rssi_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(s_rssi_timer, 1000000));

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(s_cfg.wifi_ssid[0] ? WIFI_MODE_STA : WIFI_MODE_AP));
    if (s_cfg.wifi_ssid[0]) {
        ustaw_sta();
    }
    if (mdns_init() == ESP_OK) {
        mdns_hostname_set("zoe");
        mdns_instance_name_set("Zoe tlumacz");
        mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    }
    start_http();  // od razu: klienci AP też mają dostać stronę
    s_wifi_init = true;
    g_zl.radio = false;
    zl_net_radio(true);  // jawny tryb + konfiguracja AP (gdy tylko-AP) + esp_wifi_start + zegar AP
    if (!s_cfg.wifi_ssid[0]) {
        zl_event("WIFI brak wifi_ssid - tylko wlasny AP");
    }
}
