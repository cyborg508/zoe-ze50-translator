// Strażnik budzenia: mierzy, po jakim czasie od budzenia przez auto odzywa się
// stary tłumacz i LBC, i podnosi alarm, gdy LBC nie wstanie (usterka z 06.11).
//
// ID z nasłuchów 08.11 (~/zoe-bateria/logi):
//   strona auta: EVC nadaje 0x423 co 100 ms przez cały czas, gdy auto nie śpi (budzenie B2);
//                bateria ph1 (tu: stary tłumacz) odpowiada 0x155 / 0x424 — NIEPOTWIERDZONE
//                na tym aucie, więc tylko informacyjnie, bez alarmu.
//   strona BMS:  tłumacz budzi ZE50 ramkami 0x373/0x375/0x376/0x0EE,
//                żywy LBC nadaje 0x0F8 (~40/s).
#pragma once

#include <stddef.h>
#include "ramka.h"

#define ZL_ID_EVC_WAKE 0x423
#define ZL_ID_LBC_ALIVE 0x0F8

typedef enum {
    ZL_WAKE_NONE = 0,
    ZL_WAKE_START,  // auto zaczęło budzić (pierwsza 0x423 po ciszy)
    ZL_WAKE_OK,     // termin minął, LBC odpowiedział
    ZL_WAKE_FAIL,   // termin minął, LBC milczy -> alarm
    ZL_WAKE_LATE,   // LBC odezwał się po alarmie -> alarm zgaszony
    ZL_WAKE_SLEEP,  // auto przestało budzić (brak 0x423)
} zl_wake_ev_t;

typedef struct {
    int64_t  gap_us;        // tyle bez 0x423 = auto śpi
    int64_t  deadline_us;   // tyle czekamy na LBC od początku budzenia
    bool     awake;
    bool     done;          // wynik tego budzenia już zgłoszony
    bool     alarm;         // trzyma się do następnego udanego budzenia
    int64_t  start_us;
    int64_t  last_wake_us;
    int64_t  dt_tl_bms_us;  // pierwsza ramka tłumacza na BMS, -1 = brak
    int64_t  dt_lbc_us;     // pierwsza 0x0F8, -1 = brak
    int64_t  dt_bat_auto_us;// pierwsza 0x155/0x424 na stronie auta, -1 = brak
    uint32_t attempts;
    uint32_t fails;
} zl_wake_t;

void zl_wake_init(zl_wake_t *w, uint32_t deadline_ms);
zl_wake_ev_t zl_wake_frame(zl_wake_t *w, const zl_frame_t *f);
zl_wake_ev_t zl_wake_tick(zl_wake_t *w, int64_t now_us);
// Swieze budzenie: ostatnia ramka 0x423 mlodsza niz to (jak bramka nadawania w silniku).
#define ZL_WAKE_SWIEZE_US 1000000LL
// "Bateria nie wstala" w TYM budzeniu: auto budzi TERAZ (0x423 < 1 s), minal termin (alarm_s), a 0x0F8
// nie przyszlo. Alarm z poprzedniego budzenia sie nie liczy; po spoznionym 0x0F8, zaniku 0x423 albo snie = false.
bool zl_wake_bateria_milczy(const zl_wake_t *w, int64_t now_us);

// "lbc=812ms tlum_bms=640ms auto_bat=brak"
size_t zl_wake_describe(const zl_wake_t *w, char *out, size_t cap);
