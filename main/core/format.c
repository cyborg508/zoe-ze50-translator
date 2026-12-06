#include "format.h"

static const char HEX[] = "0123456789ABCDEF";

static char *put_hex(char *p, uint32_t v, int digits)
{
    for (int i = digits - 1; i >= 0; i--) {
        p[i] = HEX[v & 0xF];
        v >>= 4;
    }
    return p + digits;
}

static char *put_dec(char *p, uint64_t v)
{
    char tmp[20];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n) {
        *p++ = tmp[--n];
    }
    return p;
}

size_t zl_format_candump(char *out, size_t cap, const zl_frame_t *f)
{
    if (cap < ZL_LINE_MAX) {
        return 0;
    }
    uint64_t t = f->t_us < 0 ? 0 : (uint64_t)f->t_us;
    uint32_t usec = (uint32_t)(t % 1000000u);
    char *p = out;

    *p++ = '(';
    p = put_dec(p, t / 1000000u);
    *p++ = '.';
    for (int div = 100000; div; div /= 10) {
        *p++ = (char)('0' + (usec / div) % 10);
    }
    *p++ = ')';
    *p++ = ' ';
    static const char *const KANAL[] = {"can0", "can1", "tx0", "tx1"};
    const char *k = f->bus < 4 ? KANAL[f->bus] : "can9";
    while (*k) {
        *p++ = *k++;
    }
    *p++ = ' ';

    if (f->flags & ZL_FLAG_EXT) {
        p = put_hex(p, f->id & 0x1FFFFFFFu, 8);
    } else {
        p = put_hex(p, f->id & 0x7FFu, 3);
    }
    *p++ = '#';

    uint8_t len = f->dlc > 8 ? 8 : f->dlc;
    if (f->flags & ZL_FLAG_RTR) {
        *p++ = 'R';
        if (len) {
            *p++ = (char)('0' + len);
        }
    } else {
        for (uint8_t i = 0; i < len; i++) {
            p = put_hex(p, f->data[i], 2);
        }
    }
    *p++ = '\n';
    return (size_t)(p - out);
}
