// Slownik Zoe ph1 <-> ZE50, wersja 3.1 (19.12.2026): v3 + 424.B0 koniec ladowania + znaczniki startu.
// Slownik Zoe ph1 <-> ZE50, wersja 3 (12.12.2026). Zrodlo: pierwsze nagrania obu magistral starego
// tlumacza w aucie (s00013, s00014 z 06.12.2026). Rozklad ramek ph1 155/424/425/445 oraz budzenia 373
// odwzorowany bajt w bajt na tych nagraniach (patrz docs/tlumacz-v1.md).
// v3 (nagrania 10-12.12: ladowanie do 100 % s24, jazda s27, usypianie s18/s27/s28):
//  - SOC w 0x381 ma 14 bitow (bity 38..51), nie 13 - stare 13 b przekrecalo sie przy 81,92 %;
//  - heartbeat 424.B6/445.B2 to odpowiedz na wyzwanie auta 423.B4: 5D -> 55, B2 -> AA;
//  - 425.B0[7:1] = stan z 426.B1 & E0 (00 -> 24, 60 -> 2A, A0 -> 0A), 425.B0[0]:B1 = 0x381 bity 52..60
//    (energia, 0,1 kWh/bit), 0x1FE zanim 0x381 jest wazne.
//
// Rozmieszczenie pol: numeracja bitow MSB-first (bit 0 = najstarszy bit bajtu 0), jak w CanZE.
// Prad i SOC ida teraz z ramek broadcast (0F8, 381) - UDS do BMS domyslnie wylaczone.
#include "slownik.h"

// Indeksy sygnalow = kolejnosc w tablicy SYGNALY.
enum {
    // broadcast ZE50 (can1) - zrodla ramek ph1
    S_HVIL, S_U_PAK, S_I_PAK, S_U_OGN_MAX, S_U_OGN_MIN, S_SOC, S_P_ROZLAD, S_T_MAX_612, S_T_MIN_612,
    // odczyty UDS (opcjonalne, uds_bms=1) - tylko podglad/log, nie wchodza do ramek ph1
    S_SOC_UZYT, S_SOH, S_U_PAK_UDS, S_T_SR, S_T_MIN, S_T_MAX,
    S_P_LAD_MAX, S_P_REGEN_MAX, S_P_ROZLAD_UDS, S_I_PAK_UDS, S_KONIEC_LAD, S_U_12V_BMS,
    S_N
};

#define BMS ZL_BUS_BMS
#define AUTO ZL_BUS_AUTO
#define MSB ZL_KOL_MSB
#define UDS_ID 0x18DADBF1u  // ID zadania do BMS
#define ODP_ID 0x18DAF1DBu  // ID odpowiedzi BMS

