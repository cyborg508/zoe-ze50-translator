// Ustawienia z pliku zoe.cfg na karcie SD (klucz = wartość, # komentarz).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char     wifi_ssid[33];
    char     wifi_pass[65];
    char     ntp[64];
    char     ntfy_url[128];    // np. https://ntfy.sh/your-topic
    char     ntfy_token[96];   // token (Bearer) — ma pierwszeństwo przed loginem
    char     ntfy_user[33];
    char     ntfy_pass[65];
    char     http_haslo[33];   // wymagane do usuwania plików i aktualizacji firmware
    uint32_t cisza_s;          // cisza na obu magistralach = koniec sesji
    uint32_t max_mb;           // rotacja pliku sesji
    uint32_t alarm_s;          // termin na odpowiedź LBC po budzeniu
    uint32_t bitrate_auto;
    uint32_t bitrate_bms;
    bool     biurko;           // test na biurku: magistrala AUTO potwierdza (ACK) ramki przez 30 min
    uint32_t wersja;           // rosnie przy kazdym zapisie z WWW; import z karty tylko gdy wieksza
    char     wifi2_ssid[33];
    char     wifi2_pass[65];
    char     ip[16], maska[16], brama[16], dns[16];   // puste ip = DHCP
    char     ap_ssid[33];
    char     ap_haslo[65];     // min. 8 znakow (WPA2); puste = AP bez hasla
    uint32_t wifi_po_usnieciu_min;  // 0 = radio zawsze
    uint32_t wifi_po_pobraniu_min;  // radio gasnie nie wczesniej niz tyle po ostatnim pobieraniu (0 = bez czekania)
    uint32_t wifi_kl15_odpusc_dbm;  // fw 0.6.0: przy zaplonie sygnal sieci domowej <= -tyle dBm przez
                                    // wifi_kl15_odpusc_s sekund = rozlacz STA do zgaszenia (0 = nigdy)
    uint32_t wifi_kl15_odpusc_s;
    bool     sterowanie_automat;    // false = PUSZKA (S1 decyduje), true = AUTOMAT (NASZ, gdy bateria nie wstala)
    bool     uds_bms;          // nasze zapytania UDS do BMS w trybie NASZ
    uint32_t uds_okres_ms;
    bool     budz_bms;         // nasze ramki budzenia ZE50 (0x373) w trybie NASZ
    bool     budz_ustap;       // gdy stary tlumacz nadaje 0x373 na U2, ustepujemy mu (nie nadajemy swojego)
    bool     bez_nadawania;    // NASZ bez nadawania do auta (test starego tlumacza)
    uint32_t bms_cisza_ms;     // BMS milczy dluzej => stop nadawania + alarm
    uint32_t max_regen_kw;     // uciecie limitow przekazywanych autu
    uint32_t max_rozlad_kw;
} zl_config_t;

// Wzor zoe.cfg zapisywany na karte przy pierwszym starcie; kazda linia przechodzi zl_cfg_line.
extern const char ZL_CFG_WZOR[];

void zl_cfg_defaults(zl_config_t *c);

// 0 = ok / pusta linia / komentarz, 1 = nieznany klucz, -1 = zła wartość lub brak '='.
int zl_cfg_line(zl_config_t *c, const char *line);

// Tekst cfg z kazda (niekomentarzowa) linia `klucz = ...` zamieniona na `klucz = wartosc`; brak linii =
// dopisana na koncu. Klucz/wartosc ze znakami sterujacymi (np. nowa linia), '=' lub '#' w kluczu,
// albo wynik >= cap: false (wy nieokreslone).
bool zl_cfg_podmien(const char *tekst, const char *klucz, const char *wartosc, char *wy, size_t cap);

// Liczba dziesietna bez znaku w [lo, hi]; same cyfry (bez spacji, znaku, ulamka). false = zla.
bool zl_parsuj_u32(const char *s, uint32_t lo, uint32_t hi, uint32_t *out);

// Radio trzyma po pobieraniu: ostatnie pobranie [s od startu +1, 0 = nigdy] mlodsze niz po_min minut.
// Znacznik nowszy niz teraz (serwer HTTP zapisal go po odczycie zegara) = pobieranie trwa (Astra 12.12).
bool zl_radio_po_pobraniu(uint32_t ost_s, uint32_t teraz_s, uint32_t po_min);

// fw 0.6.0: siec domowa przy zaplonie. Bledy karty SD wypadaja w ostatnich minutach przed utrata sieci `out` przy
// odjezdzie (walka radia o slabnacy sygnal, 13-18.12), a nie przy dobrym sygnale w garazu ani poza domem.
// Wolane co sekunde. true = wlasnie trzeba odpuscic STA (rozlaczyc i nie laczyc sie do zgaszenia zaplonu).
typedef struct {
    uint32_t slabe;       // kolejne probki ze slabym sygnalem
    bool     odpuszczone; // STA odpuszczone w tym zaplonie
} zl_kl15_wifi_t;
bool zl_kl15_wifi_krok(zl_kl15_wifi_t *w, bool kl15, bool sta_polaczone, int rssi, uint32_t prog_dbm,
                       uint32_t probek);
