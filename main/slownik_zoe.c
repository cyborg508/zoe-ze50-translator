// Slownik Zoe ph1 <-> ZE50, wersja 2 (06.12.2026). Zrodlo: pierwsze nagrania obu magistral starego
// tlumacza w aucie (s00013, s00014 z 06.12.2026). Rozklad ramek ph1 155/424/425/445 oraz budzenia 373
// odwzorowany bajt w bajt na tych nagraniach (patrz docs/tlumacz-v1.md).
//
// Rozmieszczenie pol: numeracja bitow MSB-first (bit 0 = najstarszy bit bajtu 0), jak w CanZE.
// Prad i SOC ida teraz z ramek broadcast (0F8, 381) - UDS do BMS domyslnie wylaczone.
#include "slownik.h"

// Indeksy sygnalow = kolejnosc w tablicy SYGNALY.
enum {
    // broadcast ZE50 (can1) - zrodla ramek ph1
    S_HVIL, S_U_PAK, S_I_PAK, S_U_OGN_MAX, S_U_OGN_MIN, S_SOC, S_P_ROZLAD,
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
    // SOC: bity 39..51 (13 b) x 0,01 %
    [S_SOC]          = {"soc",          BMS, 0x381, 0,      39, 13, MSB, false, 0.01f,        0,      0,     100,     500,  "%"},
    // limit rozladowania: bity 28..37 (10 b) x 0,25 kW -> 424.B3
    [S_P_ROZLAD]     = {"p_rozlad_max", BMS, 0x381, 0,      28, 10, MSB, false, 0.25f,        0,      0,     260,     500,  "kW"},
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

// Pole z sygnalu: surowe = floor((wartosc - przes) / skala), uciete do [min,max].
#define SYG(b_, l_, s_, sk_, pr_, mn_, mx_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_SYGNAL, .sygnal = s_, .skala = sk_, \
     .przesuniecie = pr_, .min = mn_, .max = mx_}
#define STALA(b_, l_, v_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_STALA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .param = v_}
#define HB(b_) \
    {.bit = b_, .dlugosc = 8, .kolejnosc = MSB, .zrodlo = ZL_ZR_HEARTBEAT_55AA, .sygnal = -1, .skala = 1.0f, .max = 255}
// Kopia `l_` bitow od `zbt_` z ostatniej ramki (zb_, zi_) odebranej w ostatnich `wz_` ms.
#define KOPIA(b_, l_, zb_, zi_, zbt_, wz_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = 1.0f, \
     .max = 0xFFFFFFFFu, .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_wazne_ms = wz_}
// Kopia skalowana zmiennoprzecinkowo z zaokragleniem i limitem z cfg: round(sk_ * min(zrodlo, limit)), uciete do mx_.
#define KOPIA_S(b_, l_, zb_, zi_, zbt_, wz_, sk_, mx_, lm_, kb_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = sk_, .max = mx_, \
     .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_wazne_ms = wz_, .zr_limit = lm_, .zr_kw_bit = kb_}
// Kopia calkowitoliczbowa (dokladna): floor(zrodlo[zl_ bitow] * mn_ / dz_), uciete do mx_.
#define KOPIA_I(b_, l_, zb_, zi_, zbt_, zl_, wz_, mn_, dz_, mx_) \
    {.bit = b_, .dlugosc = l_, .kolejnosc = MSB, .zrodlo = ZL_ZR_KOPIA, .sygnal = -1, .skala = 1.0f, .max = mx_, \
     .zr_id = zi_, .zr_bit = zbt_, .zr_bus = zb_, .zr_dlugosc = zl_, .zr_wazne_ms = wz_, \
     .zr_mnoznik = mn_, .zr_dzielnik = dz_}
// Waznosc zrodel kopii: 382 co 100 ms, 612 co 1 s (2,5 okresu), 423 jak bramka budzenia, 4AE co ~3 s, 381 co 100 ms.
#define WAZNE_382 1000
#define WAZNE_612 2500
#define WAZNE_423 1000
#define WAZNE_4AE 10000
#define WAZNE_381 500

