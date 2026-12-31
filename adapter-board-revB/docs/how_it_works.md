# How the rev B adapter board works

This guide explains every circuit on the board: what it does, how it does it and why it was built that way. The second half
helps to find a fault and repair it. Pinout, parts list, ordering and limits are in the [board README](../README.md).

- [Overview](#overview)
- [Power inputs](#power-inputs)
- [5 V converter (U1)](#5-v-converter-u1)
- [5 V protection (U6)](#5-v-protection-u6)
- [RS-232 (U2, U3)](#rs-232-u2-u3)
- [Tach inputs (U8, U9)](#tach-inputs-u8-u9)
- [Bus voltage reading](#bus-voltage-reading)
- [Dimmer input (Q2)](#dimmer-input-q2)
- [Discrete alert output (U7, Q1)](#discrete-alert-output-u7-q1)
- [Telling rev B from rev A (R18)](#telling-rev-b-from-rev-a-r18)
- [M-Bus pins (J2)](#m-bus-pins-j2)
- [Finding a fault](#finding-a-fault)
- [Repair](#repair)

**About the numbers:** values are calculated from the parts' datasheets and tolerances
([calculation](../calc/revb_calc_output.md)) unless they are marked *measured*. Measured values come from one board
of the first production run.
Voltages at a point are to ground (DA-15 pin 13); a drop is across the part.
Names in `CAPITALS` are the names of the connections in the [schematic](../schematic/IGN-MC_adapter_revB_schematic.pdf). In the circuit drawings, blue circles are test pads.

## Overview

![Block diagram](block_diagram_revB.png)

The board sits between the aircraft harness (DA-15, J1) and the Core2 / CoreS3 (M-Bus header, J2). "Unit" below means the
Core2 or CoreS3. The board does five things:

1. It turns the aircraft's 12 V into 5 V for the unit.
2. It translates between the unit's 3.3 V serial ports and the ignitions' RS-232.
3. It turns the tach signals into clean 3.3 V pulses.
4. It scales the bus voltage and the panel dimmer voltage down so the unit can measure them.
5. It switches a warning light or an EFIS input.

The board makes the 5 V. The 3.3 V for its logic chips comes back from the unit. Everything shares one ground
(DA-15 pin 13); nothing is isolated.

The harness connector, J1:

![DA-15 pinout](da15_pinout_revB.png)

## Power inputs

Main (pin 5) and backup (pin 11) have the same three parts each, then join at `VIN_PROT`.

![Power inputs](circuit_inputs.svg)

| Step | Main | Backup | Part | Job |
|---|---|---|---|---|
| 1 | F1 | F2 | resettable fuse, 1.1 A | opens when it gets hot from too much current, closes again when cool |
| 2 | D1 | D11 | SMBJ18CA surge clamp | does nothing in normal use, conducts above about 20 V and swallows spikes |
| 3 | D2 | D12 | SS36 Schottky diode, 60 V, 3 A | lets current in, never out |

**How the two inputs share the load.** Both diodes feed the same point, and a diode only conducts when its input is
the higher one. So the input with the higher voltage carries the load, and the other one takes over the moment the first
drops. There is no switch, no gap and no fixed priority. *Measured:* no restart when either input was pulled.

| Situation | What happens |
|---|---|
| Only the main input wired | D2 conducts, D12 blocks |
| Main sags while cranking, backup up | the backup carries the unit, no restart |
| Backup higher than main | the backup carries the load |
| Both below about 6.5 V | the 5 V converter switches off cleanly (next section) |
| An input wired the wrong way round | its diode blocks. *Measured on the backup input:* 14.4 V reversed, no measurable current |
| More than about 20 V for longer | the surge clamp conducts and the fuse trips |

**Why 60 V diodes.** With one input reversed and a surge on the other, the blocking diode sees about 44 V. A 40 V part
would be too weak.

**What it costs.** A diode drops about 0.3 V. *Measured:* 12.484 V at the DA-15, 12.139 V after fuse and diode.

**Choosing the backup source.** It only helps if it doesn't sag together with the main battery, so take it from a separate battery.

C1 (10 µF) and C2 (100 nF) at the join are the converter's input capacitors. They are not a reserve: with both inputs gone
they last a fraction of a millisecond.

## 5 V converter (U1)

U1 (AP63200) is a step-down switching converter. It connects the coil L1 to `VIN_PROT` about 500,000 times a second,
for just long enough each time that the average is 5 V. L1 and the output capacitors C5 / C6 smooth that into a steady
voltage. Because it switches instead of burning off the difference, it stays cool.

![5 V converter](circuit_converter.svg)

| Parts | Job |
|---|---|
| C3 | small supply for U1's upper switch |
| L1, C5, C6 | store energy and smooth the output |
| R2, R3 | set the output voltage |
| C4 | makes U1 react faster to load changes |
| R1, R15 | set the switch-off point |
| R17 (0 Ω) | link to the next stage; lift it to test the converter or U6 on its own |

**Output voltage.** U1 keeps its feedback pin at 0.8 V. R2 / R3 divide the output down to that:

```text
0.8 V x (1 + 68k / 13k) = 4.985 V      4.85 to 5.12 V with tolerances
```

*Measured:* 4.98 V without a unit, 4.99 V with a CoreS3 at full load. It is not set higher because the CoreS3's USB-C
and the M-Bus share one 5 V input.

**Clean switch-off.** R1 / R15 hand a sixth of `VIN_PROT` to U1's enable pin. U1 stops when that falls below 1.10 V and starts
again above 1.18 V. A small current from the pin itself widens the gap further:

| At the DA-15 | Calculated | Measured, main / backup |
|---|---|---|
| Switches off, voltage falling | 6.47 V (5.79 to 7.18 V) | 6.44 / 6.48 V |
| Switches on, voltage rising | 7.35 V (6.89 to 7.95 V) | 7.12 / 7.12 V |

This is the fix for rev A's weak point. On rev A the 5 V sagged along with the bus, and in a certain range the unit's
power chip switched off and stayed off, even when the bus came back. Rev B drops the 5 V completely instead, so the unit
starts normally when power returns. The price is a restart in dips to between 5 and 6.5 V that rev A rides through.
The backup input is there for that case.

## 5 V protection (U6)

U6 (TPS259470A) is an electronic fuse between the converter and the unit. It is a transistor switch with a control circuit
that watches voltage and current.

![5 V protection](circuit_protection.svg)

| It protects against | How |
|---|---|
| Too much voltage, for example a failed converter that passes 12 V through | R30 / R31 give U6 a fifth of the 5 V. When that reaches 1.2 V, so at **6.0 V** (5.82 to 6.21 V), it opens within microseconds. It closes again below about 5.45 V. |
| Too much current | R32 sets the limit to about **1.86 A**. After an overload it tries again by itself. |
| Current flowing backwards | It opens when the unit's side is slightly higher than its own, so USB on the unit never feeds the board. *Measured:* 0 V on the board's 5 V with the unit on USB only. |

R29 switches U6 on as soon as the converter runs. C7 and C25 are its input and output capacitors. Rev A had a plain diode here, which cost 0.2 to 0.45 V;
U6 costs about 0.02 V.

**R16 (2.2k)** pulls the unit's 5 V down after a switch-off. The unit's power chip only starts again if its input really went
low first, and U6 keeps the unit's side from draining back into the board.

**Limit:** U6 is rated 28 V. It covers a failed converter on a normal bus, not a failed converter and a large surge at once.

## RS-232 (U2, U3)

The unit's serial ports use 0 and 3.3 V. RS-232 uses about -5.5 V for "1" and +5.5 V for "0". U2 (left) and U3 (right),
both TRS3221E, translate both ways.

![RS-232 circuit](circuit_rs232.svg)

- **Where the ±5.5 V come from.** Each chip has a charge pump: it charges small capacitors from 3.3 V and stacks them up. That is what
  C9 to C12 (left) and C14 to C17 (right) are for. C13 / C18 support the 3.3 V supply.
- **Transmitters off until the unit is ready.** One line, `TX_EN`, switches the transmitters of both chips. R10 holds it low, so nothing
  can be sent to an ignition while the unit starts or restarts, also after a firmware install. The firmware raises it only after its
  tach check at start. The receivers work all the time.
- **Quiet lines.** R6 to R9 hold the 3.3 V side at "1", the resting state, while no unit drives it.
- **Surge clamps.** D5 to D8 protect the four lines to the harness.

## Tach inputs (U8, U9)

Left and right are the same circuit. The left side's parts are named here, the right side's in brackets.
The numbers match the steps below.

![Tach input circuit and its signals](tach_input.svg)

1. **Divider.** R22 / R23 scale the line down to 42 %.
2. **Filter.** C23 with the resistors removes spikes much shorter than about 14 µs.
3. **Clamp.** From about 10 to 12 V on the line, the zener D17 takes over and holds the point at 4 to 5 V, below the 5.5 V U8 can take.
4. **Schmitt trigger.** U8 (74LVC1G14) turns the slow or noisy signal into one clean edge.
5. **Inversion.** The line going low makes the output go high. The firmware times that edge.

C19 [C20] support the chip's supply.

**What a Schmitt trigger does.** A plain logic gate has one switching voltage. A signal that wobbles around it makes the output flip
several times, and one tach pulse would count as several. A Schmitt trigger has two: the output changes only when the input rises
above the upper one or falls below the lower one. In between it stays as it was, so a wobble smaller than the gap does nothing.

| On the tach line | Calculated range | Measured, CoreS3 | Measured, Core2 |
|---|---|---|---|
| Counts as high above | 3.06 to 4.85 V | 4.15 V | 4.04 V |
| Counts as low below | 1.99 to 3.21 V | 2.98 V | 2.85 V |

The levels rise with U8's supply. The range is calculated for 3.0 to 3.3 V. With a CoreS3 that supply *measured* 3.5 V; the upper ends are then
about 5.1 and 3.3 V.

**Why there is no optocoupler.** Rev A's needed about 0.8 mA to switch and drew up to 5 mA, which pulled a weak tach line down,
especially one shared with an EFIS. This input needs 0.07 mA (*measured*) and loads the line like a 57k resistor.

**Why the zener goes to ground.** With the unit switched off and the engine running, the tach pulses keep coming. A clamp to the 3.3 V
supply would push them into the switched-off unit. The zener sends them to ground, and U8 accepts a voltage on its input without power.

**Timing.** The unit compares left and right pulses, so a delay that is the same on both sides cancels out.

- *Calculated:* parts tolerance leaves at most about 7 µs between the sides, which is 0.12° at 2800 rpm.
- *Measured:* with both sides pulsing at the same moment, the unit showed 0.0° at 750, 1800 and 2700 rpm. It reads in steps
  of 0.1°. With 10k added in one tach line, it still showed 0.0°.

**R26 / R27** are empty places for a pull-up, for a tach source that has none of its own. See
[optional parts](../README.md#optional-parts-not-fitted).

## Bus voltage reading

R4 (100k) and R5 (15k) scale `VIN_PROT` down to 13 %, so 14 V becomes about 1.8 V, which the unit can measure. C8 removes noise. D4 keeps the
pin between ground and 3.3 V if something goes wrong.

![Bus voltage reading](circuit_bus_voltage.svg)

- The divider sits **after** the input diodes. The firmware adds the diode's drop back, with values measured for each type of unit.
- It therefore shows the **higher** of the two inputs, and not which one carries the load.
- The unit can measure up to about 18.8 V here.

## Dimmer input (Q2)

R20, R21 and C22 are the same divider as for the bus voltage: 14 V on pin 2 becomes about 1.8 V. D13 is the surge clamp, D14 keeps the unit's pin in range.

![Dimmer input](circuit_dimmer.svg)

**Q2 is a gate.** The panel lights can be on while the unit is off. Without Q2 the dimmer voltage would push a small current into
the switched-off unit. Q2 is a transistor whose control pin sits on the board's 5 V: board on, it connects the divider to the unit; board off, it disconnects it.

| At DA-15 pin 2 | At the unit (*measured*, pad DIM) |
|---|---|
| 7 V | 0.912 V |
| 14 V | 1.815 V |

- **Steady voltages only.** A dimmer that switches quickly on and off (PWM) isn't supported.
- **Positive side only.** 0 V means off, more volts mean brighter.
- With the unit on USB and no aircraft power, Q2 is off and the unit's pin is open. The firmware ignores the dimmer then.

## Discrete alert output (U7, Q1)

DA-15 pin 1 is a switch to ground. The warning light or input gets its supply from the aircraft; the board completes the circuit. In the schematic
this part is called STATUS.

![Discrete alert output](circuit_alert.svg)

1. The unit puts 3.3 V on `STATUS_IO`.
2. **U7**, a buffer that runs on 5 V, makes about 5 V of it, because Q1 needs more than 3.3 V to switch fully on.
3. **Q1** (BSP75N) connects pin 1 to ground. *Measured:* 0.004 V on pin 1 with an LED as load.

**Q1 protects itself.** According to its datasheet it limits the current, switches off when it gets too hot and tries again after cooling down, and absorbs voltage
spikes above 60 V. That is why pin 1 has no separate surge clamp.

**It stays off when nothing drives it.** R18 holds U7's input low while the unit starts or restarts, also after a firmware install. R19 holds Q1 off
when the board has no 5 V.

**Loads:** up to 0.5 A. LEDs and relays are the best choice; a relay needs its own flyback diode. A cold incandescent lamp draws
several times its normal current for a moment and can run into Q1's limit.

**EFIS input:** set it to **active low**. Pin 1 is connected to ground during an alert and open otherwise. Some EFIS inputs need a pull-up
resistor to 12 V for that: see the EFIS manual, and fit it in the harness.

**R28** is an empty place for a pull-up to 5 V, for a logic input that has none. Leave it empty with a load or pull-up on 12 V. C21 supports U7's supply.

## Telling rev B from rev A (R18)

R18 (4.7k to ground) has a second job. When it starts, before it uses the pin, the firmware reads `STATUS_IO` twice, using the weak pull resistors inside
the unit's processor:

![The two readings on rev A and rev B](circuit_strap.svg)

| Board | Pulled up | Pulled down | Result |
|---|---|---|---|
| Rev A, or no board | high | low | rev A |
| Rev B | **low**, R18 wins | low | rev B |

With R18 the pin stays at about 0.3 V during the test. That is too low to switch the alert output on. The discrete alert output and the dimmer input are only used
on rev B.

## M-Bus pins (J2)

The unit plugs onto this header. The pin ends stick out on the DA-15 side, so they can be measured with the unit fitted.

![M-Bus pinout](mbus_pinout.svg)

For most checks three are enough: **1, 3 or 5** (ground), **12** (3.3 V from the unit) and **28** (5 V to the unit).

**Careful at pin 28 with the unit fitted.** This board doesn't use the pins around it, but the unit does: 26 goes to its processor and 30 to its
battery line. A clip that slips from 28 puts 5 V on them and can damage the unit. Use pad **5V** instead; it is the same connection.

## Finding a fault

Work from the outside in: harness first, then resistances without power, then voltages without a unit, then with a unit. Where the pads and
parts are: [test pads](#test-pads) and the placement pictures of the [DA-15 side](../assembly/preview_bottom.jpg) and the
[unit side](../assembly/preview_top.jpg). The pictures show the layout of 2026-12-30; the pink marks on the parts
and the small yellow dots are not on the real board. On boards of the first run a few parts sit up to 0.8 mm further over, many labels are in
other places and U6 has none; the parts and the pads to touch are the same.

- **All resistances and voltages are measured to ground**, unless the text says otherwise: black lead on M-Bus pin 1, 3 or 5,
  DA-15 pin 13 or the **GND** pad (TP3), red lead on the point in the table. With a bench supply on DA-15 pin 13, its
  minus clip works too.
- "Free pad" means the pad of a part that is not connected to ground. [Measuring points](#measuring-points) shows which one it is.
- Parts on the unit side can't be reached with the unit fitted. The pin ends of the M-Bus header can: they stick out on the DA-15 side.

### Test pads

15 bare copper pads, all on the DA-15 side. The board shows the short name, the schematic the TP number. Good values for
most of them are in the resistance and voltage tables below.

![Test pads and unpopulated parts](test_pads_revB.png)

| On the board | Schematic | Signal |
|---|---|---|
| 5V | TP1 | 5 V to the unit, after the eFuse |
| 3V3 | TP2 | 3.3 V from the unit |
| GND | TP3 | Ground |
| VSNS | TP4 | Bus voltage sense, after the divider |
| DIM | TP5 | Dimmer input, after the divider (smaller pad than the others) |
| TL / TR | TP6 / TP7 | Tach left / right, output of the Schmitt trigger to the unit |
| TLA / TRA | TP8 / TP9 | Tach left / right, after the input divider |
| STAT | TP10 | Discrete alert output, DA-15 pin 1. Carries the supply of its load, e.g. 12 V |
| STRAP | TP11 | Read at start to tell rev B from rev A, then drives the discrete alert output (high = on) |
| RXL / TXL | TP12 / TP13 | RS-232 left, receive / transmit, 3.3 V side |
| RXR / TXR | TP14 / TP15 | RS-232 right, receive / transmit, 3.3 V side |

### Measuring points

Some points have no test pad. The rings show the pad to touch on each part in the tables below. R17 is the link between the converter and the
protection, so both its pads read the same.

![Measuring points on parts](measuring_points_revB.png)

### Resistance, no power, no unit, no harness

The meter has to charge the capacitors first, so the reading climbs before it stops: a second or two at most points, **15 to 20
seconds at R17**. Wait until it stops.

| Measure to ground (GND pad) at | Good board | If not |
|---|---|---|
| DA-15 pin 13, M-Bus 1, 3 and 5 | 0 Ω | open solder joint |
| C1, free pad (`VIN_PROT`) | 59k, *measured* 59.1k | near 0: C1, C2 or U1 shorted |
| R17, either pad (`5V3`) | 53k, *measured* 53k | near 0: C5, C6, C7, U1 or U6 shorted |
| Pad 5V | 2.2k, *measured* 2.2k | near 0: C21, C25, U6 or U7 shorted, or a bridge at the header. Much higher: R16 missing |
| Pad 3V3 | more than 1k | near 0: a capacitor or chip on the 3.3 V is shorted |
| Pad VSNS | 14k, *measured* 13.4k | near 0: C8 or D4 shorted |
| Pads TLA and TRA | 24k, *measured* 24.1k | near 0: C23 / C24 or D17 / D18 shorted |
| Pad STRAP | 4.7k, *measured* 4.7k | open: R18 missing, the board is taken for rev A |
| Pad STAT | open | near 0: Q1 shorted |
| C22, free pad (unit side) | 15k | near 0: C22 shorted |
| R10, free pad (unit side) | 10k | near 0: the RS-232 transmitters would stay off |
| DA-15 pins 15 and 6 | 3 to 7k, *measured* 5.2k | near 0: D6 / D8 shorted. Open: U2 / U3 not soldered |
| DA-15 pins 5 and 11 | about 100k, *measured* 101k on pin 5 | near 0: D1 / D11 shorted. Open: F1 / F2 or D2 / D12 open |

Pins 5 and 11 read through D2 / D12, so the value depends on the meter. With the leads swapped the diodes block.

Diode test across D2 and D12: about 0.22 V in one direction (*measured*), open in the other.

### Voltage, 12 V on DA-15 pin 5

Supply plus on pin 5, minus on pin 13. Use one with a current limit: 0.1 A without a unit, 0.5 A with one.

| Measure to ground at | No unit | With a unit, running |
|---|---|---|
| D2, end without the stripe (`VIN_F`) | 12 V | 12 V |
| C1, free pad (`VIN_PROT`) | *measured* 11.79 V | about 11.65 V |
| R15, free pad (U1 enable) | about 1.96 V | about 1.94 V |
| R3, free pad (U1 feedback) | 0.80 V | 0.80 V |
| R17, either pad | *measured* 5.00 V | about 5 V |
| R31, free pad (U6 over-voltage sense) | *measured* 1.00 V | 1.00 V |
| Pad 5V | *measured* 4.98 V | *measured* 4.99 V |
| Pad 3V3 | *measured* 1.4 V, see below | about 3.3 V, *measured* 3.51 V |
| Pad VSNS | *measured* 1.5 V | about 1.5 V |
| Pads RXL, TXL, RXR, TXR | not meaningful | 3.3 V at rest |
| Pads TL and TR, no tach wire | not meaningful | 3.3 V |
| Pads TLA and TRA, tach line at 12 V | 4.0 to 4.94 V | 4.0 to 4.94 V |
| Pad STRAP, alert output off / on | 0 V | 0 / 3.3 V |
| Pad STAT with a light to 12 V, alert output off / on | 12 V | 12 V / about 0 V |
| Pad DIM, 12 V on DA-15 pin 2 | about 1.6 V | about 1.6 V |
| M-Bus 8 (`TX_EN`) | 0 V | 3.3 V once the unit has started |
| DA-15 pins 8 and 14, at rest | not meaningful | about -5.5 V |

**Pad 3V3 without a unit:** the 3.3 V comes from the unit, so this supply is missing. The 1.4 V there is only a trickle through
D4 from the bus voltage divider. It is normal, and the logic chips don't work then.

### 5 V under load, without a unit

Two 220 Ω resistors (1/4 W) take the place of the unit. In parallel they are 110 Ω and draw 45 mA.

![5 V test without a unit](load_test.svg)

1. Take the unit off. Connect both resistors and the meter from M-Bus 28 to M-Bus 1, 3 or 5.
2. Put 12 V on DA-15 pin 5, minus on pin 13, current limit 0.1 A.
3. Compare:

| Check | Good board (*measured*) |
|---|---|
| M-Bus 28 to ground, with the resistors | 4.97 V |
| Current from the supply at 12 V | about 22 mA |
| Turn the supply down slowly: the 5 V switches off at | 6.44 V |
| Turn it up again: the 5 V comes back at | 7.12 V |

Parts tolerance allows 4.85 to 5.12 V, switching off at 5.79 to 7.18 V and on at 6.89 to 7.95 V.

Repeat with 12 V on pin 11 instead of pin 5 to test the backup input: 6.48 V and 7.12 V.

This is a light load; a running unit draws several times as much. A board that passes here but fails with a unit points to U1, L1,
U6 or a poor solder joint.

### Power

| Symptom | Check | Likely cause |
|---|---|---|
| Unit dead on aircraft power, works on USB | follow the 12 V: pin 5, then D2, then C1 | wiring; F1 tripped (let it cool) or broken |
| The fuse trips again and again | resistance from D2's end without the stripe to ground | surge clamp D1 / D11 shorted, or a short after the diodes |
| 12 V at C1, no 5 V at R17 | R15 about 1.95 V? | no: R1 open. Yes: U1 or L1 faulty, or a short on the 5 V |
| 5 V at R17, none on pad 5V | R31 about 1.0 V? | R29 open, R30 / R31 swapped, U6 faulty or badly soldered |
| 5 V present but wrong | R3 0.80 V? | yes: wrong R2 (68k) or R3 (13k); measured on the board both read lower. No: U1 faulty |
| Restarts under load | voltage at the DA-15 while it happens | voltage drop in the harness, fuse close to tripping |
| Restarts while cranking | bus voltage in the log | normal below about 6.5 V. Wire the backup input |
| Doesn't start again after a dip | pad 5V to ground 2.2k | R16 missing or open |
| Backup input does nothing | D12, end without the stripe: backup voltage? | F2 or D12 open, wiring. It only carries the load when it is the higher one |

### Bus voltage reading

| Symptom | Likely cause |
|---|---|
| Reads 0 V | R4 open, or C8 / D4 shorted to ground |
| Wrong by the same percentage everywhere | R4 or R5 has the wrong value |
| About 25 V whatever the input | D4 shorted to 3.3 V |

### RS-232

| Symptom | Check | Likely cause |
|---|---|---|
| No data on either side | M-Bus 8: 3.3 V once the unit has started? | the unit is still in its start check or paused; R10 shorted; M-Bus 8 not soldered |
| One side doesn't send | that side's TX pin: about -5.5 V at rest? | one of its charge pump capacitors, D5 / D7 shorted, solder bridge at the chip |
| One side doesn't receive | pad RXL / RXR moves when the ignition sends? | D6 / D8 shorted, chip faulty |
| Garbled data | wiring | RX and TX swapped, ground missing |

### Tach

| Symptom | Check | Likely cause |
|---|---|---|
| No rpm on one side | pads TLA / TRA pulse, then pads TL / TR pulse? | nothing at TLA: wiring, R22 open, D15 shorted. TLA good, TL dead: U8 (right side: R24, D16, U9) |
| TLA / TRA only reaches 0.7 V | direction of the zener | D17 / D18 fitted the wrong way round |
| The EFIS lost its rpm too | DA-15 pin 7 / 4 to ground, no power: more than 50k? | D15 / D16 shorted, it loads the shared line |
| rpm drops out at low speed | TLA / TRA rises above about 2 V? | weak tach source with a series resistor in the harness: remove the resistor, this board doesn't need it |
| Extra pulses | scope on TLA / TRA | C23 / C24 missing or cracked; shield or ground of the harness |

### Dimmer input

Take the unit off for this: 12 V on pin 5 and 12 V on pin 2, minus on pin 13. C22's free pad (unit side) should then read about 1.6 V, and pad DIM nearly the same.

| Symptom | Likely cause |
|---|---|
| Reads 0 with the lights on, C22 also 0 V | wiring, R20 open, C22, D13 or D14 shorted |
| Reads 0 with the lights on, C22 right, pad DIM 0 V | Q2 faulty or turned |
| Reads too high | R21 open or wrong value |
| About 25 V whatever the dimmer does | D14 shorted to 3.3 V |
| Panel lights flicker when the alert output is on | pins 1 and 2 touch in the harness; they are neighbors |

### Discrete alert output

| Symptom | Check | Likely cause |
|---|---|---|
| Never switches on | press *Test 5 s* on the web page (Configuration): STRAP 3.3 V? | STRAP low: the unit, or M-Bus 10 not soldered. STRAP right but pin 1 stays high: U7 or Q1 |
| Always on, even without power | DA-15 pin 1 to ground without power: open? | Q1 shorted, often by a relay without a flyback diode |
| Unit reports rev A | pad STRAP to ground: 4.7k? | R18 missing or wrong |

## Repair

These steps come from the circuit and from measurements on a good board. Take the board out of the aircraft and take the unit off
before you solder.

1. Find the part: [Finding a fault](#finding-a-fault). If the 5 V is wrong, [split it at R17](#split-the-5-v-at-r17) first.
2. Look the part up in the [repair table](#repair-table).
3. Check [which way round](#which-way-round) it goes.
4. Do the [checks before the unit goes back on](#before-the-unit-goes-back-on).

### Split the 5 V at R17

R17 is a 0 Ω link between the converter and the protection. Without it, each half can be tested alone. It is large enough to lift with
an iron: heat both ends in turn until it slides off.

R17 has two pads. The one next to C1 belongs to the converter (`5V3`), the other to the protection (`5V3_J`).

| Test, unit off, R17 lifted | Good | If not |
|---|---|---|
| Resistance, converter pad to ground | about 81k | near 0: C5, C6 or U1 shorted |
| Resistance, protection pad to ground | about 150k | near 0: C7 or U6 shorted |
| **Converter:** 12 V on DA-15 pin 5, minus on pin 13, limit 0.1 A, both 220 Ω resistors from the converter pad to ground | 4.85 to 5.12 V on that pad | U1, L1, R1, R15, R2, R3, C3 to C6 |
| **Protection:** no 12 V. A second supply with 5.0 V, limit 0.1 A: plus on the protection pad, minus on ground. Resistors from M-Bus 28 to ground | about 5 V on M-Bus 28 | U6, R29 to R32, C7, C25 |

After work on U6, R30 or R31, also test the cut-off this way: raise the second supply slowly to 6.3 V. M-Bus 28 must drop to 0 V between
5.82 and 6.21 V, and come back between 5.67 and 5.29 V on the way down. **Never do this with a unit fitted.**

Afterwards solder R17 back in.

### Repair table

| Parts | Tool | Difficulty | Check afterwards |
|---|---|---|---|
| Resistors, small capacitors, D5 to D8, D13, D15 to D18 | fine iron, flux | easy | resistance table |
| R17, C1, C5, C6, F1, F2 | iron with a wide tip | easy | resistance table, 5 V under load |
| D1, D11, D2, D12 | iron with a wide tip | easy | diode test, pins 5 and 11 about 100k |
| Q2, D4, D14, U7, U8, U9 | fine iron, flux | medium | the table for that circuit |
| Q1 | strong iron or hot air, its tab sits on the ground copper | medium | DA-15 pin 1 to ground open without power, then **Test 5 s** with the unit |
| L1 | hot air | medium | 5 V under load |
| U1 | hot air, flux | medium | 5 V under load |
| U2, U3 | hot air, or iron and solder wick | medium | no bridges. Later with the unit: about -5.5 V on DA-15 pins 8 and 14, data from both ignitions |
| U6 | hot air, flux; its pads are underneath | hard | 5 V under load, cut-off test above |
| J1, J2 | cut the pins, then remove them one by one | hard | every pin to its first part, no bridges |

- **Hot air:** about 330 °C, low airflow. Keep it off the plastic of J1 and J2.
- **Both sides carry parts.** Support the board so that the parts underneath don't touch the bench.
- **F1 and F2** reset by themselves once they are cool. Replace one only if it stays open.

### Which way round

![Pin 1 and stripe of each part](part_directions_revB.png)

- **Orange:** fits both ways, so look for the mark: a dot at pin 1, a stripe on a diode. A wrong direction can destroy the part.
- **Blue:** fits only one way.
- Resistors, capacitors, fuses, L1 and the surge clamps (D1, D5 to D8, D11, D13, D15, D16) have no direction.

### Before the unit goes back on

A wrong 5 V can destroy the unit. After **any** repair:

1. Look for solder bridges with a magnifier.
2. Repeat the [resistance table](#resistance-no-power-no-unit-no-harness).
3. Repeat the [voltages without a unit](#voltage-12-v-on-da-15-pin-5).
4. Do the [5 V test with the resistors](#5-v-under-load-without-a-unit). Leave the unit off if M-Bus 28 is outside 4.85 to 5.12 V.
   After work on F2, D11 or D12, repeat it on pin 11.
5. Fit the unit and check bus voltage, both ignitions, both tach signals, dimmer and alert output.

With the bench instruments for it, run the [board test](../../tools/revb_board.md) instead of step 5.

### Finding a short

If a point in the resistance table reads near 0, several parts can be the cause. Let the short show itself:

1. Unit and harness off, no 12 V.
2. Put **1 V at most** on the shorted point, minus on ground. Start at 0.1 A and raise the current limit slowly, up to 1 A.
3. Feel for the part that gets warm, or use a thermal camera. A drop of isopropyl alcohol dries first on the warm part.
4. Remove that part and measure again.

On the 5 V, lift R17 first: that halves the number of parts.

### Other parts than in the parts list

The [parts list](../assembly/IGN-MC_adapter_revB_BOM.csv) has the exact numbers. If one isn't available, this must match:

| Part | Must match |
|---|---|
| Resistors | same value and size, 1 % |
| C1 | 10 µF, 50 V, X5R or X7R, 1206 |
| C5, C6 / C7 | 22 µF, 25 V, 1206 / 10 µF, 25 V, 0805 |
| Other capacitors | same value and size, X7R or X5R, at least 50 V for C2 |
| C23, C24 | 1 nF **C0G**, the same type on both sides |
| F1, F2 | resettable, 1.1 A hold, at least 33 V, 1812 |
| D1, D11 | SMBJ18**CA**, any maker. CA means two-way |
| D2, D12 | Schottky, at least 60 V and 3 A, SMA |
| D5 to D8 | PESD15VL1BA: 15 V, two-way, SOD-323 |
| D13, D15, D16 | PESD24VL1BA: 24 V, two-way, SOD-323 |
| D17, D18 | 4.7 V zener, SOD-123, the same type on both sides |
| L1 | 10 µH, shielded, 4 x 4 mm, at least 1.6 A saturation. The part in the list has 3.5 A, which leaves more margin during a short on the 5 V |
| U8, U9 | 74LVC1G14 in the same package, the same maker on both sides |
| U7 | 74**AHCT**1G125. The plain AHC type may not switch on with 3.3 V |
| U1, U2, U3, U6, Q1, Q2 | exact part. Similar numbers can behave differently |

### When to stop

Replace the board instead of repairing it if:

- pads are torn off under U6 or U1
- the board is burnt or traces have melted
- the board is cracked or was bent hard
- it fails step 4 of the checks above and you can't find the reason

If the same part fails twice, look for the cause in the aircraft: a relay without a flyback diode, swapped wires or a surge.
