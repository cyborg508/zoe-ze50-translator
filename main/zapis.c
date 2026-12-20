#include "zapis.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "can_wejscie.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "format.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "sdmmc_cmd.h"
#include "sesja.h"
#include "siec.h"
#include "stan.h"
#include "tlumacz.h"
#include "ustawienia.h"

#define EVENTS_FILE    ZL_SD_ROOT "/zdarzenia.txt"
#define CONFIG_FILE    ZL_SD_ROOT "/zoe.cfg"
#define WBUF_SIZE      (16 * 1024)
#define LOOP_MS        10
#define FLUSH_US       (2 * 1000000LL)
#define STATS_US       (60 * 1000000LL)
#define REMOUNT_US     (10 * 1000000LL)
#define SD_LOW_BYTES   (200ULL * 1024 * 1024)
#define MAX_PER_LOOP   1024
#define TXERR_US       (1000000LL)  // co ile bledy magistrali trafiaja do zdarzen
#define TXERR_LINII    3            // najwyzej tyle linii TXERR na sekunde (reszta: linia zbiorcza)
#define SD_PONOWIENIA  2            // fw 0.6.0: tyle prob (ponowne otwarcie pliku) przed odmontowaniem karty
static const uint32_t SD_PAUZA_MS[SD_PONOWIENIA] = {20, 100};  // pauza przed kolejna proba

static const char *TAG = "zapis";

static sdmmc_card_t *s_card;
static bool s_spi_ready;
static zl_config_t s_cfg;
static zl_sess_t s_sess;
static SemaphoreHandle_t s_file_lock;

static FILE *s_log;
static char s_base[40];
static char s_wbuf[WBUF_SIZE];
static size_t s_wlen;
static uint32_t s_last_session;
static int64_t s_session_start_us;
static uint32_t s_rx_at_start[ZL_BUS_COUNT];
static uint32_t s_drop_at_start[ZL_BUS_COUNT];
// A3: dziura po bledzie karty (od odmontowania do ponownego zamontowania)
static int64_t s_sd_blad_us = -1;
static uint32_t s_bez_pliku_przy_bledzie;
static uint32_t s_proby_montazu;
static uint32_t s_wramki;   // linie w s_wbuf (do licznika utraconych przy bledzie karty)
static uint32_t s_niezsync; // linie przyjete przez fwrite od ostatniego udanego fflush+fsync (niepewne)
// Numeracja czesci: nowa czesc (part_no++) tylko, gdy biezaca ma juz plik na karcie - nieudane otwarcie
// ponawia ten sam numer. Sesja bez zadnego pliku (start bez karty) dostaje numer z karty po zamontowaniu.
static bool s_czesc_ma_plik;
static bool s_numer_z_karty;  // numer sesji uzgodniony z zamontowana karta (zob. zl_sess_ponowienie)
static int64_t s_powiadom_us = -1;  // ostatnie powiadomienie ntfy o bledzie karty (najwyzej co 10 min)
static char s_sciezka[80];          // plik biezacej czesci - do ponownego otwarcia po bledzie zapisu
static uint64_t s_bajty_pliku;      // bajty biezacej czesci przyjete przez fwrite
static uint64_t s_bajty_sync;       // ...z nich potwierdzone udanym fsync (rozmiar pliku w katalogu FAT)
// fw 0.6.0: numer sesji trwaly w NVS. Numer = max(NVS, karta, biezacy) - nigdy w dol: pusta karta (sciagacz
// kasuje pobrane) ani ponowne zamontowanie w trakcie sesji (skan karty, zanim powstal plik biezacej sesji -
// 18.12: s00035 i s00036 nadane dwa razy) nie cofaja numeracji.
#define SESJA_MAX 99999999u          // fw 0.6.0: najwiekszy numer sesji (8 cyfr); dalej jawnie od 1 (Astra 19.12)
static uint32_t s_numer_nvs;        // ostatni numer zapisany w NVS
static bool s_numer_nvs_wczytany;
static bool s_zawinieto;            // numeracja przeszla SESJA_MAX -> 1: szukamy wolnego numeru w gore od biezacego,
                                    // bez podnoszenia do maksimum z karty/NVS (to by znow zawijalo do zajetego 1)

