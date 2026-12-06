#include "stan.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define RECENT_N   24
#define RECENT_LEN 160
#define PLIK_Q     32

static const char *TAG = "zdarzenie";

zl_status_t g_zl;

static SemaphoreHandle_t s_lock;   // tylko krotkie sekcje: kopia linii, sciezka
static QueueHandle_t s_q;          // linie do dopisania do pliku (zadanie "zdarzenia")
static char s_recent[RECENT_N][RECENT_LEN];
static uint32_t s_recent_next;
static uint32_t s_zgubione;
static char s_path[64];

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

// Zapis na karte (fopen/fsync) poza zadaniami czasu rzeczywistego: TLUMACZ tylko wrzuca do kolejki.
static void plik_task(void *arg)
{
    (void)arg;
    char line[RECENT_LEN];
    char path[sizeof(s_path)];
    for (;;) {
        xQueueReceive(s_q, line, portMAX_DELAY);
        lock();
        strcpy(path, s_path);
        unlock();
        if (!path[0]) {
            continue;  // brak karty: zdarzenie zostaje tylko w pamieci (jak dotad)
        }
        FILE *f = fopen(path, "a");
        if (f) {
            fprintf(f, "%s\n", line);
            fflush(f);
            fsync(fileno(f));
            fclose(f);
        }
    }
}

void zl_stan_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_q = xQueueCreate(PLIK_Q, RECENT_LEN);
    xTaskCreate(plik_task, "zdarzenia", 4096, NULL, 3, NULL);
}

void zl_time_str(char *out, size_t cap)
{
    if (!g_zl.time_valid) {
        snprintf(out, cap, "---------- --:--:--");
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(out, cap, "%Y-%m-%d %H:%M:%S", &tm);
}

void zl_event_set_file(const char *path)
{
    lock();
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    unlock();
}

void zl_event(const char *fmt, ...)
{
    char msg[112];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    char when[24];
    zl_time_str(when, sizeof(when));
    int64_t t = esp_timer_get_time();

    char line[RECENT_LEN];
    snprintf(line, sizeof(line), "%s  t=%lld.%03lld  %s", when, (long long)(t / 1000000),
             (long long)(t / 1000 % 1000), msg);
    ESP_LOGI(TAG, "%s", msg);

    lock();
    strcpy(s_recent[s_recent_next % RECENT_N], line);
    s_recent_next++;
    unlock();
    if (s_q && xQueueSend(s_q, line, 0) != pdTRUE) {
        s_zgubione++;  // kolejka pelna (karta wolna): nie blokujemy wolajacego
    }
}

void zl_events_recent(void (*cb)(const char *line, void *ctx), void *ctx)
{
    static char kopia[RECENT_N][RECENT_LEN];  // jedno zadanie HTTP; mutex trzymany tylko na czas kopii
    static SemaphoreHandle_t kopia_lock;
    if (!kopia_lock) {
        kopia_lock = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(kopia_lock, portMAX_DELAY);
    lock();
    uint32_t start = s_recent_next > RECENT_N ? s_recent_next - RECENT_N : 0;
    uint32_t n = s_recent_next - start;
    for (uint32_t i = 0; i < n; i++) {
        strcpy(kopia[i], s_recent[(start + i) % RECENT_N]);
    }
    unlock();
    for (uint32_t i = 0; i < n; i++) {
        cb(kopia[i], ctx);
    }
    xSemaphoreGive(kopia_lock);
}