static const zl_sygnal_t SYGNALY[S_N] = {
    //  nazwa            bus  id      did     bit len kol  zn     skala         przes.  min    max      wazne  jedn.
    // --- broadcast (can1) ---
    [S_HVIL]         = {"hvil",         BMS, 0x0F8, 0,      0,  16, MSB, false, 1.0f,         0,      0,     65535,   200,  ""},
    [S_U_PAK]        = {"u_pak",        BMS, 0x0F8, 0,      16, 16, MSB, false, 1.0f / 80,    0,      0,     500,     200,  "V"},
    // prad: bity 33..47 (B4&0x7F : B5), I = (raw - 16000) / 32 A; plus = ladowanie
    [S_I_PAK]        = {"i_pak",        BMS, 0x0F8, 0,      33, 15, MSB, false, 1.0f / 32,    16000,  -500,  500,     200,  "A"},
    [S_U_OGN_MAX]    = {"u_ogn_max",    BMS, 0x4DB, 0,      0,  12, MSB, false, 1.0f,         -1000,  1000,  5000,    500,  "mV"},
    [S_U_OGN_MIN]    = {"u_ogn_min",    BMS, 0x4DB, 0,      12, 12, MSB, false, 1.0f,         -1000,  1000,  5000,    500,  "mV"},
    // SOC: bity 38..51 (14 b) x 0,01 %; 0x3FFF = brak danych (zrodlo_dostepne). Do v2 bylo 13 b od 39 -
    // powyzej 81,91 % wartosc przekrecala sie do 0 (nagranie s24: bit 38 0->1 przy 81,91 %).
    [S_SOC]          = {"soc",          BMS, 0x381, 0,      38, 14, MSB, false, 0.01f,        0,      0,     100,     500,  "%"},
    // limit rozladowania: bity 28..37 (10 b) x 0,25 kW -> 424.B3
    [S_P_ROZLAD]     = {"p_rozlad_max", BMS, 0x381, 0,      28, 10, MSB, false, 0.25f,        0,      0,     260,     500,  "kW"},
    // temperatury pakietu z broadcastu 0x612 (co 1 s): B1 = Tmax+40, B2 = Tmin+40 [C]; 7F = brak danych.
    // Tylko podglad (telefon/strona) - do 424 ida kopia bajtow (KOPIA), nie te sygnaly.
    [S_T_MAX_612]    = {"t_max_612",    BMS, 0x612, 0,      8,  8,  MSB, false, 1.0f,         40,     -40,   215,     2500, "C"},
    [S_T_MIN_612]    = {"t_min_612",    BMS, 0x612, 0,      16, 8,  MSB, false, 1.0f,         40,     -40,   215,     2500, "C"},
    // --- odczyty UDS (gdy uds_bms=1); dekodowane biernie, kto by nie pytal ---
    [S_SOC_UZYT]     = {"soc_uzyt",     BMS, ODP_ID, 0x9002, 0, 16, MSB, false, 0.01f,        0,      0,     100,     3000, "%"},
    [S_SOH]          = {"soh",          BMS, ODP_ID, 0x9003, 0, 16, MSB, false, 0.01f,        0,      0,     100,     3000, "%"},
    [S_U_PAK_UDS]    = {"u_pak_uds",    BMS, ODP_ID, 0x9005, 0, 16, MSB, false, 0.1f,         0,      0,     500,     3000, "V"},
    [S_T_SR]         = {"t_sr",         BMS, ODP_ID, 0x9012, 0, 16, MSB, false, 0.0625f,      640,    -40,   80,      3000, "C"},
    [S_T_MIN]        = {"t_min",        BMS, ODP_ID, 0x9013, 0, 16, MSB, false, 0.0625f,      640,    -40,   80,      3000, "C"},
    [S_T_MAX]        = {"t_max",        BMS, ODP_ID, 0x9014, 0, 16, MSB, false, 0.0625f,      640,    -40,   80,      3000, "C"},
    [S_P_LAD_MAX]    = {"p_lad_max",    BMS, ODP_ID, 0x9018, 0, 16, MSB, false, 0.01f,        0,      0,     100,     3000, "kW"},
    [S_P_REGEN_MAX]  = {"p_regen_max",  BMS, ODP_ID, 0x900E, 0, 16, MSB, false, 0.01f,        0,      0,     100,     3000, "kW"},
    [S_P_ROZLAD_UDS] = {"p_rozlad_uds", BMS, ODP_ID, 0x900F, 0, 16, MSB, false, 0.01f,        0,      0,     260,     3000, "kW"},
    [S_I_PAK_UDS]    = {"i_pak_uds",    BMS, ODP_ID, 0x925D, 0, 16, MSB, false, 0.03125f,     32640,  -500,  500,     3000, "A"},
    [S_KONIEC_LAD]   = {"koniec_lad",   BMS, ODP_ID, 0x9019, 7, 1,  MSB, false, 1.0f,         0,      0,     1,       3000, ""},
    [S_U_12V_BMS]    = {"u_12v_bms",    BMS, ODP_ID, 0x9011, 0, 16, MSB, false, 0.000976563f, 0,      0,     20,      3000, "V"},
};