bool zl_safe_name(const char *name)
{
    size_t n = strlen(name);
    if (n == 0 || n > 64 || strstr(name, "..")) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = name[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------ karta SD */

// Może trwać sekundy (skan FAT 32 GB, gdy FSINFO jest nieważne) — wołać tylko, gdy nic nie nagrywamy.
static void refresh_space(void)
{
    if (g_zl.session_active) {
        return;
    }
    uint64_t total = 0, free_b = 0;
    if (esp_vfs_fat_info(ZL_SD_ROOT, &total, &free_b) == ESP_OK) {
        g_zl.sd_total = total;
        g_zl.sd_free = free_b;
        g_zl.sd_full = free_b < SD_LOW_BYTES;
    }
}

// Blad odczytu (Astra 19.12): numer z NVS nieznany - probujemy znowu przy kolejnym montowaniu/sesji, a do tego
// czasu niczego do NVS nie zapisujemy (nie nadpiszemy wiekszego numeru mniejszym).
static void numer_z_nvs(void)
{
    if (s_numer_nvs_wczytany) {
        return;
    }
    uint32_t n;
    if (!zl_ust_numer_sesji(&n)) {
        return;
    }
    s_numer_nvs_wczytany = true;
    if (n > SESJA_MAX) {
        zl_event("SD numer sesji w NVS poza zakresem (%lu) - pomijam", (unsigned long)n);
        n = 0;  // nastepny zapis na koncu sesji nadpisze go poprawnym
    }
    s_numer_nvs = n;
    if (!s_zawinieto && s_numer_nvs > s_last_session) {
        s_last_session = s_numer_nvs;
    }
}

// Zapis numeru do NVS tylko na koncu sesji (auto spi, nic nie nadajemy): zapis do flash zatrzymuje na chwile
// kod spoza IRAM, wiec nie przy budzeniu. Utrata zasilania w trakcie sesji: po starcie numer i tak = max(NVS, karta).
static void numer_do_nvs(void)
{
    numer_z_nvs();
    if (s_numer_nvs_wczytany && s_last_session > s_numer_nvs) {
        if (zl_ust_zapisz_numer_sesji(s_last_session)) {
            s_numer_nvs = s_last_session;
        } else {
            zl_event("SD blad zapisu numeru sesji %lu do NVS", (unsigned long)s_last_session);
        }
    }
}

// Numer sesji z nazwy "sNNNNN_..." / "sNNNNN.log": same cyfry (5 i wiecej - %05u to szerokosc minimalna),
// bez znaku, najwyzej SESJA_MAX (Astra 19.12).
static bool numer_z_nazwy(const char *nazwa, uint32_t *n)
{
    if (nazwa[0] != 's' || !isdigit((unsigned char)nazwa[1])) {
        return false;
    }
    uint64_t v = 0;
    const char *p = nazwa + 1;
    for (; isdigit((unsigned char)*p); p++) {
        v = v * 10 + (uint64_t)(*p - '0');
        if (v > SESJA_MAX) {
            return false;  // spoza zakresu numeracji (obcy plik) - nie podnosi licznika
        }
    }
    if (p - (nazwa + 1) < 5 || (*p != '_' && *p != '.')) {
        return false;
    }
    *n = (uint32_t)v;
    return true;
}

static uint32_t scan_last_session(void)
{
    uint32_t last = 0;
    DIR *d = opendir(ZL_LOG_DIR);
    if (!d) {
        return 0;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        uint32_t n;
        if (numer_z_nazwy(e->d_name, &n) && n > last) {
            last = n;
        }
    }
    closedir(d);
    return last;
}

bool zl_sd_mount(void)
{
    if (!s_spi_ready) {
        spi_bus_config_t bus = {
            .mosi_io_num = CONFIG_ZL_PIN_SD_MOSI,
            .miso_io_num = CONFIG_ZL_PIN_SD_MISO,
            .sclk_io_num = CONFIG_ZL_PIN_SD_SCK,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 16 * 1024,
        };
        if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
            ESP_LOGE(TAG, "SPI karty nie wstało");
            return false;
        }
        s_spi_ready = true;
    }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    host.max_freq_khz = CONFIG_ZL_SD_FREQ_KHZ;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = CONFIG_ZL_PIN_SD_CS;
    slot.host_id = SPI2_HOST;
    esp_vfs_fat_sdmmc_mount_config_t mount = {
        .format_if_mount_failed = false,
        .max_files = 8,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fat_sdspi_mount(ZL_SD_ROOT, &host, &slot, &mount, &s_card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "brak karty SD (%s)", esp_err_to_name(err));
        s_card = NULL;
        g_zl.sd_ok = false;
        return false;
    }
    mkdir(ZL_LOG_DIR, 0775);
    numer_z_nvs();
    uint32_t na_karcie = scan_last_session();
    if (!s_zawinieto && na_karcie > s_last_session) {
        s_last_session = na_karcie;  // nigdy w dol (dawniej: = skan karty, takze w trakcie sesji)
    }
    g_zl.sd_ok = true;
    refresh_space();
    zl_event_set_file(EVENTS_FILE);
    return true;
}

static void sd_unmount(void)
{
    zl_event_set_file(NULL);
    if (s_card) {
        esp_vfs_fat_sdcard_unmount(ZL_SD_ROOT, s_card);
        s_card = NULL;
    }
    g_zl.sd_ok = false;
}

int zl_sd_czytaj_cfg(char *buf, size_t cap)
{
    FILE *f = fopen(CONFIG_FILE, "r");
    if (!f) {
        return 0;
    }
    size_t n = fread(buf, 1, cap, f);
    bool blad = ferror(f) != 0;
    fclose(f);
    if (blad || n >= cap) {
        buf[0] = '\0';
        return -1;  // ucietego pliku nie wolno przyjac jako kompletnej konfiguracji
    }
    buf[n] = '\0';
    return 1;
}

bool zl_sd_zapisz_cfg(const char *tekst)
{
    if (!g_zl.sd_ok) {
        return false;
    }
    FILE *f = fopen(CONFIG_FILE, "w");
    if (!f) {
        return false;
    }
    bool ok = fputs(tekst, f) >= 0;
    fclose(f);
    return ok;
}

/* --------------------------------------------------------------- pliki sesji */

// Blad karty przy zapisie sesji (fwrite/fflush/fsync): diagnostyka, zamkniecie pliku, odmontowanie.
// Linie z bufora, ktore nie dotarly na karte, ida do licznika sd_ramki_bez_pliku.
static void sd_blad(const char *gdzie, int e, size_t zapisano, size_t mialo)
{
    // Czy karta w ogole odpowiada (CMD13)? Rozroznia "karta zniknela/zasilanie" od bledu systemu plikow.
    esp_err_t st = s_card ? sdmmc_get_status(s_card) : ESP_ERR_INVALID_STATE;
    g_zl.sd_bledy++;
    s_bez_pliku_przy_bledzie = g_zl.sd_ramki_bez_pliku;
    // Utracone albo niepewne: caly bufor (czesc mogla wejsc) i wszystko od ostatniej udanej synchronizacji.
    uint32_t niepewne = s_wramki + s_niezsync;
    g_zl.sd_ramki_bez_pliku += niepewne;
    s_wlen = 0;
    s_wramki = 0;
    s_niezsync = 0;
    s_sd_blad_us = esp_timer_get_time();
    s_proby_montazu = 0;
    // Zdarzenie przed odmontowaniem; jesli nie wejdzie na karte, czeka w RAM i trafi tam po zamontowaniu.
    zl_event("SD blad %s errno=%d zapisano=%u/%u niepewne=%lu karta=%s (nr %lu) - odmontowuje", gdzie, e,
             (unsigned)zapisano, (unsigned)mialo, (unsigned long)niepewne, esp_err_to_name(st),
             (unsigned long)g_zl.sd_bledy);
    if (s_log) {
        fclose(s_log);
        s_log = NULL;
    }
    sd_unmount();
    // Przy trwale uszkodzonej karcie blad wraca co REMOUNT_US - powiadomienie najwyzej co 10 min.
    if (s_powiadom_us < 0 || s_sd_blad_us - s_powiadom_us >= 600 * 1000000LL) {
        s_powiadom_us = s_sd_blad_us;
        zl_net_notify("Zoe: blad karty SD", "Zapis logu przerwany, probuje ponownie zamontowac karte.");
    }
}

// fw 0.6.0: ponowienie bez odmontowania. FatFs zapamietuje blad w obiekcie pliku (fp->err), wiec ten sam FILE juz
// nic nie zapisze - zamykamy go, czekamy chwile, pytamy karte o stan (CMD13) i otwieramy te sama czesc do
// dopisywania. Dopisujemy TYLKO, gdy rozmiar pliku == bajty po ostatnim udanym fsync (s_bajty_sync, granica
// linii): wtedy nic z nieudanej proby nie zostalo w pliku i caly bufor mozna zapisac od nowa bez podwojnych ani
// ucietych linii. Inny rozmiar (np. czesciowy zapis przy pelnej karcie, ktory fclose zdazyl utrwalic) = bez
// ponowienia: odmontowanie i nowa czesc jak w 0.5.0 (Astra 19.12). Linie zapisane po ostatnim fsync przepadaja
// (licznik sd_ramki_bez_pliku). *proby = ile prob (pauza + CMD13 + otwarcie) zostalo na te operacje.
// true = plik znow otwarty.
static bool ponow_plik(const char *gdzie, int e, int *proby)
{
    if (s_log) {
        fclose(s_log);  // blad zamkniecia oczekiwany (ten sam zapamietany blad); deskryptor i tak zwolniony
        s_log = NULL;
    }
    g_zl.sd_ramki_bez_pliku += s_niezsync;
    uint32_t utracone = s_niezsync;
    s_niezsync = 0;
    while (*proby > 0) {
        int proba = SD_PONOWIENIA - *proby + 1;
        (*proby)--;
        g_zl.sd_ponowienia++;
        vTaskDelay(pdMS_TO_TICKS(SD_PAUZA_MS[proba - 1]));
        esp_err_t st = s_card ? sdmmc_get_status(s_card) : ESP_ERR_INVALID_STATE;
        const char *wynik = "karta nie odpowiada";
        long rozmiar = -1;
        int e2 = 0;
        if (st == ESP_OK && s_sciezka[0]) {
            struct stat sb;
            if (stat(s_sciezka, &sb) != 0) {
                e2 = errno;
                wynik = "brak pliku";
            } else if ((uint64_t)sb.st_size != s_bajty_sync) {
                rozmiar = (long)sb.st_size;
                wynik = "inny rozmiar - nowa czesc";
                *proby = 0;  // rozmiaru nie naprawimy kolejna proba
            } else if ((s_log = fopen(s_sciezka, "a")) == NULL) {
                e2 = errno;
                wynik = "fopen nieudany";
            } else {
                wynik = "otwarty ponownie";
            }
        }
        zl_event("SD blad %s errno=%d - proba %d: karta=%s, %s (rozmiar %ld/%llu, errno %d), utracone %lu linii",
                 gdzie, e, proba, esp_err_to_name(st), wynik, rozmiar, (unsigned long long)s_bajty_sync, e2,
                 (unsigned long)utracone);
        utracone = 0;
        if (s_log) {
            setvbuf(s_log, NULL, _IONBF, 0);  // buforujemy sami w s_wbuf
            return true;  // sd_ponowienia_ok liczy wolajacy, dopiero gdy ponowiona operacja sie uda
        }
    }
    return false;
}

// false = karta padla (s_log == NULL).
static bool write_out(void)
{
    if (!s_wlen || !s_log) {
        return s_log != NULL;
    }
    int proby = SD_PONOWIENIA;
    for (;;) {
        size_t zapisano = fwrite(s_wbuf, 1, s_wlen, s_log);
        if (zapisano == s_wlen) {
            break;
        }
        int e = errno;
        if (!ponow_plik("zapisu", e, &proby)) {
            sd_blad("zapisu", e, zapisano, s_wlen);
            return false;
        }
        s_bajty_pliku = s_bajty_sync;  // plik znow konczy sie na ostatnim fsync; bufor od nowa
    }
    if (proby < SD_PONOWIENIA) {
        g_zl.sd_ponowienia_ok++;  // zapis poszedl dalej w tym samym pliku (strate liczy sd_ramki_bez_pliku)
    }
    s_niezsync += s_wramki;  // na karcie dopiero po udanym fsync
    s_bajty_pliku += s_wlen;
    s_wlen = 0;
    s_wramki = 0;
    return true;
}

static void flush_and_sync(void)
{
    int proby = SD_PONOWIENIA;
    for (;;) {
        if (!write_out() || !s_log) {
            return;
        }
        const char *gdzie;
        int e;
        if (fflush(s_log) != 0) {
            gdzie = "fflush";
            e = errno;
        } else if (fsync(fileno(s_log)) != 0) {
            gdzie = "fsync";
            e = errno;
        } else {
            s_niezsync = 0;
            s_bajty_sync = s_bajty_pliku;
            if (proby < SD_PONOWIENIA) {
                g_zl.sd_ponowienia_ok++;
            }
            return;
        }
        // Po ponownym otwarciu plik konczy sie na s_bajty_sync - wszystko pozniej przepadlo (policzone w
        // ponow_plik); nastepna proba: pusty bufor + fsync nowego deskryptora.
        if (!ponow_plik(gdzie, e, &proby)) {
            sd_blad(gdzie, e, 0, 0);
            return;
        }
        s_bajty_pliku = s_bajty_sync;
    }
}

// Nazwa sesji z biezacego numeru (s_last_session) i czasu.
static void nadaj_nazwe_sesji(void)
{
    if (g_zl.time_valid) {
        time_t t = time(NULL);
        struct tm tm;
        localtime_r(&t, &tm);
        char stamp[20];
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M", &tm);
        snprintf(s_base, sizeof(s_base), "s%05u_%s", (unsigned)s_last_session, stamp);
    } else {
        snprintf(s_base, sizeof(s_base), "s%05u", (unsigned)s_last_session);
    }
}

// Nastepny numer po n. Po SESJA_MAX jawnie od 1 (zdarzenie); NVS dostanie nizszy numer na koncu sesji
// (s_numer_nvs = 0), a zajete nazwy na karcie omija "wx" + nowy_numer_sesji.
static uint32_t nastepny_numer(uint32_t n)
{
    if (n < SESJA_MAX) {
        return n + 1;
    }
    zl_event("SD numeracja sesji doszla do %lu - dalej od 1", (unsigned long)n);
    s_numer_nvs = 0;
    s_zawinieto = true;
    return 1;
}

// Biezaca sesja dostaje nastepny wolny numer z karty (start bez karty albo nazwa zajeta), od czesci 1.
static void nowy_numer_sesji(const char *powod)
{
    char stara[sizeof(s_base)];
    snprintf(stara, sizeof(stara), "%s", s_base);
    uint32_t na_karcie = s_zawinieto ? 0 : scan_last_session();
    s_last_session = nastepny_numer(na_karcie > s_last_session ? na_karcie : s_last_session);
    g_zl.session_no = s_last_session;
    g_zl.part_no = 1;
    s_czesc_ma_plik = false;
    s_numer_z_karty = true;
    nadaj_nazwe_sesji();
    zl_event("SD sesja %s dalej jako %s (%s)", stara, s_base, powod);
}

static FILE *otworz_nowy(char *path, size_t cap)
{
    if (g_zl.part_no <= 1) {
        snprintf(path, cap, ZL_LOG_DIR "/%s.log", s_base);
    } else {
        snprintf(path, cap, ZL_LOG_DIR "/%s_p%u.log", s_base, (unsigned)g_zl.part_no);
    }
    return fopen(path, "wx");  // tylko nowy plik: nigdy nie nadpisujemy nagrania z karty
}

static bool blad_zasobow(int e)
{
    return e == EMFILE || e == ENFILE || e == ENOMEM;
}

// true = plik czesci otwarty. Porazka: ponowna proba w petli zapisu co REMOUNT_US (ten sam numer czesci).
static bool open_part(void)
{
    if (!g_zl.sd_ok) {
        return false;
    }
    char path[80];
    s_log = otworz_nowy(path, sizeof(path));
    if (!s_log && errno == EEXIST) {  // inna karta albo numer sprzed zamontowania: nowy numer sesji
        nowy_numer_sesji("nazwa zajeta");
        s_log = otworz_nowy(path, sizeof(path));
    }
    // fw 0.6.0: blad I/O przy otwieraniu (18.12: errno=5 przy samym KL15, start radia) - 1-2 ponowienia z pauza,
    // zanim odmontujemy karte. Nieudane "wx" moglo juz zalozyc pusty wpis katalogu: wtedy (EEXIST, 0 B) to nasz
    // plik - dopisujemy do niego, zamiast brac nowy numer sesji.
    for (int proba = 1; !s_log && proba <= SD_PONOWIENIA; proba++) {
        int e = errno;
        if (e == EEXIST || blad_zasobow(e)) {
            break;
        }
        g_zl.sd_ponowienia++;
        vTaskDelay(pdMS_TO_TICKS(SD_PAUZA_MS[proba - 1]));
        s_log = otworz_nowy(path, sizeof(path));
        struct stat st;
        if (!s_log && errno == EEXIST && stat(path, &st) == 0 && st.st_size == 0) {
            s_log = fopen(path, "a");
        }
        zl_event("SD blad fopen errno=%d - proba %d: plik %s", e, proba, s_log ? "otwarty" : "NIE");
        if (s_log) {
            g_zl.sd_ponowienia_ok++;
        }
    }
    if (!s_log) {
        int e = errno;
        zl_event("SD nie moge otworzyc %s (%d)", path, e);
        // Brak zasobow (deskryptory/pamiec): zwykla ponowna proba. Reszta (I/O, system plikow, karta zniknela):
        // ta sama sciezka co blad zapisu - odmontowanie i ponowne montowanie co REMOUNT_US.
        if (!blad_zasobow(e) && e != EEXIST) {
            sd_blad("fopen", e, 0, 0);
        }
        return false;
    }
    snprintf(s_sciezka, sizeof(s_sciezka), "%s", path);
    s_bajty_pliku = s_bajty_sync = 0;  // nowy plik albo pusty (0 B) z nieudanej proby "wx"
    setvbuf(s_log, NULL, _IONBF, 0);  // buforujemy sami w s_wbuf
    s_niezsync = 0;
    s_czesc_ma_plik = true;
    return true;
}

static void session_open(int64_t now_us)
{
    numer_z_nvs();  // start bez karty: numer i tak nie mniejszy niz w NVS
    s_last_session = nastepny_numer(s_last_session);
    g_zl.session_no = s_last_session;
    g_zl.part_no = 1;
    g_zl.session_bytes = 0;
    g_zl.session_active = true;
    s_session_start_us = now_us;
    zl_can_update_stats();
    for (int b = 0; b < ZL_BUS_COUNT; b++) {
        s_rx_at_start[b] = g_zl.rx[b];
        s_drop_at_start[b] = g_zl.dropped[b];
    }

    s_czesc_ma_plik = false;
    s_numer_z_karty = g_zl.sd_ok;  // bez karty numer jest tylko tymczasowy (zl_sess_ponowienie)
    nadaj_nazwe_sesji();
    open_part();
    zl_event("START %s kl15=%d plik=%s", s_base, g_zl.kl15, s_log ? "tak" : "BRAK");
}

static void session_close(const char *why)
{
    flush_and_sync();
    if (s_log) {
        fclose(s_log);
        s_log = NULL;
    }
    zl_can_update_stats();
    int64_t dur = (esp_timer_get_time() - s_session_start_us) / 1000000;
    zl_event("STOP %s %s czas=%llds auto=%lu bms=%lu utracone=%lu/%lu MB=%.1f czesci=%u", s_base, why,
             (long long)dur, (unsigned long)(g_zl.rx[0] - s_rx_at_start[0]),
             (unsigned long)(g_zl.rx[1] - s_rx_at_start[1]),
             (unsigned long)(g_zl.dropped[0] - s_drop_at_start[0]),
             (unsigned long)(g_zl.dropped[1] - s_drop_at_start[1]), g_zl.session_bytes / 1048576.0,
             (unsigned)g_zl.part_no);
    g_zl.session_active = false;
    numer_do_nvs();  // auto spi - bezpieczny moment na zapis do flash
    if (g_zl.sd_ok) {
        refresh_space();  // auto śpi, ring pusty — bezpieczny moment na skan
    }
}

static void session_rotate(void)
{
    flush_and_sync();
    if (s_log) {
        fclose(s_log);
        s_log = NULL;
    }
    if (s_czesc_ma_plik) {
        g_zl.part_no++;
        s_czesc_ma_plik = false;
    }
    open_part();
    zl_event("CZESC %s p%u plik=%s", s_base, (unsigned)g_zl.part_no, s_log ? "tak" : "BRAK");
}

/* --------------------------------------------------------------- pętla zapisu */

static void handle_frame(const zl_frame_t *f)
{
    // Tylko ramki ODEBRANE otwieraja/podtrzymuja sesje; nasze (tx0/tx1) nie.
    if (f->bus < ZL_BUS_COUNT && zl_sess_activity(&s_sess, f->t_us) == ZL_SESS_OPEN) {
        session_open(f->t_us);
    }

    // Bufor pelny: zrzut na karte; jesli karta przy tym padla, ta ramka tez nie ma dokad trafic.
    if (s_log && s_wlen + ZL_LINE_MAX > WBUF_SIZE) {
        write_out();
    }
    if (!s_log) {
        if (g_zl.session_active) {
            g_zl.sd_ramki_bez_pliku++;  // linia sesji (odebrana albo nasza), ktora nie trafi na karte
        }
        return;
    }
    size_t n = zl_format_candump(s_wbuf + s_wlen, WBUF_SIZE - s_wlen, f);
    s_wlen += n;
    s_wramki++;
    g_zl.session_bytes += n;
    if (zl_sess_written(&s_sess, n) == ZL_SESS_ROTATE) {
        session_rotate();
    }
}

static void writer_task(void *arg)
{
    (void)arg;
    int64_t last_flush = 0, last_stats = 0, last_remount = 0, last_txerr = 0;
    bool kl15 = false;  // KL15 załączone już przy starcie też otwiera sesję

    for (;;) {
        int64_t now = esp_timer_get_time();

        xSemaphoreTake(s_file_lock, portMAX_DELAY);

        if (g_zl.kl15 != kl15) {
            kl15 = g_zl.kl15;
            if (zl_sess_kl15(&s_sess, kl15, now) == ZL_SESS_OPEN) {
                session_open(now);
            }
        }

        zl_ring_t *lr = zl_tlumacz_log_ring();
        const zl_frame_t *f;
        for (int i = 0; i < MAX_PER_LOOP && (f = zl_ring_peek(lr)) != NULL; i++) {
            handle_frame(f);
            zl_ring_pop(lr);
        }

        if (zl_sess_tick(&s_sess, now) == ZL_SESS_CLOSE) {
            session_close("cisza");
        }

        if (now - last_flush >= FLUSH_US) {
            last_flush = now;
            flush_and_sync();
        }

        // Karta odmontowana (blad) albo zamontowana, ale plik sesji sie nie otworzyl: ponawiaj co REMOUNT_US.
        if ((!g_zl.sd_ok || (g_zl.session_active && !s_log)) && now - last_remount >= REMOUNT_US) {
            last_remount = now;
            bool zamontowana_teraz = false;
            if (!g_zl.sd_ok) {
                s_proby_montazu++;
                zamontowana_teraz = zl_sd_mount();
            }
            if (zamontowana_teraz) {
                g_zl.sd_remonty++;
                uint32_t dziura_ms = 0;
                if (s_sd_blad_us >= 0) {
                    // Swiezy czas po zamontowaniu (blad mogl byc w tej samej iteracji, po odczycie `now`).
                    int64_t d = (esp_timer_get_time() - s_sd_blad_us) / 1000;
                    dziura_ms = d <= 0 ? 0 : d > UINT32_MAX ? UINT32_MAX : (uint32_t)d;
                    if (dziura_ms > g_zl.sd_dziura_max_ms) {
                        g_zl.sd_dziura_max_ms = dziura_ms;
                    }
                    s_sd_blad_us = -1;
                }
                zl_event("SD karta zamontowana ponownie po %lu ms (proba %lu), bez zapisu %lu ramek",
                         (unsigned long)dziura_ms, (unsigned long)s_proby_montazu,
                         (unsigned long)(g_zl.sd_ramki_bez_pliku - s_bez_pliku_przy_bledzie));
                s_proby_montazu = 0;
                s_bez_pliku_przy_bledzie = g_zl.sd_ramki_bez_pliku;
            }
            if (g_zl.sd_ok && g_zl.session_active && !s_log) {
                switch (zl_sess_ponowienie(s_numer_z_karty, s_czesc_ma_plik)) {
                case ZL_PONOW_NOWY_NUMER:  // sesja zaczeta bez karty: raz bierzemy nastepny wolny numer z karty
                    nowy_numer_sesji("start bez karty");
                    break;
                case ZL_PONOW_NOWA_CZESC:  // poprzednia czesc ma plik: dalej w nowej czesci
                    g_zl.part_no++;
                    s_czesc_ma_plik = false;
                    break;
                case ZL_PONOW_TA_SAMA:
                    break;
                }
                // Porazka: nastepna proba za REMOUNT_US, ten sam numer czesci.
                if (open_part() && !zamontowana_teraz) {
                    zl_event("SD nagrywanie wznowione %s p%u, bez zapisu %lu ramek", s_base, (unsigned)g_zl.part_no,
                             (unsigned long)(g_zl.sd_ramki_bez_pliku - s_bez_pliku_przy_bledzie));
                    s_bez_pliku_przy_bledzie = g_zl.sd_ramki_bez_pliku;
                }
            }
        }

        xSemaphoreGive(s_file_lock);

        if (now - last_txerr >= TXERR_US) {  // A2: bledy magistrali z rejestru (przerwanie) do zdarzen
            last_txerr = now;
            zl_can_loguj_bledy(TXERR_LINII);
        }

        if (now - last_stats >= STATS_US) {
            last_stats = now;
            zl_can_update_stats();
            zl_can_minuta_start(g_zl.session_active);  // TXID/TXSTAT tylko w sesji; okno zerowane zawsze
            if (g_zl.session_active) {
                zl_event("SDSTAT bledy=%lu ponowienia=%lu/%lu remonty=%lu dziura_max=%lums bez_pliku=%lu czesc=%u "
                         "zdarz_zgub=%lu",
                         (unsigned long)g_zl.sd_bledy, (unsigned long)g_zl.sd_ponowienia_ok,
                         (unsigned long)g_zl.sd_ponowienia, (unsigned long)g_zl.sd_remonty,
                         (unsigned long)g_zl.sd_dziura_max_ms, (unsigned long)g_zl.sd_ramki_bez_pliku,
                         (unsigned)g_zl.part_no, (unsigned long)g_zl.zdarzenia_zgubione);
            }
            if (g_zl.session_active) {
                static const char *const TRYBY[] = {"NAGRYWARKA", "wchodze", "NASZ", "wychodze"};
                char t[200];
                zl_tlumacz_stat(t, sizeof(t));
                zl_event("STAT auto=%lu bms=%lu utracone=%lu/%lu szczyt=%lu/%lu bledy=%lu/%lu stan=%lu/%lu tryb=%s %s",
                         (unsigned long)g_zl.rx[0], (unsigned long)g_zl.rx[1],
                         (unsigned long)g_zl.dropped[0], (unsigned long)g_zl.dropped[1],
                         (unsigned long)g_zl.ring_peak[0], (unsigned long)g_zl.ring_peak[1],
                         (unsigned long)g_zl.bus_errors[0], (unsigned long)g_zl.bus_errors[1],
                         (unsigned long)g_zl.bus_state[0], (unsigned long)g_zl.bus_state[1],
                         TRYBY[g_zl.tryb & 3], t);
            }
        }

        // Minutowe TXID/TXBL/TXSTAT po kawalku (najwyzej 2 linie na petle): miedzy krokami zadanie "zdarzenia"
        // (nizszy priorytet) zdazy oproznic kolejke, ktora ma tylko 32 miejsca.
        zl_can_minuta_krok();

        vTaskDelay(pdMS_TO_TICKS(LOOP_MS));
    }
}

void zl_storage_start(const zl_config_t *cfg)
{
    s_cfg = *cfg;
    s_file_lock = xSemaphoreCreateMutex();
    zl_sess_init(&s_sess, cfg->cisza_s, cfg->max_mb);
    xTaskCreate(writer_task, "zapis", 8192, NULL, 10, NULL);
}

void zl_storage_parametry(const zl_config_t *cfg)
{
    if (!s_file_lock) {
        return;
    }
    xSemaphoreTake(s_file_lock, portMAX_DELAY);
    s_cfg = *cfg;
    s_sess.idle_close_us = (int64_t)cfg->cisza_s * 1000000;
    s_sess.rotate_bytes = (uint64_t)cfg->max_mb * 1024u * 1024u;
    xSemaphoreGive(s_file_lock);
}

void zl_storage_shutdown(void)
{
    if (!s_file_lock) {
        return;
    }
    xSemaphoreTake(s_file_lock, portMAX_DELAY);
    if (g_zl.session_active) {
        session_close("restart");
    }
    // Lock zostaje zajęty: po tym wywołaniu następuje restart.
}
