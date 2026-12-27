# Open Questions

Open points marked `[O]` in the FSD are not to be treated as final values.
The hardware and measurements below must be recorded before implementation.

| Question | Required evidence | Status |
|---|---|---|
| Chain motors, encoders, stall currents, fuse value | Datasheets and measurements | Open |
| Turret motor, driver, slip ring, magnet mounting | CAD and commissioning | Open |
| Gun limits | Measure travel; enter `gun_min_deg` / `gun_max_deg` as tank profile | Open |
| NRF channel and address | RF test | Open |
| Proposed pins and LED purposes | Hardware assembly | Open |

## WP-00 – Klärungen vor WP-01

Diese Punkte sind keine Freigabe, fehlende Hardwarewerte selbst festzulegen.
Die genannten FSD-Abschnitte/Testvektoren müssen vom Auftraggeber
widerspruchsfrei bestätigt oder korrigiert werden. Details und Architektur-
Vorschlag stehen in [ARCHITECTURE_BASELINE.md](./ARCHITECTURE_BASELINE.md).

| Question | FSD conflict / missing contract | Needed decision | Status |
|---|---|---|---|
| Runtime actuator-write failure | §4 specifies restart after output initialization failure; no policy defines recovery if a runtime HAL write fails or an output cannot be deasserted. | Confirm whether to latch the affected subsystem disabled until reboot, retry, or escalate to a controlled reset, and what status/fault is exposed. | Open; safety behavior must be explicit |

## Beschlossene Entscheidungen aus WP-00-Fortführung

| Decision | Contract |
|---|---|
| Fixed timeout | `timeout_ms` is fixed at 500 ms and cannot be configured or disabled. |
| Gun limits | The tank profile defines `gun_min_deg` and `gun_max_deg`; the example is −5° to +20°. `gun=0` means 0°, not a generic neutral. No manual calibration. |
| Gun pulses | Fixed 1000 / 1500 / 2000 µs for −1000 / 0° / +1000. |
| Free turret | No software angle stops or direction reversal at an angle. Continuous rotation is required. A slip ring carries the turret/servo electrical connections. |
| Battery protection | No firmware undervoltage warning or shutdown feature. The BMS performs automatic shutdown. |
| HTTP API | Not yet specified or implemented. Endpoint, JSON, status, error, and test design is postponed to a later WP-05/API phase. |
