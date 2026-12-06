// Format linii logu zgodny z `candump -l` (can-utils, python-can, SavvyCAN):
//   (12345.678901) can0 423#071E0005B2A0B2BF
#pragma once

#include <stddef.h>
#include "ramka.h"

#define ZL_LINE_MAX 64  // najdłuższa możliwa linia z '\n', z zapasem

// Zwraca długość zapisanej linii (z '\n', bez '\0') albo 0, gdy cap < ZL_LINE_MAX.
size_t zl_format_candump(char *out, size_t cap, const zl_frame_t *f);
