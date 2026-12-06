#pragma once
#include <stdint.h>
// Odczyt/zapis pola bitowego w buforze n bajtow. kolejnosc: ZL_KOL_MSB / ZL_KOL_LSB.
// Pole poza buforem: odczyt = 0, zapis nic nie robi.
uint32_t zl_bity_czytaj(const uint8_t *d, int n, uint16_t bit, uint8_t dlugosc, uint8_t kolejnosc);
void     zl_bity_pisz(uint8_t *d, int n, uint16_t bit, uint8_t dlugosc, uint8_t kolejnosc, uint32_t v);
// CRC8 SAE J1850 (wielomian 0x1D, init 0, bez odbicia) ^ xor — jak w Battery-Emulator.
uint8_t  zl_crc8_j1850(const uint8_t *d, int n, uint8_t xor);
