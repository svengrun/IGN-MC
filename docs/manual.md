---
title: "IGN-MC User Manual"
subtitle: "Ignition Monitor & Configurator for P-Mag / E-Mag ignitions"
---

<!--
How to edit this manual, its drawings and pictures: docs/README.md.
The dashes under a table header set the column widths in the PDF.
-->

# 1. Overview and safety

> **WARNING: not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by the maker of the ignitions.
> It does not replace the instruments and checks your aircraft requires.
> Use it at your own risk.

## 1.1 What IGN-MC does

IGN-MC is a cockpit display and setup tool for one or two P-Mag / E-Mag
ignitions. It connects to their serial ports and tach outputs.

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_emag.png" alt="E-Mag page" width="320"><br>E-Mag page: live data from both ignitions</td>
<td width="50%" valign="top"><img src="img/screen_config.png" alt="Config page" width="320"><br>Config page: the settings of both ignitions</td>
</tr>
</table>

- **Live data:** rpm, target advance, supply voltage and coil bars of each ignition.
- **Timing divergence (TD):** how far the two ignitions' timing differs. More than
  6° for 2 seconds shows a red **CHECK IGNITION**.
- **Settings:** shows the settings of both ignitions and warns when one isn't set as it
  should be. You change them on the unit's web page, with the engine stopped.
- **Timing presets** (optional): switch between up to three timing sets on the unit, also
  in flight.
- **Logging:** everything goes to the SD card, once you switch that on.

## 1.2 Words used in this manual

Two labels mark what matters for safety:

- **WARNING:** ignoring it can put the engine, the aircraft or you at risk.
- **CAUTION:** ignoring it can damage the unit or lose its settings.

