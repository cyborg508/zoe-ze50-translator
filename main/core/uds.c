#include "uds.h"
#include <string.h>

#define ISOTP_TIMEOUT_US 1000000LL
#define UDS_TIMEOUT_US   100000LL

void zl_isotp_init(zl_isotp_rx_t *r, uint32_t id)
{
    memset(r, 0, sizeof(*r));
    r->id = id;
}

int zl_isotp_odbior(zl_isotp_rx_t *r, const zl_frame_t *f, const uint8_t **msg, uint16_t *len)
{
    if (f->id != r->id || f->dlc < 1) {
        return 0;
    }
    uint8_t typ = f->data[0] >> 4;
    if (typ == 0) {  // Single Frame
        uint16_t n = f->data[0] & 0x0F;
        if (n == 0 || n > f->dlc - 1) {
            return 0;
        }
        memcpy(r->buf, f->data + 1, n);
        r->len = n;
        r->w_toku = false;
        *msg = r->buf;
        *len = n;
        return 1;
    }
    if (typ == 1) {  // First Frame
        uint16_t n = (uint16_t)(((f->data[0] & 0x0F) << 8) | f->data[1]);
        if (n < 8 || n > ZL_ISOTP_MAX || f->dlc < 8) {
            r->w_toku = false;
            return 0;
        }
        memcpy(r->buf, f->data + 2, 6);
        r->len = 6;
        r->oczekiwane = n;
        r->nast_sn = 1;
        r->w_toku = true;
        r->t_us = f->t_us;
        *msg = r->buf + 1;  // bajty po SID (DID)
        *len = 2;
        return 2;
    }
    if (typ == 2 && r->w_toku) {  // Consecutive Frame
        if ((f->data[0] & 0x0F) != r->nast_sn || f->t_us - r->t_us > ISOTP_TIMEOUT_US) {
            r->w_toku = false;
            return 0;
        }
        uint16_t k = (uint16_t)(f->dlc - 1);
        if (r->len + k > ZL_ISOTP_MAX) {
            k = (uint16_t)(ZL_ISOTP_MAX - r->len);
        }
        memcpy(r->buf + r->len, f->data + 1, k);
        r->len = (uint16_t)(r->len + k);
        r->nast_sn = (uint8_t)((r->nast_sn + 1) & 0x0F);
        if (r->len >= r->oczekiwane) {
            r->w_toku = false;
            *msg = r->buf;
            *len = r->oczekiwane;
            return 1;
        }
    }
    return 0;
}

void zl_uds_init(zl_uds_t *u, const zl_uds_lista_t *l, uint32_t okres_ms)
{
    memset(u, 0, sizeof(*u));
    u->l = l;
    u->okres_us = (int64_t)okres_ms * 1000;
    u->timeout_us = UDS_TIMEOUT_US;
}

void zl_uds_wlacz(zl_uds_t *u, bool on)
{
    if (on && !u->wlaczone) {
        u->t_nastepne_us = 0;
    }
    if (!on) {
        u->czeka = false;  // porzucamy oczekujaca odpowiedz
    }
    u->wlaczone = on;
}

uint16_t zl_uds_czeka_na(const zl_uds_t *u)
{
    return (u->czeka && u->l) ? u->l->did[u->idx] : 0;
}

static void ramka_zadania(const zl_uds_lista_t *l, zl_frame_t *out)
{
    memset(out, 0, sizeof(*out));
    memset(out->data, 0xAA, sizeof(out->data));
    out->id = l->id_zadania;
    out->bus = l->bus;
    out->dlc = 8;
    out->flags = l->ext ? ZL_FLAG_EXT : 0;
}

int zl_uds_tick(zl_uds_t *u, int64_t now_us, zl_frame_t *out)
{
    if (!u->wlaczone || !u->l || u->l->n_did == 0) {
        return 0;
    }
    if (u->czeka) {
        if (now_us - u->t_wyslano_us < u->timeout_us) {
            return 0;
        }
        u->czeka = false;
        u->bez_odp++;
        u->idx = (uint8_t)((u->idx + 1) % u->l->n_did);
        u->t_nastepne_us = u->t_wyslano_us + u->okres_us;
    }
    if (now_us < u->t_nastepne_us) {
        return 0;
    }
    uint16_t did = u->l->did[u->idx];
    ramka_zadania(u->l, out);
    out->data[0] = 0x03;
    out->data[1] = 0x22;
    out->data[2] = (uint8_t)(did >> 8);
    out->data[3] = (uint8_t)did;
    u->czeka = true;
    u->t_wyslano_us = now_us;
    u->wyslane++;
    return 1;
}

bool zl_uds_odpowiedz(zl_uds_t *u, uint16_t did, int64_t now_us)
{
    if (!u->czeka || u->l->did[u->idx] != did) {
        return false;
    }
    u->czeka = false;
    u->odpowiedzi++;
    u->idx = (uint8_t)((u->idx + 1) % u->l->n_did);
    int64_t n = u->t_wyslano_us + u->okres_us;
    u->t_nastepne_us = n > now_us ? n : now_us;
    return true;
}

void zl_uds_flow_control(const zl_uds_lista_t *l, zl_frame_t *out)
{
    ramka_zadania(l, out);
    out->data[0] = 0x30;
    out->data[1] = 0x00;
    out->data[2] = 0x00;
}
