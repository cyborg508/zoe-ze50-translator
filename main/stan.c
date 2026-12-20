#include "stan.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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
#define RECENT_LEN 208  // naglowek z czasem (~40) + tresc; linie TX* mieszcza sie przy maksymalnych licznikach
#define PLIK_Q     32
#define PACZKA_N   32   // linie zapisywane jednym fsync; w czasie bez karty tyle czeka na zamontowanie
#define PONOW_MS   10000  // nieudana paczka: ponowna proba najpozniej po tylu ms (takze gdy brak nowych zdarzen)

static const char *TAG = "zdarzenie";

zl_status_t g_zl;

static SemaphoreHandle_t s_lock;   // tylko krotkie sekcje: kopia linii, sciezka
static QueueHandle_t s_q;          // linie do dopisania do pliku (zadanie "zdarzenia")
static char s_recent[RECENT_N][RECENT_LEN];
static uint32_t s_recent_next;
static char s_path[64];
// Trzymany przez zadanie "zdarzenia" na czas operacji na pliku; zl_event_set_file go bierze, wiec
// odmontowanie karty czeka na koniec biezacego zapisu (zamiast wyrwac karte spod otwartego pliku).
static SemaphoreHandle_t s_plik_lock;
// Tylko zadanie "zdarzenia": paczka linii do zapisu - biezace z kolejki i zalegle z czasu bez karty
// (gdy brak miejsca, najstarsze zostaja - pierwszy blad karty jest najwazniejszy).
static char s_paczka[PACZKA_N][RECENT_LEN];
static uint32_t s_pacz_n;
static uint32_t s_pacz_zgubione;  // nie zmiescily sie w paczce w czasie bez karty
static bool s_po_awarii;          // poprzedni zapis nie wyszedl: w paczce sa linie zapisywane z opoznieniem

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

static void dodaj(const char *line)
{
    if (s_pacz_n < PACZKA_N) {
        strcpy(s_paczka[s_pacz_n++], line);
    } else {
        s_pacz_zgubione++;  // do linii ZALEGLE po powrocie karty
        __atomic_fetch_add(&g_zl.zdarzenia_zgubione, 1, __ATOMIC_RELAXED);  // widac od razu (SDSTAT, /api/stan)
    }
}

// Cala paczka jednym fopen/fsync; wszystko albo nic. Paczke kasujemy dopiero po udanym fflush+fsync,
// wiec przy awarii karty nic nie ginie (najwyzej czesc linii trafi do pliku dwa razy).
static void zapisz_paczke(void)
{
    if (!s_pacz_n && !s_pacz_zgubione) {
        return;
    }
    xSemaphoreTake(s_plik_lock, portMAX_DELAY);
    lock();
    bool jest = s_path[0] != '\0';
    unlock();
    // Brak karty albo plik sie nie otwiera (karta wlasnie padla): paczka czeka w RAM na zamontowanie.
    FILE *f = jest ? fopen(s_path, "a") : NULL;
    bool ok = f != NULL;
    for (uint32_t i = 0; ok && i < s_pacz_n; i++) {
        ok = fprintf(f, "%s\n", s_paczka[i]) >= 0;
    }
    if (ok && (s_po_awarii || s_pacz_zgubione)) {
        ok = fprintf(f, "ZALEGLE: powyzsze zapisane z opoznieniem (karta niedostepna), zgubione: %lu\n",
                     (unsigned long)s_pacz_zgubione) >= 0;
    }
    ok = ok && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (f) {
        fclose(f);
    }
    xSemaphoreGive(s_plik_lock);
    if (ok) {
        s_pacz_n = 0;
        s_pacz_zgubione = 0;
    }
    s_po_awarii = !ok;
}

// Zapis na karte (fopen/fsync) poza zadaniami czasu rzeczywistego: TLUMACZ tylko wrzuca do kolejki.
// Wszystko, co zdazylo sie zebrac w kolejce, idzie jedna paczka (jeden fsync zamiast jednego na linie).
static void plik_task(void *arg)
{
    (void)arg;
    char line[RECENT_LEN];
    for (;;) {
        // Paczka czeka (karta niedostepna albo zapis nie wyszedl): nie czekamy w nieskonczonosc na kolejne
        // zdarzenie - ostatnie zdarzenia sesji trafia na karte, gdy tylko znow sie da.
        TickType_t czekaj = s_pacz_n ? pdMS_TO_TICKS(PONOW_MS) : portMAX_DELAY;
        if (xQueueReceive(s_q, line, czekaj) != pdTRUE) {
            zapisz_paczke();
            continue;
        }
        if (s_pacz_n == PACZKA_N) {
            zapisz_paczke();  // pelna paczka z czasu bez karty: najpierw sprobuj ja zapisac, potem dokladaj
        }
        dodaj(line);
        while (s_pacz_n < PACZKA_N && xQueueReceive(s_q, line, 0) == pdTRUE) {
            dodaj(line);
        }
        zapisz_paczke();
    }
}

void zl_stan_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_plik_lock = xSemaphoreCreateMutex();
    s_q = xQueueCreate(PLIK_Q, RECENT_LEN);
    // Bez tych obiektow dziennik zdarzen nie dziala, a wolaja go wszystkie zadania: na starcie to
    // tylko brak pamieci - restart jest jedyna sensowna reakcja.
    if (!s_lock || !s_plik_lock || !s_q ||
        xTaskCreate(plik_task, "zdarzenia", 4096, NULL, 3, NULL) != pdPASS) {
        ESP_LOGE(TAG, "brak pamieci na dziennik zdarzen - restart");
        abort();
    }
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
    xSemaphoreTake(s_plik_lock, portMAX_DELAY);  // nie zmieniamy pliku/karty w trakcie zapisu linii
    lock();
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    unlock();
    xSemaphoreGive(s_plik_lock);
}

void zl_event(const char *fmt, ...)
{
    char when[24];
    zl_time_str(when, sizeof(when));
    int64_t t = esp_timer_get_time();

    // Jeden bufor na stosie (wolaja tez zadania z malym stosem, np. petla zdarzen Wi-Fi): naglowek,
    // potem tresc formatowana od razu za nim. Na tresc zostaje ~165 znakow.
    char line[RECENT_LEN];
    int n = snprintf(line, sizeof(line), "%s  t=%lld.%03lld  ", when, (long long)(t / 1000000),
                     (long long)(t / 1000 % 1000));
    if (n < 0) {
        n = 0;
        line[0] = '\0';
    } else if ((size_t)n >= sizeof(line)) {
        n = sizeof(line) - 1;
    }
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(line + n, sizeof(line) - (size_t)n, fmt, ap);
    va_end(ap);
    if (m >= 0 && (size_t)m >= sizeof(line) - (size_t)n) {
        line[sizeof(line) - 2] = '~';  // tresc ucieta - widoczny znak zamiast cichej utraty
    }
    ESP_LOGI(TAG, "%s", line + n);

    lock();
    strcpy(s_recent[s_recent_next % RECENT_N], line);
    s_recent_next++;
    unlock();
    if (s_q && xQueueSend(s_q, line, 0) != pdTRUE) {
        // Kolejka pelna (karta wolna): nie blokujemy wolajacego; licznik w SDSTAT i /api/stan.
        __atomic_fetch_add(&g_zl.zdarzenia_zgubione, 1, __ATOMIC_RELAXED);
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
