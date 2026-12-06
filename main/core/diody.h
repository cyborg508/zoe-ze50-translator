// Wzory migania kontrolek zielonej (PRACA) i czerwonej (ALARM).
// Żółta (NASZ) nie jest tu — świeci sprzętowo z cewki przekaźnika.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ZL_LED_OFF = 0,
    ZL_LED_ON,      // ciągle
    ZL_LED_IDLE,    // krótki błysk co 3 s — czuwa, sesja zamknięta
    ZL_LED_REC,     // miga 2x/s — nagrywa
    ZL_LED_FAST,    // szybkie mruganie — żądanie S1 czeka, aż auto zaśnie
    ZL_LED_BLINK2,  // 2 błyski co 2 s — karta SD: brak / błąd / pełna
    ZL_LED_BLINK3,  // 3 błyski co 2 s — bateria nie wstała
} zl_led_pat_t;

bool zl_led_on(zl_led_pat_t p, uint32_t t_ms);

// Stan rejestratora -> wzory obu kontrolek.
typedef struct {
    bool sd_ok;
    bool sd_full;
    bool session_active;
    bool wake_alarm;
    bool tryb_czeka;   // zadanie S1 czeka na sen auta (szybkie mruganie)
    bool relay_fault;   // styki przekaźnika załączone, choć firmware ich nie załącza
} zl_led_state_t;

zl_led_pat_t zl_led_green(const zl_led_state_t *s);
zl_led_pat_t zl_led_red(const zl_led_state_t *s);
