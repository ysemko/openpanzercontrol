# Hardware Acceptance

Hardware acceptance must be performed by a human.
Before the first motor test, place the tank on a bench stand and remove load
from both tracks.

All acceptance cases are defined in `docs/Functionality/RC-Panzer-FSD.md`,
section 13.2. Each result must be recorded with date, firmware version,
configuration, and measurements.

Additional acceptance requirements from the current FSD:

- The turret shall rotate continuously without software or mechanical angle
  stops; its slip ring shall carry the turret and servo connections reliably.
- The gun shall use the tank's configured `gun_min_deg` / `gun_max_deg`
  profile. The firmware shall not require manual servo calibration.
- The BMS shall perform automatic undervoltage shutdown; the firmware shall
  not claim or implement its own battery shutdown threshold.
- HTTP acceptance shall start only after a separate, approved API design.

NRF24 acceptance for HW-06 remains pending: no RF hardware test has been
performed, and channel/address have not been released by a human.
