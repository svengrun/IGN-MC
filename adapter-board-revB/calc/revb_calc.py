#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""IGN-MC adapter rev B: design figures at typical and worst-case corners.

Run: python3 revb_calc.py  (Python 3.8+, stdlib only; writes revb_calc_output.md next to it)

Datasheet sources:
  TPS25947 = TI SLVSFC9C   AP63200 = Diodes DS41326 rev 3-2
  ESP32    = Espressif ESP32 datasheet v5.3   SN74LVC1G14 = TI SCES218AA   74LVC1G14 = Nexperia
Values marked ASSUMED or ESTIMATE are not from a datasheet. Every range is (min, typ, max).
Part references (R2, U6, ...) are those of the rev B schematic.
"""
import itertools, os

OUT = []
def p(s=""): OUT.append(s)
def rng(lo, ty, hi): return (lo, ty, hi)
def fmt(v, unit="", d=2): return f"{v:.{d}f}{unit}"
def span(vals, unit="", d=2):
    return f"{fmt(min(vals),'',d)}..{fmt(max(vals),'',d)}{unit}"

# ---------------------------------------------------------------- constants
# Input diodes D2 / D12: SS36 (60 V 3 A, SMA).
VF = rng(0.30, 0.42, 0.55)           # V at 0.1..0.6 A, -40..85 C  ASSUMED (not from the part's datasheet)
# TVS D1 / D11 SMBJ18CA: standoff 18 V, breakdown 20.0..22.1 V, clamp 29.2 V at 20.6 A
TVS_VBR = rng(20.0, 21.0, 22.1); TVS_VC = 29.2

# AP63200 (DS41326)
FB = rng(0.792, 0.800, 0.808)
BUCK_UVLO_R = rng(3.30, 3.50, 3.70); BUCK_UVLO_HYS = 0.44
BUCK_RDS_HS = 0.125
BUCK_VIN_MAX_OP, BUCK_VIN_ABS = 32.0, 35.0
VEN_H = rng(1.15, 1.18, 1.23); VEN_L = rng(1.05, 1.10, 1.15)
I_EN_OFF, I_EN_ON = 1.5e-6, 5.5e-6   # A pull-up below / above the threshold, typ only
I_EN_TOL = 0.30                      # ASSUMED spread of those currents

# TPS259470A eFuse U6 (SLVSFC9C)
EF_RON = rng(0.0, 0.0283, 0.045)     # ohm, typ at 25 C, max -40..125 C
EF_VIN_REC, EF_VIN_ABS = 23.0, 28.0
EF_OV_R = rng(1.183, 1.20, 1.223); EF_OV_F = rng(1.076, 1.09, 1.116)   # OVLO pin, rising / falling
EF_OV_PIN_ABS = 6.5
EF_REV = rng(-0.03645, -0.0293, -0.0223)   # VIN - VOUT for reverse blocking
EF_ILIM_K = 3346.0                   # A*ohm: 1.65k -> 2.028 A typ (1.80..2.20) in the table; ESTIMATE between table rows
EF_ILIM_TOL = (1.80/2.028, 2.20/2.028)

# ESP32
ESP_RPU_TYP = 45e3                   # typ only
ESP_VIL_MAX = 0.25 * 3.3
ESP_ADC_MAX_11DB = 2.45              # V, "effective range 150..2450 mV" (ESP32, atten 3)

# SN74AHCT1G125 at 4.5..5.5 V
AHCT_VIL, AHCT_VIH = 0.8, 2.0

# 74LVC1G14 (Nexperia, at 3.0 V supply; 3.3 V values estimated)
LVC_VTP_3V0 = (1.29, 1.71); LVC_VTN_3V0 = (0.88, 1.24)
LVC_VTP_3V3_MAX_EST = 1.84; LVC_VTN_3V3_MAX_EST = 1.35   # ESTIMATE
# TI SN74LVC1G14 (SCES218AA, -40..125 C): 3.0 V VT+ 1.50..1.87, VT- 0.84..1.16; 4.5 V VT+ 2.16..2.74, VT- 1.41..1.79
TI_3V0 = ((1.50, 1.87), (0.84, 1.16)); TI_4V5 = ((2.16, 2.74), (1.41, 1.79))

TOL_R = 0.01        # resistors

# BSS138 Q2 (dimmer pass FET)
BSS_VTH = (0.8, 1.5)

# Loads (ASSUMED, on the high side: rev A logs showed > 500 mA peaks at 5 V)
P_PEAK, P_RUN = 3.0, 1.5             # W at the buck input

# ---------------------------------------------------------------- helpers
def holdup_t(C, v1, v2, P): return C*(v1*v1 - v2*v2)/(2*P)

# ================================================================ diode-OR + EN divider
p("## Inputs: diode-OR, clean off by the buck's EN divider (R1 100k / R15 20k)\n")
R5, R6 = 100e3, 20e3
def en_trip(vth, i_pull, r5, r6): return vth + r5*(vth/r6 - i_pull)
offs, ons = [], []
for d5, d6 in itertools.product((-TOL_R, TOL_R), repeat=2):
    for k in (1-I_EN_TOL, 1+I_EN_TOL):
        for v in (VEN_L[0], VEN_L[2]): offs.append(en_trip(v, I_EN_ON*k, R5*(1+d5), R6*(1+d6)))
        for v in (VEN_H[0], VEN_H[2]): ons.append(en_trip(v, I_EN_OFF*k, R5*(1+d5), R6*(1+d6)))
off_t = en_trip(VEN_L[1], I_EN_ON, R5, R6); on_t = en_trip(VEN_H[1], I_EN_OFF, R5, R6)
p(f"- Buck input off {off_t:.2f} V ({min(offs):.2f}..{max(offs):.2f}), on {on_t:.2f} V ({min(ons):.2f}..{max(ons):.2f})")
p(f"- At the DA-15 input (+ diode {VF[0]}..{VF[2]} V): off {off_t+VF[1]:.2f} V ({min(offs)+VF[0]:.2f}..{max(offs)+VF[2]:.2f}), "
  f"on {on_t+VF[1]:.2f} V ({min(ons)+VF[0]:.2f}..{max(ons)+VF[2]:.2f})")
p(f"- EN pin at 14.4 V input: {(14.4-VF[0])*R6/(R5+R6):.2f} V (abs max 35 V); divider current {(14.4/(R5+R6))*1e6:.0f} µA")
for v in (12.0, 6.5):
    i = P_PEAK/(v-VF[1])
    p(f"- Diode at {v} V input, {P_PEAK} W: {i:.2f} A, {i*VF[1]*1e3:.0f} mW typ ({i*VF[2]*1e3:.0f} mW max)")
p(f"- Diode reverse voltage, reversed backup (−14.4 V) with the main at 14.4 V: {28.8:.1f} V; "
  f"with the main at the TVS clamp: {TVS_VC+14.4:.1f} V (60 V part: OK; 40 V SS34: over)")
p(f"- Rail maximum: TVS breakdown {TVS_VBR[2]} V continuous, clamp {TVS_VC} V in a surge: capacitors on the joined rail ≥ 35 V; "
  f"buck {BUCK_VIN_MAX_OP} V operating / {BUCK_VIN_ABS} V abs")

# ================================================================ 5 V rail
p("\n## 5 V rail: buck (R2 68k / R3 13k) and eFuse U6\n")
R2, R3 = 68e3, 13e3
vb = FB[1]*(1+R2/R3)
vmax = FB[2]*(1+R2*(1+TOL_R)/(R3*(1-TOL_R))); vmin = FB[0]*(1+R2*(1-TOL_R)/(R3*(1+TOL_R)))
p(f"- Buck output {vb:.3f} V ({vmin:.3f}..{vmax:.3f} V with FB ±1 % and 1 % resistors)")
R30, R31 = 120e3, 30e3
def ov_corners(th):
    vals = [t*(1+(R30*(1+a))/(R31*(1+c))) for t in (th[0], th[2]) for a in (-TOL_R, TOL_R) for c in (-TOL_R, TOL_R)]
    return th[1]*(1+R30/R31), min(vals), max(vals)
off = ov_corners(EF_OV_R); on = ov_corners(EF_OV_F)
p(f"- U6 over-voltage off at {off[0]:.2f} V ({off[1]:.2f}..{off[2]:.2f}), back on below {on[0]:.2f} V ({on[1]:.2f}..{on[2]:.2f}) "
  f"(R30 120k / R31 30k)")
p(f"- Lowest 'back on' {on[1]:.2f} V vs highest buck output {vmax:.3f} V: margin {on[1]-vmax:.2f} V "
  + ("(OK: a trip always recovers)" if on[1] > vmax else "(CHECK: a unit could stay off)"))
for v in (14.4, 28.0, 29.0):
    pin = v*R31/(R30+R31)
    p(f"- Shorted buck, {v} V on U6 IN: OVLO pin {pin:.2f} V (abs max {EF_OV_PIN_ABS} V), IN abs max {EF_VIN_ABS} V: "
      + ("OK" if v <= EF_VIN_ABS and pin <= EF_OV_PIN_ABS else "OVER: U6 covers a shorted buck on a normal bus, not a load dump at the same time"))
R32 = 1.8e3
il = EF_ILIM_K/R32
p(f"- Current limit R32 1.8k: {il:.2f} A ({il*EF_ILIM_TOL[0]:.2f}..{il*EF_ILIM_TOL[1]:.2f} A, ESTIMATE from the 1.65k row)")
for i in (0.3, 0.6, 1.0):
    p(f"- U6 drop at {i} A: {i*EF_RON[1]*1e3:.0f} mV typ, {i*EF_RON[2]*1e3:.0f} mV max")
p(f"- Reverse blocking: U6 turns off when the unit side is {-EF_REV[0]*1e3:.0f}..{-EF_REV[2]*1e3:.0f} mV above its input "
  f"(USB on the Core2 / CoreS3 with the adapter unpowered)")
p(f"- R29 470k EN pull-up from 5V3_J: TI asks ≥ 350k for supplies above 5 V; EN abs max 6.5 V")
p(f"- Bleed R16 2.2k at {vb:.2f} V: {vb/2.2e3*1e3:.1f} mA, {vb**2/2.2e3*1e3:.0f} mW")
p(f"- Buck UVLO falling: {BUCK_UVLO_R[0]-BUCK_UVLO_HYS:.2f}..{BUCK_UVLO_R[2]-BUCK_UVLO_HYS:.2f} V")

# ================================================================ input capacitor (no hold-up)
p("\n## Input capacitor only (C1 10 µF 50 V; no hold-up bank)\n")
C_in = 10e-6*0.5   # ASSUMED: 50 V 1206 keeps ~half its capacitance at 12..14 V bias
p(f"- Both inputs lost from 12 V at {P_RUN} W: {holdup_t(C_in, 12-VF[1], off_t, P_RUN)*1e6:.0f} µs to the EN off point (effectively none)")

# ================================================================ strap
p("\n## Rev A / B strap (R18 4.7k pull-down vs ESP32 internal pull-up, typ 45k; spread ASSUMED 20k..80k)\n")
for R in (4.7e3,):
    vs = [3.3*R/(R+rpu) for rpu in (20e3, 30e3, 45e3, 80e3)]
    p(f"- {R/1e3:.1f}k: {', '.join(f'{v:.2f} V' for v in vs)} at 20k/30k/45k/80k; "
      f"low read needs ≤ {ESP_VIL_MAX:.3f} V, buffer low ≤ {AHCT_VIL} V; lowest pull-up still OK: "
      f"{R*(3.3/ESP_VIL_MAX-1)/1e3:.1f}k; current when driven high {3.3/R*1e3:.2f} mA")

# ================================================================ dimmer
p("\n## Dimmer (R20 100k / R21 15k, Q2 BSS138 gate on +5V)\n")
k = 15/115
p(f"- 100k/15k: 14.0 V → {14*k:.2f} V, 14.4 V → {14.4*k:.2f} V; ESP32 11 dB range ends {ESP_ADC_MAX_11DB} V "
  f"→ {ESP_ADC_MAX_11DB/k:.1f} V bus; τ with 100 nF = {100*15/115*0.1:.2f} ms; load at 14 V {14/115e3*1e3:.3f} mA")
for vg in (4.85, 5.12):
    p(f"- Q2 gate at {vg} V: passes the divider node up to {vg-BSS_VTH[1]:.2f}..{vg-BSS_VTH[0]:.2f} V "
      f"(above the {ESP_ADC_MAX_11DB} V ADC range: " + ("OK" if vg-BSS_VTH[1] > ESP_ADC_MAX_11DB else "CHECK") + ")")

# ================================================================ tach
p("\n## Tach front end (R22 / R24 33k, R23 / R25 24k, D17 / D18 zener, U8 / U9 74LVC1G14)\n")
RLOW = 24.0
div = (33 + RLOW)/RLOW
def _ti(v):
    f = (v - 3.0)/1.5
    return [tuple(a + (b - a)*f for a, b in zip(TI_3V0[i], TI_4V5[i])) for i in (0, 1)]
for vcc in (3.0, 3.3, 3.45):
    (tp, tn) = _ti(vcc)
    p(f"- TI at {vcc} V (interpolated): line on {tp[0]*div:.2f}..{tp[1]*div:.2f} V, off {tn[0]*div:.2f}..{tn[1]*div:.2f} V")
on = (LVC_VTP_3V0[0]*div, LVC_VTP_3V3_MAX_EST*div); off = (LVC_VTN_3V0[0]*div, LVC_VTN_3V3_MAX_EST*div)
p(f"- Line thresholds: on {on[0]:.2f}..{on[1]:.2f} V (Dynon counts above 5.1 V: "
  + ("OK" if on[1] <= 5.1 else "CHECK") + f"), off {off[0]:.2f}..{off[1]:.2f} V (Dynon below 2.0 V: "
  + ("OK" if off[0] >= 2.0 else "CHECK") + ")")
# Clamp: BZT52C4V7 zener node -> GND (D17 / D18), so nothing feeds the 3.3 V rail with the master off. 4.47..4.94 V at its 5 mA test current; at the 0.05..1 mA it sees here
# the soft knee sits lower: ~4.0 V assumed as the low end (ESTIMATE). Gate input <= 5.5 V.
ZEN_LO, ZEN_HI = 4.0, 4.94
R_TOP, R_LOW = 33e3, RLOW*1e3
def _node(vl, vz):
    vu = vl*R_LOW/(R_TOP + R_LOW)                       # unclamped divider node
    vn = min(vu, vz)
    iz = max(0.0, (vl - vn)/R_TOP - vn/R_LOW)           # current into the zener
    return vu, vn, iz
for vl in (12.0, 14.4, 36.0):
    vu, n_lo, iz_lo = _node(vl, ZEN_LO); _, n_hi, iz_hi = _node(vl, ZEN_HI)
    p(f"- {vl} V line: unclamped node {vu:.2f} V; zener holds {n_lo:.2f}..{n_hi:.2f} V "
      f"(gate max 5.5 V: " + ("OK" if n_hi <= 5.5 else "CHECK") + f"), zener current {iz_hi*1e3:.3f}..{iz_lo*1e3:.3f} mA, "
      f"line load {(vl-n_hi)/R_TOP*1e3:.3f}..{(vl-n_lo)/R_TOP*1e3:.3f} mA; nothing into the 3.3 V rail")
# P-Mag 2.2k pull-up (ASSUMED value, inside the P-Mag): high level (worst case: zener at its low end draws the most)
for vs in (12.0, 10.0):
    vn = ZEN_LO
    i = (vs - vn)/(2.2e3 + R_TOP)
    vh = vs - 2.2e3*i
    p(f"- P-Mag 2.2k pull-up from {vs} V: line high {vh:.2f} V, {i*1e3:.2f} mA (rev B); rev A (2.2k + LED 1.2 V): "
      f"{vs - 2.2e3*(vs-1.2)/4.4e3:.2f} V, {(vs-1.2)/4.4e3*1e3:.2f} mA; stiff 12 V into rev A: {(12-1.2)/2.2e3*1e3:.1f} mA")
for cn in (1e-9, 10e-9):
    p(f"- RC {cn*1e9:.0f} nF: τ = {33*RLOW/(33+RLOW)*cn*1e3*1e6:.0f} µs")

text = "\n".join(OUT) + "\n"
dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "revb_calc_output.md")
open(dst, "w").write(text)
print(text)