// Ostatni (opcjonalny) argument makr pol: znacznik startu ZN(v) / ZN_ZAL(syg, v) - patrz slownik.h.
// Dopoki ramka po budzeniu nie miala kompletu zrodel, pole bez zrodla = v (jak stary tlumacz).
#define ZN(v_) .start_znacznik = true, .znacznik = v_
#define ZN_ZAL(s_, v_) .start_znacznik = true, .znacznik = v_, .start_zal_syg = (s_) + 1
// Pole z sygnalu: surowe = floor((wartosc - przes) / skala), uciete do [min,max].
#define SYG(b_, l_, s_, sk_, pr_, mn_, mx_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_SYGNAL, .sygnal = s_, .skala = sk_, \
     .przesuniecie = pr_, .min = mn_, .max = mx_, __VA_ARGS__}
#define STALA(b_, l_, v_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_STALA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .param = v_, __VA_ARGS__}
#define HB(b_) \
    {.bit = b_, .dlugosc = 8, .kolejnosc = MSB, .zrodlo = ZL_ZR_HEARTBEAT_55AA, .sygnal = -1, .skala = 1.0f, .max = 255}
// Kopia `l_` bitow od `zbt_` z ostatniej ramki (zb_, zi_) odebranej w ostatnich `wz_` ms.
#define KOPIA(b_, l_, zb_, zi_, zbt_, wz_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_wazne_ms = wz_, __VA_ARGS__}
// Kopia skalowana zmiennoprzecinkowo z zaokragleniem i limitem z cfg: round(sk_ * min(zrodlo, limit)), uciete do mx_.
#define KOPIA_S(b_, l_, zb_, zi_, zbt_, wz_, sk_, mx_, lm_, kb_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = sk_, .max = mx_, \
     .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_wazne_ms = wz_, .zr_limit = lm_, .zr_kw_bit = kb_, __VA_ARGS__}
// Kopia calkowitoliczbowa (dokladna): floor(zrodlo[zl_ bitow] * mn_ / dz_), uciete do mx_.
#define KOPIA_I(b_, l_, zb_, zi_, zbt_, zl_, wz_, mn_, dz_, mx_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = 1.0f, .max = mx_, \
     .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_dlugosc = zl_, .zr_wazne_ms = wz_, \
     .zr_mnoznik = mn_, .zr_dzielnik = dz_, __VA_ARGS__}
// Kopia jak KOPIA, ale gdy zrodla brak albo jest nieswieze: pole = zs_ i ramka i tak wychodzi.
#define KOPIA_Z(b_, l_, zb_, zi_, zbt_, wz_, zs_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_wazne_ms = wz_, \
     .zr_zastepcza = true, .param = zs_}
// Mapa: (zrodlo[zl_ bitow od zbt_] & mk_) -> wartosc z par mp_ (n_ par); brak pary/zrodla = dom_.
#define MAPA(b_, l_, zb_, zi_, zbt_, zl_, mk_, mp_, n_, dom_, wz_, ...) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_MAPA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_dlugosc = zl_, .zr_wazne_ms = wz_, \
     .zr_maska = mk_, .zr_mapa = mp_, .zr_n_mapa = n_, .param = dom_, __VA_ARGS__}
// Warunek z dwoch zrodel: tak_, gdy (zrodlo1[zl1_ od zbt1_] & mk1_) == w1_ i (zrodlo2[...] & mk2_) == w2_,
// oba swieze; inaczej nie_. Ramki nie wstrzymuje (brak/nieswieze zrodlo = nie_).
#define WARUNEK(b_, l_, zb1_, zi1_, zbt1_, zl1_, mk1_, w1_, wz1_, zb2_, zi2_, zbt2_, zl2_, mk2_, w2_, wz2_, tak_, nie_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_WARUNEK, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .zr_bus = zb1_, .zr_id = zi1_, .zr_bit = zbt1_, .zr_dlugosc = zl1_, .zr_maska = mk1_, \
     .zr_wart = w1_, .zr_wazne_ms = wz1_, .zr2_bus = zb2_, .zr2_id = zi2_, .zr2_bit = zbt2_, .zr2_dlugosc = zl2_, \
     .zr2_maska = mk2_, .zr2_wart = w2_, .zr2_wazne_ms = wz2_, .zr_tak = tak_, .param = nie_, .zr_zastepcza = true}
