#!/usr/bin/env python3
"""Gera docs/diagrama-ligacoes.svg (diagrama de ligações da rega automática)."""
import os

W, H = 1880, 1700
out = []
def add(s): out.append(s)

def esc(t): return t.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')

def text(x, y, t, size=14, color='#222', anchor='start', weight='normal', rot=None, family='Arial, Helvetica, sans-serif'):
    tr = f' transform="rotate({rot} {x} {y})"' if rot is not None else ''
    add(f'<text x="{x}" y="{y}" font-family="{family}" font-size="{size}" fill="{color}" '
        f'text-anchor="{anchor}" font-weight="{weight}"{tr}>{esc(t)}</text>')

def rect(x, y, w, h, fill, stroke='none', rx=6, sw=1, extra=''):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" {extra}/>')

def dot(x, y, c='#222', r=5):
    add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c}" stroke="#fff" stroke-width="1.5"/>')

def pin(x, y, c='#d4af37'):
    add(f'<rect x="{x-6}" y="{y-6}" width="12" height="12" rx="2" fill="{c}" stroke="#111" stroke-width="1.2"/>')

def path_rounded(pts, r=14):
    d = f'M{pts[0][0]},{pts[0][1]}'
    for i in range(1, len(pts) - 1):
        (x0, y0), (x1, y1), (x2, y2) = pts[i - 1], pts[i], pts[i + 1]
        def towards(ax, ay, bx, by, dist):
            L = max(((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5, 1e-9)
            dist = min(dist, L / 2)
            return ax + (bx - ax) / L * dist, ay + (by - ay) / L * dist
        a = towards(x1, y1, x0, y0, r)
        b = towards(x1, y1, x2, y2, r)
        d += f' L{a[0]:.1f},{a[1]:.1f} Q{x1},{y1} {b[0]:.1f},{b[1]:.1f}'
    d += f' L{pts[-1][0]},{pts[-1][1]}'
    return d

WIRES = []
def wire(pts, color, width=4, num=None, numpos=None, dash=None):
    WIRES.append((pts, color, width, num, numpos, dash))

def draw_wires():
    for pts, color, width, num, numpos, dash in WIRES:
        d = path_rounded(pts)
        add(f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{width+6}" stroke-linecap="round" stroke-linejoin="round"/>')
        da = f' stroke-dasharray="{dash}"' if dash else ''
        add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round"{da}/>')
    for pts, color, width, num, numpos, dash in WIRES:
        if num is not None:
            x, y = numpos if numpos else pts[len(pts) // 2]
            add(f'<circle cx="{x}" cy="{y}" r="11" fill="{color}" stroke="#fff" stroke-width="2"/>')
            text(x, y + 4.5, str(num), 12, '#fff', 'middle', 'bold')

# ------------------------------------------------------------------ cores
C12P, C12N, C5, C33, CGND = '#c0001a', '#111111', '#ff7f0e', '#d9a400', '#111111'
CV = ['#1f6fd1', '#2ca02c', '#8e44ad']  # vaso 1, 2, 3
CSDA, CSCL, CFLOAT = '#12a5b8', '#8c564b', '#7f7f7f'

add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">')
add(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
text(40, 36, 'Rega automática – diagrama de ligações', 28, '#1d2b1f', weight='bold')
text(40, 58, 'WeMos D1 R1 (ESP8266) · placa de 8 relés HL-58S · ADS1115 · 3 sensores capacitivos · 3 bombas 12 V', 15, '#555')

# ------------------------------------------------------------------ posições
SUP = (60, 130, 230, 120)          # fonte
D1 = (380, 300, 340, 470)          # placa D1 R1
D1L = {'5V_1': 400, 'RESET': 430, '3.3V': 460, '5V': 490, 'GND_1': 520, 'GND_2': 550, 'VIN': 580}
D1R = [('D11/MOSI/D7', 'GPIO13'), ('D12/MISO/D6', 'GPIO12'), ('D13/SCK/D5', 'GPIO14'),
       ('D14/SDA/D4', 'GPIO4'), ('D15/SCL/D3', 'GPIO5'), ('D2', ''), ('TX->D1', ''), ('RX<-D0', '')]
D1Ry = {n: 470 + 30 * i for i, (n, g) in enumerate(D1R)}
D1X2 = D1[0] + D1[2]
RB = (1080, 150, 340, 740)          # placa de relés
RHy = {'GND': 360}
for k in range(8): RHy[f'IN{k+1}'] = 390 + 30 * k
RHy['VCC'] = 630
RJy = {'GND': 740, 'VCC': 770, 'JD-VCC': 800}
REL_Y = [190 + 88 * k for k in range(8)]      # centro de cada relé
TX = RB[0] + RB[2]                              # x dos bornes
BUS12P, BUS12N = 1460, 1770
PUMP_X = 1640
BAR33, BARG, BAR_X1, BAR_X2 = 930, 960, 300, 1520
ADS = (430, 1080, 330, 100)
ADSP = ['VDD', 'GND', 'SCL', 'SDA', 'ADDR', 'ALRT', 'A0', 'A1', 'A2', 'A3']
ADSx = {n: ADS[0] + 30 + 30 * i for i, n in enumerate(ADSP)}
SENS_X = [880, 1060, 1240]
SENS_TOP = 1130
SIG_Y = [1062, 1050, 1038]   # A0, A1, A2
A3_Y = 1026
FX = 1460

# ------------------------------------------------------------------ barramentos (desenhados antes dos fios)
for y, c in [(BAR33, C33), (BARG, CGND)]:
    add(f'<line x1="{BAR_X1}" y1="{y}" x2="{BAR_X2}" y2="{y}" stroke="{c}" stroke-width="9" stroke-linecap="round"/>')
text(BAR_X2 + 14, BAR33 + 5, 'Distribuição 3,3 V', 14, C33, weight='bold')
text(BAR_X2 + 14, BARG + 5, 'Distribuição GND', 14, '#111', weight='bold')
text(BAR_X2 + 14, BARG + 24, '(emendas, conector Wago', 12, '#555')
text(BAR_X2 + 14, BARG + 40, ' ou mini protoboard)', 12, '#555')

# ------------------------------------------------------------------ fios
# 1/2: 12 V da fonte
wire([(130, SUP[1]), (130, 102), (BUS12P, 102), (BUS12P, REL_Y[2])], C12P, 5, 1, (760, 102))
for k in range(3):
    wire([(BUS12P, REL_Y[k]), (TX, REL_Y[k])], C12P, 5)
wire([(210, SUP[1]), (210, 84), (BUS12N, 84), (BUS12N, REL_Y[2] + 50)], C12N, 5, 2, (900, 84))
# 3: bombas
for k in range(3):
    y = REL_Y[k]
    wire([(TX, y - 24), (PUMP_X - 70, y - 24)], C12P, 4, 3 if k == 0 else None, (1520, y - 24))
    wire([(PUMP_X - 70, y + 24), (PUMP_X - 70, y + 50), (BUS12N, y + 50)], C12N, 4)
# 4: cabo P4 da fonte para o jack da D1
wire([(175, SUP[1] + SUP[3]), (175, 275), (435, 275), (435, D1[1] + 18)], '#666', 7, 4, (300, 275))
# 5/6: 3,3 V e GND da D1 para os barramentos
wire([(D1[0], D1L['3.3V']), (330, D1L['3.3V']), (330, BAR33)], C33, 4, 5, (330, 720))
wire([(D1[0], D1L['GND_1']), (350, D1L['GND_1']), (350, BARG)], CGND, 4, 6, (350, 780))
# 7: 5 V -> JD-VCC
wire([(D1[0], D1L['5V_1']), (310, D1L['5V_1']), (310, 905), (1045, 905), (1045, RJy['JD-VCC']), (RB[0], RJy['JD-VCC'])], C5, 4, 7, (880, 905))
# 8-10: sinais dos relés
for k, (name, xturn) in enumerate([('D11/MOSI/D7', 770), ('D12/MISO/D6', 800), ('D13/SCK/D5', 830)]):
    y0 = D1Ry[name]
    wire([(D1X2, y0), (xturn, y0), (xturn, RHy[f'IN{k+1}']), (RB[0], RHy[f'IN{k+1}'])], CV[k], 4, 8 + k, (960, RHy[f'IN{k+1}']))
# 11/12: VCC da barra de pinos (3,3 V) e GND do bloco do jumper
wire([(990, BAR33), (990, RHy['VCC']), (RB[0], RHy['VCC'])], C33, 4, 11, (990, 700))
wire([(1015, BARG), (1015, RJy['GND']), (RB[0], RJy['GND'])], CGND, 4, 12, (1015, 860))
# 13/14: I2C
wire([(D1X2, D1Ry['D14/SDA/D4']), (755, D1Ry['D14/SDA/D4']), (755, 1012), (ADSx['SDA'], 1012), (ADSx['SDA'], ADS[1])], CSDA, 4, 13, (755, 640))
wire([(D1X2, D1Ry['D15/SCL/D3']), (738, D1Ry['D15/SCL/D3']), (738, 998), (ADSx['SCL'], 998), (ADSx['SCL'], ADS[1])], CSCL, 4, 14, (738, 690))
# 15/16: alimentação do ADS
wire([(ADSx['VDD'], ADS[1]), (ADSx['VDD'], BAR33)], C33, 4, 15, (ADSx['VDD'], 985))
wire([(ADSx['GND'], ADS[1]), (ADSx['GND'], BARG)], CGND, 4, 16, (ADSx['GND'], 1040))
wire([(ADSx['ADDR'], ADS[1]), (ADSx['ADDR'], 1050), (ADSx['GND'] + 12, 1050), (ADSx['GND'] + 12, BARG)], CGND, 3)
# 18-20: sensores
for k in range(3):
    sx = SENS_X[k]
    a = ADSx[f'A{k}']
    wire([(a, ADS[1]), (a, SIG_Y[k]), (sx, SIG_Y[k]), (sx, SENS_TOP)], CV[k], 4, 18 + k, (sx - 50, SIG_Y[k]))
    wire([(sx + 22, SENS_TOP), (sx + 22, BAR33)], C33, 3)
    wire([(sx + 44, SENS_TOP), (sx + 44, BARG)], CGND, 3)
# 21: boia (opcional) + resistor 10k para 3,3 V
wire([(ADSx['A3'], ADS[1]), (ADSx['A3'], A3_Y), (FX, A3_Y), (FX, 1120)], CFLOAT, 4, 21, (1380, A3_Y))
wire([(FX, BAR33), (FX, 975)], C33, 3)
wire([(FX, 1010), (FX, A3_Y)], CFLOAT, 3)
wire([(FX + 60, 1150), (FX + 60, BARG)], CGND, 3)

draw_wires()

for x in [330, 990, ADSx['VDD'], FX] + [s + 22 for s in SENS_X]:
    dot(x, BAR33, C33)
for x in [350, 1015, ADSx['GND'], ADSx['GND'] + 12, FX + 60] + [s + 44 for s in SENS_X]:
    dot(x, BARG, CGND)

# ------------------------------------------------------------------ fonte
x, y, w, h = SUP
rect(x, y, w, h, '#4a4f55', '#222', 10, 2)
pin(130, y, '#e33'); text(130, y + 24, '+12V', 13, '#fff', 'middle', 'bold')
pin(210, y, '#ccc'); text(210, y + 24, '−', 18, '#fff', 'middle', 'bold')
text(x + w / 2, y + 62, 'Fonte 12 V · 3 A', 18, '#fff', 'middle', 'bold')
text(x + w / 2, y + 82, 'saída em borne + plugue P4', 12, '#ddd', 'middle')
text(x + w / 2, y + 100, '(ou adaptador P4 com borne)', 11, '#ccc', 'middle')

# ------------------------------------------------------------------ D1 R1
x, y, w, h = D1
rect(x, y, w, h, '#1d4f9c', '#0d2c5c', 12, 2)
rect(x + 20, y - 4, 70, 46, '#111', rx=4); text(x + 55, y + 26, 'JACK', 12, '#fff', 'middle', 'bold')
text(x + 98, y + 22, '← 12 V da fonte (9–24 V)', 11, '#cfe0ff')
rect(x + 250, y - 6, 50, 28, '#bbb', '#777', 3); text(x + 275, y + 13, 'USB', 11, '#222', 'middle', 'bold')
text(x + w / 2 + 20, y + 62, 'WeMos D1 R1', 20, '#fff', 'middle', 'bold')
text(x + w / 2 + 20, y + 82, '(ESP8266)', 13, '#cfe0ff', 'middle')
rect(x + 30, y + 330, 120, 115, '#c9ccd1', '#888', 4)
text(x + 90, y + 380, 'ESP-12F', 15, '#333', 'middle', 'bold')
text(x + 90, y + 400, 'Wi-Fi', 12, '#333', 'middle')
rect(x - 2, D1L['5V_1'] - 16, 16, 212, '#111', rx=3)
for n, py in D1L.items():
    pin(x + 6, py)
    text(x + 22, py + 5, n.split('_')[0], 13, '#fff', weight='bold')
text(x + 60, D1L['VIN'] + 5, '(= 12 V, não usar)', 11, '#ffb3b3')
rect(x + w - 14, D1Ry['D11/MOSI/D7'] - 16, 16, 242, '#111', rx=3)
for n, g in D1R:
    py = D1Ry[n]
    pin(x + w - 6, py)
    used = bool(g)
    text(x + w - 22, py + 5, n + (f'  ({g})' if g else ''), 12.5, '#fff' if used else '#9fb8e0', 'end', 'bold')
text(x + w - 22, D1Ry['D11/MOSI/D7'] - 40, 'use o conector de BAIXO', 11.5, '#ffe28a', 'end', 'bold')
text(x + w - 22, D1Ry['D11/MOSI/D7'] - 25, 'do lado direito', 11.5, '#ffe28a', 'end', 'bold')

# ------------------------------------------------------------------ relés
x, y, w, h = RB
rect(x, y, w, h, '#1b3e86', '#0d2350', 10, 2)
text(x + 16, y + h - 10, 'Placa de relés HL-58S (5 V)', 14, '#fff', weight='bold')
rect(x - 2, RHy['GND'] - 16, 16, RHy['VCC'] - RHy['GND'] + 32, '#111', rx=3)
for n, py in RHy.items():
    pin(x + 6, py)
    used = n in ('IN1', 'IN2', 'IN3', 'VCC')
    text(x + 22, py + 5, n, 13, '#fff' if used else '#8fa3c7', weight='bold')
text(x + 64, RHy['GND'] + 5, '(não precisa)', 11, '#8fa3c7')
text(x + 64, RHy['IN4'] + 5, 'IN4–IN8 livres', 11, '#8fa3c7')
rect(x - 2, RJy['GND'] - 16, 16, 92, '#111', rx=3)
for n, py in RJy.items():
    pin(x + 6, py)
    text(x + 22, py + 5, n, 13, '#fff', weight='bold')
jx = x + 100
rect(jx, RJy['VCC'] - 10, 26, 50, '#f5c518', '#9a7a00', 3)
add(f'<line x1="{jx-8}" y1="{RJy["VCC"]-16}" x2="{jx+34}" y2="{RJy["JD-VCC"]+16}" stroke="#e00" stroke-width="5"/>')
add(f'<line x1="{jx+34}" y1="{RJy["VCC"]-16}" x2="{jx-8}" y2="{RJy["JD-VCC"]+16}" stroke="#e00" stroke-width="5"/>')
text(x + 16, RJy['JD-VCC'] + 42, 'RETIRE o jumper amarelo!', 14, '#ffdd55', weight='bold')
for k, yc in enumerate(REL_Y):
    used = k < 3
    rect(x + 190, yc - 36, 110, 72, '#2f74c9' if used else '#34548f', '#0d2350', 4)
    text(x + 245, yc - 4, f'Relé {k+1}', 14, '#fff' if used else '#8fa3c7', 'middle', 'bold')
    text(x + 245, yc + 14, 'SRD-05VDC', 10, '#dfe9ff' if used else '#7d92bb', 'middle')
    for dy, lab in [(-24, 'NO'), (0, 'COM'), (24, 'NC')]:
        add(f'<circle cx="{TX}" cy="{yc+dy}" r="8" fill="{"#2a7de1" if used else "#4a6aa5"}" stroke="#0d2350" stroke-width="1.5"/>')
        add(f'<line x1="{TX-5}" y1="{yc+dy}" x2="{TX+5}" y2="{yc+dy}" stroke="#cfe0ff" stroke-width="2"/>')
        text(TX - 14, yc + dy + 4, lab, 11, '#fff' if used else '#8fa3c7', 'end', 'bold')

# ------------------------------------------------------------------ bombas + diodos
for k in range(3):
    yc = REL_Y[k]
    px = PUMP_X
    add(f'<line x1="{px-70}" y1="{yc-24}" x2="{px-30}" y2="{yc-24}" stroke="{C12P}" stroke-width="3"/>')
    add(f'<line x1="{px-70}" y1="{yc+24}" x2="{px-30}" y2="{yc+24}" stroke="{C12N}" stroke-width="3"/>')
    add(f'<circle cx="{px}" cy="{yc}" r="34" fill="#e8eef5" stroke="#333" stroke-width="2.5"/>')
    text(px, yc + 8, 'M', 24, '#333', 'middle', 'bold')
    text(px - 48, yc - 4, '+', 17, C12P, 'middle', 'bold')
    text(px - 48, yc + 18, '−', 18, '#111', 'middle', 'bold')
    text(px + 42, yc - 2, f'Bomba {k+1}', 15, '#222', weight='bold')
    text(px + 42, yc + 16, '12 V', 13, '#555')
    dx = px - 70
    dot(dx, yc - 24, C12P, 4); dot(dx, yc + 24, C12N, 4)
    add(f'<line x1="{dx}" y1="{yc-24}" x2="{dx}" y2="{yc+24}" stroke="#333" stroke-width="2"/>')
    add(f'<polygon points="{dx-10},{yc+9} {dx+10},{yc+9} {dx},{yc-6}" fill="#333"/>')
    add(f'<line x1="{dx-11}" y1="{yc-8}" x2="{dx+11}" y2="{yc-8}" stroke="#333" stroke-width="3"/>')
    text(dx - 14, yc + 4, '1N4007', 10, '#333', 'end')
    dot(BUS12N, yc + 50, C12N, 5)
    if k < 2: dot(BUS12P, yc, C12P, 5)
text(PUMP_X - 20, REL_Y[2] + 92, 'diodo: faixa (catodo) no + da bomba', 12, '#333', 'middle')

# ------------------------------------------------------------------ ADS1115
x, y, w, h = ADS
rect(x, y, w, h, '#5b2c83', '#2e1546', 8, 2)
for n, px in ADSx.items():
    pin(px, y + 8)
    text(px + 4, y + 26, n, 11.5, '#fff' if n != 'ALRT' else '#b69ad1', 'start', 'bold', rot=90)
text(x + w / 2, y + h - 12, 'ADS1115 (conversor analógico)', 14, '#fff', 'middle', 'bold')

# ------------------------------------------------------------------ sensores
for k, sx in enumerate(SENS_X):
    top = SENS_TOP
    rect(sx - 14, top, 72, 56, '#222', '#000', 4)
    add(f'<path d="M{sx-14},{top+56} L{sx+58},{top+56} L{sx+58},{top+140} L{sx+22},{top+168} L{sx-14},{top+140} Z" fill="#2b2b2b" stroke="#000"/>')
    add(f'<line x1="{sx-14}" y1="{top+80}" x2="{sx+58}" y2="{top+80}" stroke="#e0e0e0" stroke-width="2" stroke-dasharray="6 4"/>')
    text(sx + 22, top + 98, 'enterrar só', 10, '#ddd', 'middle')
    text(sx + 22, top + 110, 'até a linha', 10, '#ddd', 'middle')
    for i, lab in enumerate(['AOUT', 'VCC', 'GND']):
        pin(sx + 22 * i, top + 8)
        text(sx + 22 * i + 4, top + 22, lab, 9.5, '#fff', 'start', 'bold', rot=90)
    text(sx + 22, top + 192, f'Sensor vaso {k+1}', 15, CV[k], 'middle', 'bold')
    text(sx + 22, top + 210, 'capacitivo v1.2', 12, '#555', 'middle')

# ------------------------------------------------------------------ boia + resistor
add(f'<polyline points="{FX},975 {FX-10},979 {FX+10},985 {FX-10},991 {FX+10},997 {FX-10},1003 {FX+10},1007 {FX},1010" fill="none" stroke="#333" stroke-width="2.5"/>')
text(FX + 16, 997, '10 kΩ', 13, '#333', weight='bold')
dot(FX, A3_Y, CFLOAT, 5)
add(f'<circle cx="{FX}" cy="1120" r="5" fill="#333"/><circle cx="{FX+60}" cy="1150" r="5" fill="#333"/>')
add(f'<line x1="{FX}" y1="1120" x2="{FX+52}" y2="1138" stroke="#333" stroke-width="3"/>')
add(f'<line x1="{FX}" y1="1150" x2="{FX+60}" y2="1150" stroke="#333" stroke-width="3"/>')
add(f'<line x1="{FX}" y1="1120" x2="{FX}" y2="1150" stroke="#333" stroke-width="3" stroke-dasharray="2 4"/>')
rect(FX - 30, 1170, 120, 34, '#eef3f8', '#7f7f7f', 6)
text(FX + 30, 1192, 'Boia (opcional)', 13, '#333', 'middle', 'bold')
text(FX + 30, 1222, 'fecha o contato', 12, '#555', 'middle')
text(FX + 30, 1238, 'quando há água', 12, '#555', 'middle')

# ------------------------------------------------------------------ tabela de fios
TY = 1400
text(40, TY, 'Lista de fios', 20, '#1d2b1f', weight='bold')
rows = [
    (1, C12P, 'Fonte +12V → COM dos relés 1, 2 e 3 (faça a ponte entre os COM)'),
    (2, C12N, 'Fonte − (GND 12 V) → fio − das 3 bombas'),
    (3, C12P, 'NO do relé N → + da bomba N   (diodo 1N4007 em cada bomba, faixa no +)'),
    (4, '#666', 'Cabo com plugue P4 da fonte → JACK da D1 R1 (centro +)'),
    (5, C33, 'D1: 3.3V → distribuição 3,3 V'),
    (6, CGND, 'D1: GND → distribuição GND'),
    (7, C5, 'D1: 5V → JD-VCC da placa de relés'),
    (8, CV[0], 'D1: D11/MOSI/D7 (GPIO13) → IN1  (vaso 1)'),
    (9, CV[1], 'D1: D12/MISO/D6 (GPIO12) → IN2  (vaso 2)'),
    (10, CV[2], 'D1: D13/SCK/D5 (GPIO14) → IN3  (vaso 3)'),
    (11, C33, 'Distribuição 3,3 V → VCC da barra de pinos dos relés'),
    (12, CGND, 'Distribuição GND → GND do bloco do jumper'),
    (13, CSDA, 'D1: D14/SDA/D4 (GPIO4) → SDA do ADS1115'),
    (14, CSCL, 'D1: D15/SCL/D3 (GPIO5) → SCL do ADS1115'),
    (15, C33, 'ADS1115 VDD → 3,3 V'),
    (16, CGND, 'ADS1115 GND e ADDR → GND'),
    (18, CV[0], 'ADS A0 → AOUT sensor 1 · VCC → 3,3 V · GND → GND'),
    (19, CV[1], 'ADS A1 → AOUT sensor 2 · VCC → 3,3 V · GND → GND'),
    (20, CV[2], 'ADS A2 → AOUT sensor 3 · VCC → 3,3 V · GND → GND'),
    (21, CFLOAT, 'ADS A3 → boia → GND; resistor 10 kΩ de A3 para 3,3 V'),
]
col_w = 900
for i, (n, c, t) in enumerate(rows):
    cx = 52 + (i // 10) * col_w
    cy = TY + 30 + (i % 10) * 25
    add(f'<circle cx="{cx}" cy="{cy-5}" r="10" fill="{c}"/>')
    text(cx, cy - 1, str(n), 11, '#fff', 'middle', 'bold')
    text(cx + 18, cy, t, 14, '#222')

# avisos
AY = H - 18
text(40, AY, '⚠  Sensores e ADS1115 SEMPRE em 3,3 V (nunca 5 V).   ⚠  Ligue a fonte 12 V só depois de conferir tudo.   '
     '⚠  Bornes NO/COM/NC: confira a marcação impressa na sua placa.', 14, '#b00020', weight='bold')

add('</svg>')
dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'diagrama-ligacoes.svg')
open(dst, 'w', encoding='utf-8').write('\n'.join(out))
print('ok', os.path.abspath(dst))
