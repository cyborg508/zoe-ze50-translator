// Rejestrator i tłumacz CAN Zoe ph1 + ZE50 (fw 0.2.0).
// NAGRYWARKA: nasłuch obu stron starego tłumacza + cień. NASZ: stary tłumacz odcięty, nadajemy autu
// ramki baterii ph1 zbudowane z danych ZE50 wg słownika (slownik_zoe.c). Tryb wybiera S1.
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "can_wejscie.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "siec.h"
#include "stan.h"
#include "tlumacz.h"
#include "ustawienia.h"
#include "wejscia.h"
#include "zapis.h"

static const char *TAG = "main";

static const char *reset_reason(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "zasilanie";
    case ESP_RST_SW:       return "programowy";
    case ESP_RST_PANIC:    return "PANIKA";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "WATCHDOG";
    case ESP_RST_BROWNOUT: return "SPADEK_NAPIECIA";
    case ESP_RST_EXT:      return "zewnetrzny";
    default:               return "inny";
    }
}

void app_main(void)
{
    zl_io_early_init();  // przekaźnik wyłączony zanim cokolwiek innego wystartuje
    zl_stan_init();

    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Konfiguracja z NVS (karta dopiero po starcie tłumacza — liczy się czas gotowości).
    zl_ust_init();
    zl_config_t cfg;
    zl_ust_load(&cfg);
    zl_event("BOOT fw=%s reset=%s cfg_wersja=%lu biurko=%d", ZL_FW_VERSION, reset_reason(),
             (unsigned long)cfg.wersja, cfg.biurko);
    if (cfg.biurko) {
        zl_event("UWAGA tryb biurkowy: AUTO potwierdza ramki przez 30 min. W aucie ustaw biurko = 0");
    }

    // Karta i import zoe.cfg PRZED startem CAN: plik może zmieniać biurko/bitrate (tryb węzłów)
    // i wyłączać nadawanie (bez_nadawania, uds, budz) — węzły mają wstać już z kompletną konfiguracją.
    // Koszt: montowanie karty (~0,1–0,5 s) tylko przy zimnym starcie; puszka jest zasilana na stałe.
    zl_sd_mount();
    zl_ust_import_z_karty(&cfg);
    zl_event("KARTA %s", g_zl.sd_ok ? "zamontowana" : "BRAK");

    err = zl_can_start(&cfg);
    if (err != ESP_OK) {
        zl_event("BLAD start CAN (%s) - restart za 10 s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(10000));
        esp_restart();
    }
    // Nowy firmware po OTA działa (CAN wstał) — nie wracaj do poprzedniego.
    esp_ota_mark_app_valid_cancel_rollback();
    zl_tlumacz_start(&cfg);
    zl_io_start(&cfg);  // maszyna trybu: S1=NASZ => NASZ od razu, z kompletna konfiguracja
    zl_storage_start(&cfg);
    zl_net_start(&cfg);
    ESP_LOGI(TAG, "gotowy, heap wolny %u KB", (unsigned)(esp_get_free_heap_size() / 1024));
}
