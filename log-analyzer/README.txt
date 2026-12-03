IGN-MC log analyzer
===================

Turns IGN-MC log files (LOGnnnn.TXT from the SD card, or the zip from the web page's
"Download all") into:

  LOGnnnn.html          charts you can open in any browser (works offline, nothing is sent anywhere)
  LOGnnnn.csv           all values, for Excel, Numbers, Google Sheets or LibreOffice
  LOGnnnn_settings.csv  the ignition settings read during that power-on

It also prints a short summary: mag checks with rpm drop and timing divergence (TD), TD alarms,
whether the tach readings match the ignitions' own rpm, ignition volts, bus voltage, vibration.

You need Python 3.8 or newer (the same as for the firmware flasher). Nothing else to install.


Quick start
-----------
1. Put your log files (or the downloaded zip) in this folder.
2. Mac: double-click "Analyze logs (Mac).command".
   (The first time, macOS may refuse to open it: right-click it, choose Open, then Open.)
   Windows: double-click "Analyze logs (Windows).bat".
3. The chart pages open in your browser. The CSV files are next to the logs
   (for a zip: in a folder named after the zip).

From a terminal:

  python3 log_analyzer.py                         every log and log zip in this folder
  python3 log_analyzer.py LOG0003.TXT             one log
  python3 log_analyzer.py LOG0003.TXT --from 200 --to 400    only 200 .. 400 s
  python3 log_analyzer.py --list                  what every CSV column means
  python3 log_analyzer.py --help                  all options

On Windows, type "py" instead of "python3".


The chart page
--------------
- Views (top left): ready-made sets of charts, e.g. "Mag check" or "Ignition supply".
- Values: tick any value to add it. Values with the same unit share a chart;
  left ignition is blue, right is orange.
- Drag across a chart to zoom in; double-click (or "Whole log") to see everything.
- Shaded bands: an ignition reported itself switched off (mag check). Red lines: TD alarm.
- Hover (or tap) for the exact values. "Save picture" saves the charts as a PNG.
- The summary and the list of events (firmware, settings writes) are below the charts.


The CSV file
------------
- One row per logged line, at its own time stamp, in seconds since the unit was switched on
  (the unit has no clock). The "source" column says which line the row comes from:
  L / R = ignition data (about once a second each), TD = tach and timing (once a second while
  the engine turns), PW = power (every 10 s), VB = vibration (CoreS3), event = messages.
- Each row also shows the latest value of everything else, until it is 3 s old (power and
  vibration: 15 s). So you can chart any column against time_s directly.
  --sparse writes only each row's own values instead.
- Columns starting with L_ are the left ignition, R_ the right.


What the values mean (and what is not known)
--------------------------------------------
- rpm_tach: measured by IGN-MC from the tach pulses. rpm_stream: reported by the ignition.
- adv_deg: the ignition's target advance (P-Mag value, 1.4 deg steps).
- td_deg: timing divergence, + = left fires first. Blank while not armed (below 450 rpm,
  settling, a tach missing).
- volts_V: the voltage the ignition runs on (its generator, or the bus while that is higher).
- coil12 / coil34: the coil bars as on the screen (0..100). Green on the screen = 35..75.
- off: 1 while the ignition reports itself switched off (P-lead grounded).
- temp_C and byte3: decoded as well as is known. byte3's meaning is not known.
Values are decoded the same way the firmware does. Log formats from older firmware
(for example "TDA" before 2026-12-01) are read too.
