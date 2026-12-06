// Ramka CAN tak, jak ją widzi rejestrator — wspólna dla firmware i testów na PC.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define ZL_BUS_AUTO  0  // strona auta: piny 6/12 złącza LV (przed starym tłumaczem) -> "can0" w logu
#define ZL_BUS_BMS   1  // strona BMS ZE50: piny X/Y (za starym tłumaczem)          -> "can1" w logu
#define ZL_BUS_COUNT 2
#define ZL_BUS_TX_AUTO 2  // nasza ramka nadana do auta -> "tx0" w logu
#define ZL_BUS_TX_BMS  3  // nasza ramka nadana do BMS  -> "tx1" w logu

#define ZL_FLAG_EXT 0x01  // identyfikator 29-bitowy
#define ZL_FLAG_RTR 0x02  // ramka zdalna

typedef struct {
    int64_t  t_us;     // czas odbioru od startu ESP (esp_timer), w µs
    uint32_t id;
    uint8_t  bus;      // ZL_BUS_*
    uint8_t  dlc;      // 0..8
    uint8_t  flags;    // ZL_FLAG_*
    uint8_t  data[8];
} zl_frame_t;
