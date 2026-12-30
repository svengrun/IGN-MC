# Licensing

IGN-MC (Ignition Monitor & Configurator).

Copyright (c) 2026 Sven Gruenitz

This project has three parts under three licenses. All three are
reciprocal: whoever distributes a changed version has to release it under
the same license.

| Part | Files | License |
|---|---|---|
| Software | `src/`, `lib/`, `tools/`, `simulator/`, `log-analyzer/`, `flasher/` (script), `mech/*.py`, the calculation script in `adapter-board-revB/calc/`, `platformio.ini` | GNU GPL v3.0 or later ([LICENSE](LICENSE), [LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt)) |
| Hardware | `adapter-board/` (rev A) and `adapter-board-revB/` (rev B): schematic, Gerbers, BOM, CPL, EasyEDA source, STEP; `mech/*.step`, `mech/*.stl` | CERN Open Hardware Licence v2, Strongly Reciprocal (CERN-OHL-S-2.0, [LICENSES/CERN-OHL-S-2.0.txt](LICENSES/CERN-OHL-S-2.0.txt)) |
| Documentation | `docs/`, README files and other written docs, with their pictures | Creative Commons Attribution-ShareAlike 4.0 (CC BY-SA 4.0, [LICENSES/CC-BY-SA-4.0.txt](LICENSES/CC-BY-SA-4.0.txt)) |

Hardware source location (CERN-OHL-S sections 1.9 and 4):
https://github.com/svengrun/IGN-MC (adapter board rev A and rev B, enclosure)

Third-party components keep their own licenses; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The files in `flasher/boot/`
are built from Espressif's ESP-IDF and Arduino-ESP32 and are covered there,
as are the parts of the simulator's browser version that come from others.

"Emagair", "E-Mag", Hartzell and "P-Mag" are names of their owner. They are used here
only to say which ignitions this project works with. This project is not
made, endorsed or supported by Emagair or Hartzell Aviation.

There is no warranty for any part of this project (GPL sections 15-16,
CERN-OHL-S section 6, CC BY-SA section 5). It is not certified for use in
aircraft.
