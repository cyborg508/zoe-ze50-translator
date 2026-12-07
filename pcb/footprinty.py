# Własne footprinty modułów rejestratora (KiCad .kicad_mod, S-wyrażenia).
# Wymiary z prototypu na płytce PY-7x9 (dok/src/layout.json, sprawdzone na sprzęcie) i z kart katalogowych.
# Uruchom: python3 pcb/footprinty.py  ->  pcb/zoe.pretty/*.kicad_mod
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'zoe.pretty')
P = 2.54


def pad(num, x, y, shape='circle', size=(1.7, 1.7), drill=1.0):
    d = f'(drill {drill})' if not isinstance(drill, tuple) else f'(drill oval {drill[0]} {drill[1]})'
    return (f'  (pad "{num}" thru_hole {shape} (at {x:.3f} {y:.3f}) (size {size[0]} {size[1]}) {d} '
            f'(layers "*.Cu" "*.Mask"))')


def rect(x0, y0, x1, y1, layer, w=0.12):
    return (f'  (fp_rect (start {x0:.3f} {y0:.3f}) (end {x1:.3f} {y1:.3f}) '
            f'(stroke (width {w}) (type solid)) (fill none) (layer "{layer}"))')


def text(kind, s, x, y, layer, size=1.0):
    return (f'  (property "{kind}" "{s}" (at {x:.3f} {y:.3f} 0) (layer "{layer}") '
            f'(effects (font (size {size} {size}) (thickness {size * 0.15:.3f}))))')


def label(s, x, y, layer='F.SilkS', size=0.8):
    return (f'  (fp_text user "{s}" (at {x:.3f} {y:.3f} 0) (layer "{layer}") '
            f'(effects (font (size {size} {size}) (thickness {size * 0.15:.3f}))))')


def footprint(name, body, items, descr):
    x0, y0, x1, y1 = body
    out = [f'(footprint "{name}" (version 20240108) (generator "zoe-footprinty") (layer "F.Cu")',
           f'  (descr "{descr}")', '  (attr through_hole)',
           text('Reference', 'REF**', x0, y0 - 1.2, 'F.SilkS'),
           text('Value', name, (x0 + x1) / 2, y1 + 1.2, 'F.Fab'),
           rect(x0, y0, x1, y1, 'F.SilkS'), rect(x0, y0, x1, y1, 'F.Fab', 0.1),
           rect(x0 - 0.25, y0 - 0.25, x1 + 0.25, y1 + 0.25, 'F.CrtYd', 0.05)]
    out += items
    out.append(')')
    with open(os.path.join(OUT, name + '.kicad_mod'), 'w') as f:
        f.write('\n'.join(out) + '\n')


def esp32c6():
    # Waveshare ESP32-C6-DEV-KIT-N8: 2x16, rzędy co 22,86 mm. Pady 1-16 = dolny rząd od strony anteny
    # (3V3, RST, G4, G5, G6, G7, G0, G1, G8, G10, G11, G2, G3, 5V, GND, NC), 17-32 = górny rząd
    # (GND, TX, RX, G15, G23, G22, G21, G20, G19, G18, G9, GND, G13, G12, GND, NC). Antena przy x<0, USB-C przy x>38.
    names = ['3V3', 'RST', 'G4', 'G5', 'G6', 'G7', 'G0', 'G1', 'G8', 'G10', 'G11', 'G2', 'G3', '5V', 'GND', 'NC',
             'GND', 'TX', 'RX', 'G15', 'G23', 'G22', 'G21', 'G20', 'G19', 'G18', 'G9', 'GND', 'G13', 'G12', 'GND', 'NC']
    items = []
    for i in range(32):
        x, y = (i % 16) * P, (0 if i < 16 else -9 * P)
        items.append(pad(i + 1, x, y, 'rect' if i == 0 else 'circle'))
        items.append(label(names[i], x, y + (1.6 if i < 16 else -1.6), 'F.Fab', 0.5))
    items.append(rect(-4.9, -24.11, 2.1, 1.25, 'F.Fab', 0.1))
    items.append(label('ANTENA', -1.4, -11.4, 'F.SilkS', 0.8))
    items.append(rect(42.7, -15.93, 50.5, -6.93, 'F.SilkS'))
    items.append(label('USB', 46.6, -11.4, 'F.SilkS', 0.8))
    footprint('ESP32C6_Waveshare_DevKit', (-4.9, -24.11, 50.1, 1.25), items,
              'Waveshare ESP32-C6-DEV-KIT-N8 2x16 rzedy 22.86 mm, antena przy pinie 1')