// Waznosc zrodel kopii: 382 co 100 ms, 612 co 1 s (2,5 okresu), 423 jak bramka budzenia, 4AE co ~3 s, 381 co 100 ms,
// 426 co 100 ms.
#define WAZNE_382 1000
#define WAZNE_612 2500
#define WAZNE_423 1000
#define WAZNE_4AE 10000
#define WAZNE_381 500
#define WAZNE_426 1000

// Heartbeat (s24/s27: 100 % ramek po 1 ramce opoznienia): auto co 0,5 s przelacza 423.B4 5D <-> B2,
// stary tlumacz odpowiada w 424.B6 i 445.B2: 5D -> 55, B2 -> AA. Inna wartosc (nie widziana) -> 55.
static const uint8_t MAPA_HB_423[] = {0x5D, 0x55, 0xB2, 0xAA};
// Stan 425.B0[7:1] (7 bitow, czyli bajt >> 1) z 426.B1 & E0 (s18/s24/s27/s28: 99,97 %; widziane 426.B1:
// 00/08/10 -> 24, 60/68/70 -> 2A, A0/A8 -> 0A). Inna grupa (20/40/80/C0/E0, nie widziana) -> 2A.
static const uint8_t MAPA_STAN_426[] = {0x00, 0x24 >> 1, 0x60, 0x2A >> 1, 0xA0, 0x0A >> 1};

