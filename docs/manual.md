---
title: "IGN-MC User Manual"
subtitle: "Ignition Monitor & Configurator for two P-Mag / E-Mag ignitions"
---

<!--
Editing this manual:
- Text: plain Markdown. GitHub shows it formatted; CI turns it into a PDF (tools/build_manual.sh).
- Drawings: docs/img/*.svg, plain SVG text. Edit in a text editor or any SVG editor.
- Screenshots: docs/img/screen_*.png, taken from the Core2 or CoreS3 over USB with
  tools/screenshot.py (see "Updating the screenshots" at the end).
-->

# 1. What IGN-MC does

> **Not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by the maker of the ignitions.
> It does not replace the instruments and checks your aircraft requires.
> Use it at your own risk.

IGN-MC is a cockpit display and setup tool for two electronic ignitions
(left and right). It connects to both ignitions over RS-232 and to their tach
outputs, and shows:

- **Live data** from both ignitions: rpm, target advance, the ignition's
  supply voltage and four coil bars.
- **Timing divergence (TD):** compares the left and right tach pulses
  and shows how far the two ignitions' timing differs, in crank degrees. If
  they differ by more than 6° for 2 seconds it shows a red **CHECK IGNITION**.
- **Configuration** of both ignitions side by side, with differences between
  left and right marked in red. Settings can be changed from the web page,
  only with the engine stopped.
- **Logging** of all data to an SD card, USB and the web page.

Safety rules built into the unit:

- **Engine lock:** while either tach, or either ignition's data, reads more
  than 50 rpm, the Config, Setup and Wi-Fi pages are blocked and the unit shows
  the live data. Ignition settings can't be read or written and firmware can't
  be installed with the engine running. A unit without
  tach wires only has the ignitions' data to go by, and that arrives on the
  E-Mag page: an engine started while another page is shown isn't noticed
  there. Set such a unit to the RPM source *Ignition data* (section 5), also
  after a factory reset.
- Writing settings, updating the firmware and resetting the unit are for the
  ground, with the engine stopped.
- Settings are only written while the **Config page is open on the unit
  itself**. The web page can't open it.
- Every setting is read back and checked before it is stored in the ignition.
- After each power-up the unit checks that the ignitions still hold what it
  last wrote (see "Not as written" in 4.3). It does so when the Config page is
  first shown: at startup, except with the RPM source *Ignition data*. Open the
  Config page once before the engine start there.
- The two RS-232 transmitters are switched off in hardware by default; only
  the firmware turns them on, after the startup check.

# 2. Hardware

## 2.1 The unit

IGN-MC is an M5Stack unit (a small computer with a 320 × 240 touch screen) with
an adapter board on its back. The battery is removed (if the unit has one), so
the unit runs only while it has aircraft or USB power. The adapter board has the
DA-15 connector, two RS-232 ports, two tach inputs and a power supply that runs
the unit from the aircraft bus.

Four M5Stack units are supported. They work the same apart from these
differences:

| | [Core2 v1.3](https://docs.m5stack.com/en/core/Core2_v1.3) | [CoreS3](https://docs.m5stack.com/en/core/CoreS3) | [CoreS3 Lite](https://docs.m5stack.com/en/core/CoreS3-Lite) | [CoreS3 SE](https://docs.m5stack.com/en/core/CoreS3-SE) |
|---|---|---|---|---|
| Chip | ESP32 | ESP32-S3 | ESP32-S3 | ESP32-S3 |
| Firmware file | `ign-mc-<version>.m5fw` | `ign-mc-cores3-<version>.m5fw` | same as CoreS3 | same as CoreS3 |
| Battery (removed in assembly) | Inside, unplugged | Comes off with the base plate | Inside, unplugged | None |
| Touch buttons below the screen | Yes (Brightness / E-Mag / Config) | No, swipes only | No, swipes only | Yes, the < O > marks (Brightness / E-Mag / Config) |
| Screen brightness (4.1) | Manual | Manual or Auto, set as screen light | Manual or Auto, set as screen light | Manual only, set as screen light |
| Hand hold (Auto paused while a hand is near) | – | Yes | Yes | – |
| Vibration logging (5. Web page) | – | Yes | Yes | – |
| All other IGN-MC features | Yes | Yes | Yes | Yes |

The older Core2 (v1.0) and Core2 v1.1 are not supported.

## 2.2 Buttons and ports

![Buttons and ports](img/core2_buttons.svg)

| | Where | Use |
|---|---|---|
| Power | Left side, upper part | Press to switch on. Hold for 6 s to switch off. |
| USB-C | Left side, below the power button | Power on the bench, firmware install from a computer, USB log. |
| microSD card slot | Bottom side, left of centre | Log files and firmware files (`.m5fw`). FAT16/32 or exFAT. |
| Reset (RST) | Bottom side, near the right end | Press to restart. Settings stay as they were. |
| Touch buttons | The three red dots below the screen (Core2); the < O > marks (CoreS3 SE) | Left = Brightness, middle = E-Mag (live data), right = Config |

The touch buttons are part of the touch screen, not mechanical buttons. The
CoreS3 has its power button, reset button, USB-C and SD slot in the same
places, but no touch buttons: swipe to change pages. The CoreS3 SE has them:
the < O > marks below the screen work like the Core2's red dots.

**microSD card:** insert the card with its contacts on the screen side: with the
screen facing you, you see the card's gold contacts as you push it in.

## 2.3 DA-15 connector

![DA-15 pin-out](img/da15_pinout.svg)

| Pin | Signal | Direction |
|---|---|---|
| 5 | +12 V aircraft power | in |
| 13 | Ground, from pin 1 of both P-Mags only (power, RS-232 and tach share it) | |
| 15 | RX left: serial data from the left ignition | in |
| 8 | TX left: serial data to the left ignition | out |
| 7 | Tach left | in |
| 6 | RX right: serial data from the right ignition | in |
| 14 | TX right: serial data to the right ignition | out |
| 4 | Tach right | in |
| 1–3, 9–12 | not connected | |

The drawing shows the unit's socket from the front. The solder side of the
mating plug looks the same, so you can wire the plug from it.

Note: this unit is pin-to-pin compatible with an EI Commander, making it an
easy drop-in replacement.

## 2.4 Wiring

![Wiring overview](img/wiring.svg)

| P-Mag pin | Signal on the P-Mag | IGN-MC pin, left P-Mag | IGN-MC pin, right P-Mag |
|---|---|---|---|
| 1 | Ground | 13 | 13 |
| 2 | RX (serial in) | 8 (TX left) | 14 (TX right) |
| 3 | TX (serial out) | 15 (RX left) | 6 (RX right) |
| 6 | Tach | 7 | 4 |

- **Ground comes only from the P-Mags:** wire pin 1 of both P-Mags to IGN-MC
  pin 13. Don't connect pin 13 to the aircraft ground (or anywhere else).
- **Serial lines cross over:** the P-Mag's RX (pin 2) goes to IGN-MC's TX, and
  the P-Mag's TX (pin 3) to IGN-MC's RX.
- **Protect the +12 V aircraft power (pin 5) with a 1 A fuse or circuit
  breaker.**
- **The tach wires (pins 7 and 4) can be left out:** set the RPM source to
  *Ignition data* (5.) and the unit takes the rpm from the ignitions' data. It
  then has no TD.
- **The RS-232 ports are not isolated:** both ignitions and the unit's power
  share one ground (pin 13).
- **RS-232:** 9600 baud, 8 data bits, no parity, 1 stop bit.
- **Tach inputs:** the ignitions' tach outputs (12 V pulses). They go through
  optocouplers on the board.
- **Engine monitor rpm problems:** the P-Mag's tach output also feeds the
  aircraft's engine monitor, and IGN-MC adds a load to that line. If the
  engine monitor's rpm reading drops out or reads low after IGN-MC is
  installed (usually at idle), fit a **470 Ω resistor** in each tach wire
  going to IGN-MC (pins 7 and 4), between the split to the engine monitor and
  IGN-MC. Don't use a higher value: with 1 kΩ, IGN-MC itself missed tach
  pulses below about 1300 rpm. Not needed with a Garmin engine monitor
  (tested); needed on at least one Dynon installation.
- **Timing the P-Mags to TDC:** follow the procedure in the P-Mag ignition
  manual, and pause IGN-MC first: touch the screen while it says "Touch to
  pause startup" (see 3. Startup). IGN-MC talks to the ignitions as soon as
  it starts, and that takes a P-Mag out of setup mode, so TDC can't be set.
  Leave it paused until both ignitions are timed, then touch to resume.

## 2.5 Power

| | |
|---|---|
| Input | 7–18 V, made for 12 V aircraft systems. **Not for 24/28 V systems.** |
| Aircraft fuse | **1 A fuse or circuit breaker** in the +12 V supply (pin 5). |
| Protection | Reverse polarity up to −40 V. Above about 20 V a protection diode conducts and a 1.1 A self-resetting fuse trips. |
| Battery | None: the battery is removed for safety (Core2 and CoreS3 Lite: from inside; CoreS3: it is in the base plate, which comes off; CoreS3 SE: has none) and the firmware does not support it. Back-up power can be provided via the USB-C port. |
| USB and aircraft together | Fine: the unit keeps running when either is connected or removed (tested on the CoreS3). |

**Automatic power-on:** when external power (aircraft bus or USB) is applied,
the unit automatically turns on.

**Power-off:** the unit switches off as soon as aircraft power (and USB) goes
away.

**Voltage dips while starting the engine:** if the aircraft bus voltage drops
to about 4–5 V and comes back without going away completely, the unit can
switch itself off and stay off when the voltage returns. That can happen when
the starter pulls a weak battery down. Shallower dips don't affect the unit.
After deeper dips (below about 4 V) or a complete loss of power it restarts by
itself.

If the screen is dark after an engine start although aircraft power is on,
**press the power button once** to switch the unit back on. Settings are kept;
logging continues in a new log file.

# 3. Startup

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_boot.png" alt="Startup screen" width="320"><br>Startup: checking the tach</td>
<td width="50%" valign="top"><img src="img/screen_boot_paused.png" alt="Startup paused" width="320"><br>Startup paused by a touch, with the other firmware</td>
</tr>
</table>

After switching on, the unit shows **Checking tach...** for 1.5 seconds, also
with the engine running, so there is always time to pause the startup. Then:

- If a tach reads more than 50 rpm, the unit starts on the **E-Mag** page
  (engine running).
- Otherwise it starts on the **Config** page. With the RPM source
  *Ignition data* (no tach wires, 5.) it starts on the E-Mag page instead.

**Pausing the startup:** touch the screen anywhere while it says "Touch to
pause startup." The screen then shows **Startup paused** and "Touch to
resume." While paused, the unit sends nothing to the ignitions (its RS-232
transmitters stay switched off). Touch again to continue; the tach check then
runs again. The paused screen also offers **Start other firmware** (see
6. Firmware update).

**Why pause:** besides being a safety feature, pausing is needed to time the
ignitions to TDC with the procedure in the P-Mag ignition manual. The P-Mag
has to stay in setup mode for that, and IGN-MC takes it out of setup mode as
soon as it talks to it. So pause the startup before timing the ignitions, and
leave it paused until you are done.

**Ignition start-up delay:** after power-up the ignitions may not answer for
10–15 seconds, sometimes up to about 45 seconds. The unit keeps trying every
3 seconds; the values appear as soon as an ignition answers. Until then that
side shows `--`.

# 4. Pages

Swipe left or right to go to the next or previous page, or use the touch
buttons below the screen. The dots at the bottom show which page is open.

| Page | Touch button (Core2, CoreS3 SE) | Reached |
|---|---|---|
| Brightness | left | always |
| E-Mag (live data) | middle | always |
| Config | right | engine stopped only |
| Setup | — | swipe, engine stopped only |
| Wi-Fi | — | swipe, engine stopped only |

A short click sounds when a touch does something, and a low tone when the
control can't be used right now. The sounds can be turned off on the Setup
page.

## 4.1 Brightness

![Brightness page](img/screen_brightness.png)

Drag the slider's knob or tap **−** / **+** to set the screen brightness (15–100 %,
or from the lowest brightness set on the web page).
Only a touch on or next to the knob moves it; a swipe that starts elsewhere on the
bar changes the page.
The setting is kept after power-off.

**Lowest brightness:** the screen never goes darker than the lowest brightness, by
hand or in Auto, so it can't be set too dark to read. It is 15 % unless changed on
the web page (Configuration, 5 to 50 %; 5.). A small mark on the slider shows it: the
bar left of the mark is dark blue, and the knob and **−** stop at the mark with the
low tone. At 5 % there is no mark.

On the Core2 the percent sets the backlight directly. On the CoreS3 and CoreS3 SE it
means the screen's light, see below.

### CoreS3: brightness as light, and Auto

![Brightness page on the CoreS3, Auto](img/screen_brightness_auto.png)

**Brightness is light.** On the CoreS3 and CoreS3 SE the brightness percent is the light the screen
gives (white), in cd/m², on an even scale: 5 % is about 1.3 cd/m², 100 % about
1000 cd/m², and each percent is about 7 % more light than the one below. So the
setting changes the screen evenly over the whole range, in Manual and in Auto.

| Brightness | Screen light (white) |
|---|---|
| 5 % (darkest, with the lowest brightness set to 5 %) | about 1.3 cd/m² |
| 15 % (the default lowest brightness) | about 2.8 cd/m² |
| 20 % | about 4 cd/m² |
| 40 % | about 17 cd/m² |
| 60 % | about 60 cd/m² |
| 80 % | about 270 cd/m² |
| 100 % | about 1000 cd/m² (sunlight) |

The darkest level was chosen by eye in a dark room, for night flying. The values were
measured on one unit with a luminance meter; another unit may differ a little.

The CoreS3's backlight itself has only a few coarse steps. Below about 270 cd/m² the
unit also draws all colours darker to get the levels in between. When that changes,
the page is drawn again in the new colours, which you may see as a quick change of
shade. In Auto this happens only for a clear change in light (about 25 %), at most
every 5 seconds.

The CoreS3 SE has no light sensor, so it has Manual only (the page shows no Manual /
Auto buttons).

The Brightness page has two buttons at the top:

- **Manual:** the slider and **−** / **+** set the brightness. The line below the
  value shows the screen's light: "Screen light 51 cd/m2".
- **Auto:** the screen follows the light around the unit, measured by the light
  sensor in the bezel below the screen, slightly right of the center:

  | Light around the unit | Screen (offset 0) |
  |---|---|
  | Dark cockpit, 1 lux or less | about 1.3 cd/m² (5 %), or the lowest brightness |
  | Dim, about 5 lux | about 10 cd/m² (32 %) |
  | Lit room, about 20 lux | about 51 cd/m² (56 %) |
  | Bright room, about 200 lux | about 140 cd/m² (71 %) |
  | Sunlight, 16,000 lux | about 1000 cd/m² (100 %) |

  Changes are smoothed over about 3 seconds, and changes smaller than about 15 %
  in light are left out, so the screen doesn't flicker.

  The lowest brightness (4.1) still applies: at its default of 15 % the screen
  stays at about 2.8 cd/m² or more, also in a dark cockpit.

In Auto the slider sets an **offset** instead, from −50 to +50. Each step is about
7 % more (or less) light than the automatic level: +10 is about twice as bright,
−10 about half, and ±50 about 30 times brighter or darker. For example +10 keeps the
screen always a little brighter. The offset snaps to 0 near the middle; **−** / **+**
change it by 5.

**Hold while hand is near** (on by default): when a hand comes close to the
sensor, for example reaching for the screen, the brightness stays where it is
until 2 seconds after the hand is gone, so the hand's shadow doesn't dim the
screen. Something that stays close for more than 30 seconds (a mounting part)
counts as normal and no longer holds it. In very strong sun the sensor may not be able
to detect a hand; the brightness then follows the light as if none was there.

In Auto the line below the slider shows the brightness, the screen's light and the
light the sensor reads: "Screen 60 % (62 cd/m2), light 33 lux". While a hand holds
the level it says "held: hand near" in yellow.

Manual or Auto, the offset and the hold setting are kept after power-off.

## 4.2 E-Mag: live data

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_emag.png" alt="E-Mag page with coil bars" width="320"><br>E-Mag page with coil bars</td>
<td width="50%" valign="top"><img src="img/screen_emag_large.png" alt="E-Mag page above 2000 rpm" width="320"><br>Above 2000 rpm: no coil bars, larger values</td>
</tr>
</table>

Left part, left ignition on the left and right ignition on the right:

| Value | Meaning |
|---|---|
| L ADV / R ADV | Target advance in degrees, from the ignition |
| RPM | From the tach input, in steps of 10 rpm. 0 without tach pulses. Can come from the ignitions' data instead, fully or below a set rpm (web page, Configuration: RPM source); then `--` without data from that ignition. |
| V | The ignition's supply voltage as it reports it (see below) |

A side shows `--` if its ignition hasn't sent data for 3 seconds, and a yellow
**OFF** in place of the advance while its ignition reports itself switched off
(mag check, or the switch off with the engine stopped). Its coil bars are then
empty with **OFF** across them: the ignition keeps sending coil data while it
is off, but that data means nothing then.

**Coil bars** (right side): see Coil data below.

When all sides with a tach signal are above 2000 rpm, the bars are hidden and
the values are shown larger. They come back below 1600 rpm. The web page's
Configuration card (5.) can keep the bars at every rpm instead, hide the
voltage row always or above an rpm, and take the rpm from the ignition data
instead of the tach (RPM source: *Hybrid* or *Ignition data*).

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_emag_notach.png" alt="E-Mag page without tach wires" width="320"><br>RPM source Ignition data (no tach wires): no TD row</td>
<td width="50%" valign="top"></td>
</tr>
</table>

**Ignition data while on the Brightness page:** with the engine turning, the
ignitions keep sending their data while the Brightness page is shown, so the
log has no gap. It stops once the engine stops (any other page stops it at
once, as before).

### Coil data (ignition health)

The coil bars show the relative "health" of the ignitions. Each ignition
reports how much current is discharged through the firing event, separately
for its two coils (cylinders 1 & 2 and cylinders 3 & 4). A direct short makes
the value high; an open circuit (for example a failed or unplugged wire) makes
it low.

![Coil bar mapping](img/coil_map.svg)

| Bar | Shows |
|---|---|
| L, left bar | Left ignition, cylinders 1 & 2 |
| L, right bar | Left ignition, cylinders 3 & 4 |
| R, left bar | Right ignition, cylinders 1 & 2 |
| R, right bar | Right ignition, cylinders 3 & 4 |

Green is the usual range, yellow and red are outside it. The bars need the
serial link and are only meaningful at lower rpm: they show in colour up to
2000 rpm; above that a side's bars turn grey, and when both sides are above
2000 rpm they are hidden.

**For trend monitoring only.** A value outside the green band doesn't
necessarily mean there is a problem. A sudden change from one test to the
next does. Note the readings at the same rpm each time (for example during the
run-up) and compare.

Examples (screens at 1200 rpm):

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/coil_normal.png" alt="All coils normal" width="320"><br>Normal: all four in the green band. The bars are rarely exactly the same height.</td>
<td width="50%" valign="top"><img src="img/coil_l12_open.png" alt="Left ignition cylinders 1 and 2 open" width="320"><br>Left ignition, cylinders 1 & 2 very low (red): open circuit, for example a broken or unplugged wire.</td>
</tr>
</table>

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/coil_r34_short.png" alt="Right ignition cylinders 3 and 4 high" width="320"><br>Right ignition, cylinders 3 & 4 very high (red): possible short.</td>
<td width="50%" valign="top"><img src="img/coil_l34_yellow.png" alt="Left ignition cylinders 3 and 4 yellow" width="320"><br>Left ignition, cylinders 3 & 4 below green (yellow). If it reads the same in every test, it is probably that installation's normal; a sudden drop to this is worth checking.</td>
</tr>
</table>

**About the volts:** below about 1900 rpm the value follows the ignition's
supply (the aircraft bus at low rpm, its own generator above). Above about
1900 rpm the reported value drops to 7–10 V and rises again with rpm. This
comes from the ignition and doesn't mean the supply has failed.

### TD (timing divergence)

The bottom line shows the TD: how far the left and right ignitions' timing
differs, in crank degrees, as a number and a bar. The bar's zero is in the
middle and it grows toward the side that fires earlier ("leads"). Full scale
is ±10°, the red ticks mark ±6°.

Examples, as shown with the coil bars (without them the text also says "deg"):

| Display | Meaning |
|---|---|
| ![](img/td_ok.png) | **Green:** less than 4° apart. Here the left ignition fires 1.5° earlier. |
| ![](img/td_warn.png) | **Yellow:** 4–6° apart. |
| ![](img/td_alarm.png) | **CHECK IGNITION:** more than 6° for 2 seconds. Clears below 4°. A reading above 6° that hasn't lasted 2 s yet shows in red without the banner. |
| ![](img/td_low.png) | **Grey**: the TD works from 450 rpm. |
| ![](img/td_lowrpm.png) | **Grey**, RPM source *Hybrid* only: below the set rpm the TD isn't armed (5.). |
| ![](img/td_nosignal.png) | **Grey**: no tach pulses on either side (engine stopped). |
| ![](img/td_lost.png) | **Red**: one tach has no pulses while the other side runs (here the right). Check that tach wire. |
| ![](img/td_differ.png) | **Red**: the two tachs read more than 10 % apart (here 1200 / 1400 rpm), so no comparison. |

Two more texts can appear: grey "TD settling" for 1 second after the TD
arms, and red "TD tach ppr L2 R1 differ" when the ignitions are set to
different tach pulses per revolution.

**Mag check:** when one ignition is switched off, its tach pulses come about
15–18° later than those of the running one, so the TD reading swings by that
much. The ignition reports that it is switched off, about once a second, and
IGN-MC then shows **TD  RIGHT OFF** (or LEFT OFF, BOTH OFF) instead of the
reading. The bar still shows the swing. There is no **CHECK IGNITION** while a
side is off, nor after it is back on until the reading is under 4° again (at
most 5 seconds). The text is yellow, and red above 2100 rpm: an ignition off in
flight deserves attention. Tach lost, rpm differ and ppr differ still show as
usual.

If the "off" report doesn't arrive (for example the ignition's data stops), the
TD works as without it: a divergence above 6° for 2 seconds shows **CHECK
IGNITION**, which is then expected during the mag check.

## 4.3 Config

![Config page](img/screen_config.png)

Shows the settings of both ignitions side by side, read from the ignitions:

| Row | Meaning |
|---|---|
| ADV shift | ADV shift (advance shift) in degrees |
| Max ADV | Max ADV (maximum advance) in degrees |
| Max RPM | Overspeed limit: the ignition stops firing above it |
| Prop angle | Propeller position in degrees, updated about once a second |

A value is red when left and right differ. Prop angles are red when they are
more than 2° apart. `--` means that side hasn't answered for 3 seconds.

Start delay, tach PPR, LED mode and the ignitions' firmware version are shown
only on the web page.

The page is only available with the engine stopped (tach and ignition data below 50 rpm). While
it is open, settings can be changed from the web page; the title then shows
"Writing", followed by "Written" or "Write failed".

### Not as written

The read-back after a write (5.3) reads what the ignition holds in memory. It
can't show whether the values were stored permanently. So the unit keeps the
values of its last write for each side and compares them with the first
reading after each power-up. With the RPM source *Ignition data* the unit starts
on the E-Mag page, so the check waits until the Config page is opened:

![A red banner at power-up](img/screen_config_banner.png)

- A red banner over the title row, "Left not as written" (or "Right", or
  "Left + right"), shows once per power-up. **Close** (or a tap anywhere else
  on the banner) closes it. **Accept** takes the values read now as the new
  reference: tap it, then tap "Sure?" within 3 seconds.
- Each value that differs shows what was written under it, "written 29.4",
  with a red box around it. It stays until the next write.
- Start delay, tach PPR and LED mode have no row on this page. When one of
  them differs, a red tag next to the title names it, for example "L: ppr".
  The web page shows their written values.

![After the banner is closed](img/screen_config_written.png)

Not as written means the last write wasn't stored, or the settings were
changed since with another tool. Check the values on the web page and write
them again. A side that was never written by IGN-MC isn't checked.

If you changed the settings on purpose with another tool, use **Accept**
(banner or web page): the check then compares with the values read now, and
shows "not as accepted" and "accepted X" if they change later. **Forget** on
the web page deletes the reference instead: that side isn't checked until
IGN-MC writes it again.

## 4.4 Setup

![Setup page](img/screen_setup.png)

- **Firmware (\*.m5fw):** the `.m5fw` files in the SD card's root folder,
  newest first, shown without the `.m5fw` ending. Card size and format are shown at the top right; "No SD card"
  in red if there is none. Pick a file with the arrows, then **Install
  selected** (see 6. Firmware update).
- **Running:** the firmware version installed.
- **Log to SD card:** writes one log file per power-on to the SD card. The file
  name (green) or the problem (red) is shown at the right.
- **Log to USB serial:** sends the same log over the USB cable.
- **Touch sound:** the click and refuse tones.

The SD card is checked every second while the page is open, so you can insert
or remove it.

## 4.5 Wi-Fi

![Wi-Fi page](img/screen_wifi.png)

| Mode | |
|---|---|
| Off | Default. |
| AP | The unit makes its own network "IGN-MC-XXXX". The page shows the password and a QR code to join it. |
| Client | The unit joins your network. Set the network up on the web page first (in AP mode). |

The page shows the network, the address of the web page (also as a QR code)
and how many devices are connected. In AP and Off mode, **Forget** next to the
saved client network deletes it: tap it, then tap "Sure?" within 3 seconds. In AP
mode, **New** next to the password makes a new random password the same way;
phones and computers that joined before have to join again with the new password
or QR code. Use it if the password got out, or once on a unit set up before
2026-11-26 (its first password was made with weaker randomness). The name `ign-mc.local` also works on most
computers and phones. Wi-Fi stays on with the engine running.

**Security:** the web page has no password. Anyone who can reach it can read
the log and, with the engine stopped, upload firmware; it is only installed
once someone taps **Install** on the unit itself. In AP mode only devices with
the Wi-Fi password get in. Use client mode only on a network you trust, and
switch Wi-Fi off when you don't need it. The unit only answers requests that
come from its own web page and are addressed to its own address or
`ign-mc.local`, so other web sites open in a browser can't change it.

# 5. Web page

Open the address shown on the Wi-Fi page in a browser. The web page needs no
internet connection and has no password (see Security in 4.5); ignition
settings can only change while the Config page is open on the unit.

- **Status:** engine stopped or turning, the firmware version, and whether
  the unit shows its Config page.
- **Settings:** the settings of both ignitions (ADV shift, max
  ADV, max rpm, start delay, tach pulses per revolution, LED mode and
  ignition firmware). Edit a value, then **Write changes**. **Copy left to
  right** copies all left values to the right. **Undo edits** goes back to the
  values read. Edited fields are outlined until they have been written and
  read back. Red means left and right differ. What each setting does: see 5.1.
  A value that wasn't as written at power-up shows the written value under it,
  with one red line below the table: "Left not as written by IGN-MC on",
  followed by the date of that write (see "Not as written" in 4.3). Below it, **Accept
  left as is** and **Forget left reference** (each asks first), under the same
  rule as Write: Config page shown on the unit, engine stopped.

  ![Web page: left max ADV not as written](img/web_not_written.png)
- **Firmware:** choose a `.m5fw` file and **Install**, then confirm on the
  unit (see 6. Firmware update).
- **Power:** the aircraft bus, the 5 V the adapter board supplies (with the
  lowest value of the last 10 to 20 s), the current drawn from it and the
  temperature of the unit's power chip, updated live. With USB-C connected the
  unit runs from USB, so the current reads about 0. The CoreS3 shows no current.
- **Vibration** (CoreS3 only, not the CoreS3 SE; shown when its vibration sensor works): the
  vibration of the last second in g RMS: the total, the part at crank speed
  (1x: prop and crank balance) and at twice crank speed (2x: firing), with a
  line of the total over the last 60 s. 1x and 2x need the engine above
  300 rpm and steady (within 40 rpm over that second). They are also left out in
  the first seconds after power-on, and while the two tachs differ by more than
  5 % with no ignition data to decide. The numbers depend on how the unit is mounted: compare them with
  your own earlier readings, for example before and after balancing the prop.
- **Log:** the live log. **Pause**, **Clear view** and **Download**. The buttons
  below them pick which lines are shown: Left serial, Right serial, Tach / TD,
  Power, Vibration, Firmware and System, each with its number of lines. Tap one to
  hide or show it; **All** shows everything again. The search field shows only
  lines that contain the text (for example `/I1` or `Alarm`), and the count next
  to it says how many lines are shown. Hidden lines are kept, so changing the
  filter shows them again. **Download** always saves the full log. The browser
  remembers which line types you hid.
- **Log files:** the log files on the SD card (see 7. Logging), newest first,
  with their size and length (how long the unit ran: the time stamp of the
  file's last line). The file being written now is marked "now". **Download**
  saves one file. **Download new** saves, in one zip file, the files newer
  than the last ones this browser saved; **Download all** saves all of them.
  The zip is put together in the browser, uncompressed. Downloads run at about
  200 KB/s while the unit keeps working normally. They are blocked while the
  engine turns, and a download in progress stops when it starts.
- **Wi-Fi client:** enter your network's name and password, then **Save** or
  **Save and switch to client**. In client mode there is one button, **Save
  and join**: the unit joins the new network at once, so the page loses its
  link; open it again on that network (`ign-mc.local`). If the unit can't
  join, switch it to AP on its Wi-Fi page. In AP mode, **Forget saved
  network** deletes the saved network (it asks first).
- **Configuration:** options kept on the unit. **Save** stores them, **Undo**
  goes back to the saved ones; both also work while the engine turns (the
  E-Mag page changes at once). Factory reset is blocked while the engine turns.
  - **Coil bars:** *Hide above 2000 rpm* (default; the values are then shown
    larger, see 4.2) or *Show at all rpm*: the compact layout stays and the
    bars keep their colours at every rpm.
  - **Voltage row:** *Always* (default), *Only below* an rpm (500 to 2800, in
    steps of 100; hidden above it, back 100 rpm below it) or *Never*. Without
    it the rpm row and the TD move closer to the middle.
  - **RPM source:** where the rpm comes from.
    - *Tach pulses* (default): the tach inputs, as before.
    - *Hybrid*: the rpm the ignitions report in their data below a set rpm
      (800 to 2500 in steps of 100, 1400 by default), the tach at and above it;
      back to the ignitions' rpm 150 rpm below it. It switches for the whole
      engine, so a tach fault on one side still shows above the set rpm. Below
      it the TD isn't armed (no reading, no alarm) and its line reads a calm grey
      "TD  low rpm" (tach pulses can drop out at idle); above it the TD settles
      for a second, then reads as usual. Set it below the rpm of your mag check.
      For installations whose tach reads unreliably at idle.
    - *Ignition data*: for units without tach wires. The ignitions' rpm only,
      no TD row (the other rows spread out).

    The rpm in use also drives the coil bar and voltage row rules, the red OFF
    (4.2) and the vibration orders (CoreS3). The log keeps the raw tach rpm on
    its `TD:` lines. A side shows `--` after 3 s without data from that ignition.
    With *Hybrid* and no data from either ignition the tach is used at every rpm.

    With *Ignition data* the unit starts on the E-Mag page, and the engine lock
    has only the ignitions' data to go by (see Engine lock in section 1). Open the
    Config page once before the engine start: the "as written" check runs there.
  - **Lowest brightness:** 5 to 50 % in steps of 5, 15 % by default. The screen
    never goes darker than this, by hand or in Auto (4.1). A brightness set
    below it on the unit goes up to it.
  - **Factory reset:** sets brightness, touch sound, log switches, tach pulses
    per revolution, these options and the Config page's "as written"
    references back to how the unit was delivered. With **Also reset Wi-Fi**
    ticked, Wi-Fi goes Off, the saved network is forgotten and the unit makes
    a new access point password; the page then loses its link. Not changed:
    the ignitions' own settings, the log files on the SD card and the
    firmware. After **Reset to factory defaults…** (the browser asks first),
    tap **Reset** on the unit's screen within 2 minutes; the unit then
    restarts. **Cancel**, no tap, or the engine turning leaves everything as
    it was.

## 5.1 The settings

- **ADV shift:** moves the entire firing table (above low idle) up or
  down in steps of 1.4°.
- **Max ADV:** caps the advance. The ignition never fires earlier than
  this, whatever its stored firing table asks for.
- **Max RPM:** an overspeed safety defence. If the engine suddenly unloads
  (for example, the prop comes off), it can overspeed to the point of
  destruction within moments. Above the max rpm the ignition stops firing the
  plugs. The default is roughly 3200 rpm.
- **Start delay:** the run mode start delay makes the ignition wait a set
  number of revolutions before it fires the plugs. The default is 0.
- **Tach PPR:** tach pulses per revolution. The default is 2 pulses per
  revolution (12 V). The unit reads this setting and counts its tach inputs
  to match.
- **Mode:** sets what the ignition's LED shows. Not configurable: it stays in
  "Sense" mode and is shown read-only.

## 5.2 A few words on P-Mag timing

**Curve A and curve B.** A P-Mag keeps two configurations. **Curve A** is fixed
at the factory and can't be changed; it is selected with a jumper between
P-Mag pins 2 and 3. **Curve B** is used without the jumper and is the only one
that can be configured. Both use the same firing table, which advances the
timing with rpm and manifold pressure; curve B adds its own ADV shift and max
ADV on top. As delivered, curve B fires about 5° earlier than curve A
throughout.

**With IGN-MC connected, the P-Mag runs on curve B.** IGN-MC's serial lines use
P-Mag pins 2 and 3, so there is no jumper. The P-Mag then runs on curve B with
whatever was last written to it: the factory values, unless a different
configuration was written before.

**The factory curve B is aggressive.** Owners who read it from their P-Mags
reported:

| Factory curve B | Value |
|---|---|
| ADV shift | +4.2° (3 steps) |
| Max ADV | 40.6° |
| Advance at full power | about 32° BTDC |
| Advance at lower power | up to 40.6° BTDC |

Most Lycoming engines specify 20° or 25° BTDC magneto timing, so this is 7–12°
more advance at full power. **For most engine installations, adjusting ADV
shift and max ADV is strongly recommended.** Start from the timing your engine
manufacturer specifies, stay conservative, and change in small steps, watching
CHTs.

Examples used by owners (not recommendations for your engine; use at your own
risk):

- **IO-390 or other angle-valve engines with 20° BTDC on the data plate:** ADV
  shift −7.0° or −4.2°, max ADV 28.0°.
- **IO-360 or other engines with 25° BTDC on the data plate:** ADV shift −1.4°,
  max ADV 33.6°.

**Clock the P-Mags to TDC.** Time each P-Mag to TDC with the procedure in the
P-Mag ignition manual, and pause IGN-MC while you do it (see 3. Startup). Then
the advance values on the E-Mag page and the max ADV setting are real degrees
before TDC.

If you clock the P-Mags a few degrees past TDC instead (for example for a light
composite prop, or to lower the advance overall), every advance is that much
less than IGN-MC shows. Subtract it when choosing ADV shift and max ADV, and
when reading the advance on the E-Mag page. For example, clocked 3° past TDC, a
max ADV of 35.0° fires at most 32° BTDC, and an E-Mag reading of 28.0° is 25°
BTDC.

## 5.3 How a settings write works

1. Each ignition being written must have answered recently, and all its values
   must have been read in the last 15 seconds. The engine must be stopped; the
   browser asks before it writes.
2. For each ignition, every value is sent and read back. A value that doesn't
   read back correctly is sent again, up to three times. Then all values are
   read once more, in case the ignition restarted meanwhile.
3. Only when all values of a side match are they stored permanently in the
   ignition (command `/W`). If one doesn't match, nothing is stored for that
   side and the page says which value failed, for example "Left max ADV not
   confirmed: left not stored, right not written".
4. The store counts only once the ignition answers it (it echoes every
   command). Without that answer `/W` is sent again, up to three times, and
   then the write stops with "Left /W not confirmed: left may not be stored".
5. The second ignition is written 1 second after the first. "Written and read
   back" then means: every value of each side written was read back right, and
   the ignition answered the store command.
6. A write that stops (for example because the Config page was left) says what
   was stored, for example "left stored, right not stored". Values sent but not
   stored count until the ignition is powered off. *Write failed* then stays in
   the Config title until a write has stored that side. Check both sides and
   write again before you fly.
7. The unit keeps the stored values of each side, with the date and time from
   your browser (the unit has no clock). After the next power-up it compares
   them with the first reading (see "Not as written" in 4.3).

# 6. Firmware update

The version installed is shown on the Setup page ("Running:"). New versions
come as `.m5fw` files, one per board: `ign-mc-<version>.m5fw` for the Core2,
`ign-mc-cores3-<version>.m5fw` for the CoreS3. A file for the other board is
refused (SD, web page and USB flasher alike) and nothing is written.

| Method | How |
|---|---|
| SD card | Copy the `.m5fw` to the card's root folder. On the Setup page pick it and tap **Install selected**, then **Install**. |
| Web page | Firmware section: choose the file, **Install**. The file is uploaded, then the unit asks "Install from Wi-Fi?": tap **Install** on the unit within 2 minutes. **Cancel**, no answer or the engine starting cancels it. |
| USB | With a computer: download `IGN-MC-flasher-<version>.zip` (Core2) or `IGN-MC-flasher-cores3-<version>.zip` (CoreS3) from the GitHub release. It holds the flasher and that board's firmware; its `README.md` explains how to run it. The first install on a new unit must be done this way. |

SD card and web updates need the engine stopped. No web update or factory reset
can start while a settings write is running, and no write while one of them
waits for a tap. Keep the power on until 15
seconds after the unit restarts (the install dialogs say "Keep power on 15 s
after the restart."; see First start below). If anything goes wrong, the
installed firmware stays and keeps working.

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_install_sd.png" alt="Install firmware from the SD card" width="320"><br>SD card: file, new and running version</td>
<td width="50%" valign="top"><img src="img/screen_install_web.png" alt="Install from Wi-Fi question" width="320"><br>A web upload waits for Install on the unit</td>
</tr>
</table>

<table class="pair">
<tr>
<td width="50%" valign="top"><img src="img/screen_install_older.png" alt="Install older firmware question" width="320"><br>An older version asks a second time</td>
<td width="50%" valign="top"><img src="img/screen_boot_paused.png" alt="Startup paused with Start other firmware" width="320"><br>Paused startup: start the other firmware</td>
</tr>
</table>

**Checks before an install (SD card and web):**

- Only IGN-MC firmware is accepted. Any other file, including firmware for
  other devices, is refused with "Not an IGN-MC firmware".
- The confirm dialog shows the new and the running version. An older version
  than the one running asks a second time ("Install OLDER firmware?").

**First start and automatic rollback:** the unit keeps the firmware it ran
before in a second slot. A newly installed firmware has to run for 15 seconds
before it is kept. If it crashes, hangs or loses power before that, the unit
starts the previous firmware again at the next power-on and logs "Firmware …
failed to start: back to …". So after an update, leave the unit on for at
least 15 seconds before switching it off; the startup screen of a new firmware
says so ("New firmware: keep power on for 15 s").

**Starting the other firmware:** pause the startup (see 3. Startup). The
paused screen then shows **Start other firmware** with the version in the
second slot (marked "failed to start" if that is why it isn't running). Tap it
twice to start it. This is the way back to the previous version without a
computer. Every install uses the second slot, so an upload, even a cancelled
one, replaces what was there.

# 7. Logging

Each log line starts with a type and the seconds since power-on:

<div class="longtable">

| Line | Meaning |
|---|---|
| `LS:` / `LR:` | Sent to / received from the left ignition |
| `RS:` / `RR:` | Sent to / received from the right ignition |
| `TD:` | Tach and TD, once a second while the engine turns, e.g. `TD: 123.456 L1800 R1805 TD +1.2 Ok G0/0` (+ = left leads; G = tach pulses dropped as glitches since power-on, left / right; ` off R`, ` off L` or ` off LR` at the end while an ignition reports itself switched off, and until the TD is back under 4°) |
| `PW:` | Power, every 10 s: the unit's 5 V input as average (lowest..highest), the current (Core2 only), the USB-C voltage (Core2 only), the power chip's temperature and the aircraft bus (latest, then lowest..highest). `loop` is how long the unit's main loop takes, average and longest pass (normally well under 100 ms; after a pass over 500 ms the TD starts over). E.g. `PW: 10.006 5V 4.94 (4.93..4.95) chip 39.3 C bus 12.4 V (12.3..12.5) loop 3.0 max 51 ms`. At startup one line says why the unit started, e.g. `PW: 1.950 Start: reset power-on (ROM 1), AXP2101 on by VBUS (04), last off by none (00), batt no, VSYS off 2600 mV` |
| `VB:` | Vibration (CoreS3 only, not the SE), g RMS: every second while the engine turns, every 10 s with it stopped, e.g. `VB: 123.456 rpm 1800 rms 0.123 1x 0.045 2x 0.067 g` (`1x -- 2x --` below 300 rpm, while the rpm changes, and in the other cases listed under Vibration in section 5; `lost N` = seconds dropped because the unit was busy) |
| `BL:` | Screen brightness and light sensor (CoreS3 only, not the SE), every 10 s, e.g. `BL: 123.456 auto 56 % (54..58) offset +0 light 20.1 lux (18.0..23.4) counts 1234/567 gain 48 invalid 0 prox 26 (25..31) overload 0 bad 0`: Auto or Manual, the brightness and the light (latest, then lowest..highest), the sensor's raw counts and gain, and how many readings were not valid (marked so by the sensor, or overloaded by strong light). `prox` (only in Auto with **Hold while hand is near**): the proximity sensor's counts, more = closer (latest, then lowest..highest), how many readings were overloaded by strong light and how many were garbled. ` held` at the end: the brightness was held because a hand was near |
| `FW:` | Firmware: the version running at each start, every update step (from the SD card or the web page, with the uploader's address), cancels, refusals, the first-start check and rollbacks. Also `SD log interrupted at … s` when the log goes on after a card error |
| `CF:` | Settings check: the values stored by each write (with its date in UTC), and after each power-up whether they are still there, e.g. `CF: 5.580 Left settings differ from IGN-MC write 2 on 2026-11-26 01:10 UTC: max ADV`, followed by the values read and written; also Accept and Forget, and a settings write that failed |
| `SYS:` | Unit messages, web log only (Wi-Fi events, startup) |

</div>

On the SD card each power-on gets its own file, `LOG0001.TXT`, `LOG0002.TXT`
and so on. To get them off the card without taking it out, use **Log files** on
the web page (see 5. Web page).

Example of a web update, as logged:

```
FW: 47.542 Web upload from 192.168.4.2 started (1173 KB), running 2026-11-20-2215
FW: 54.977 Web upload from 192.168.4.2: 2026-11-21-0900 (1173 KB) in the spare slot, waiting for Install on the device
FW: 61.310 Web install of 2026-11-21-0900 confirmed on the device
FW: 63.402 Installed 2026-11-21-0900 (was 2026-11-20-2215), restarting
```

and in the next file, after the restart:

```
FW: 0.792 Running 2026-11-21-0900 (slot app1)
FW: 0.792 Firmware 2026-11-21-0900: first start, confirmed after 15 s
FW: 15.755 Firmware 2026-11-21-0900 confirmed after 15 s
```

## 7.1 Log analyzer

Each release has `IGN-MC-log-analyzer-<version>.zip`, a script that turns log
files into charts and spreadsheets on a computer. It needs Python 3.8 or newer
(the same as the flasher), nothing else, and works offline.

1. Unzip it and put your `LOGnnnn.TXT` files, or the zip from **Download all**,
   in the same folder.
2. Double-click **Analyze logs (Mac).command** or **Analyze logs (Windows).bat**
   (on a Mac, the first time: right-click, Open, Open), or run
   `python3 log_analyzer.py` in that folder.

For each log it writes:

- `LOGnnnn.html`: charts in the browser. Ready-made views (mag check, timing,
  ignition supply, coils, tach check, aircraft power, vibration) or any values
  ticked by hand; drag across a chart to zoom in, hover for the values, save a
  picture. Mag checks are shaded, TD alarms marked.
- `LOGnnnn.csv`: every value with its time stamp (seconds since power-on), the
  ignitions' data decoded (advance in degrees, volts, coil bars as on the screen,
  switched off), tach rpm, TD, power and vibration, for any spreadsheet.
- `LOGnnnn_settings.csv`: the settings read from both ignitions.
- A short summary: each mag check with its rpm drop and TD swing, TD alarms,
  whether the tach rpm matches the ignitions' own rpm, ignition and bus volts,
  and the longest pause of the unit's main loop.

Use the analyzer from the same release as the firmware or a newer one: an older one
may not read new kinds of log values.

The P-Mag temperature is shown as the P-Mag reports it and is not calibrated:
its accuracy is unknown, so use it for trends only, not as a real temperature.

`python3 log_analyzer.py --help` lists the options (a time window, one file),
`--list` what each CSV column means. The zip's `README.md` has the details.

# 8. Messages and what to do

<div class="longtable">

| Message | Meaning | What to do |
|---|---|---|
| **CHECK IGNITION** | The ignitions' timing differs by more than 6° | Expected during a mag check if the ignition didn't report itself off. Otherwise follow your aircraft's procedures for an ignition problem. |
| **TD  RIGHT OFF** / **LEFT OFF** / **BOTH OFF**, **OFF** for the advance | That ignition reports itself switched off | Expected during a mag check (yellow). Red above 2100 rpm: check the ignition switches. |
| Screen dark after an engine start, aircraft power on | A voltage dip during the start switched the unit off (see 2.5) | Press the power button once. |
| `--` on a side | No data from that ignition for 3 s | Check the wiring. After power-up, wait up to about 45 s. |
| TD LEFT / RIGHT tach lost | No tach pulses from one side | Check that tach wire. |
| Config page not available | Engine running (tach or ignition data above 50 rpm) | Stop the engine. |
| No SD card / SD error | Card missing or unreadable | Insert the card, or format it (FAT32 or exFAT). After a card error while logging, the unit tries a new log file every 10 s, up to five times, and notes the gap in the log. After that, or at once when the card is full, open the Setup page to try again (or restart the unit). |
| SD card not readable (Setup page) | A card is in the slot, but the unit can't read it | Format it (FAT32 or exFAT), or use another card. |
| TD left/right rpm differ | The two tachs read more than 10 % apart, so no comparison | Check both tach wires. If it stays, one ignition may be missing pulses. |
| TD tach ppr L2 R1 differ | The ignitions are set to different tach pulses per revolution | Set both to the same tach PPR on the web page (engine stopped). |
| Left not as written (Config banner, web page) | After power-up the ignition doesn't hold what IGN-MC last wrote: the write wasn't stored, or the settings were changed with another tool | Check the values ("written" shows what was written) and write them again on the web page. If the change was on purpose: Accept. |
| Write failed (Config title) | A settings write from the web page didn't finish, so an ignition may be left changed or the two sides may differ | See the message on the web page (below), check both sides and write again. The title stays until a write has stored that side. |
| Stopped, Config page left (engine turning?): … | The write stopped partway; the rest of the message says what was stored and what wasn't | With the engine stopped, check both sides and write again. |
| Left max ADV not confirmed: left not stored, … | A value didn't read back correctly after three tries, so that side wasn't stored. "Left stored, right not stored" means the left side was already done; "right not written" means the right side wasn't started. | Check the wiring and write again. Values sent before the failure may stay in the ignition's memory (not stored) until power-off. |
| Left /W not confirmed: left may not be stored | The ignition didn't answer the store command (`/W`) after three tries | Check the wiring and write again. Until stored, the values sent are only in the ignition's memory until power-off. |
| Write stopped: the device has restarted | The unit restarted during the write; the ignitions may hold values that were sent but not stored | Open the Config page, check both sides and write again. |
| Settings were written meanwhile / Another write was started meanwhile | Another browser wrote settings after this page read them | Check the values, then write again. |
| A firmware update / factory reset is waiting on the device | The unit is waiting for a tap | Tap **Install**, **Reset** or **Cancel** on the unit, then try again. |
| Last write not stored: write again first | Accept was used after a write that failed partway; those values are lost when the ignition is powered off | Write the settings again. |
| Left LED mode invalid | The ignition reports an unknown LED mode, so nothing is written to it | Check the ignition with the manufacturer's tool. |
| Left settings not read recently | Not every setting of that side was read in the last 15 s | Wait until all values show, then write again. |
| Config page not shown on the device | Settings can only be written while the Config page is open on the unit | Open the Config page on the unit. |
| Not an IGN-MC firmware | The file is not IGN-MC firmware | Use a `.m5fw` from an IGN-MC release. |
| Firmware for another board | The file is for the Core2 and the unit is a CoreS3, or the other way round | Use the file for this board: `ign-mc-cores3-…` for a CoreS3, `ign-mc-…` without "cores3" for a Core2. |
| Not confirmed on the device in time | A web upload waited 2 minutes without **Install** on the unit | Upload again and tap **Install** on the unit. |
| Not a firmware file | The file isn't a firmware image at all | Use a `.m5fw` from an IGN-MC release. |
| Engine turning: update stopped | The engine started while a web upload was running | Start the update again with the engine stopped. |
| Image check failed / Flash write error / File too big | The new firmware wasn't installed; the one running is kept | Try again, with a freshly downloaded file. |
| Upload stopped: the device refused it or the connection was lost | The upload didn't arrive; the firmware running is kept | Check that the engine is stopped and the Wi-Fi link is good, then upload again. |
| A settings write is running: try again | An update or factory reset was started during a settings write | Wait for "Written and read back", then try again. |
| One firmware file per upload | More than one file was sent in one upload (not possible from the web page) | Upload one file. |

</div>

# 9. Specifications

| | |
|---|---|
| Unit | M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE (2.1), with the adapter board |
| Display | 2.0" 320 × 240 colour touch screen |
| Power input | 7–18 V (12 V aircraft systems) |
| Battery | None (removed) |
| Light sensor | CoreS3 and CoreS3 Lite: automatic screen brightness |
| Screen light | CoreS3, CoreS3 Lite and CoreS3 SE: about 1.3 to 1000 cd/m² (white), measured on one unit |
| Vibration sensor | CoreS3 and CoreS3 Lite: total, 1x and 2x crank order, g RMS |
| Ignition ports | 2 × RS-232, 9600 baud, not isolated |
| Tach inputs | 2, optocoupled |
| TD | ±10° display, alarm above 6° for 2 s, armed from 450 rpm |
| Engine lock | Config, Setup and Wi-Fi blocked above 50 rpm (tach or ignition data) |
| Wi-Fi | Off, own access point (WPA2) or client; web page on port 80 |
| SD card | microSD, FAT16/32 or exFAT |

# Appendix: updating this manual

- **Text:** edit `docs/manual.md`.
- **Drawings:** edit `docs/img/*.svg`.
- **Screenshots:** connect the Core2 (or CoreS3) over USB, open the page on the device,
  then run

  ```
  ~/.platformio/penv/bin/python tools/screenshot.py --series docs/img
  ```

  and type the file name for each page (for example `screen_config`).
  Opening the USB port restarts the unit once; the script then stays
  connected. Instead of touching the screen, a USB line `page 1` .. `page 5`
  opens a page (blocked pages stay blocked).
- The Wi-Fi screenshot shows the access point password and QR code: blur
  them before committing.
- **PDF:** `tools/build_manual.sh` makes `docs/manual.pdf`. GitHub Actions
  builds it on every change and attaches it to each firmware release.
