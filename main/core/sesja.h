// Sesja = jeden plik logu na jedno przebudzenie auta.
// Otwiera ją pierwsza ramka na dowolnej magistrali albo KL15, zamyka cisza na obu
// magistralach przy wyłączonym KL15. Długą sesję dzieli na części (rotacja).
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    ZL_SESS_NONE = 0,
    ZL_SESS_OPEN,    // otwórz nową sesję
    ZL_SESS_CLOSE,   // zamknij bieżącą sesję
    ZL_SESS_ROTATE,  // zamknij bieżącą część pliku i otwórz następną
} zl_sess_action_t;

typedef struct {
    int64_t  idle_close_us;
    uint64_t rotate_bytes;
    bool     active;
    bool     kl15;
    int64_t  last_activity_us;
    uint64_t part_bytes;
} zl_sess_t;

void zl_sess_init(zl_sess_t *s, uint32_t idle_close_s, uint32_t rotate_mb);
zl_sess_action_t zl_sess_activity(zl_sess_t *s, int64_t now_us);
zl_sess_action_t zl_sess_kl15(zl_sess_t *s, bool on, int64_t now_us);
zl_sess_action_t zl_sess_written(zl_sess_t *s, size_t bytes);
zl_sess_action_t zl_sess_tick(zl_sess_t *s, int64_t now_us);

// Ponowne otwarcie pliku aktywnej sesji (po bledzie karty albo nieudanym otwarciu), fw 0.5.0.
typedef enum {
    ZL_PONOW_TA_SAMA = 0,   // ten sam numer czesci (poprzednia proba nie utworzyla pliku)
    ZL_PONOW_NOWA_CZESC,    // biezaca czesc ma plik na karcie: nastepny numer czesci
    ZL_PONOW_NOWY_NUMER,    // numer sesji nadany bez karty: raz bierzemy nastepny wolny z karty
} zl_ponow_t;

// numer_z_karty: numer sesji uzgodniony z zamontowana karta (start z karta albo juz przenumerowana);
// czesc_ma_plik: biezacy numer czesci ma juz utworzony plik.
zl_ponow_t zl_sess_ponowienie(bool numer_z_karty, bool czesc_ma_plik);