static const zl_ramka_wy_t RAMKI[] = {
    // ====================== zestaw AUTO (ramki LBC ph1, can0) ======================
    // 0x155 (10 ms): B0 = round(1,5*382.B1) (rampa 04->22 pochodzi z BMS; limit max_regen_kw jak 424.B2);
    //                B1 gorny nibble=8, B1[3:0]:B2 = prad 2000+floor(4*I); B3=54;
    //                B4-5 = 4*SOC_raw(381) dokladnie calkowicie; B6-7 = floor(U*2).
    // Start (fw 0.6.0): jak stary tlumacz zaraz po budzeniu - FF CF FF 54 FF F8 0C CC (nibble C, dopoki
    // nie ma pradu), pola wypelniaja sie w miare naplywu danych z BMS (55 budzen 06-19.12).
    {AUTO, 0x155, 10, 8, ZL_ZESTAW_AUTO, 6, {
        KOPIA_S(0, 8, BMS, 0x382, 8, WAZNE_382, 1.5f, 255, ZL_LIM_REGEN, 0.5f, ZN(0xFF)),  // round(1,5*min(382.B1, limit))
        STALA(8, 4, 0x8, ZN_ZAL(S_I_PAK, 0xC)),
        SYG(12, 12, S_I_PAK, 0.25f, -500, 0, 4095, ZN(0xFFF)),  // 2000 + floor(4*A) (dokladne: potegi 2)
        STALA(24, 8, 0x54),
        KOPIA_I(32, 16, BMS, 0x381, 38, 14, WAZNE_381, 4, 1, 40000, ZN(0xFFF8)),  // 4 * SOC_raw (14 b), bez floatow
        SYG(48, 16, S_U_PAK, 0.5f, 0, 0, 65535, ZN(0x0CCC))}, .grupa = 0},  // floor(raw/40) - sprawdzone wyczerpujaco w testach
    // 0x424 (100 ms): B0 = 11, a 12 pod koniec ladowania (382.B1 == 0 przy 426.B1&E0 == A0 - fw 0.6.0, s24:
    //                 stary daje 12, az auto zejdzie z ladowania; bez tego auto nie konczy sesji, s33 17.12);
    //                 B1=40; B2 = regen (kopia 382.B1, 0,5 kW/bit, ucinana max_regen_kw);
    //                 B3 = limit rozladowania (381)/2; B4 = Tmin (kopia 612.B2); B5 = SOH 0x66;
    //                 B6 = HB: odpowiedz na 423.B4 (5D -> 55, B2 -> AA); B7 = Tmax (kopia 612.B1).
    // Start: 11 40 FF FF Tmin 66 HB Tmax - B2/B3 = FF do pierwszych danych 382/381 (jak stary). Temperatura BEZ
    // znacznika: stary podaje wtedy zapamietana (nie 7F z BMS), a 7F auto czytaloby jako 87 C - wiec 424 czeka
    // na wazne 0x612, a 425/445 (grupa 1) czekaja na 424: cala trojka rusza razem (stary: ta sama ms).
    {AUTO, 0x424, 100, 8, ZL_ZESTAW_AUTO, 8, {
        WARUNEK(0, 8, BMS, 0x382, 8, 8, 0, 0x00, WAZNE_382, AUTO, 0x426, 8, 8, 0xE0, 0xA0, WAZNE_426, 0x12, 0x11),
        STALA(8, 8, 0x40),
        KOPIA_S(16, 8, BMS, 0x382, 8, WAZNE_382, 1.0f, 255, ZL_LIM_REGEN, 0.5f, ZN(0xFF)),  // regen = min(382.B1, limit)
        SYG(24, 8, S_P_ROZLAD, 0.5f, 0, 0, 255, ZN(0xFF)),  // floor(limit_kW / 0,5) = floor(lim_raw/2)
        KOPIA(32, 8, BMS, 0x612, 16, WAZNE_612),           // Tmin+40 = 612.B2 (bez znacznika: 7F = 87 C dla auta)
        STALA(40, 8, 0x66),                                 // SOH 102 %
        MAPA(48, 8, AUTO, 0x423, 32, 8, 0, MAPA_HB_423, 2, 0x55, WAZNE_423),  // HB z 423.B4
        KOPIA(56, 8, BMS, 0x612, 8, WAZNE_612)}, .grupa = 1},  // Tmax+40 = 612.B1
    // 0x425 (100 ms): B0[7:1] = stan z 426.B1 (24 uspienie / 2A czuwanie-jazda / 0A ladowanie),
    //                 B0[0]:B1 = 0x381 bity 52..60 (9 b, energia 0,1 kWh/bit; 0x1FE zanim 381 wazne);
    //                 B2-7 stale (fałszywe ogniwa 3E 27 2D 12). Start: 24 zanim przyjdzie 426 (stary: 25 FE).
    {AUTO, 0x425, 100, 8, ZL_ZESTAW_AUTO, 8, {
        MAPA(0, 7, AUTO, 0x426, 8, 8, 0xE0, MAPA_STAN_426, 3, 0x2A >> 1, WAZNE_426, ZN(0x24 >> 1)),
        KOPIA_Z(7, 9, BMS, 0x381, 52, WAZNE_381, 0x1FE),
        STALA(16, 8, 0x44), STALA(24, 8, 0x9C),
        STALA(32, 8, 0x3E), STALA(40, 8, 0x27), STALA(48, 8, 0x2D), STALA(56, 8, 0x12)}, .grupa = 1},
    // 0x445 (100 ms, DLC 7): 80 55 [HB] 65 04 82 00. B1=55 stale, B2=HB z 423.B4 (jak 424.B6).
    {AUTO, 0x445, 100, 7, ZL_ZESTAW_AUTO, 7, {
        STALA(0, 8, 0x80), STALA(8, 8, 0x55),
        MAPA(16, 8, AUTO, 0x423, 32, 8, 0, MAPA_HB_423, 2, 0x55, WAZNE_423),
        STALA(24, 8, 0x65), STALA(32, 8, 0x04), STALA(40, 8, 0x82), STALA(48, 8, 0x00)}, .grupa = 1},
    // 0x4AE (~2,9 s): kopia calej ramki 0x4AE z BMS; nie nadajemy, dopoki BMS jej nie przyslal.
    {AUTO, 0x4AE, 2900, 8, ZL_ZESTAW_AUTO, 2, {
        KOPIA(0, 32, BMS, 0x4AE, 0, WAZNE_4AE), KOPIA(32, 32, BMS, 0x4AE, 32, WAZNE_4AE)}, .grupa = 2},
    // 0x4AF (~2,9 s, DLC 5) i 0x659 (~2,9 s, DLC 4): stale od starego tlumacza (nie kopia z BMS).
    // Grupa startu 2 (fw 0.6.0): stary rusza 4AE/4AF/659 razem (55 budzen), wiec 4AF/659 czekaja na 4AE.
    {AUTO, 0x4AF, 2900, 5, ZL_ZESTAW_AUTO, 2, {STALA(0, 32, 0x653C4B64u), STALA(32, 8, 0x00)}, .grupa = 2},
    {AUTO, 0x659, 2900, 4, ZL_ZESTAW_AUTO, 1, {STALA(0, 32, 0x26015712u)}, .grupa = 2},
    // ====================== zestaw BUDZENIE_BMS (can1) ======================
    // 0x373 (100 ms): C1 40 [423.B4] [423.B6] 00 00 00 20. Budzenie kopiowane z 423 auta (B4/B6).
    // Stary tlumacz NIE nadaje 375/376/0EE/5F8/6BF - u nas tez ich nie ma.
    {BMS, 0x373, 100, 8, ZL_ZESTAW_BUDZENIE_BMS, 6, {
        STALA(0, 8, 0xC1), STALA(8, 8, 0x40),
        KOPIA(16, 8, AUTO, 0x423, 32, WAZNE_423),      // 373.B2 = 423.B4
        KOPIA(24, 8, AUTO, 0x423, 48, WAZNE_423),      // 373.B3 = 423.B6
        STALA(32, 24, 0x000000u), STALA(56, 8, 0x20)}, .grupa = 0},
};

