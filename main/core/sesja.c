#include "sesja.h"

void zl_sess_init(zl_sess_t *s, uint32_t idle_close_s, uint32_t rotate_mb)
{
    s->idle_close_us = (int64_t)idle_close_s * 1000000;
    s->rotate_bytes = (uint64_t)rotate_mb * 1024u * 1024u;
    s->active = false;
    s->kl15 = false;
    s->last_activity_us = 0;
    s->part_bytes = 0;
}

static zl_sess_action_t touch(zl_sess_t *s, int64_t now_us)
{
    s->last_activity_us = now_us;
    if (s->active) {
        return ZL_SESS_NONE;
    }
    s->active = true;
    s->part_bytes = 0;
    return ZL_SESS_OPEN;
}

zl_sess_action_t zl_sess_activity(zl_sess_t *s, int64_t now_us)
{
    return touch(s, now_us);
}

zl_sess_action_t zl_sess_kl15(zl_sess_t *s, bool on, int64_t now_us)
{
    s->kl15 = on;
    if (on) {
        return touch(s, now_us);
    }
    // Odliczanie ciszy startuje od zgaszenia KL15, nie od ostatniej ramki.
    s->last_activity_us = now_us;
    return ZL_SESS_NONE;
}

zl_sess_action_t zl_sess_written(zl_sess_t *s, size_t bytes)
{
    if (!s->active) {
        return ZL_SESS_NONE;
    }
    s->part_bytes += bytes;
    if (s->rotate_bytes && s->part_bytes >= s->rotate_bytes) {
        s->part_bytes = 0;
        return ZL_SESS_ROTATE;
    }
    return ZL_SESS_NONE;
}

zl_sess_action_t zl_sess_tick(zl_sess_t *s, int64_t now_us)
{
    if (s->active && !s->kl15 && now_us - s->last_activity_us >= s->idle_close_us) {
        s->active = false;
        return ZL_SESS_CLOSE;
    }
    return ZL_SESS_NONE;
}

zl_ponow_t zl_sess_ponowienie(bool numer_z_karty, bool czesc_ma_plik)
{
    if (!numer_z_karty) {
        return ZL_PONOW_NOWY_NUMER;
    }
    return czesc_ma_plik ? ZL_PONOW_NOWA_CZESC : ZL_PONOW_TA_SAMA;
}