def kamod_can():
    # KAmod CAN SN65HVD230 27x10,5: listwa 1x4 (TX, RX, GND, 3V3) wzdłuż x, moduł w stronę +y.
    # CAN-H/L w otworach po złączu Phoenix: ~21-23 mm od listwy, rozstaw ~3,5-3,81 -> otwory owalne.
    items = [pad(i + 1, i * P, 0, 'rect' if i == 0 else 'circle') for i in range(4)]
    for i, n in enumerate(['TX', 'RX', 'GND', '3V3']):
        items.append(label(n, i * P, -2.0, 'F.SilkS', 0.8))
    # CAN-H/L: goldpiny pinami w dół w otworach po złączu Phoenix (pomiar usera 22.11): ~23,5 mm od listwy,
    # pośrodku modułu (oś = środek listwy, 3,81), rozstaw 3 mm; H od strony TX. Otwór 1,3 = luz ±0,3.
    items.append(pad(5, 3.81 - 1.5, 23.3, 'circle', (2.0, 2.0), 1.3))   # CAN-H
    items.append(pad(6, 3.81 + 1.5, 23.3, 'circle', (2.0, 2.0), 1.3))   # CAN-L
    items.append(label('H', 0.2, 23.3, 'F.SilkS', 0.8))
    items.append(label('L', 7.4, 23.3, 'F.SilkS', 0.8))
    items.append(pad(7, 4.2, -3.5, 'circle', (1.6, 1.6), 0.8))        # Rs: drut z nóżki 8 układu, za listwą
    items.append(label('Rs', 6.6, -3.5, 'F.SilkS', 0.8))
    footprint('KAmod_CAN_SN65HVD230', (-1.44, -1.4, 9.06, 25.6), items,
              'KAmod CAN: 1x4 + goldpin CAN-H/L 1x2, pad Rs')


def kamod_sd():
    # KAmodMicroSD 20,4x21,75: listwa 1x8 wzdłuż y (CD, DO, CLK, DI, CS, GND, +3V3, VCC),
    # gniazdo karty po przeciwnej stronie (x<0), karta wystaje ~2,5 mm poza moduł.
    names = ['CD', 'DO', 'CLK', 'DI', 'CS', 'GND', '3V3', 'VCC']
    items = []
    for i, n in enumerate(names):
        items.append(pad(i + 1, 0, i * P, 'rect' if i == 0 else 'circle'))
        items.append(label(n, -1.9, i * P, 'F.Fab', 0.5))
    # otwory modułu na piny stabilizujące (bez połączeń): 6 i 7 oczek od listwy, przy pinie 1 i 8 (zdjęcia 20-21.11)
    for x in (-6 * P, -7 * P):
        for y in (0, 7 * P):
            items.append(pad('', x, y, 'circle', (1.7, 1.7), 1.0))
    items.append(rect(-21.6, 1.0, -19.11, 16.8, 'F.Fab', 0.1))
    items.append(label('karta', -15.0, 8.9, 'F.SilkS', 0.8))
    footprint('KAmod_MicroSD', (-19.11, -1.98, 1.3, 19.76), items,
              'KAmodMicroSD 1x8, gniazdo karty po stronie x<0')


def pololu():
    names = ['SHDN', 'VIN', 'GND', 'VOUT']
    items = [pad(i + 1, i * P, 0, 'rect' if i == 0 else 'circle') for i in range(4)]
    items += [label(n, i * P, 2.4, 'F.Fab', 0.5) for i, n in enumerate(names)]
    footprint('Pololu_D24V5F5_stojaco', (-1.4, -1.6, 9.02, 1.6), items,
              'Pololu D24V5F5, piny zgiete 90 st., modul stoi')


def tq2():
    # Panasonic TQ2: 10 otworów Ø1,0, raster 2,54, rzędy 7,62 (karta katalogowa). Widok z góry:
    # górny rząd 10,9,8,7,6; dolny 1,2,3,4,5. Cewka + pin 1, - pin 10.
    items = []
    for i, n in enumerate(['10', '9', '8', '7', '6']):
        items.append(pad(n, i * P, 0))
    for i, n in enumerate(['1', '2', '3', '4', '5']):
        items.append(pad(n, i * P, 3 * P, 'rect' if n == '1' else 'circle'))
    items.append(label('1', -2.6, 3 * P, 'F.SilkS', 0.8))
    footprint('Relay_Panasonic_TQ2', (-1.92, -1.5, 12.08, 9.12), items, 'Panasonic TQ2 DPDT, DIP-10 2.54x7.62')


def mf_r025():
    items = [pad(1, 0, 0, 'rect'), pad(2, 5.1, 0)]
    footprint('Fuse_Bourns_MF-R025', (-1.15, -1.6, 6.25, 1.6), items, 'Bourns MF-R025 radialny, raster 5.1')


def nitka():
    # Otwór bez metalizacji Ø1,2 na nitkę/opaskę odciążającą kable.
    out = ['(footprint "Otwor_nitka_1.2" (version 20240108) (generator "zoe-footprinty") (layer "F.Cu")',
           '  (descr "NPTH 1.2 na nitke/opaske")', '  (attr exclude_from_pos_files exclude_from_bom)',
           text('Reference', 'REF**', 0, -1.5, 'F.Fab'), text('Value', 'nitka', 0, 1.5, 'F.Fab'),
           '  (pad "" np_thru_hole circle (at 0 0) (size 1.2 1.2) (drill 1.2) (layers "*.Cu" "*.Mask"))', ')']
    with open(os.path.join(OUT, 'Otwor_nitka_1.2.kicad_mod'), 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for f in (esp32c6, kamod_can, kamod_sd, pololu, tq2, mf_r025, nitka):
        f()
    print('footprinty:', sorted(os.listdir(OUT)))