// Odczyty UDS diagnostyczne (gdy uds_bms=1). Prad/SOC NIE sa tu - ida z broadcastu (0F8/381).
static const zl_uds_lista_t UDS = {
    .bus = BMS, .id_zadania = UDS_ID, .id_odpowiedzi = ODP_ID, .ext = true,
    .n_did = 11,
    .did = {0x9003, 0x9012, 0x9013, 0x9014, 0x900E, 0x900F, 0x9018, 0x9005, 0x9002, 0x9011, 0x9019},
};

// Ramki auta (EVC/PEB/UCH/diag) na can0, ktore znamy; inne ID = "nieznane". Nasze wyjscia AUTO i 0x423
// obsluguje silnik osobno, wiec ich tu nie ma.
static const uint32_t ZNANE_AUTO[] = {
    0x157, 0x19F, 0x1A1, 0x1C7, 0x419, 0x426, 0x428, 0x42F, 0x435, 0x436,
    0x4F7, 0x500, 0x511, 0x69F, 0x79B, 0x7BB};

const zl_slownik_t ZL_SLOWNIK = {
    .wersja = "3.1", .data = "2026-12-19",
    .sygnaly = SYGNALY, .n_sygnalow = S_N,
    .ramki = RAMKI, .n_ramek = sizeof(RAMKI) / sizeof(RAMKI[0]),
    .uds = &UDS,
    .znane_auto = ZNANE_AUTO, .n_znane_auto = sizeof(ZNANE_AUTO) / sizeof(ZNANE_AUTO[0]),
};