| Word | Meaning |
|-----|--------------------|
| **TD** | Timing divergence: the difference between the left and right ignition's timing, in crank degrees |
| **BASE** | The one set of settings both ignitions should have. The unit keeps it and compares the ignitions with it ([5.3](#53-base-the-settings-both-ignitions-should-have)) |
| **Preset** | A second or third timing set you can switch to, also in flight ([5.6](#56-timing-presets)) |
| **Target advance** | The timing the ignition is aiming for now, in degrees before top dead centre (BTDC) |
| **ADV shift** | Moves the ignition's whole timing table earlier or later |
| **Max ADV** | The most advance the ignition will ever use |
| **PPR** | Tach pulses per revolution |
| **Write / store** | *Write* sends values to an ignition. *Store* makes it keep them after a power-off |

## 1.3 Safety rules built in

- **Engine lock.** Above 50 rpm (either tach, or either ignition's data) the Config, Setup
  and Wi-Fi pages are blocked. Settings can't be stored in the ignitions and firmware can't
  be installed.
- **One exception:** timing presets, if you set them up and allow them. They change max ADV
  and ADV shift in the ignitions' memory only, never what is stored.
- **Settings change only with the Config page open on the unit itself.** The web page
  can't open it.
- **Every value is read back** before it is stored in an ignition.
- **Nothing is sent to the ignitions during the startup check.** The transmitters are switched
  off in hardware until then.

**Without tach wires** the unit has only the ignitions' data to notice a running engine. That
data arrives only on the E-Mag and Timing pages, so an engine started while another page is
open isn't noticed. Set such a unit to the RPM source *Ignition data*
([7.4](#74-rpm-source)), again after a factory reset too.

> **WARNING:** Change settings, update the firmware and reset the unit only on the ground, with
> the engine stopped.

# 2. Quick start

For a unit that is assembled and has its firmware. Building it and the first
firmware install are in the assembly guide (`IGN-MC-assembly.pdf` in each release).

> **WARNING:** Read [5.2](#52-choosing-the-timing) before the first flight. The factory timing
> settings of the P-Mags are too aggressive for most engines.

Only one ignition, or no tach wires? Set that on the web page before step 5
([7.3](#73-configuration)).

1. **Wire the unit** ([3.4](#34-wiring)). Ground comes only from the P-Mags, and the
   +12 V needs its own 1 A fuse.
2. **Time the P-Mags to TDC** if that isn't done yet
   ([3.6](#36-timing-the-p-mags-to-tdc)).
3. **Switch on, engine stopped.** The unit opens the **Config** page. Wait until both columns
   show values, up to 45 seconds.
4. **Check the timing settings** ([5.2](#52-choosing-the-timing)). To change them, use the web
   page ([5.4](#54-changing-settings)).
5. **Store BASE.** If both sides are set as you want, tap **Store as BASE** in the blue
   banner, twice.
6. **Switch on logging.** Swipe to **Setup** and tick **Log to SD card**. It is off on a
   new unit.
7. **Do a mag check on the first engine run.** It shows whether left and right are wired
   correctly ([3.7](#37-checking-left-and-right)).

# 3. Installation

## 3.1 The unit and its adapter board

IGN-MC is an M5Stack unit (a small computer with a touch screen) on an adapter board. The board
has the DA-15 connector, the two serial ports, the tach inputs and the power supply. The
M5Stack's battery is removed, so the unit runs only on aircraft or USB power.

**Four M5Stack units** are supported. The differences:

| | [Core2 v1.3](https://docs.m5stack.com/en/core/Core2_v1.3) | [CoreS3](https://docs.m5stack.com/en/core/CoreS3) | [CoreS3 Lite](https://docs.m5stack.com/en/core/CoreS3-Lite) | [CoreS3 SE](https://docs.m5stack.com/en/core/CoreS3-SE) |
|--------|--------|--------|--------|--------|
| Touch buttons below the screen | Yes, red dots | No, swipe | No, swipe | Yes, < O > marks |
| Automatic brightness | – | Yes | Yes | – |
| Vibration logging | – | Yes | Yes | – |
| Firmware file | `ign-mc-…` | `ign-mc-cores3-…` | as CoreS3 | as CoreS3 |
| Battery, removed in assembly | Inside | In the base plate | Inside | None |

"CoreS3" in this manual means all three CoreS3 types unless it says otherwise. The older Core2
v1.0 and v1.1 are not supported.

**Two adapter boards** exist, rev A and rev B. A rev A harness fits rev B unchanged. Rev B adds:

- a **discrete alert output** for a warning light,
- a **lighting bus** input: the screen follows the panel dimmer,
- a **backup power** input,
- tach inputs that load the tach line much less,
- a clean switch-off when the supply gets too low.

Parts of this manual for rev B only are marked **Adapter rev B**. The web page's header
shows which board the unit has.

## 3.2 Buttons and ports

![Buttons and ports](img/core2_buttons.svg)

| | Where | Use |
|-----|--------|------------|
| Power | Left side, upper part | Press: on. Hold for 6 s: off |
| USB-C | Left side, below the power button | Bench power, firmware install, USB log |
| microSD | Bottom, left of centre | Logs and firmware files. FAT16/32 or exFAT. Insert it with the gold contacts toward you, screen facing you |
| Reset (RST) | Bottom, near the right end | Press: restart. Settings are kept |
| Touch buttons | Below the screen (Core2, CoreS3 SE) | Left: Brightness. Middle: E-Mag. Right: Config |

## 3.3 DA-15 connector

![DA-15 pin-out](img/da15_pinout.svg)

| Pin | Signal | Direction |
|--|------------|---|
| 5 | +12 V aircraft power | in |
| 13 | Ground, from pin 1 of both P-Mags only | |
| 15 | RX left: serial data from the left ignition | in |
| 8 | TX left: serial data to the left ignition | out |
| 7 | Tach left | in |
| 6 | RX right: serial data from the right ignition | in |
| 14 | TX right: serial data to the right ignition | out |
| 4 | Tach right | in |
| 1 | Discrete alert output, switches to ground (**Adapter rev B**) | out |
| 2 | Lighting bus, 0–14 V (**Adapter rev B**) | in |
| 11 | Backup power, +12 V (**Adapter rev B**) | in |
| 3, 9, 10, 12 | Not connected (rev A: also 1, 2 and 11) | |

The drawing shows the unit's socket from the front. The solder side of the
mating plug looks the same, so you can wire the plug from it.

Note: this unit is pin-to-pin compatible with an EI Commander, making it an
easy drop-in replacement.

## 3.4 Wiring

> **CAUTION:** Connect the unit only to a 12 V aircraft system. It is not made for 24/28 V.

![Wiring overview](img/wiring.svg)

| P-Mag pin | Signal on the P-Mag | IGN-MC pin, left P-Mag | IGN-MC pin, right P-Mag |
|----|------|------|------|
| 1 | Ground | 13 | 13 |
| 2 | RX (serial in) | 8 (TX left) | 14 (TX right) |
| 3 | TX (serial out) | 15 (RX left) | 6 (RX right) |
| 6 | Tach | 7 | 4 |

**Every installation:**

- **Ground comes only from the P-Mags.** Wire pin 1 of both to IGN-MC pin 13. Don't
  connect pin 13 to the aircraft ground or anywhere else. Nothing on the unit is isolated:
  power, serial and tach share this ground.
- **The serial lines cross over:** the P-Mag's RX goes to IGN-MC's TX, and its TX to
  IGN-MC's RX.
- **Protect the +12 V (pin 5) with a 1 A fuse or circuit breaker.**

**Variations:**

- **Only one P-Mag or E-Mag:** wire it as left or right and leave the other side's pins open.
  Then set **P-Mags / E-Mags fitted** on the web page ([7.3](#73-configuration)).
- **No tach wires:** pins 7 and 4 can stay open. Set the RPM source to *Ignition data*
  ([7.4](#74-rpm-source)). There is no TD then.

**Engine monitor on the same tach line (Adapter rev A).** IGN-MC rev A loads the P-Mag's tach
output with about 5 mA. If the engine monitor's rpm drops out or reads low since IGN-MC is
installed, usually at idle:

1. Fit a **470 Ω resistor** in each tach wire to IGN-MC (pins 7 and 4). Put it after the split
   to the engine monitor.
2. If IGN-MC still misses pulses at idle, set the RPM source to *Hybrid*
   ([7.4](#74-rpm-source)).
3. If the engine monitor still does, see [Appendix C](#appendix-c-tach-booster-adapter-rev-a).

Don't use more than 470 Ω: with 1 kΩ, IGN-MC itself missed pulses below about 1300 rpm.
At least one Dynon installation needed the resistors; a Garmin one didn't.

**Adapter rev B** needs no resistor: remove it when you change from rev A. Its inputs draw about
0.2 mA and switch on above about 4.1 V and off below about 2.9 V.

### Adapter rev B: discrete alert output, pin 1

A switch to ground for a warning light, or for an EFIS or engine monitor input that counts
"connected to ground" as active. It is on while the screen shows **CHECK IGNITION**, and if you
choose so also while the E-Mag page shows a red tag ([7.3](#73-configuration)).
It is off while the unit starts or has no power.

- Wire it: aircraft bus → fuse → LED with its resistor → pin 1. Up to 0.5 A.
- An LED is best. A filament lamp's switch-on current can trip the current limit. A relay needs a
  diode across its coil.
- **EFIS input:** set it to **active low**. Pin 1 is connected to ground during an alert and open otherwise.
- Check the light with **Test 5 s** on the web page, engine running or not.

### Adapter rev B: lighting bus, pin 2

The output of the panel lighting dimmer. It must be a steady voltage on the positive side:
0 V with the lights off, up to about 14 V at full brightness. Dimmers that pulse (PWM) or switch
the ground side don't work. The input draws about 0.12 mA. Calibrate it on the web page after
wiring ([7.5](#75-lighting-bus-calibration-adapter-rev-b)).

### Adapter rev B: backup power, pin 11

A second +12 V source through its own **1 A fuse or circuit breaker**, for example a backup
avionics bus with its own battery. A source that drops with the main battery during the
engine start doesn't help. Leave the pin open if you have none.

## 3.5 Power

| | |
|----|--------------|
| Input | 7–18 V, for 12 V aircraft systems. **Not for 24/28 V systems** |
| Protection | Reverse polarity up to −40 V. Above about 20 V a protection diode conducts and a self-resetting fuse trips |
| Backup input (**Adapter rev B**) | The input with the higher voltage powers the unit. If one drops, the other takes over without a restart |
| USB-C | Can be connected together with aircraft power, and can serve as backup power |

The unit switches on by itself when power comes, and off when all power is gone.

**Low voltage during the engine start:**

- **Adapter rev A:** if a weak battery drops to about 4–5 V and recovers, the unit can switch
  itself off and stay off. **Press the power button once.** Smaller dips don't matter, and after
  deeper ones the unit restarts by itself.
- **Adapter rev B:** the unit switches off below about 6.5 V and restarts above
  about 7.1 V. It never stays off. A good backup input keeps it running throughout.

After any of these the settings are kept, and logging goes on in a new file.

## 3.6 Timing the P-Mags to TDC

Follow the procedure in the P-Mag manual, but **pause IGN-MC first**. A P-Mag leaves its
setup mode as soon as IGN-MC talks to it, and then TDC can't be set.

1. Switch the unit on.
2. Touch the screen while it says "Touch to pause startup". It shows **Startup paused** and
   sends nothing.
3. Time both ignitions.
4. Touch the screen again to go on.

## 3.7 Checking left and right

Do this once after the installation, and after any work on the wiring. With the
engine running at your mag check rpm, on the E-Mag page:

1. Switch the **left** ignition off (key on R).
2. Look at the TD line and its bar:

| You see | It means |
|--------|------------|
| **TD  LEFT OFF**, and the bar grows to the **left** | Left and right are wired correctly |
| **TD  LEFT OFF**, but the bar grows to the **right** | The two tach wires (pins 7 and 4) are probably swapped |
| **TD  RIGHT OFF** | The serial wires are swapped: pins 15 and 8 belong to the left ignition, 6 and 14 to the right |

3. Switch the left ignition on again.
4. Repeat with the **right** ignition: everything is mirrored.

This works because a switched-off P-Mag's tach pulses come about 15–18° early, as seen on
two aircraft. There is no bar without tach wires, or below the set rpm with the RPM
source *Hybrid*.

# 4. In flight

## 4.1 From power-on to shutdown

| Phase | What you see | What to do |
|----|----------|----------|
| Power on | "Checking tach…" for 1.5 s, then the **Config** page. `--` until an ignition answers, up to 45 s | Wait until both columns show values. No banner then means both ignitions are on BASE ([5.3](#53-base-the-settings-both-ignitions-should-have)) |
| Engine start | The unit changes to the **E-Mag** page by itself | Dark screen after the start? Press the power button once (Adapter rev A) |
| Run-up | Coil bars, and the TD from 450 rpm | Compare the coil bars with your earlier run-ups ([4.6](#46-coil-bars)) |
| Mag check | Yellow **OFF** for the side that is off, and **TD  LEFT OFF** or **RIGHT OFF** | Both sides back on: the tags go and the TD returns to its usual value |
| Cruise | Above 2000 rpm larger values without coil bars | Watch the TD: green is normal |
| Shutdown | "TD  no tach signal" | Switch the power off when you like: the log loses about the last second at most |

**Unit switched on with the engine already running?** Timing, max RPM and tach PPR are compared with
BASE all the same, on the E-Mag page ([4.4](#44-e-mag-page-live-data)). With the RPM source *Ignition data* the unit always
starts there.

**If CHECK IGNITION shows:** the two ignitions' timing has differed by more than 6° for 2 seconds.
Follow your aircraft's procedures for an ignition problem. The E-Mag page helps to see
which side it is. Look for **OFF** or `--` on one side, a coil bar in the red, or a red tag.

## 4.2 Startup

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_boot.png" alt="Startup screen" width="320"><br>Checking the tach</td>
<td width="50%" valign="top"><img src="img/screen_boot_paused.png" alt="Startup paused" width="320"><br>Paused by a touch</td>
</tr>
</table>

The unit always waits 1.5 seconds. If a tach then reads more than 50 rpm it opens the
E-Mag page, otherwise the Config page. One exception: if the unit restarted in the middle of a
timing switch with the engine running, it opens the Timing page ([4.7](#47-timing-page-switching-presets)).

**Touch the screen during this time to pause.** While paused, the unit sends nothing
to the ignitions. Touch again to go on. The paused screen also offers
**Start other firmware** ([8.3](#83-going-back-to-the-previous-version)).

**Slow ignitions:** after power-up a P-Mag usually answers within 10–15 seconds, sometimes only
after 45. The unit asks again every 3 seconds.

## 4.3 Moving between the pages

Swipe left or right, or use the touch buttons below the screen (Core2, CoreS3 SE). The dots at
the bottom show which page is open.

| Page | Touch button | Available |
|----|------|---------|
| Brightness | Left | Always |
| E-Mag | Middle | Always |
| Timing | Right, with the engine running | With timing presets, or to get back to BASE |
| Config | Right | Engine stopped |
| Setup | – | Engine stopped |
| Wi-Fi | – | Engine stopped |

A click confirms a touch. A low tone means that it can't be used now.

## 4.4 E-Mag page: live data

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_emag.png" alt="E-Mag page with coil bars" width="320"><br>Up to 2000 rpm: with coil bars</td>
<td width="50%" valign="top"><img src="img/screen_emag_large.png" alt="E-Mag page above 2000 rpm" width="320"><br>Above 2000 rpm: larger values</td>
</tr>
</table>

| Value | Meaning |
|----|----------------|
| L ADV / R ADV | Target advance of the left and right ignition, in degrees |
| RPM | From the tach inputs, in steps of 10. Can come from the ignitions' data instead ([7.4](#74-rpm-source)) |
| V | The ignition's supply voltage, as it reports it |
| `--` | No data from that ignition for 3 seconds |
| **OFF** (yellow) | The ignition reports that it is switched off. Its coil bars are then empty |
| `--` (yellow) across empty coil bars | The ignition has stopped updating its coil values ([4.6](#46-coil-bars)) |

> **WARNING:** Don't take off with a red **Max RPM** tag. An ignition with its max RPM set too low
> stops firing at high rpm. Stop the engine and check the Config page.

**A tag between the two advance values** tells how the ignitions are set:

| Tag | Meaning |
|-----|---------------|
| None | Nothing wrong was found. Right after power-on, or without a BASE, the settings haven't been compared yet |
| A preset's name | Both ignitions run that timing preset |
| Switching | A switch to another timing set is running |
| Red **L/R differ** | One ignition runs a preset and the other doesn't, or they run different presets: a switch didn't finish |
| Red **Timing** | Max ADV or ADV shift of an ignition isn't as in BASE, nor as in a preset |
| Red **Max RPM** | An ignition has another max RPM than BASE. Don't take off: see the warning above |
| Red **Tach PPR** | An ignition sends another number of tach pulses. The unit's tach rpm and TD can be wrong |
| Red **Not stored** | The last write of BASE wasn't finished |
| Red **Not read** | An ignition hasn't been read since BASE was stored, or it doesn't answer and may still run a preset |
| Red **Not on BASE** | Another setting was found wrong earlier. The unit is still reading which |

If several are wrong, the tag names them all, for example **Timing+RPM**.

**When this is compared:** only with a BASE stored. Once this page starts to get data, the unit reads
timing, max RPM and tach PPR of each ignition once. It reads them again when an ignition's data comes
back after a gap. That ignition's values stand still for 1 to 2 seconds meanwhile, longer if an
answer is lost. A change made by another device while the data keeps coming shows only at the next
comparison. Start delay
and LED mode don't matter while the engine runs: they are compared on the Config page only.

**A red tag with ">" can be tapped,** also on the advance values below it. It opens the page where you
can put it right: the Timing page with the engine running, the Config page with the engine stopped.
Without ">" there is nothing to do about it until the engine is stopped.

**About the volts:** at low rpm the ignition runs from the aircraft bus. At higher rpm it runs from
its own generator, and the reading rises to about 15–19 V. Somewhere between about 2000 and 2600 rpm it can
suddenly drop to 7–10 V. That comes from the ignition and doesn't mean its supply has
failed.

The coil bars come back below 1600 rpm. The web page can keep them at every rpm, or hide the
voltage row ([7.3](#73-configuration)).

## 4.5 TD: timing divergence

The bottom line shows how far the left and right timing differ, as a number and a bar. The
bar grows toward the side whose pulses come earlier ("leads"). Full scale is ±10°, the red
ticks mark ±6°.

| Display | Meaning |
|--------|------------|
| ![](img/td_ok.png) | **Green:** less than 4° apart. Here the left leads by 1.5° |
| ![](img/td_warn.png) | **Yellow:** 4–6° apart |
| ![](img/td_alarm.png) | **CHECK IGNITION:** more than 6° for 2 seconds. Goes again below 4° |
| ![](img/td_low.png) | **Grey:** the TD works from 450 rpm |
| ![](img/td_lowrpm.png) | **Grey:** below the set rpm with the RPM source *Hybrid* |
| ![](img/td_nosignal.png) | **Grey:** no tach pulses, engine stopped |
| ![](img/td_lost.png) | **Red:** one tach has no pulses while the other runs. Check that tach wire |
| ![](img/td_differ.png) | **Red:** the two tachs read more than 10 % apart, so nothing can be compared |

"TD  settling" shows for a second before the first reading.

**Mag check.** The tach pulses of a switched-off ignition come about 15–18° earlier
than those of the running one. The bar swings that far to its side. The ignition also reports
that it is off, and the line then reads **TD  LEFT OFF**, **RIGHT OFF** or **BOTH OFF**. It is
yellow, and red above 2100 rpm. **CHECK IGNITION** is held back until the reading is under 4° again, at most
5 seconds after the side is back on. If that report doesn't arrive, **CHECK
IGNITION** can show during a mag check.

There is no TD, and so no CHECK IGNITION, with only one ignition fitted or with the RPM
source *Ignition data*.

## 4.6 Coil bars

Each bar shows how much current one coil discharges when it fires. A shorted wire reads high; an
open one (broken or unplugged) reads low.

![Coil bar mapping](img/coil_map.svg)

**Use them for trends.** Compare at the same rpm each time, for example in the run-up. A
bar outside the green band isn't necessarily a problem; a sudden change is.

**Empty bars with a yellow `--`** mean that the ignition has stopped updating its coil values. It
has repeated exactly the same ones for about 30 seconds with the engine running. Some P-Mags do this
after a mag check, until the engine is shut down. The bars then say nothing about the coils on
that side. They come back as soon as a value changes. Why it happens isn't known.

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/coil_normal.png" alt="All coils normal" width="320"><br>Normal: all in the green. They are rarely exactly the same height</td>
<td width="50%" valign="top"><img src="img/coil_l12_open.png" alt="Left ignition cylinders 1 and 2 open" width="320"><br>Left, cylinders 1 & 2 very low: open circuit</td>
</tr>
</table>

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/coil_r34_short.png" alt="Right ignition cylinders 3 and 4 high" width="320"><br>Right, cylinders 3 & 4 very high: possible short</td>
<td width="50%" valign="top"><img src="img/coil_l34_yellow.png" alt="Left ignition cylinders 3 and 4 yellow" width="320"><br>Left, cylinders 3 & 4 a little low: normal if it always reads so, worth checking if it is new</td>
</tr>
</table>

The readings are only meaningful at lower rpm. Above 2000 rpm a side's bars turn grey, or
hide when both sides are above it.

## 4.7 Timing page: switching presets

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_timing.png" alt="Timing page, LEAN running" width="320"><br>LEAN runs on both sides</td>
<td width="50%" valign="top"><img src="img/screen_timing_failed.png" alt="Timing page after a failed switch" width="320"><br>The right ignition didn't take it</td>
</tr>
</table>

Only there with timing presets set up and allowed ([5.6](#56-timing-presets)). With the engine
running the right touch button opens it, or swipe right of the E-Mag page. Each button shows a
set with its max ADV / ADV shift. The one that runs is filled with its colour.

- **To switch:** tap a set, then tap again within 3 seconds ("Sure?"). It takes 3 to 6 seconds:
  the left ignition first, then the right.
- **Back to BASE:** the same, and always possible.
- **Preset buttons grey:** an ignition sends no data, or its timing isn't read yet. The TD line
  says why. An ignition switch that is off doesn't matter, as long as the ignition has power.
- **If a side didn't take it,** LEFT / RIGHT turn red and name what each side runs. Tap BASE
  (**Go back**) twice, or try the preset again.
- **If the unit restarts during a switch,** the switch stays unfinished: one ignition may run the
  preset and the other BASE. The unit then starts on this page. Wait until it has read both
  sides (a few seconds), then tap BASE twice. It changes nothing by itself.

The TD alarm is held back during a switch and for at most 5 seconds after it. Nothing is stored:
when the ignitions lose power, they go back to what they have stored.

Without presets this page appears only if an ignition's timing isn't BASE, and offers
only the way back.

# 5. Ignition settings

## 5.1 What each setting does

| Setting | What it does |
|----|----------------|
| **ADV shift** | Moves the whole firing table (above low idle) up or down, in steps of 1.4° |
| **Max ADV** | Caps the advance: the ignition never fires earlier than this |
| **Max RPM** | Overspeed protection, for example if the prop comes off: above it the ignition stops firing. Default about 3200 rpm |
| **Start delay** | Revolutions the ignition waits before it fires. Default 0 |
| **Tach PPR** | Tach pulses per revolution. Default 2. The unit adjusts its tach inputs to it |
| **LED mode** | What the ignition's LED shows, normally "Sens". Can't be edited, but it is part of BASE: writing BASE to an ignition with another LED mode changes it |

The Config page also shows the **prop angle**, the propeller's position. It is red when the two
sides are more than 2° apart.

## 5.2 Choosing the timing

> **WARNING:** Check ADV shift and max ADV before the first flight. Most Lycoming engines specify
> 20° or 25° BTDC magneto timing. The P-Mag's factory settings give 7–12° more at full power.

**With IGN-MC connected, a P-Mag runs on its curve B.** A P-Mag has two timing curves. Curve A is
fixed and needs a jumper between P-Mag pins 2 and 3; IGN-MC's serial lines use those
pins. Curve B is the one that can be set. Both follow the same table for rpm and
manifold pressure, and curve B adds its own ADV shift and max ADV.

**The factory curve B is aggressive.** Owners read these values from their P-Mags:

| Factory curve B | |
|------|------------|
| ADV shift | +4.2° |
| Max ADV | 40.6° |
| Advance at full power | About 32° BTDC |
| Advance at lower power | Up to 40.6° BTDC |

**For most engines, adjusting ADV shift and max ADV is strongly recommended.** Start from
the timing your engine manufacturer specifies and stay conservative. Change it in small steps and
watch the CHTs.

Examples used by owners. They are not recommendations for your engine; use them at your own
risk:

| Engine | ADV shift | Max ADV |
|----------|------|-----|
| IO-390 and other angle-valve engines, 20° BTDC on the data plate | −7.0° or −4.2° | 28.0° |
| IO-360 and other engines, 25° BTDC on the data plate | −1.4° | 33.6° |

**P-Mags timed past TDC.** Timed to TDC, the values shown are real degrees BTDC. Some
owners time them a few degrees past TDC instead, for example for a light composite prop. The
real advance is then that much less than shown. Timed 3° past TDC, a max ADV of 35.0° fires at most
32° BTDC.

## 5.3 BASE: the settings both ignitions should have

BASE is one set of all six settings, kept on the unit. Whenever the Config page is open, the unit
compares both ignitions with it. If everything matches, the page shows nothing special.

> **WARNING:** Don't tap **Write BASE** on a unit that was moved to another aircraft. It would write
> the old aircraft's settings. First follow "After moving the unit to another aircraft" at the end of
> this section.

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_config_nobase.png" alt="Config page, no BASE stored" width="320"><br>New unit: no BASE stored yet</td>
<td width="50%" valign="top"><img src="img/screen_config_banner.png" alt="Config page, left not on BASE" width="320"><br>Left max ADV isn't as BASE</td>
</tr>
</table>

**Storing BASE the first time.** This writes nothing to the ignitions.

- **Both sides the same:** tap **Store as BASE** on the unit, twice.
- **The sides differ:** on the web page, choose the side that is set correctly (**Use left as
  BASE** or **Use right as BASE**). Then write BASE to the other one.

**When something is wrong,** a banner says so. Its button takes two taps within 3
seconds.

| Banner | Meaning | Button |
|------|----------|-------|
| Blue: **No BASE stored** | New unit, or after a factory reset | **Store as BASE** |
| Red: **Left not on BASE** | That ignition has other settings. A red box shows what differs and the BASE value; the banner names settings without a row here | **Write BASE** |
| Red: **Left: not stored** | The last write wasn't finished: the ignition may lose the values at its next power-off | **Write BASE** |
| Yellow: **Running CLIMB** | The ignitions run that timing preset | **Back to BASE** (nothing is stored) |
| Red: **Sides differ** | The ignitions run different sets | **Back to BASE** |
| Red: **Write failed**, **Not back on BASE**, **Not done** | The last tap didn't work; the second line says why | Try again |

Nothing is blocked if you start the engine anyway. The E-Mag page then shows a red tag if the
timing, max RPM or tach PPR is wrong. Start delay, PPR, LED mode and the ignitions' firmware version are only on the web page.

**When settings change without IGN-MC:**

| What happened | What to do |
|-------|------------|
| Changed on purpose with another tool | Web page: **Use left as BASE** (or right), then write BASE to the other side |
| A P-Mag was replaced or serviced | **Write BASE** |
| An ignition was removed or added | Set **P-Mags / E-Mags fitted** ([7.3](#73-configuration)) |
| Firmware updated from a version without BASE | **Store as BASE** once |

**After moving the unit to another aircraft:**

1. On the web page, take this aircraft's values with **Use left as BASE** (or right).
2. Change or remove the old timing presets.
3. If the unit still reports an unfinished write, tap **Write BASE** now.

## 5.4 Changing settings

The ignitions need power; the ignition switches can stay off.

1. Stop the engine.
2. Open the **Config** page on the unit.
3. Open the web page ([7.1](#71-opening-it)). The Settings card then says "The device shows its Config
   page: settings can be changed."
4. Change the values in the **BASE** column.
5. Tap **Save and write BASE** and confirm.
6. Wait for **Written and read back**.
7. The first time, also check that the values were stored ([5.5](#55-checking-that-they-were-stored)).

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/web_settings.png" alt="Web page: settings, all as BASE" width="400"><br>Everything as BASE</td>
<td width="50%" valign="top"><img src="img/web_not_base.png" alt="Web page: left max ADV not as BASE" width="400"><br>Left max ADV isn't as BASE</td>
</tr>
</table>

**What happens in between:** the unit stores the new BASE, then writes the left and
right ignition one after the other. Every value is read back, and sent up to three times if
needed. Only when all six match does the ignition get the command to store them, and it has to
confirm that.

> **WARNING:** If a write stops, tap **Write BASE** before you fly. Values that were sent but not
> stored are lost at the ignition's next power-off.

**If a write stops,** the message says what was stored, for example "left stored, right not
stored". The unit remembers it, also after a restart, and offers **Write BASE** until it is done.

**An ignition that doesn't answer** isn't written. The web page says so before you confirm,
and it can be written later.

If one ignition isn't on BASE, the web page shows the same as the unit's banner. **Write BASE to
left** puts it right; **Use left as BASE** takes its values as the new BASE instead.

## 5.5 Checking that they were stored

The Config page shows what an ignition runs now, not what it has stored. Only a power-off
shows that:

1. Open the Config page.
2. Cut the power of both P-Mags with the breaker or power switch. Both sides must show `--`.
3. Switch the power on again.
4. Wait until both sides show values (up to 45 seconds), then another 15 seconds.
5. Look for a banner. If there is none, the settings were stored.

**The ignition switch isn't enough:** a P-Mag that is only switched off keeps its values.

## 5.6 Timing presets

Optional: one or two more timing sets next to BASE, for example SAFE and LEAN. You can
switch to them on the unit in flight ([4.7](#47-timing-page-switching-presets)). A preset has its own
max ADV and ADV shift, at most 5.6° from BASE each, and is the same for both ignitions.

**A preset is temporary.** Switching to one changes only the P-Mags' working memory; nothing is
stored permanently. After a power cycle, the P-Mags run their stored settings again, normally
BASE. The ignition switch alone isn't a power cycle: the P-Mags need to lose their power.

> **WARNING:** Use only presets that are safe for your engine, including a go-around at full power.
> If the unit fails, the P-Mags stay on the preset until they lose power.

![Web page: timing presets](img/web_presets.png)

To set them up, with BASE stored and the Config page open on the unit:

1. On the web page, tick **Use**.
2. Give the preset a name: up to 8 letters, digits, spaces and hyphens.
3. Pick its values and a button colour.
4. Tick **Allow switching on the device**.
5. Tap **Save**.

You can try a preset on the ground first: the Timing page works with the engine stopped too.

**Good to know:**

- The web page can't switch presets, only the unit can.
- Once presets are stored, they can only be changed while both ignitions answer and run BASE.
- If you change BASE later, a preset that is then too far from it or equal to it can't be used. The
  card says so: change its values and save again.

# 6. The other pages on the unit

## 6.1 Brightness

<table class="triple">
<tr>
<td width="33%" valign="top"><img src="img/screen_brightness.png" alt="Brightness page" width="260"><br>Core2</td>
<td width="33%" valign="top"><img src="img/screen_brightness_auto.png" alt="Brightness page on the CoreS3, Auto" width="260"><br>CoreS3 in Auto</td>
<td width="33%" valign="top"><img src="img/screen_brightness_bus.png" alt="Brightness page, lighting bus in control" width="260"><br>Lighting bus in control (Adapter rev B)</td>
</tr>
</table>

Drag the knob, or tap **−** / **+**. The screen never goes darker than the **lowest
brightness**, 15 % on a new unit (the small mark on the slider). You can change that on the web page
([7.3](#73-configuration)).

**Auto (CoreS3 and CoreS3 Lite):** the screen follows the light in the cockpit. The slider
then sets an **offset**, from −50 to +50, that keeps the screen brighter or darker than
the automatic level. An offset of +10 is about twice as bright, −10 about half. The light sensor is in the
bezel below the screen; keep it uncovered.

**Hold while hand is near** (on by default): when you reach for the screen, your hand's shadow
doesn't dim it. In very strong sun the sensor may not notice a hand.

More about the brightness levels: [Appendix B](#appendix-b-screen-brightness-in-numbers).

### Adapter rev B: lighting bus

> **WARNING:** At night, use Auto if your unit has it. On Manual the screen may turn very bright when
> the lighting bus loses its power.

Wired, calibrated and switched on ([7.5](#75-lighting-bus-calibration-adapter-rev-b)), the panel
dimmer sets the brightness, and an amber **LIGHTING BUS** label shows. The slider then
shifts the whole dimmer curve brighter or darker.

Below the dimmest calibrated position the lighting bus lets go, and the screen goes back to
Manual or Auto, whichever is chosen here. So the screen never stays dark in daylight,
with a broken wire or with a dead lighting bus. Manual, Auto and the lighting bus each keep
their own setting.

The lighting bus can also lose its power, for example with the main power switched off and the unit
running on backup power. The screen then keeps its brightness for about 1 second and goes to
Manual or Auto.

## 6.2 Setup

![Setup page](img/screen_setup.png)

- **Firmware:** the firmware files on the SD card, newest first. Pick one with the arrows, then
  **Install selected** ([8](#8-firmware-update)). "Running" is the version installed.
- **Log to SD card:** one log file per power-on. **Off on a new unit and after a factory
  reset:** tick it once. The file name shows in green, a problem in red.
- **Log to USB serial:** the same log over the USB cable (115200 baud).
- **Touch sound:** the click and the low tone.

You can insert or remove the card while this page is open.

## 6.3 Wi-Fi

![Wi-Fi page](img/screen_wifi.png)

| Mode | |
|---|----------------|
| **Off** | On a new unit |
| **AP** | The unit makes its own network, IGN-MC-XXXX. Join it with the QR code or the password shown |
| **Client** | The unit joins your network. Enter that network on the web page first, in AP mode |

- **Address:** the web page is at the address shown, and on most devices at `ign-mc.local`.
- **New** makes a new password for the unit's own network. Tap it twice. Do this if
  the password got out, and once on a unit set up before 2026-11-26.
- **Forget** deletes the saved client network. Tap it twice, in AP or Off mode.

Wi-Fi stays on with the engine running.

# 7. Web page

## 7.1 Opening it

1. On the unit, swipe to **Wi-Fi**.
2. Tap **AP**.
3. Join the unit's network with your phone, tablet or computer. Scan the QR code, or type
   the password.
4. Open the address shown on the unit in a browser, for example `192.168.4.1`.

It needs no internet connection.

**Security.** The web page has no password, so use Client mode only on a network you trust, and
switch Wi-Fi off when you don't need it. Anyone who can open the page can read the live log and
change the display options at any time. With the engine stopped they can also download logs and
change the Wi-Fi network. But:

- ignition settings and presets change only while the unit shows its Config page;
- firmware and a factory reset need a tap on the unit itself.

## 7.2 What is on it

| Card | What it is for |
|----|----------------|
| **Settings** | BASE and what both ignitions run. Red = not as BASE ([5.4](#54-changing-settings)) |
| **Timing presets** | Set up to two presets ([5.6](#56-timing-presets)) |
| **Firmware** | Update the unit ([8](#8-firmware-update)) |
| **Power** | Aircraft bus, the unit's 5 V supply and its chip temperature |
| **Vibration** | CoreS3 and CoreS3 Lite, see below |
| **Log** | The live log, with filters and search |
| **Log files** | Download the log files from the SD card ([9.1](#91-recording-and-downloading)) |
| **Wi-Fi client** | The network for Client mode |
| **Lighting bus** | **Adapter rev B:** calibrate the panel dimmer ([7.5](#75-lighting-bus-calibration-adapter-rev-b)) |
| **Configuration** | Options of the unit ([7.3](#73-configuration)) |

The settings are read only while the unit shows its Config page. On other pages they read `--`;
ADV shift and max ADV stay as last known.

**Vibration** shows the last second in g RMS: the total, and the parts at crank speed (1x) and at
twice crank speed (2x). 1x is prop and crank balance, 2x is firing. Both need a steady engine above
300 rpm. The numbers depend on how the unit is mounted. Compare them only with your own earlier
readings, for example before and after balancing the prop.

**Log:** the coloured buttons hide or show types of lines, and the search field shows only lines
with that text. **Download** saves the lines the page has received so far, whatever is hidden. The
complete log is the file on the SD card.

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/web_power_vibration.png" alt="Web page: power and vibration" width="400"><br>Power and vibration</td>
<td width="50%" valign="top"><img src="img/web_log.png" alt="Web page: log with line types and search" width="400"><br>Log with line types and search</td>
</tr>
</table>

**Wi-Fi client:** enter the network's name and password, then **Save and switch to client**. The
page loses its connection; open it again on that network. If the unit can't join, switch it back
to AP on its Wi-Fi page.

## 7.3 Configuration

**Save** stores the options. Most can also be changed with the engine running.

| Option | Choices (default first) |
|-----|----------------|
| **P-Mags / E-Mags fitted** | *Left and right*, *Left only*, *Right only*. The side not fitted is left alone and gives no warnings. There is no TD then. Engine stopped only |
| **Coil bars** | *Hide above 2000 rpm*, or *Show at all rpm* |
| **Voltage row** | *Always*, *Only below* an rpm you set, or *Never* |
| **RPM source** | *Tach pulses*, *Hybrid* or *Ignition data* ([7.4](#74-rpm-source)) |
| **Lowest brightness** | 15 %, or 5 to 50 % |
| **Discrete alert output** (**Adapter rev B**) | *TD alarm*: on with CHECK IGNITION. *TD alarm or not on BASE*: also on after 2 s of a red tag on the E-Mag page. On the Config page, also on with an ignition not on BASE. *Never (off)*. **Test 5 s** checks the light |

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/web_configuration_1.png" alt="Web page: Configuration, upper part" width="400"><br>Configuration card, upper part</td>
<td width="50%" valign="top"><img src="img/web_configuration_2.png" alt="Web page: Configuration, lower part" width="400"><br>Lower part, with an Adapter rev B</td>
</tr>
</table>

## 7.4 RPM source

| Source | For | What changes |
|----|--------|------------|
| **Tach pulses** | Most installations | Rpm and TD from the tach wires |
| **Hybrid** | A tach that drops pulses at idle | Below a set rpm (800 to 2500, 1400 on a new unit) the rpm comes from the ignitions' data and there is no TD. At and above it the tach and the TD work as usual. **Set it below your mag check rpm** |
| **Ignition data** | No tach wires | Rpm from the ignitions only, no TD. The unit starts on the E-Mag page |

<table class="pair">
<tr>
<td valign="top"><img src="img/screen_emag_notach.png" alt="E-Mag page without tach wires" width="320"><br>RPM source Ignition data: no TD line</td>
</tr>
</table>

With *Hybrid* the unit goes back to the ignitions' rpm 150 rpm below the set value.

With *Ignition data* the engine lock depends on the ignitions' data alone: read
"Without tach wires" in [1.3](#13-safety-rules-built-in). Open the Config page once before each
engine start, as BASE is compared there.

## 7.5 Lighting bus calibration (Adapter rev B)

Best done in the dark, with the panel lights on. The unit's screen follows the slider on the
web page, so judge the brightness on the unit.

1. Tap **Calibrate**.
2. Turn the dimmer to the dimmest position you still use. It must give at least 1.0 V.
3. Drag the slider until the unit's screen looks right.
4. Tap **Save off point**.
5. Turn the dimmer brighter and wait a moment.
6. Set the slider again.
7. Tap **Save point**.
8. Repeat steps 5 to 7 up to the brightest position, 2 to 10 points in all.
9. Tap **Done**. This saves the calibration and switches the lighting bus on.

A point within 0.2 V of an
earlier one replaces it. **Cancel** keeps the old calibration.

![Web page: lighting bus](img/web_lighting_bus.png)

## 7.6 Factory reset

At the end of the Configuration card, engine stopped only. It sets the unit back to the state in
[11.2](#112-settings-of-a-new-unit), including **BASE and the timing presets**. The ignitions' own
settings, the log files and the firmware are not changed. Wi-Fi is only reset if you tick **Also
reset Wi-Fi**.

> **WARNING:** If a timing preset runs, go back to BASE before the reset. After it the unit no longer
> recognises a preset, and the preset's values could be stored as BASE.

1. Tap **Reset to factory defaults…** and confirm on the web page.
2. On the unit, tap **Reset** within 2 minutes, then again within 3 seconds.
3. Store BASE again.
4. Switch **Log to SD card** on again.

# 8. Firmware update

## 8.1 Installing a new version

New versions come as `.m5fw` files with each release: `ign-mc-<version>.m5fw` for the Core2,
`ign-mc-cores3-<version>.m5fw` for all CoreS3 types. A file for the other board is refused.
The engine must be stopped.

> **CAUTION:** Keep the power on until 15 seconds after the restart. Before that the new firmware
> counts as failed, and the unit goes back to the old one.

| Way | How |
|---|------------------|
| **SD card** | Copy the file to the card's root folder. On the **Setup** page pick it, tap **Install selected**, then **Install** |
| **Web page** | In the **Firmware** card choose the file and tap **Install**. Then tap **Install** on the unit within 2 minutes |
| **USB** | For the first install, or from a computer: unzip `IGN-MC-flasher-<version>.zip` (Core2) or `IGN-MC-flasher-cores3-<version>.zip` (CoreS3) and follow its `README.md` |

<table class="triple">
<tr>
<td width="33%" valign="top"><img src="img/screen_install_sd.png" alt="Install firmware from the SD card" width="260"><br>From the SD card</td>
<td width="33%" valign="top"><img src="img/screen_install_web.png" alt="Install from Wi-Fi question" width="260"><br>From the web page</td>
<td width="33%" valign="top"><img src="img/screen_install_older.png" alt="Install older firmware question" width="260"><br>An older version asks again</td>
</tr>
</table>

## 8.2 If something goes wrong

The firmware that runs is never overwritten: a new one goes into a second slot. The unit
keeps or restarts the old one if the new one is damaged or isn't IGN-MC firmware. It does the same
if the new one crashes or loses power in its first 15 seconds.

An older version than the one running asks a second time ("Install OLDER firmware?").

## 8.3 Going back to the previous version

Pause the startup ([4.2](#42-startup)) and tap **Start other firmware** twice. This needs no computer. An
upload replaces the version in the second slot, even if you cancel it.

# 9. Logs

## 9.1 Recording and downloading

**Switch on Log to SD card once on the Setup page** ([6.2](#62-setup)). From then on each power-on
makes one file: `LOG0001.TXT`, `LOG0002.TXT` and so on, roughly 0.5 to 1.5 MB per hour.

To get them, use **Log files** on the web page with the engine stopped, or take the card out.
**Download new** saves everything since this browser's last download in one zip.

![Web page: log files](img/web_log_files.png)

The ignitions' data is in the log while the E-Mag, Timing or Config page is open. With the
engine running it is there on the Brightness page too. What each line means: [Appendix A](#appendix-a-log-lines).

## 9.2 Log analyzer

Turns log files into charts and spreadsheets on your computer. It needs Python 3.8 or newer and
works offline.

1. Download `IGN-MC-log-analyzer-<version>.zip` from the release. Use the same version as the
   firmware, or a newer one.
2. Unzip it.
3. Put your log files, or the zip from the web page, into the same folder.
4. Double-click **Analyze logs (Mac).command** or **Analyze logs (Windows).bat**. On a Mac the first
   time: right-click, Open, Open.

![Log analyzer: mag check view (sample data)](img/log_analyzer.png)

You get the charts in the browser (`.html`), all values as a spreadsheet (`.csv`) and the ignitions'
settings. A summary lists each mag check, TD alarms and voltages. The P-Mag temperature is
not calibrated: use it for trends only. All options are in the zip's `README.md`.

# 10. Troubleshooting

"Left" in a message can also be "Right", and CLIMB stands for the name of your preset.

## 10.1 In flight and on the E-Mag page

<div class="longtable">

| You see | Meaning | What to do |
|------|--------|----------|
| **CHECK IGNITION** | The two ignitions' timing differs by more than 6° | Follow your aircraft's procedures for an ignition problem ([4.1](#41-from-power-on-to-shutdown)). It can also show during a mag check ([4.5](#45-td-timing-divergence)) |
| **TD  LEFT OFF**, **OFF** | That ignition reports that it is switched off | Normal in a mag check. Otherwise check the ignition switches |
| A red tag between the advance values | It names what isn't as in BASE ([4.4](#44-e-mag-page-live-data)) | On the ground: stop the engine and check the Config page. With a ">": tap it, then tap BASE twice on the Timing page. Watch the TD. After the flight, open the Config page |
| Dark screen after an engine start | Adapter rev A: a voltage dip switched the unit off | Press the power button once ([3.5](#35-power)) |
| Yellow `--` across empty coil bars | The ignition repeats the same coil values ([4.6](#46-coil-bars)) | Don't judge that side's coils until the bars are back. Compare them on the next flight |
| `--` on one side | No data from that ignition for 3 s | After power-on wait up to 45 s. Then check its power and serial wires |
| TD LEFT tach lost | No tach pulses from that side | Check that tach wire |
| TD left/right rpm differ | The tachs read more than 10 % apart | Check both tach wires. Only at idle: see the engine monitor notes in [3.4](#34-wiring) |
| TD tach ppr L2 R1 differ | The ignitions are set to different tach PPR | Write BASE to both |
| Config, Setup or Wi-Fi can't be opened | The engine lock: a tach or an ignition reads above 50 rpm | Stop the engine |

</div>

## 10.2 Config page and settings on the web page

The banners are explained in [5.3](#53-base-the-settings-both-ignitions-should-have).

<div class="longtable">

| Message | Meaning | What to do |
|------|--------|----------|
| Config page not shown on the device | Settings and presets change only with the Config page open on the unit | Open it on the unit |
| Engine turning: … blocked | This needs the engine stopped | Try again with the engine stopped |
| Not done: something changed while the question was open. … | The question no longer fitted, for example because the engine was started or an ignition reported other values. Nothing was changed | Check the values, then try again |
| Reading the ignitions / Only left answers: use the web page | Not both ignitions have been read yet | Wait up to 45 s. If one stays silent, find out why. Is only one installed? Set **P-Mags / E-Mags fitted** ([7.3](#73-configuration)) |
| Sides differ: choose on the web page | No BASE yet, and the sides have different settings | **Use left as BASE** or **Use right as BASE**, then write it to the other |
| Left and right differ, so also choose: … / Left and right differ: use one of them as BASE first / LED modes differ: … | No BASE yet, and the values you didn't enter differ between the sides | Enter those too, or first use one side as BASE and then edit it |
| Left can't be used as BASE: … | The message says why, for example a value out of range or a preset's timing | Enter the right values in the BASE column, then **Save and write BASE** |
| Left settings not read recently | Not every value was read in the last 15 s | Wait until all values show, then try again |
| Left ignition not answering | Only an ignition that answers can be written | Switch it on and wait for its values |
| Left LED mode invalid / These values can't be BASE | The ignition reports an unknown LED mode | Check the ignition with the manufacturer's tool |
| Left max ADV not confirmed: … | The ignition didn't take a value in three tries. The rest says what was stored | Check the wiring, then **Write BASE** again |
| Left /W not confirmed: left may not be stored | The ignition didn't confirm the store command | Check the wiring, then **Write BASE** again |
| Stopped, Config page left … / Write stopped: the device has restarted | The write ended partway | Open the Config page and **Write BASE** again |
| Left: the last write failed / The last write to the left ignition wasn't finished | BASE may not be stored in that ignition | Switch it on with the Config page open, then **Write BASE** |
| The right ignition hasn't been compared with this BASE yet | It didn't answer since BASE was stored | Switch it on with the Config page open |
| A timing preset is running: go back to BASE first / A preset's timing is running | An ignition runs a timing preset | Tap **Back to BASE** on the Config page. If the preset is back after the ignitions' next power-on, it is stored in them: use **Write BASE** on the web page |
| Right back on BASE, left didn't answer | The left ignition may still run the preset | Switch its power off and on, then look at the Config page |
| Left max ADV not confirmed: not back on BASE | The ignition didn't take the value in three tries | Tap **Back to BASE** again, or switch the ignitions' power off and on |
| BASE was changed meanwhile / Changed: look again / An ignition stopped or started answering: try again | Something changed just before your tap. Nothing was written | Look at the values again, then repeat |
| Save or undo your changes first | The BASE column has unsaved changes | **Save and write BASE** or **Undo edits** |
| BASE could not be stored on this unit (also: The presets …) | The unit's own memory refused it. The old values are kept | Restart the unit and try again. If it stays, the unit needs repair |
| A firmware update (or factory reset) is waiting on the device | The unit waits for a tap | Tap **Install**, **Reset** or **Cancel** on the unit |

</div>

## 10.3 Timing presets and the Timing page

<div class="longtable">

| Message | Meaning | What to do |
|------|--------|----------|
| No data from left / Reading left timing | A preset can't be used now. BASE can | Both ignitions need power; the ignition switches don't matter. "Reading" goes by itself in a few seconds |
| Right max ADV not confirmed / Left ignition doesn't answer / Left timing didn't stay / Left timing reads differently each time | The switch failed on that side. "Right not switched" means the right side wasn't started | Tap BASE (**Go back**), or try the preset again. If it keeps failing, check the wiring |
| Switch interrupted: reading… / tap BASE twice | The unit restarted in the middle of a switch, so the sides may run different timing | Wait for the reading, then tap BASE twice |
| Stopped before it was done / Left and right run different timing | The sides may run different timing | Tap BASE |
| Left timing is no known set: BASE first | That ignition runs neither BASE nor a preset | Tap BASE, then the preset |
| Presets are off: only back to BASE | An ignition isn't on BASE, and switching to presets isn't allowed | Tap BASE |
| BASE isn't stored yet: Config page | A write of BASE wasn't finished | Engine stopped: **Write BASE** on the Config page |
| Engine turning: presets can't be changed | Presets are set up with the engine stopped. Switching still works | Stop the engine, open the Config page |
| Right ignition not read: it may run a preset | Presets can't be changed while an ignition is silent | Switch it on, or set **P-Mags / E-Mags fitted** |
| CLIMB doesn't fit BASE any more | BASE was changed: the preset is now more than 5.6° away, or the same | Change its values and save |
| A preset has the same values as BASE / Both presets have the same name / BASE and OFF can't be preset names / No preset to switch to | The presets can't be saved like this | Change the name or values, or tick **Use** |
| A timing switch is running: try again | The ignitions fitted can't be changed during a switch | Wait a few seconds |

</div>

## 10.4 Firmware update

<div class="longtable">

| Message | Meaning | What to do |
|------|--------|----------|
| Firmware for another board | A Core2 file on a CoreS3, or the other way round | `ign-mc-cores3-…` is for the CoreS3, `ign-mc-…` for the Core2 |
| Not an IGN-MC firmware / Not a firmware file | The wrong file | Use a `.m5fw` file from an IGN-MC release |
| Not confirmed on the device in time | Nobody tapped **Install** within 2 minutes | Upload again and tap **Install** on the unit |
| Engine turning: update stopped | The engine started during the upload | Start again with the engine stopped |
| Image check failed / Flash write error / File too big | The new firmware wasn't installed | Download the file again and retry |
| Upload stopped … / Upload aborted | The upload didn't arrive | Check the Wi-Fi link, then upload again |
| A settings write is running: try again | Updates and resets wait for a settings write | Wait for "Written and read back" |

</div>

## 10.5 SD card, Wi-Fi and Adapter rev B

<div class="longtable">

| Message | Meaning | What to do |
|------|--------|----------|
| No SD card / SD error | No card, a card error, or the card is full | Insert or change the card, then open the Setup page. The unit retries a few times by itself |
| SD card not readable | The unit can't read the card in the slot | Format it (FAT32 or exFAT), or use another |
| SD read error / Can't open the file | A log file couldn't be read | Try again. If it stays, copy the files off with a computer and format the card |
| Another download is running | The unit sends one file at a time | Wait until it is done |
| Network not found | The saved network isn't in range, or its name is wrong | Switch to AP and check the name on the web page |
| Wrong password? | The network refused the unit | Switch to AP and enter the password again. It needs at least 8 characters |
| Set it up in AP mode | No network is saved yet | Switch to AP and enter it on the web page |
| Switch to AP first | The saved network is in use | Switch to AP or Off, then delete it |
| Calibrate the lighting bus first | It can't be switched on without a calibration | [7.5](#75-lighting-bus-calibration-adapter-rev-b) |
| The off point must be at least 1.0 V | Too close to a dead lighting bus | Turn the dimmer up a little for the off point |
| No lighting bus input / No discrete alert output on this adapter board | The unit has a rev A board | Only on **Adapter rev B** |

</div>

# 11. Specifications and defaults

## 11.1 Specifications

| | |
|------|--------------|
| Unit | M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE, with adapter board |
| Display | 2.0", 320 × 240, colour touch screen |
| Power input | 7–18 V, 12 V aircraft systems. **Adapter rev B:** backup input; off below about 6.5 V, on above about 7.1 V |
| Fuse | 1 A for each power input |
| Ignition ports | 2 × RS-232, 9600 baud 8N1, not isolated |
| Tach inputs | 2, for 12 V pulses. Rev A: optocouplers, about 5 mA. **Adapter rev B:** Schmitt trigger, about 0.2 mA |
| Discrete alert output | **Adapter rev B:** switch to ground, up to 0.5 A, current-limited |
| Lighting bus input | **Adapter rev B:** 0–14 V DC, positive side, about 0.12 mA |
| TD | ±10° display, alarm above 6° for 2 s, from 450 rpm |
| Engine lock | Above 50 rpm |
| Screen light | CoreS3 types: about 1.3 to 1000 cd/m², measured on one unit |
| Wi-Fi | Own access point (WPA2) or client; web page on port 80 |
| SD card | microSD, FAT16/32 or exFAT |

## 11.2 Settings of a new unit

Also the state after a factory reset:

| Setting | New unit | Where to change it |
|-------|------|-------|
| Log to SD card, Log to USB serial | **Off** | Setup page |
| BASE | **None:** store it once | Config page or web page |
| Timing presets | None, switching not allowed | Web page |
| Wi-Fi | Off | Wi-Fi page |
| Touch sound | On | Setup page |
| Brightness | Manual, 100 % | Brightness page |
| Hold while hand is near | On | Brightness page (CoreS3, CoreS3 Lite) |
| Lowest brightness | 15 % | Web page, Configuration |
| P-Mags / E-Mags fitted | Left and right | Web page, Configuration |
| Coil bars, voltage row | Hide above 2000 rpm, always | Web page, Configuration |
| RPM source | Tach pulses | Web page, Configuration |
| Discrete alert output (**Adapter rev B**) | TD alarm | Web page, Configuration |
| Lighting bus (**Adapter rev B**) | Off, not calibrated | Web page |

# Appendix A: log lines

Each line starts with its type and the seconds since power-on.

<div class="longtable">

| Line | Content |
|--|---------------------|
| `LS:` `LR:` | Sent to / received from the left ignition |
| `RS:` `RR:` | Sent to / received from the right ignition |
| `TD:` | Tach rpm and TD, every second with the engine running and at each change of state. Example: `TD: 123.456 L1800 R1805 TD +1.2 Ok G0/0`. + = left leads. `G` = tach pulses dropped as glitches, left / right. ` off L`, ` off R` or ` off LR` at the end: that ignition is switched off |
| `PW:` | Power, every 10 s: the unit's 5 V and the aircraft bus, both with their lowest and highest value. Then the chip temperature. `dim` = lighting bus (**Adapter rev B**). `loop` = how long the unit's main loop takes, normally well under 100 ms. The first one after power-on says why the unit started |
| `CF:` | Settings: BASE, what each ignition runs, whether max RPM and tach PPR are as BASE, and how each write or timing switch ended |
| `IG:` | An ignition stopped updating its coil values, or updates them again. Example: `IG: 534.100 Right coil data frozen since 504.0 s (raw 28 2A)`; the bars show twice the raw value |
| `FW:` | Firmware version at each start, updates, adapter board, factory resets, gaps in the SD log |
| `VB:` | Vibration in g RMS (CoreS3, CoreS3 Lite): total, 1x and 2x. `--` = engine too slow or not steady. `lost` = seconds dropped because the unit was busy |
| `BL:` | Brightness and light sensor, every 10 s (CoreS3, CoreS3 Lite): mode, brightness, light in lux, then the sensor's raw values. `held` = held because a hand was near |
| `BR:` | Lighting bus (**Adapter rev B**): takes over, lets go (with the voltage just before, every 50 ms), calibrated, switched |
| `SO:` | Discrete alert output (**Adapter rev B**): on or off, and why |
| `SYS:` | Messages of the unit, such as Wi-Fi connections. Not on the SD card |

</div>

The state on a `TD:` line:

| State | Meaning |
|-----|---------------|
| `Ok` | Measured, no alarm |
| `Alarm` | CHECK IGNITION |
| `Settling` | Pulses are back; the TD follows after about a second |
| `Low` | Below 450 rpm, or below the set rpm with *Hybrid* |
| `NoSignal` | No tach pulses |
| `LeftLost`, `RightLost` | No pulses from that side while the other runs |
| `RpmDiffer` | The tachs read more than 10 % apart |
| `PprMismatch` | The ignitions are set to different tach PPR |

# Appendix B: screen brightness in numbers

On the Core2 the percent sets the backlight directly. On the CoreS3 types it means the light of a
white screen, on an even scale: each percent is about 7 % more light. Measured on one unit:

| Brightness | Screen light | Automatic at this light in the cockpit (offset 0) |
|----|------|-----------|
| 5 % | 1.3 cd/m² | 1 lux or less, dark (if the lowest brightness allows it) |
| 15 % | 2.8 cd/m² | |
| 32 % | 10 cd/m² | 5 lux, dim |
| 56 % | 51 cd/m² | 20 lux, lit room |
| 71 % | 140 cd/m² | 200 lux, bright room |
| 100 % | 1000 cd/m² | 16,000 lux, sunlight |

Auto follows the light within about 3 seconds and leaves out small changes. Below about
270 cd/m² the unit also draws all colours darker, as the backlight has only a few steps. You may
see that as a quick change of shade.

**Lighting bus (Adapter rev B):** it lets go once the dimmer has been 0.3 V below the off point for
1 second. The screen keeps its brightness meanwhile. It takes over again once the voltage is
back above the off point and steady, after 1 second at most. Turning the dimmer down shows about
0.3 seconds late. Between calibration points the brightness changes in a straight line.

# Appendix C: tach booster (Adapter rev A)

Most installations don't need this, and **Adapter rev B** never does. It is an idea for a P-Mag
whose tach output is too weak for IGN-MC rev A and an engine monitor together. Try the 470 Ω
resistors first ([3.4](#34-wiring)). One transistor per P-Mag repeats the pulses and takes the
current from the aircraft power.

![Tach booster schematic](img/tach_booster.svg)

| Part, per side | Purpose |
|-------|------------|
| 2N3904 transistor | Drives the line to IGN-MC and the engine monitor |
| 2.2 kΩ, base | Protects the P-Mag's tach output |
| 470 Ω, ½ W, collector | Protects the transistor if the output is shorted to ground |
| 4.7 kΩ, output to ground | Pulls the line down between pulses |

- **Power:** from the wire to IGN-MC pin 5, after its 1 A fuse.
- **Ground:** from the wire to pin 13, not the aircraft ground.
- **Build both sides the same,** so the TD isn't affected.
- **Remove the 470 Ω resistors** in the tach wires, if fitted.
