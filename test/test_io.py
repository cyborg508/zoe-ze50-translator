# Test rzeczywistej polityki IO i skrzynki trybu bez sprzetu ESP-IDF.
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parent
io = (root / "../main/wejscia.c").read_text()
translator = (root / "../main/tlumacz.c").read_text()
policy = io[io.index("static void nadawanie_wg_cfg"):io.index("// Awaryjny przelot:")]
command = translator[translator.index("void zl_tlumacz_w_nasz("):translator.index("void zl_tlumacz_parametry")]
apply = translator[translator.index("        unsigned tryb ="):translator.index("        int bus;")]
source = """
#define main test_silnik_main
#include "test_silnik.c"
#undef main
#include <stdatomic.h>
#include "konfig.h"
#include "tryb.h"
static zl_config_t s_cfg;
static zl_silnik_t s_silnik;
static atomic_uint s_tryb_pending;
static struct { bool obcy_tlumacz; } g_zl;
#define zl_event(...) ((void)0)
""" + command + policy + """
static void zastosuj_pending(void)
{
""" + apply + """
}
int main(void)
{
    zl_silnik_init(&s_silnik, &ZL_SLOWNIK, NULL, NULL);
    zl_tryb_wy_t wy = {.nadawaj = true, .bms_normal = true};
    s_cfg.budz_bms = true;
    s_cfg.uds_bms = true;
    s_cfg.bez_nadawania = true;
    nadawanie_wg_cfg(&wy);
    CHECK(!s_silnik.w_nasz);
    zastosuj_pending();
    CHECK(s_silnik.w_nasz);
    sygnaly_testowe(&s_silnik, 1000000);
    zl_frame_t out[16];
    CHECK_EQ(zl_silnik_tick(&s_silnik, 1000000, out, 16), 0);
    CHECK(!s_silnik.uds.wlaczone);
    wy.nadawaj = false;
    nadawanie_wg_cfg(&wy);
    zastosuj_pending();
    sygnaly_testowe(&s_silnik, 1100000);
    wy.nadawaj = true;
    s_cfg.bez_nadawania = false;
    nadawanie_wg_cfg(&wy);
    CHECK(!s_silnik.nadawaj_auto);
    zastosuj_pending();
    CHECK(s_silnik.w_nasz && s_silnik.nadawaj_auto && s_silnik.nadawaj_budz);
    for (int k = 0; k < s_silnik.n_kopie; k++) CHECK_EQ(s_silnik.kopie[k].t_us, -1);
    int n = zl_silnik_tick(&s_silnik, 1100000, out, 16);
    // fw 0.6.0: wejscie w NASZ = faza startu: 155 wychodzi, ale pola z kopii z NAGRYWARKI (382, 381) to
    // znaczniki "brak" (FF / FFF8), nie stare wartosci; 373 (kopia 423, bez znacznika) czeka na swieze 423.
    const zl_frame_t *r155 = znajdz(out, n, 0x155);
    CHECK(r155 && r155->data[0] == 0xFF && r155->data[4] == 0xFF && r155->data[5] == 0xF8);
    CHECK(!znajdz(out, n, 0x373));
    printf("test_io: %d sprawdzen, %d bledow\\n", checks, failures);
    return failures != 0;
}
"""
with tempfile.TemporaryDirectory(dir=root) as tmp:
    c = Path(tmp) / "test_io.c"
    c.write_text(source)
    binary = Path(tmp) / "test_io"
    subprocess.run(shlex.split(os.environ.get("CC", "cc")) +
                   shlex.split(os.environ["CFLAGS"]) + ["-I.", str(c),
                   "../main/core/bity.c", "../main/core/uds.c",
                   "../main/core/silnik.c", "../main/slownik_zoe.c",
                   "-lm", "-o", str(binary)], cwd=root, check=True)
    subprocess.run([str(binary)], check=True)
