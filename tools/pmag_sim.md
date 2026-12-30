# P-Mag simulator (`tools/pmag_sim.py`)

`pmag_sim.py` makes a Mac behave like one P-Mag / E-Mag ignition on a serial port. It lets the
E-Mag page, the Config page and the web page be tested without ignitions. Run two copies, one
per USB-RS232 adapter, for the left and right sides.

It needs only Python 3's standard library (no pyserial) and runs on macOS.

## Setup

**Wiring:** each adapter goes to one side of the adapter board's DA-15 (Core2 or CoreS3):

| Side | Unit RX (adapter TX goes here) | Unit TX (adapter RX goes here) |
|---|---|---|
| Left (port A) | pin 15 | pin 8 |
| Right (port B) | pin 6 | pin 14 |

GND is pin 13. The adapters' ports are `/dev/cu.usbserial-*`; `ls /dev/cu.*` lists them.

**One side with the screen:**

```bash
python3 tools/pmag_sim.py /dev/cu.usbserial-XXXX
```

**Both sides, headless, logged, controllable while running:**

```bash
python3 tools/pmag_sim.py /dev/cu.usbserial-AAAA --headless --side L --log logs/sim_left.log --control /tmp/left.ctl
```

```bash
python3 tools/pmag_sim.py /dev/cu.usbserial-BBBB --headless --side R --log logs/sim_right.log --control /tmp/right.ctl
```

**A virtual port** for testing a program on the Mac itself, without hardware. The port's name
is printed at startup.

```bash
python3 tools/pmag_sim.py --pty
```

## Options

| Option | Does |
|---|---|
| `PORT` | Serial device to use. Fixed at 9600 8N1. |
| `--pty` | Create a virtual serial port instead of using `PORT`. |
| `--headless` | No screen. Every event goes to stdout as a timestamped line. Stop with Ctrl-C. |
| `--set KEY=VALUE` | Starting value of a field (see Fields). Can be given several times. |
| `--log FILE` | Line log of both directions, appended to `FILE` (see Log file). |
| `--side L` / `--side R` | Prefix in the log file: `LS`/`LR` or `RS`/`RR`. Default `L`. |
| `--no-echo` | Don't echo commands back. |
| `--eol cr` / `crlf` / `lfcr` / `lf` | Line ending of replies, echoes and stream frames. Default `cr`. |
| `--control FIFO` | Named pipe for `key=value` changes while running, with or without the screen. Created if missing. |

## What it does

**Requests** are lower case (`/n`): the reply is `<letter><2 hex digits>`, then the line
ending. It comes after the reply delay (`delay`, default 10 ms).

| Request | Reply |
|---|---|
| `c` | ADV shift, one's complement for negatives (−1 = `FE`, −3 = `FC`), or `craw` if set |
| `d` `l` `m` `n` `p` `t` `u` | the field of the same name |
| `e` | temperature |
| `w` | P-Mag volts, raw |
| `z` | highest temperature since start |
| `r` | rotation (set by `/R`) |
| `f` `g` `k` `v` `y` | `00` |
| `b` `h` `j` `q` `x` | no reply: their reply format is unknown |

**Commands** are upper case:

| Command | Effect |
|---|---|
| `/M` `/N` `/C` `/D` `/L` `/T` + value | set that field, clamped to its range; `/C` also clears `craw` |
| `/I1` / `/I0` | start / stop the hex stream (`/I2`, the binary stream, isn't simulated) |
| `/R` + value | rotation, bit 0 |
| `/PZ` | prop angle to 0 |
| `/S+` / `/S-` | target advance one step up / down |
| `/SM` / `/SA` | manual / automatic advance; only shown on screen |
| `/W` | stores the settings permanently (see Running and permanent settings) |
| `/*` `/J` `/F` `/G` `/A` | accepted, no effect |
| `/Z` | restarts the ignition: permanent settings, stream off (watchdog test) |

**Echo:** like a real P-Mag, every command and request is echoed back as its own line, after
any reply (`cFC`, then `/c`). `--no-echo` turns this off. Use it to test the firmware's "/W not
confirmed" path.

**Stream:** with the stream on, a frame `=` + hex bytes is sent `rate` times a second:

```
rpm (2 bytes, high first), target advance, byte 3, mode, volts, temperature, coil 1/2, coil 3/4
```

`frame` sets how many of these 9 bytes are sent (3..9). The 7-byte short form has no coil
values.

**Running and permanent settings:** like a real P-Mag, the simulator has `n c m d t l` twice: the
values it runs on, and the permanent ones. Commands, the screen and the control pipe change the
running values; only `/W` copies them to the permanent ones. After a power cycle (`power=0`, then
`power=1`) it runs on the permanent values again. At the start both are the same, `--set` values
included. The screen shows `/W: 20` behind a value whose permanent one is different.

**Offline:** an offline ignition (`online=0`, or the space key) ignores everything and sends
nothing.

## Fields

Set them with `--set`, on the screen, or through the control pipe. Values are whole numbers;
`0x` hex works too (`craw=0xFE`). `volts` takes volts (`volts=13.9`), which become
raw = (V − 0.5) × 10.

| Key | Meaning | Range | Default |
|---|---|---|---|
| `rpm` | stream rpm | 0..9999 | 0 |
| `tadv` | target advance, steps of 1.4° (stream byte 2) | 0..45 | 14 |
| `cadv` | stream byte 3 (0x1F when stopped on a real P-Mag) | 0..255 | 0 |
| `volts` | P-Mag supply, raw (V = raw / 10 + 0.5); stream and `w` | 10..255 | 128 (13.3 V) |
| `temp` | temperature, °C (stream and `e`) | 0..150 | 35 |
| `coil1` / `coil2` | coil 1/2 and 3/4, raw (IGN-MC shows × 2) | 0..255 | 23 |
| `mode` | stream mode byte | 0..255 | 0 |
| `frame` | stream frame length, bytes | 3..9 | 9 |
| `rate` | stream frames per second | 1..20 | 5 |
| `stream` | stream on (1) / off (0), as `/I1` / `/I0` | 0..1 | 0 |
| `n` | max ADV, steps | 14..35 | 20 |
| `c` | ADV shift, steps | −9..9 | 0 |
| `craw` | raw byte for the `c` reply, −1 = off (to test odd encodings) | −1..255 | −1 |
| `m` | max rpm, × 256 | 0..16 | 12 |
| `p` | prop angle, × 1.406° | 0..255 | 64 |
| `d` | start delay | 0..8 | 0 |
| `t` | tach ppr | 0..2 | 2 |
| `l` | LED mode: 0 Kill, 1 Mode, 2 Diag, 3 Sens | 0..3 | 3 |
| `u` | firmware rev | 0..255 | 40 |
| `delay` | reply and echo delay, ms | 0..500 | 10 |
| `drop` | ignore the next N setting commands | 0..99 | 0 |
| `asleep` | silent at start: 0 no, 1 until `/*`, 2 deaf | 0..2 | 0 |

**Switches** (0 = off, 1 = on), also with `--set` and the control pipe:

| Key | Meaning | Default | Screen key |
|---|---|---|---|
| `power` | 0 = without power: sends nothing, unstored settings are lost. 1 = on again, stream off | 1 | `p` |
| `online` | 0 = the ignition ignores everything and sends nothing, but keeps its settings | 1 | space |
| `ramp` | rpm ramp, 0 → 2700 → 0 rpm over 30 s (restarts at 0 when switched on) | 0 | `r` |
| `jitter` | stream rpm ±20 and coils ±2, per frame. Without it the coil values never change, so with the rpm at 300 or more IGN-MC shows its coil bars as `--` after about 30 s | 0 | `j` |

## Fault simulation

**Lost setting commands (`drop=N`):** the next N of `/M /N /C /D /L /T` with a value are
ignored and not echoed, as if lost on the line. This tests the write read-back and
its retries, up to 3 sends per setting.

```bash
echo drop=2 > /tmp/left.ctl
```

**Power loss (`power`):** takes the settings back to the permanent ones, as a real P-Mag does.

```bash
echo power=0 > /tmp/left.ctl
```

```bash
echo power=1 > /tmp/left.ctl
```

**Slow power-up (`asleep`):** a real P-Mag can ignore everything for 20–45 s after power-up,
then answer only after the next `/*`, echoing just `/`.
- `asleep=1`: everything is ignored until a `/*` arrives, which is echoed as `/`. After that
  the simulator answers normally.
- `asleep=2`: ignores everything until changed.

This tests the Config page's `/*` retry for a silent side.

**Odd ADV shift bytes (`craw`):** sends any raw byte as the `c` reply, for example `craw=0xFF`
(read as 0) or `craw=0xF6` (−9). `/C` with a value switches it off.

**Other faults:**
- **Reply timing:** `delay` up to 500 ms, past IGN-MC's 300 ms reply timeout.
- **Line endings:** `--eol` for clients that expect a different ending.
- **No stream rpm:** `frame=3` sends only rpm and target advance.

## Screen (without `--headless`)

The screen lists the fields on the left and the log on the right. The top line shows online /
offline, ramp, jitter, the advance mode, the stream (sending or off) and the lines sent (TX, of
them stream frames) and received (RX) so far. The log lists the commands received and the keys
pressed; stream frames aren't logged (several a second), only counted in the top line.

| Key | Does |
|---|---|
| Up / Down | select a field |
| Left / Right | change it by one step (rpm in steps of 50) |
| `[` / `]` | change it by ten steps |
| Enter | type a value |
| space | online / offline |
| `p` | power off / on |
| `r` | rpm ramp on / off: 0 → 2700 → 0 rpm over 30 s, crossing the E-Mag page's 1600 / 2000 rpm bar limits |
| `j` | jitter on / off: stream rpm ±20, coils ±2, per frame |
| `q` | quit |

Changing the rpm by hand stops the ramp. The control pipe works here too.

## Control pipe (`--control`)

Write `key=value` lines to the pipe while the simulator runs:

```bash
echo rpm=1800 > /tmp/left.ctl
```

```bash
echo stream=1 > /tmp/left.ctl
```

```bash
echo coil1=8 > /tmp/left.ctl
```

Each change is logged, and goes into the log file as a `#` line. An unknown key or a bad
value is logged and ignored.

To take a side offline and back:

```bash
echo online=0 > /tmp/left.ctl
```

```bash
echo online=1 > /tmp/left.ctl
```

## Log file (`--log`)

Every line both ways, with seconds since start, in IGN-MC's SD log format:

```
# pmag_sim L on /dev/cu.usbserial-AAAA, started 2026-11-22 10:15:00, eol cr, echo on
LS:   12.345 /C-3  [+12 +11 +10 +11 ms]
LR:   12.360 cFC
#   15.002 set drop=2
```

- `LS` / `RS`: what the controller (the IGN-MC unit) sent, with the gaps between its bytes. The gaps
  show whether a command came as one burst or one character at a time.
- `LR` / `RR`: what the simulator sent.
- Non-printable bytes are shown as `<1B>`.

Compare it with the unit's SD log of the same run to check timing from both ends.

## Limits

- One ignition per process; run two for both sides.
- No tach pulses. The TD always needs them, and so does the E-Mag page's rpm with the RPM
  source *Tach pulses* (default): use the generator (`tools/td_bench.py`). The stream rpm
  is shown with *Ignition data*, and below the set rpm with *Hybrid*. It also sets the engine
  lock above 50 rpm.
- The permanent settings live only while the simulator runs.
- `power=1` answers at once; add `asleep=1` or `asleep=2` for a P-Mag's slow start.
- The binary stream (`/I2`) isn't simulated.
