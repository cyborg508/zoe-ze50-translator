#include "bity.h"
#include "slownik.h"

uint32_t zl_bity_czytaj(const uint8_t *d, int n, uint16_t bit, uint8_t dlugosc, uint8_t kolejnosc)
{
    if (dlugosc == 0 || dlugosc > 32 || (int)(bit + dlugosc) > n * 8) {
        return 0;
    }
    uint32_t v = 0;
    if (kolejnosc == ZL_KOL_MSB) {
        for (int i = 0; i < dlugosc; i++) {
            int b = bit + i;
            v = (v << 1) | ((d[b >> 3] >> (7 - (b & 7))) & 1u);
        }
    } else {
        for (int i = dlugosc - 1; i >= 0; i--) {
            int b = bit + i;
            v = (v << 1) | ((d[b >> 3] >> (b & 7)) & 1u);
        }
    }
    return v;
}

void zl_bity_pisz(uint8_t *d, int n, uint16_t bit, uint8_t dlugosc, uint8_t kolejnosc, uint32_t v)
{
    if (dlugosc == 0 || dlugosc > 32 || (int)(bit + dlugosc) > n * 8) {
        return;
    }
    for (int i = 0; i < dlugosc; i++) {
        int b = bit + i;
        int src = (kolejnosc == ZL_KOL_MSB) ? dlugosc - 1 - i : i;
        int pos = (kolejnosc == ZL_KOL_MSB) ? 7 - (b & 7) : (b & 7);
        d[b >> 3] = (uint8_t)((d[b >> 3] & ~(1u << pos)) | (((v >> src) & 1u) << pos));
    }
}

uint8_t zl_crc8_j1850(const uint8_t *d, int n, uint8_t xor)
{
    uint8_t crc = 0;
    for (int i = 0; i < n; i++) {
        crc ^= d[i];
        for (int k = 0; k < 8; k++) {
            crc = (uint8_t)((crc & 0x80) ? (crc << 1) ^ 0x1D : (crc << 1));
        }
    }
    return (uint8_t)(crc ^ xor);
}
