## Inputs: diode-OR, clean off by the buck's EN divider (R1 100k / R15 20k)

- Buck input off 6.05 V (5.49..6.63), on 6.93 V (6.59..7.40)
- At the DA-15 input (+ diode 0.3..0.55 V): off 6.47 V (5.79..7.18), on 7.35 V (6.89..7.95)
- EN pin at 14.4 V input: 2.35 V (abs max 35 V); divider current 120 µA
- Diode at 12.0 V input, 3.0 W: 0.26 A, 109 mW typ (142 mW max)
- Diode at 6.5 V input, 3.0 W: 0.49 A, 207 mW typ (271 mW max)
- Diode reverse voltage, reversed backup (−14.4 V) with the main at 14.4 V: 28.8 V; with the main at the TVS clamp: 43.6 V (60 V part: OK; 40 V SS34: over)
- Rail maximum: TVS breakdown 22.1 V continuous, clamp 29.2 V in a surge: capacitors on the joined rail ≥ 35 V; buck 32.0 V operating / 35.0 V abs

## 5 V rail: buck (R2 68k / R3 13k) and eFuse U6

- Buck output 4.985 V (4.853..5.120 V with FB ±1 % and 1 % resistors)
- U6 over-voltage off at 6.00 V (5.82..6.21), back on below 5.45 V (5.29..5.67) (R30 120k / R31 30k)
- Lowest 'back on' 5.29 V vs highest buck output 5.120 V: margin 0.17 V (OK: a trip always recovers)
- Shorted buck, 14.4 V on U6 IN: OVLO pin 2.88 V (abs max 6.5 V), IN abs max 28.0 V: OK
- Shorted buck, 28.0 V on U6 IN: OVLO pin 5.60 V (abs max 6.5 V), IN abs max 28.0 V: OK
- Shorted buck, 29.0 V on U6 IN: OVLO pin 5.80 V (abs max 6.5 V), IN abs max 28.0 V: OVER: U6 covers a shorted buck on a normal bus, not a load dump at the same time
- Current limit R32 1.8k: 1.86 A (1.65..2.02 A, ESTIMATE from the 1.65k row)
- U6 drop at 0.3 A: 8 mV typ, 14 mV max
- U6 drop at 0.6 A: 17 mV typ, 27 mV max
- U6 drop at 1.0 A: 28 mV typ, 45 mV max
- Reverse blocking: U6 turns off when the unit side is 36..22 mV above its input (USB on the Core2 / CoreS3 with the adapter unpowered)
- R29 470k EN pull-up from 5V3_J: TI asks ≥ 350k for supplies above 5 V; EN abs max 6.5 V
- Bleed R16 2.2k at 4.98 V: 2.3 mA, 11 mW
- Buck UVLO falling: 2.86..3.26 V

## Input capacitor only (C1 10 µF 50 V; no hold-up bank)

- Both inputs lost from 12 V at 1.5 W: 162 µs to the EN off point (effectively none)

## Rev A / B strap (R18 4.7k pull-down vs ESP32 internal pull-up, typ 45k; spread ASSUMED 20k..80k)

- 4.7k: 0.63 V, 0.45 V, 0.31 V, 0.18 V at 20k/30k/45k/80k; low read needs ≤ 0.825 V, buffer low ≤ 0.8 V; lowest pull-up still OK: 14.1k; current when driven high 0.70 mA

## Dimmer (R20 100k / R21 15k, Q2 BSS138 gate on +5V)

- 100k/15k: 14.0 V → 1.83 V, 14.4 V → 1.88 V; ESP32 11 dB range ends 2.45 V → 18.8 V bus; τ with 100 nF = 1.30 ms; load at 14 V 0.122 mA
- Q2 gate at 4.85 V: passes the divider node up to 3.35..4.05 V (above the 2.45 V ADC range: OK)
- Q2 gate at 5.12 V: passes the divider node up to 3.62..4.32 V (above the 2.45 V ADC range: OK)

## Tach front end (R22 / R24 33k, R23 / R25 24k, D17 / D18 zener, U8 / U9 74LVC1G14)

- TI at 3.0 V (interpolated): line on 3.56..4.44 V, off 1.99..2.75 V
- TI at 3.3 V (interpolated): line on 3.88..4.85 V, off 2.27..3.05 V
- TI at 3.45 V (interpolated): line on 4.03..5.06 V, off 2.40..3.20 V
- Line thresholds: on 3.06..4.37 V (Dynon counts above 5.1 V: OK), off 2.09..3.21 V (Dynon below 2.0 V: OK)
- 12.0 V line: unclamped node 5.05 V; zener holds 4.00..4.94 V (gate max 5.5 V: OK), zener current 0.008..0.076 mA, line load 0.214..0.242 mA; nothing into the 3.3 V rail
- 14.4 V line: unclamped node 6.06 V; zener holds 4.00..4.94 V (gate max 5.5 V: OK), zener current 0.081..0.148 mA, line load 0.287..0.315 mA; nothing into the 3.3 V rail
- 36.0 V line: unclamped node 15.16 V; zener holds 4.00..4.94 V (gate max 5.5 V: OK), zener current 0.735..0.803 mA, line load 0.941..0.970 mA; nothing into the 3.3 V rail
- P-Mag 2.2k pull-up from 12.0 V: line high 11.50 V, 0.23 mA (rev B); rev A (2.2k + LED 1.2 V): 6.60 V, 2.45 mA; stiff 12 V into rev A: 4.9 mA
- P-Mag 2.2k pull-up from 10.0 V: line high 9.62 V, 0.17 mA (rev B); rev A (2.2k + LED 1.2 V): 5.60 V, 2.00 mA; stiff 12 V into rev A: 4.9 mA
- RC 1 nF: τ = 14 µs
- RC 10 nF: τ = 139 µs
