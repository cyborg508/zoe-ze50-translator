#include "diody.h"

static bool blinks(uint32_t t_ms, uint32_t n)
{
    uint32_t phase = t_ms % 2000u;
    return phase < n * 300u && phase % 300u < 150u;
}

bool zl_led_on(zl_led_pat_t p, uint32_t t_ms)
{
    switch (p) {
    case ZL_LED_ON:     return true;
    case ZL_LED_IDLE:   return t_ms % 3000u < 60u;
    case ZL_LED_REC:    return t_ms % 500u < 100u;
    case ZL_LED_FAST:   return t_ms % 125u < 60u;
    case ZL_LED_BLINK2: return blinks(t_ms, 2);
    case ZL_LED_BLINK3: return blinks(t_ms, 3);
    case ZL_LED_OFF:
    default:            return false;
    }
}

zl_led_pat_t zl_led_green(const zl_led_state_t *s)
{
    if (s->tryb_czeka) {
        return ZL_LED_FAST;
    }
    if (!s->sd_ok) {
        return ZL_LED_OFF;
    }
    return s->session_active ? ZL_LED_REC : ZL_LED_IDLE;
}

zl_led_pat_t zl_led_red(const zl_led_state_t *s)
{
    if (s->relay_fault) {
        return ZL_LED_ON;
    }
    if (!s->sd_ok || s->sd_full) {
        return ZL_LED_BLINK2;
    }
    if (s->wake_alarm) {
        return ZL_LED_BLINK3;
    }
    return ZL_LED_OFF;
}
