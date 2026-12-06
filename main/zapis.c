#include "zapis.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

#define EVENTS_FILE    ZL_SD_ROOT "/zdarzenia.txt"
#define CONFIG_FILE    ZL_SD_ROOT "/zoe.cfg"
#define WBUF_SIZE      (16 * 1024)
#define LOOP_MS        10
#define FLUSH_US       (2 * 1000000LL)
#define STATS_US       (60 * 1000000LL)
#define REMOUNT_US     (10 * 1000000LL)
#define SD_LOW_BYTES   (200ULL * 1024 * 1024)
#define MAX_PER_LOOP   1024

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

static uint32_t scan_last_session(void)
{
    uint32_t last = 0;
    DIR *d = opendir(ZL_LOG_DIR);
    if (!d) {
        return 0;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        unsigned n;
        if (sscanf(e->d_name, "s%5u", &n) == 1 && n > last) {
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
    s_last_session = scan_last_session();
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

static void write_out(void)
{
    if (!s_wlen) {
        return;
    }
    if (s_log && fwrite(s_wbuf, 1, s_wlen, s_log) != s_wlen) {
        zl_event("SD blad zapisu (%d) - karta odmontowana", errno);
        fclose(s_log);
        s_log = NULL;
        sd_unmount();
        zl_net_notify("Zoe: blad karty SD", "Zapis logu przerwany, probuje ponownie zamontowac karte.");
    }
    s_wlen = 0;
}

static void flush_and_sync(void)
{
    write_out();
    if (s_log) {
        fflush(s_log);
        fsync(fileno(s_log));
    }
}

static void open_part(void)
{
    char path[80];
    if (g_zl.part_no <= 1) {
        snprintf(path, sizeof(path), ZL_LOG_DIR "/%s.log", s_base);
    } else {
        snprintf(path, sizeof(path), ZL_LOG_DIR "/%s_p%u.log", s_base, (unsigned)g_zl.part_no);
    }
    if (!g_zl.sd_ok) {
        return;
    }
    s_log = fopen(path, "w");
    if (!s_log) {
        zl_event("SD nie moge otworzyc %s (%d)", path, errno);
        return;
    }
    setvbuf(s_log, NULL, _IONBF, 0);  // buforujemy sami w s_wbuf
}

static void session_open(int64_t now_us)
{
    s_last_session++;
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
    g_zl.part_no++;
    open_part();
    zl_event("CZESC %s p%u", s_base, (unsigned)g_zl.part_no);
}

/* --------------------------------------------------------------- pętla zapisu */

static void handle_frame(const zl_frame_t *f)
{
    // Tylko ramki ODEBRANE otwieraja/podtrzymuja sesje; nasze (tx0/tx1) nie.
    if (f->bus < ZL_BUS_COUNT && zl_sess_activity(&s_sess, f->t_us) == ZL_SESS_OPEN) {
        session_open(f->t_us);
    }

    if (!s_log) {
        return;
    }
    if (s_wlen + ZL_LINE_MAX > WBUF_SIZE) {
        write_out();
    }
    size_t n = zl_format_candump(s_wbuf + s_wlen, WBUF_SIZE - s_wlen, f);
    s_wlen += n;
    g_zl.session_bytes += n;
    if (zl_sess_written(&s_sess, n) == ZL_SESS_ROTATE) {
        session_rotate();
    }
}

static void writer_task(void *arg)
{
    (void)arg;
    int64_t last_flush = 0, last_stats = 0, last_remount = 0;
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

        if (!g_zl.sd_ok && now - last_remount >= REMOUNT_US) {
            last_remount = now;
            if (zl_sd_mount()) {
                zl_event("SD karta zamontowana ponownie");
                if (g_zl.session_active && !s_log) {
                    g_zl.part_no++;
                    open_part();
                }
            }
        }

        xSemaphoreGive(s_file_lock);

        if (now - last_stats >= STATS_US) {
            last_stats = now;
            zl_can_update_stats();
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