static const zl_ramka_wy_t RAMKI[] = {
    // ====================== zestaw AUTO (ramki LBC ph1, can0) ======================
    // 0x155 (10 ms): B0 = round(1,5*382.B1) (rampa 04->22 pochodzi z BMS; limit max_regen_kw jak 424.B2);
    //                B1 gorny nibble=8, B1[3:0]:B2 = prad 2000+floor(4*I); B3=54;
    //                B4-5 = 4*SOC_raw(381) dokladnie calkowicie; B6-7 = floor(U*2).
    {AUTO, 0x155, 10, 8, ZL_ZESTAW_AUTO, 6, {
        KOPIA_S(0, 8, BMS, 0x382, 8, WAZNE_382, 1.5f, 255, ZL_LIM_REGEN, 0.5f),  // B0 = round(1,5 * min(382.B1, limit))
        STALA(8, 4, 0x8),
        SYG(12, 12, S_I_PAK, 0.25f, -500, 0, 4095),    // 2000 + floor(4*A) (dokladne: raw/32 i *4 to potegi 2)
        STALA(24, 8, 0x54),
        KOPIA_I(32, 16, BMS, 0x381, 39, 13, WAZNE_381, 4, 1, 40000),  // 4 * SOC_raw (0,0025 %/bit), bez floatow
        SYG(48, 16, S_U_PAK, 0.5f, 0, 0, 65535)}},     // floor(raw/40) - sprawdzone wyczerpujaco w testach
    // 0x424 (100 ms): B0=11 B1=40; B2 = regen (kopia 382.B1, 0,5 kW/bit, ucinana max_regen_kw);
    //                 B3 = limit rozladowania (381)/2; B4 = Tmin (kopia 612.B2); B5 = SOH 0x66;
    //                 B6 = HB 55/AA; B7 = Tmax (kopia 612.B1).
    {AUTO, 0x424, 100, 8, ZL_ZESTAW_AUTO, 8, {
        STALA(0, 8, 0x11),
        STALA(8, 8, 0x40),
        KOPIA_S(16, 8, BMS, 0x382, 8, WAZNE_382, 1.0f, 255, ZL_LIM_REGEN, 0.5f),  // regen = min(382.B1, limit)
        SYG(24, 8, S_P_ROZLAD, 0.5f, 0, 0, 255),       // floor(limit_kW / 0,5) = floor(lim_raw/2)
        KOPIA(32, 8, BMS, 0x612, 16, WAZNE_612),       // Tmin+40 = 612.B2
        STALA(40, 8, 0x66),                            // SOH 102 %
        HB(48),
        KOPIA(56, 8, BMS, 0x612, 8, WAZNE_612)}},      // Tmax+40 = 612.B1
    // 0x425 (100 ms): B2-7 stale (fałszywe ogniwa 3E 27 2D 12); B0/B1 nierozszyfrowane (patrz dok) - stale.
    {AUTO, 0x425, 100, 8, ZL_ZESTAW_AUTO, 8, {
        STALA(0, 8, 0x2A), STALA(8, 8, 0xFE),          // B0/B1: nieznane, przyblizone stala (postoj/jazda)
        STALA(16, 8, 0x44), STALA(24, 8, 0x9C),
        STALA(32, 8, 0x3E), STALA(40, 8, 0x27), STALA(48, 8, 0x2D), STALA(56, 8, 0x12)}},
    // 0x445 (100 ms, DLC 7): 80 55 [HB] 65 04 82 00. B1=55 stale, B2=HB (zsync z 424.B6).
    {AUTO, 0x445, 100, 7, ZL_ZESTAW_AUTO, 7, {
        STALA(0, 8, 0x80), STALA(8, 8, 0x55), HB(16),
        STALA(24, 8, 0x65), STALA(32, 8, 0x04), STALA(40, 8, 0x82), STALA(48, 8, 0x00)}},
    // 0x4AE (~2,9 s): kopia calej ramki 0x4AE z BMS; nie nadajemy, dopoki BMS jej nie przyslal.
    {AUTO, 0x4AE, 2900, 8, ZL_ZESTAW_AUTO, 2, {
        KOPIA(0, 32, BMS, 0x4AE, 0, WAZNE_4AE), KOPIA(32, 32, BMS, 0x4AE, 32, WAZNE_4AE)}},
    // 0x4AF (~2,9 s, DLC 5) i 0x659 (~2,9 s, DLC 4): stale od starego tlumacza (nie kopia z BMS).
    {AUTO, 0x4AF, 2900, 5, ZL_ZESTAW_AUTO, 2, {STALA(0, 32, 0x653C4B64u), STALA(32, 8, 0x00)}},
    {AUTO, 0x659, 2900, 4, ZL_ZESTAW_AUTO, 1, {STALA(0, 32, 0x26015712u)}},
    // ====================== zestaw BUDZENIE_BMS (can1) ======================
    // 0x373 (100 ms): C1 40 [423.B4] [423.B6] 00 00 00 20. Budzenie kopiowane z 423 auta (B4/B6).
    // Stary tlumacz NIE nadaje 375/376/0EE/5F8/6BF - u nas tez ich nie ma.
    {BMS, 0x373, 100, 8, ZL_ZESTAW_BUDZENIE_BMS, 6, {
        STALA(0, 8, 0xC1), STALA(8, 8, 0x40),
        KOPIA(16, 8, AUTO, 0x423, 32, WAZNE_423),      // 373.B2 = 423.B4
        KOPIA(24, 8, AUTO, 0x423, 48, WAZNE_423),      // 373.B3 = 423.B6
        STALA(32, 24, 0x000000u), STALA(56, 8, 0x20)}},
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
    .wersja = "2", .data = "2026-12-06",
    .sygnaly = SYGNALY, .n_sygnalow = S_N,
    .ramki = RAMKI, .n_ramek = sizeof(RAMKI) / sizeof(RAMKI[0]),
    .uds = &UDS,
    .znane_auto = ZNANE_AUTO, .n_znane_auto = sizeof(ZNANE_AUTO) / sizeof(ZNANE_AUTO[0]),
};
