# RC-Panzer 1:16 — Functional Specification Document (FSD)

| Feld | Wert |
|---|---|
| Version | 0.3 (ersetzt 0.2) |
| Stand | 2026-12-26 |
| Status | Entwurf, Freigabe ausstehend |
| Repository | `ysemko/openpanzercontrol` |
| Zielplattform | ESP32-WROOM-32 |
| Toolchain | ESP-IDF **v6.1.1**, C++26 (`gnu++26`) |

**Änderungen gegenüber 0.2:** SAFE-Modus, `arm`-Reset, Neutral-Regel und abschaltbarer Timeout (FR-CMD-04) entfallen. Stepper und ULN2003A entfallen, Turm mit DC-Getriebemotor und AS5600. Bis zu 10 LEDs über MCP23017. Akku und BMS neu festgelegt. Funkframe auf 18 Byte geändert.

## 0. Arbeitsregeln für den KI-Agenten

1. **Reihenfolge:** Die Phasen aus §14 nacheinander umsetzen. Eine Phase ist erst fertig, wenn ihre Tests grün sind und `idf.py build` ohne Warnungen läuft.
2. **Testgetrieben:** Zuerst die Host-Tests aus §12 schreiben, dann die Implementierung.
3. **Kennzeichnung:** `[F]` = festgelegte Anforderung (aus 0.1 oder vom Auftraggeber). `[V]` = Vorschlag. `[O]` = offen (§15). `[V]`-Werte wie angegeben umsetzen, aber zentral konfigurierbar halten.
4. **Nichts erfinden:** Für `[O]`-Punkte keine Werte als final behandeln. Bei Widersprüchen Motoren aus lassen und die Frage in `docs/QUESTIONS.md` notieren.
5. **Ehrliche Nachweise:** Ein grüner Host-Test belegt nur Logik. Anforderungen mit Hardware-Nachweis (§13) niemals als verifiziert melden.
6. **Keine Testbench:** Es darf keine Abhängigkeit von der früheren Testbench geben.
7. **Kein SAFE-Modus:** Keinen Fehler-, Sperr- oder Quittierzustand für Kommandoverlust einbauen.
8. Tests nicht abschwächen oder löschen, um sie grün zu bekommen. Zweifel an Testvektoren in `docs/QUESTIONS.md` begründen.

## 1. Systemüberblick

Eingebettete Steuerung für einen 1:16-RC-Panzer (2–4 kg) mit **einem** ESP32 in der Wanne.

**Ziele v1:** Fahren mit zwei Ketten, Turmdrehung, Rohrhöhe, bis zu 10 LEDs, Batteriemessung, Status per REST/JSON, Steuerung per NRF24L01+ oder HTTP. Ohne eingehende Kommandos führt der Panzer keine Aktionen aus. Fahren und Turm funktionieren ohne Server.

**Nicht Teil von v1:** ESP-NOW, Turm-ESP32, IR-Kampf, FPV/Video, Match-Verwaltung, Replay, autonomes Fahren, Abstandssensoren, SD-Karte, Sound, Mündungsfeuer/Rauch, Outdoor-Härtung, OTA, BLE, MQTT, Laden im Panzer.

**Liefergrenze [V]:** Diese FSD beschreibt die Hull-Firmware. Fernbedienung und Relay-Server (Raspberry Pi 5 / Linux-Laptop) sind eigene Arbeitspakete mit den Schnittstellen aus §7 und §8.

## 2. Hardware

### 2.1 Komponenten

| Funktion | Bauteil |
|---|---|
| Controller | ESP32-WROOM-32 (kein WROVER: GPIO16/17 werden benutzt) |
| Funk | NRF24L01+ |
| Kettenantrieb [F] | 2 × 12-V-Getriebemotor mit Encoder (Typ [O]) |
| Kettentreiber [F] | L298N; beide H-Brücken sind durch die Ketten belegt |
| Turmantrieb [V] | kleiner DC-Getriebemotor, z. B. N20 6 V (Typ [O]) |
| Turmtreiber [V] | DRV8833-Modul an 5 V (eine Brücke genutzt) |
| Turmwinkel [F] | AS5600 (I²C, 0x36), diametraler Magnet |
| Rohrhöhe [F] | SG90-Servo |
| LED-Erweiterung [F] | MCP23017-Board (I²C, 0x20) |
| Akku und BMS | siehe §2.4 |

Der L298N hat nur zwei H-Brücken (OUT1/2 und OUT3/4). Für den Turm ist deshalb ein eigener Treiber nötig. Hat das vorhandene Board tatsächlich vier Motorkanäle, ändert sich nur §2.2 und die Turm-HAL.

### 2.2 Pinbelegung

| Signal | GPIO | Hinweis |
|---|---:|---|
| L298N ENA / M1 / M2 (links) | 25 / 26 / 27 | [F] |
| L298N M3 / M4 / ENB (rechts) | 32 / 33 / 4 | [F] |
| SG90 PWM | 22 | [F] |
| DRV8833 IN1 / IN2 (Turm) | 21 / 16 | [V], frühere Stepper-Pins |
| I²C SDA / SCL | 13 / 14 | [V], 3,3-V-Pull-ups; AS5600 + MCP23017 |
| NRF24 SCK / MISO / MOSI | 18 / 19 / 23 | [V] VSPI |
| NRF24 CE / CSN | 17 / 5 | [V] |
| Encoder links / rechts (ein Kanal) | 34 / 35 | [V], nur Eingang, externe Pull-ups |
| Batteriespannung | 36 | [V], ADC1 (ADC2 ist mit WLAN nicht nutzbar) |

Frei: GPIO2, 15, 39. GPIO1/3 sind die Konsole. GPIO0 und GPIO12 nicht belegen. NRF24-IRQ wird nicht verbunden (Polling).

### 2.3 LEDs

| Expander-Pin | Funktion |
|---|---|
| GPA0–GPA7, GPB0, GPB1 | LED 0–9, frei steuerbar (Bit 0–9 der Lichtmaske) |
| GPB2 | [V] Verbindungs-LED der Firmware |

- Zuordnung LED → Zweck (Fahrlicht, Rücklicht, …) ist Sache des Fahrzeugprofils.
- Jede LED mit eigenem Vorwiderstand, ca. 5 mA; bei roter LED an 3,3 V etwa 270 Ω.
- Weiße und blaue LEDs haben an 3,3 V wenig Spannungsreserve: über einen Treiber (z. B. ULN2803A) an 5 V betreiben. Die Firmware-Logik bleibt gleich (Ausgang high = LED an).
- Gesamtstrom des MCP23017 unter dem Datenblattlimit halten.

### 2.4 Akku, BMS und Versorgung [V]

Kostengünstiger Vorschlag (ersetzt den 3S-LiPo-Vorschlag):

| Teil | Vorschlag |
|---|---|
| Zellen | 3 × 18650 Li-Ion in Serie (3S1P), ca. 2500–3000 mAh, ≥ 10 A Dauerstrom, z. B. Samsung 25R; Markenware vom seriösen Händler |
| BMS | **HX-3S-FL25A-A**, 3S 25 A, Variante **mit Balancer** |
| Ladegerät | CC/CV-Netzteil für 3S Li-Ion, 12,6 V, ca. 1 A |
| Sicherung | 7,5 A in der Plusleitung [O: nach Messung der Blockierströme] |
| 5-V-Versorgung | Step-down-Modul ≥ 3 A für ESP32, Servo, Turm, LEDs |

Das Akkupack (Zellen im Halter oder verschweißt, BMS, Stecker) wird **zum Laden aus dem Panzer entnommen**. Das BMS schützt, es lädt nicht. Zellen nie direkt anlöten.

```text
Zellen → BMS (B-, B1, B2, B+) → P+/P- → Akkustecker
Im Panzer: Stecker → Sicherung → Schalter → L298N (12 V) und Step-down (5 V)
Extern:    Stecker → 12,6-V-Ladegerät
```

Angaben zum BMS laut Händlerdaten (je nach Charge verschieden): Überladeschutz ca. 4,25–4,35 V, Tiefentladeschutz ca. 2,3–3,0 V je Zelle. Beides ist grob. Deshalb zusätzlich die Software-Unterspannungssperre (§6) und ein Ladegerät mit genau 12,6 V. Vor dem Einbau nachmessen.

### 2.5 Elektrische Vorgaben

- ESP32-Eingänge maximal 3,3 V; Encoder mit 3,3 V versorgen oder pegelwandeln.
- [V] 10-kΩ-Pull-downs an ENA, ENB, DRV8833 IN1/IN2, damit Motoren bei Reset aus sind. ENA/ENB-Jumper am L298N entfernen.
- [V] Spannungsteiler 100 kΩ (oben) / 22 kΩ (unten): 12,6 V ergeben ca. 2,27 V.
- Den 5-V-Ausgang eines L298N-Boards nicht mit dem Step-down parallel schalten. Gemeinsame Masse, Stützkondensatoren, Brownout-Detector aktiviert.

## 3. Softwarearchitektur

```text
L2 Anwendung    Quellenwahl | Fahrregelung | Turm/Rohr | Licht | Batteriepolitik
L1 Schnittst.   NRF24-Decoder | REST/JSON | Encoder | H-Brücken | Servo | ADC | I²C
L0 Fundament    ESP-IDF 6.1.1 | FreeRTOS | WLAN | NVS | GPIO | Watchdog
```

Regeln:
- Abhängigkeiten zeigen nur nach unten.
- NRF24- und HTTP-Handler erzeugen nur ein gemeinsames `Command`. **Kein Handler steuert Aktoren direkt**; das tut nur der Control-Task.
- Die Logik liegt in `components/core`: reines C++ **ohne ESP-IDF-Header**, Zeit als Parameter (`now_ms`), Hardware über Interfaces (`IMotorOutput`, `IServo`, `IAngleSensor`, `IEncoder`, `IBatteryAdc`, `ILeds`, `ISpiDevice`, `IConfigStore`).

```text
components/core/        Logik (hostfähig)
components/hal_esp32/   Implementierungen der Interfaces
components/net/         WLAN, HTTP-Server
main/                   Verdrahtung, Tasks
test/host/              Unit-Tests (CMake, ohne ESP-IDF)
test/target/            Unity-Test-App
docs/                   QUESTIONS.md, HARDWARE_ACCEPTANCE.md, API.md
.github/workflows/      CI
```

Command: `source {NRF, HTTP}`, `throttle`, `steering`, `turret`, `gun` (je −1000…+1000), `leds` (Bitmaske 0…1023), `rx_time_ms`.

**Tasks [V]:** Control-Task mit 10 ms Periode (höchste Anwendungspriorität, am Task-Watchdog). Funk-Polling ≤ 5 ms. HTTP und I²C dürfen den Control-Task nicht blockieren (Queue bzw. Snapshot, I²C mit Timeout).

## 4. Kommandoquellen und Zustände

- **FR-CMD-01 [F, Must]** Nur eine Quelle steuert gleichzeitig. Ausgaben werden nie gemischt.
- **FR-CMD-02 [F, Must]** NRF24 hat Vorrang vor HTTP. Wirkung ≤ 100 ms ab dem ersten gültigen Frame.
- **FR-CMD-03 [F, Must]** Ohne gültiges Kommando innerhalb von `timeout_ms` (Standard 500 ms, ±50 ms) führt der Panzer keine Aktionen aus. Das nächste gültige Kommando wirkt sofort, ohne Reset oder Quittierung.

Eine Quelle ist **frisch**, solange `now - letzter_gültiger_Frame < timeout_ms`. Aktiv ist NRF, wenn frisch, sonst HTTP, wenn frisch, sonst keine. Der Wechsel erfolgt in beide Richtungen sofort.

| Zustand | Bedingung | Verhalten |
|---|---|---|
| BOOT | Initialisierung | alle Ausgänge aus, Servo neutral |
| IDLE | keine frische Quelle | Ketten und Turm aus, Servo hält Position, LEDs unverändert |
| ACTIVE | frische Quelle | Kommandos anwenden |

IDLE ist kein Fehlerzustand. Direkt nach dem Boot sind alle LEDs aus.

Ein bereits ausgelenkter Steuerknüppel wirkt nach dem Verbindungsaufbau sofort; die Rampe (§5.1) begrenzt den Anlauf.

**Start [V]:** Schlägt die Initialisierung der Motor-/Servo-Ausgänge, des Watchdogs oder des Control-Tasks fehl: Ausgänge aus, Fehler loggen, Neustart nach 5 s. Ausfall von NRF24, AS5600, MCP23017, ADC oder WLAN setzt nur ein Fehlerflag und deaktiviert das Teilsystem.

## 5. Fahren, Turm, Rohr, Licht

### 5.1 Antrieb

- **FR-DRV-01 [F, Must]** Zwei unabhängige Ketten (Skid-Steering). Reaktion ≤ 200 ms, Richtung immer korrekt, Geschwindigkeit innerhalb 20 %.
- **FR-DRV-02 [F, Must]** Ohne frische Quelle Motoren aus, spätestens 500 ms (±50) nach dem letzten Kommando. ENA/ENB = 0 %, M1–M4 = low.
- **FR-DRV-03 [V, Should]** Fahrt und Lenkung getrennt, Beschleunigungsbegrenzung, keine sofortige Richtungsumkehr.

Mischung (Integerarithmetik; `steering > 0` = rechts):

```text
l = throttle + steering ; r = throttle - steering
m = max(|l|, |r|)
if m > 1000: l = l*1000/m ; r = r*1000/m      // Division schneidet Richtung 0 ab
```

Rampe [V]: 2000 ‰/s (20 ‰ je 10-ms-Zyklus) je Seite, durchläuft 0. **Kommandoverlust umgeht die Rampe** und schaltet sofort ab; beim Wiedereinsetzen startet die Rampe bei 0.

H-Brücke: Wert > 0 → Mx=1, My=0; < 0 → Mx=0, My=1; 0 → beide 0, Duty 0. LEDC, 10 Bit, 5 kHz [V]; `duty = |v| * 1023 / 1000`. Drehrichtung je Seite invertierbar.

Encoder [V]: Impulse per PCNT zählen, Impulse/s im Status melden. v1 fährt ungeregelt; Drehzahlregler erst, wenn Motor und Encoder feststehen [O].

### 5.2 Turm

- **FR-TWR-01 [F, Must]** Der ESP32 steuert die Turmdrehung direkt und meldet den Winkel. Reaktion ≤ 300 ms, Toleranz ±5°. Keine unbegrenzte Drehung.
- `turret` ist eine **Drehgeschwindigkeit** (0 = stehen). DRV8833: Wert > 0 → PWM auf IN1, IN2 = 0; < 0 → IN1 = 0, PWM auf IN2; 0 → beide 0. `duty = |turret| * turret_max_duty / 1000`, Default `turret_max_duty` = 1023.
- Winkelgrenzen aus dem Profil, Platzhalter ±90° [O]. An oder über der Grenze nur Bewegung zurück.
- AS5600: `angle = wrap180((raw - zero_raw) * 360 / 4096) / gear_ratio`. Sitzt der Magnet auf der Turmachse, ist `gear_ratio` = 1. Bei Übersetzung > 1 muss die Software Umläufe mitzählen; bis dahin nur 1 unterstützen [V].
- Sensor fehlt, meldet keinen Magneten oder Werte > 100 ms alt → Turm steht, Fehlerflag, Rest funktioniert.

### 5.3 Rohrhöhe

- **FR-GUN-01 [F, Must]** Servosteuerung. Bewegung ≤ 200 ms, Toleranz ±2°. Nie ein Puls außerhalb der konfigurierten Grenzen.
- `gun` ist eine **Position**: −1000 = Minimum, 0 = Neutral, +1000 = Maximum, je Halbbereich linear.
- 50 Hz. Bis zur Kalibrierung 1000 / 1500 / 2000 µs [V], Grenzen [O].
- Beim Boot neutral; in IDLE letzte Position halten.

### 5.4 Licht

- **FR-LIGHT-01 [F, Must]** Bis zu 10 LEDs einzeln schaltbar, sichtbar in ≤ 200 ms. Die Maske `leds` setzt alle zehn gleichzeitig.
- In IDLE bleiben die LEDs im letzten Zustand.
- [V] Verbindungs-LED (GPB2): an in ACTIVE, blinkt mit 2 Hz in IDLE.
- MCP23017 nur bei Änderung beschreiben. Nach I²C-Fehler neu initialisieren und letzten Zustand schreiben.

## 6. Batterie

- **FR-BAT-01 [F, Must]** Spannung fortlaufend messen und melden, Aktualisierung ≤ 1 s, ±2 % nach Kalibrierung. Fehlende oder unkalibrierte Werte nie als gültig melden.
- **FR-BAT-02 [O, Must]** Warn- und Abschaltschwelle werden nach Messungen unter Last freigegeben und **nicht fest einkodiert**. Ausgangspunkt für die Messungen: Warnung 10,2 V, Abschaltung 9,3 V (Packspannung). Ohne Konfiguration: keine Warnung/Sperre, Status `thresholds_configured:false`.
- **FR-BAT-03 [V, Must]** Unterschreitet die Spannung die Abschaltschwelle, sperrt die Firmware Ketten und Turm bis zum Neustart (also bis zum Akkuwechsel). Dies ist reiner Zellenschutz, unabhängig vom Kommandoempfang. Status und Funkempfang laufen weiter.

Umsetzung [V]: `esp_adc` Oneshot mit Kalibrierung, Abtastung 20 ms, `Vbat_mV = round(Vadc_mV * 122 / 22 * cal_factor)`. Entscheidung nach 5 aufeinanderfolgenden Unterschreitungen (`<`). Warnung wird ab Schwelle + 150 mV zurückgenommen. Ungültige Messung: Fehlerflag, keine Sperre (das BMS bleibt als Schutz).

## 7. NRF24L01+-Schnittstelle

- **FR-NRF-01 [F, Must]** Fernsteuerdaten kommen über NRF24L01+. Fehlerhafte Frames werden nie ausgeführt.
- **FR-NRF-02 [V, Must]** Frame mit Typ, Sequenznummer, Nutzdaten und Prüfsumme.
- **NFR-NRF-01 [F, Should]** Senderate 50–100 Hz; der Empfänger verarbeitet ≥ 100 Frames/s.

### 7.1 Frame v1 [V] — 18 Byte, Little Endian

| Offset | Typ | Feld |
|---:|---|---|
| 0 | u8 | Magic `0x52` |
| 1 | u8 | Version `1` |
| 2 | u8 | Frame-Typ `1` (Control) |
| 3 | u8 | reserviert, muss 0 sein |
| 4 | u16 | Sequenznummer |
| 6 | i16 | throttle |
| 8 | i16 | steering |
| 10 | i16 | turret |
| 12 | i16 | gun |
| 14 | u16 | leds (Bit 0–9, Rest 0) |
| 16 | u16 | CRC-16/CCITT-FALSE über Byte 0–15 (Poly 0x1021, Init 0xFFFF, keine Reflexion, XorOut 0) |

Ablehnen bei falscher Länge, Magic, Version, Typ, gesetzten reservierten Bits, CRC-Fehler oder Wert außerhalb des Bereichs. Kein Clamping.

Sequenz: akzeptiert, wenn `uint16(seq - last)` in 1…32767 liegt. Duplikate und ältere Frames verwerfen; sie verlängern den Timeout nicht. Ist die NRF-Quelle abgelaufen, wird jede Sequenznummer akzeptiert.

### 7.2 Funkparameter [V], Kanal/Adresse [O]

Kanal 76, 5-Byte-Adresse `PZR01`, 1 Mbit/s, Hardware-CRC 2 Byte, Nutzlast 18 Byte, Auto-ACK an; konfigurierbar. Minimalen Treiber in `core` über `ISpiDevice` schreiben (ESP-IDF bringt keinen mit).

## 8. REST/JSON-Schnittstelle

- **FR-HTTP-01 [F, Must]** HTTP für Kommandos und Status. Kommandoannahme ≤ 200 ms, Status ≤ 500 ms.
- **FR-HTTP-02 [F, Must]** Fehlerhafte, außerhalb des Bereichs liegende oder veraltete Kommandos mit 4xx ablehnen; Aktoren unverändert, Timeout nicht verlängert.
- **FR-HTTP-03 [F, Should]** Status meldet Batterie, Motoren, Turm, Rohr, LEDs und Kommunikation mit Einheiten und Zeitangaben.

Endpunkte [V]: `POST /api/v1/command`, `GET /api/v1/status`, `GET|PUT /api/v1/config`.

### 8.1 Kommando

```json
{"v":1,"session":305419896,"seq":42,
 "throttle":500,"steering":-200,"turret":0,"gun":250,"leds":5}
```

Alle Felder sind Pflicht. Unbekannte oder doppelte Felder, falsche Typen, Kommazahlen und Daten hinter dem Objekt sind Fehler. `session` und `seq` sind u32. Innerhalb einer Session muss `seq` steigen. Eine neue Session wird erst angenommen, wenn die HTTP-Quelle abgelaufen ist.

| Fall | Status | Antwort |
|---|---:|---|
| angenommen | 200 | `{"accepted":true,"applied":true,"state":"ACTIVE"}` |
| gültig, aber NRF hat Vorrang | 200 | `applied:false`, `reason:"nrf_priority"` |
| kaputtes JSON, Feld fehlt/unbekannt/falscher Typ | 400 | `{"accepted":false,"error":"…"}` |
| veraltete `seq` oder fremde Session | 409 | dito |
| Body > 512 Byte | 413 | dito |
| `Content-Type` nicht `application/json` | 415 | dito |
| Wert außerhalb des Bereichs, `v` unbekannt | 422 | dito |

Bei Batteriesperre: `applied:true` für LEDs und Rohr, `reason:"drive_locked"`.

### 8.2 Status

```json
{"v":1,"uptime_ms":123456,"state":"ACTIVE","source":"NRF","timeout_ms":500,
 "battery":{"mv":11520,"valid":true,"age_ms":12,"warning":false,
            "drive_locked":false,"thresholds_configured":false},
 "motors":{"left_permille":300,"right_permille":300,"left_ticks_s":0,"right_ticks_s":0},
 "turret":{"angle_deg":12.5,"valid":true,"age_ms":8},
 "gun":{"angle_deg":null,"pulse_us":1500},
 "leds":5,
 "comms":{"nrf_ok":true,"nrf_age_ms":15,"http_age_ms":null,"wifi":true},
 "faults":[]}
```

`state`: `BOOT`, `IDLE`, `ACTIVE`; `source`: `NRF`, `HTTP`, `null`. Ungültige Messwerte sind `null` mit `valid:false`. `gun.angle_deg` bleibt `null` ohne Winkelkalibrierung (keine Servo-Rückmeldung).

### 8.3 Netzwerk und Sicherheit

- **NFR-SEC-01 [F, Should]** Nur im Betreibernetz erreichbar, nie aus dem Internet (keine Portweiterleitung).
- Fremde WLAN-Nutzer können die API aufrufen, Funksignale können wiederholt oder eingeschleust werden. **Akzeptiertes Risiko v1:** keine Authentifizierung oder Verschlüsselung; vor öffentlichem oder geteiltem Betrieb neu bewerten.
- [V] WLAN-Station, Zugangsdaten per NVS/Kconfig, nie im Repository. Power-Save aus. Keine CORS-Freigaben. Reconnect mit Backoff ohne den Control-Task zu blockieren.

## 9. Konfiguration

| Parameter | Default | Bereich / Status |
|---|---|---|
| `timeout_ms` | 500 | 100–2000, nicht abschaltbar |
| `accel_permille_s` | 2000 | 100–10000 [V] |
| `battery_warn_mv`, `battery_shutdown_mv` | nicht gesetzt | [O]; shutdown < warn |
| `battery_cal_factor` | 1.0 | 0.9–1.1 |
| `turret_min_deg` / `turret_max_deg` | −90 / +90 | [O] |
| `turret_zero_raw` | 0 | 0–4095 [O] |
| `turret_max_duty` | 1023 | 0–1023 |
| `gun_min_us` / `neutral` / `max` | 1000 / 1500 / 2000 | 500–2500, streng steigend [O] |
| `motor_invert_left/right`, `turret_invert` | false | |
| `nrf_channel`, `nrf_address` | 76, `PZR01` | [O] |

Speicherung in NVS mit Schema-Version; beschädigte Werte → Defaults und Fehlerflag. `PUT /api/v1/config`: nur in IDLE (sonst 409), Teilupdate, ganz oder gar nicht.

## 10. Zuverlässigkeit

- **NFR-SAFE-01 [F, Must]** Watchdog (1 s [V]) setzt einen hängenden Controller zurück; Motoren bleiben über den Reset bis zum Ende der Initialisierung aus. Interrupt-Watchdog aktiv.
- **NFR-REL-01 [F, Should]** Verlust von WLAN oder Server deaktiviert die NRF-Steuerung nicht.
- Erste Aktion in `app_main`: alle Aktorausgänge inaktiv setzen.
- Reset-Grund und Zustandswechsel mit Zeitstempel über UART loggen.

## 11. Build und CI

- **NFR-BLD-01 [F, Must]** ESP-IDF 6.1.1 und C++26. GitHub Actions baut jeden Commit und lädt die Firmware als Artefakt hoch. Kein stiller Rückfall auf andere Versionen.
- **NFR-BLD-02 [V, Should]** Lokal und CI nutzen dieselbe Konfiguration (`sdkconfig.defaults`, Target `esp32`).

Hinweise für ESP-IDF 6.x:
- `gnu++26` ist Standard; Warnungen gelten per Default als Fehler. Nicht abschalten.
- Alte Treiber-APIs sind entfernt. Verwenden: `esp_driver_gpio`, `esp_driver_ledc`, `esp_driver_pcnt`, `esp_driver_spi`, `esp_driver_i2c`, `esp_adc`.
- cJSON ist nicht mehr eingebaut: `espressif/cjson: "^1.7.19"` in `idf_component.yml`, `dependencies.lock` einchecken.
- C++: RAII, keine rohen `new`/`delete`, keine Exceptions im Control-Pfad.

```bash
# Host-Tests
cmake -S test/host -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host && ctest --test-dir build/host --output-on-failure
# Firmware
idf.py set-target esp32 && idf.py build
# Target-Tests (Board per USB)
idf.py -C test/target set-target esp32 flash monitor
```

Host-Tests [V]: doctest v2.4.12 und cJSON v1.7.19 per CMake `FetchContent`, mit AddressSanitizer und UBSan. CI-Jobs: `host-tests`, `firmware` (Container `espressif/idf:v6.1.1`), Build der Target-Test-App.

## 12. Unit-Tests (Host)

Testnamen beginnen mit der ID. Fakes für alle Interfaces, keine echten Wartezeiten. Wenn nicht anders angegeben: `timeout_ms=500`.

### 12.1 CRC und Funk — FR-NRF-01/02

| ID | Eingabe | Erwartung |
|---|---|---|
| UT-CRC-01 | CRC über ASCII `123456789` | `0x29B1` |
| UT-NRF-01 | Frame A | gültig; seq=1, alles 0 |
| UT-NRF-02 | Frame B | seq=2, throttle=500, steering=−200, turret=0, gun=250, leds=5 |
| UT-NRF-03 | Frame C | seq=65535, −1000/1000/−1000/1000, leds=1023 |
| UT-NRF-04 | Frame B, jedes der 144 Bits einzeln gekippt | alle abgelehnt |
| UT-NRF-05 | Länge 0, 17, 19, 32 | abgelehnt, kein Lesezugriff außerhalb |
| UT-NRF-06 | falsches Magic, Version, Typ, Reserved≠0 (CRC korrekt) | abgelehnt |
| UT-NRF-07 | throttle=1001, gun=−1001, leds=1024 (CRC korrekt) | abgelehnt |
| UT-NRF-08 | dieselbe Sequenz zweimal | einmal angewendet, Zeitstempel unverändert |
| UT-NRF-09 | nach seq=10: seq=9 | abgelehnt |
| UT-NRF-10 | nach seq=65535: seq=0 | angenommen |
| UT-NRF-11 | nach seq=100 und 500 ms Pause: seq=1 | angenommen |
| UT-NRF-12 | Treiber-Init gegen Fake-SPI | Kanal, Adresse, Nutzlast 18, CRC 2 B; falscher Readback → Fehler |

```text
A: 52 01 01 00 01 00 00 00 00 00 00 00 00 00 00 00 A9 53
B: 52 01 01 00 02 00 F4 01 38 FF 00 00 FA 00 05 00 F1 DE
C: 52 01 01 00 FF FF 18 FC E8 03 18 FC E8 03 FF 03 BE D5
```

### 12.2 Quellen und Zustände — FR-CMD-01…03, FR-DRV-02, NFR-REL-01

| ID | Szenario | Erwartung |
|---|---|---|
| UT-CMD-01 | Start, keine Kommandos, 10 s | IDLE, alle Ausgänge aus, LEDs aus |
| UT-CMD-02 | erstes Kommando throttle=500 | sofort ACTIVE, Rampe beginnt |
| UT-CMD-03 | letzter Frame t=1000 | t=1499 ACTIVE; t=1500 IDLE, Ketten- und Turm-Duty 0 im selben Zyklus |
| UT-CMD-04 | IDLE nach Verlust, neuer Frame | sofort ACTIVE, ohne Reset; Rampe ab 0 |
| UT-CMD-05 | Verlust bei gun=500, leds=5 | Servo hält 1750 µs, LEDs bleiben 5 |
| UT-CMD-06 | HTTP aktiv, dann NRF | ab nächstem Zyklus nur NRF |
| UT-CMD-07 | NRF 100 Hz und HTTP gegensätzlich, 2 s | jeder Zyklus folgt NRF |
| UT-CMD-08 | NRF läuft ab, HTTP frisch | direkt HTTP |
| UT-CMD-09 | `now_ms` über den u32-Überlauf | Timeout weiterhin 500 ms |
| UT-CMD-10 | `timeout_ms=200` | IDLE nach 200 ms |
| UT-CMD-11 | WLAN-Ausfall während NRF aktiv | keine Änderung |

### 12.3 Antrieb — FR-DRV-01…03

| ID | Eingabe | Erwartung |
|---|---|---|
| UT-MIX-01 | t=500, s=0 | L=500, R=500 |
| UT-MIX-02 | t=500, s=200 | L=700, R=300 |
| UT-MIX-03 | t=0, s=1000 | L=1000, R=−1000 |
| UT-MIX-04 | t=1000, s=500 | L=1000, R=333 |
| UT-MIX-05 | t=−1000, s=−500 | L=−1000, R=−333 |
| UT-RMP-01 | 0 → 1000 | 20, 40, …; 1000 nach 50 Zyklen |
| UT-RMP-02 | +1000 → −1000 | 0 nach 50, −1000 nach 100; kein Sprung > 20 |
| UT-RMP-03 | Verlust bei 1000 | sofort 0 |
| UT-HBR-01 | v=500 | Mx=1, My=0, Duty 511 |
| UT-HBR-02 | v=−1000 | Mx=0, My=1, Duty 1023 |
| UT-HBR-03 | v=0 | alles 0 |
| UT-HBR-04 | invert links, v=+500 | links Mx=0, My=1; rechts unverändert |

### 12.4 Turm, Rohr, Licht — FR-TWR-01, FR-GUN-01, FR-LIGHT-01

| ID | Szenario | Erwartung |
|---|---|---|
| UT-TUR-01 | turret=+1000 / −500, Winkel 0° | IN1=1023, IN2=0 / IN1=0, IN2=511 |
| UT-TUR-02 | turret=0 oder IDLE | IN1=IN2=0 |
| UT-TUR-03 | Winkel +90°, turret >0 / <0 | gesperrt / erlaubt |
| UT-TUR-04 | Winkel −90°, turret <0 / >0 | gesperrt / erlaubt |
| UT-TUR-05 | Sensor ungültig oder 101 ms alt | Motor aus, Fehlerflag |
| UT-TUR-06 | zero=0: raw 1024 / 3072; zero=4000: raw 100 | +90° / −90° / +17,2° (±0,1°) |
| UT-GUN-01 | −1000 / 0 / 500 / 1000 | 1000 / 1500 / 1750 / 2000 µs |
| UT-GUN-02 | Kalibrierung 1100/1500/1800, Eingabe −500 / 500 | 1300 / 1650 µs |
| UT-LED-01 | Maske 0, 1, 512, 1023 | GPA/GPB-Bits entsprechend; GPB2 unabhängig |
| UT-LED-02 | unveränderte Maske, mehrere Zyklen | kein erneuter I²C-Schreibzugriff (Verbindungs-LED konstant) |
| UT-LED-03 | ACTIVE / IDLE | GPB2 an / 2 Hz |
| UT-LED-04 | I²C-Fehler, danach ok | Neuinitialisierung, letzte Maske geschrieben |

### 12.5 Batterie — FR-BAT-01…03

Testwerte: Warnung 10500 mV, Abschaltung 9900 mV.

| ID | Szenario | Erwartung |
|---|---|---|
| UT-BAT-01 | Vadc=2000 mV, cal=1.0 | 11091 mV |
| UT-BAT-02 | ADC-Fehler | `valid=false`, kein Zahlenwert, keine Sperre |
| UT-BAT-03 | keine Schwellen, 8000 mV | keine Warnung/Sperre |
| UT-BAT-04 | 4 × 10400, dann 11000 | keine Warnung |
| UT-BAT-05 | 5 × 10400 | Warnung, keine Sperre |
| UT-BAT-06 | Warnung aktiv: 10600, dann 10650 | bleibt / wird aufgehoben |
| UT-BAT-07 | 5 × 9800, danach 12000 | Ketten und Turm bleiben gesperrt |
| UT-BAT-08 | Sperre aktiv, neues Kommando mit leds=3, gun=500 | LEDs und Rohr folgen, Motoren aus |

### 12.6 REST/JSON — FR-HTTP-01…03

| ID | Eingabe | Erwartung |
|---|---|---|
| UT-API-01 | Beispiel aus §8.1 | 200, Felder korrekt |
| UT-API-02 | leer, abgeschnitten, Array, `{...}x` | 400 |
| UT-API-03 | je Pflichtfeld entfernt | 400 |
| UT-API-04 | unbekanntes oder doppeltes Feld | 400 |
| UT-API-05 | `"throttle":"5"`, `5.5`, `true`, `null` | 400 |
| UT-API-06 | throttle ±1000 / ±1001 / 1e30; leds −1 / 1024 | ±1000 ok, sonst 422 |
| UT-API-07 | `v=2` | 422 |
| UT-API-08 | gleiche oder kleinere `seq` | 409 |
| UT-API-09 | neue Session, solange alte frisch / danach | 409 / 200 |
| UT-API-10 | 513 Byte; `text/plain` | 413; 415 |
| UT-API-11 | jede Ablehnung oben | Command und Zeitstempel unverändert |
| UT-API-12 | NRF aktiv, gültiges HTTP | 200, `nrf_priority` |
| UT-API-13 | Status in IDLE und ACTIVE | alle Felder aus §8.2, Typen korrekt |

### 12.7 Konfiguration

| ID | Szenario | Erwartung |
|---|---|---|
| UT-CFG-01 | leerer Store | Defaults aus §9 |
| UT-CFG-02 | beschädigte Werte | Defaults, Fehlerflag |
| UT-CFG-03 | `timeout_ms` = 0, 99, 2001 | 422, unverändert |
| UT-CFG-04 | ein gültiger und ein ungültiger Wert | 422, nichts geändert |
| UT-CFG-05 | shutdown ≥ warn | 422 |
| UT-CFG-06 | PUT in ACTIVE | 409 |

## 13. Target-Tests und Hardware-Abnahme

### 13.1 Target-Tests (Unity, nur ESP32-Board)

| ID | Prüfung | Deckt |
|---|---|---|
| TT-01 | nach Init alle Motor-GPIOs low (Rücklesen) | FR-DRV-02 |
| TT-02 | NVS schreiben, lesen, Löschen → Defaults | §9 |
| TT-03 | Watchdog-Auslösung → Reset-Grund Watchdog | NFR-SAFE-01 |
| TT-04 | LEDC-Frequenz und Duty über Treiber-API | FR-DRV-01, FR-GUN-01 |
| TT-05 | Control-Zyklus 10 ms, Jitter < 2 ms bei HTTP-Last | FR-CMD-03 |
| TT-06 | ohne NRF24/AS5600/MCP23017: Boot ohne Absturz, Fehlerflags | §4 |
| TT-07 | HTTP über Loopback: 200 und 400 | FR-HTTP-01/02 |

### 13.2 Manuelle Abnahme

Der Agent schreibt daraus `docs/HARDWARE_ACCEPTANCE.md` mit Schritten und leeren Ergebnisfeldern. Ausgeführt wird sie vom Menschen. **Ketten beim ersten Test aufbocken.**

| ID | Prüfung | Kriterium |
|---|---|---|
| HW-01 | 20 × Kaltstart/Reset, Flashen per USB | bootet immer, keine Motorbewegung |
| HW-02 | vor/zurück/links/rechts | korrekt, ≤ 200 ms |
| HW-03 | Sender aus während der Fahrt | Motoren aus ≤ 500 ms ±50 |
| HW-04 | NRF gegen HTTP | nur NRF, ≤ 100 ms ±20 |
| HW-05 | WLAN/Server 30 s trennen | NRF ununterbrochen |
| HW-06 | Sender 60 s | ≥ 50 gültige Frames/s in ≥ 95 % der Zeit |
| HW-07 | Turm links/rechts/Grenzen | Start ≤ 300 ms, Grenzen ±5° |
| HW-08 | Rohr Min/Neutral/Max | ±2° |
| HW-09 | 10 LEDs einzeln und gemeinsam | ≤ 200 ms, Strom gemessen |
| HW-10 | Spannungen 9,0–12,6 V | ±2 % |
| HW-11 | Schwellen unter Last | ±0,15 V Pack, Sperre ≤ 1 s nach Unterschreiten |
| HW-12 | alle Verbraucher gleichzeitig, Motoren kurz blockiert | kein Brownout, BMS und Sicherung lösen nicht aus, Strom protokolliert |
| HW-13 | Watchdog mit angeschlossenen Motoren | keine Bewegung über den Reset |
| HW-14 | BMS vor Einbau: Zellspannungen nach Vollladen | keine Zelle > 4,25 V |
| HW-15 | Zugriff von außerhalb des Netzes | nicht erreichbar |

## 14. Implementierungsphasen

| Phase | Inhalt | Fertig, wenn |
|---|---|---|
| 1 Fundament | Gerüst, CI, CRC/Frame, nRF24, Quellenwahl, Konfiguration, Watchdog, WLAN, HTTP-API | UT-CRC, NRF, CMD (ohne Rampe/Servo/LED-Anteile), API, CFG und TT-01…03, 06, 07 grün |
| 2 Antrieb und Turm | Mischung, Rampe, H-Brücken, Encoder, AS5600, Turm, Rohr, Batterie | UT-CMD vollständig außer LED-Anteil, MIX, RMP, HBR, TUR, GUN, BAT und TT-04, 05 grün |
| 3 Licht und Betrieb | MCP23017, Status vollständig, `docs/API.md`, Abnahmeprotokoll | UT-LED und alle UT-CMD grün; Dokumente vorhanden |
| 4 Zurückgestellt | IR, Kamera, Sound, Outdoor-RF, Turm-ESP32 | nur nach eigener Freigabe |

Die Matrix Anforderung → Test → Ergebnis erzeugt der Agent aus Testnamen und -berichten.

## 15. Offene Entscheidungen und Risiken

| Offen | Nötiger Nachweis |
|---|---|
| Batterieschwellen | Messungen unter Last |
| Kettenmotoren, Encoder, Blockierströme, Sicherungswert | Datenblätter, Messung |
| Turmmotor, Treiber, Winkelgrenzen, Magnetmontage | CAD, Inbetriebnahme |
| Rohr-Grenzen | Verfahrweg messen |
| Funkkanal und Adresse | Funktest |
| Vorgeschlagene Pins, LED-Zwecke | Aufbau |

| Risiko | Gegenmaßnahme |
|---|---|
| NRF-Störung oder Replay | CRC, Sequenz, kurzer Timeout |
| Turmmagnet nicht auf der Achse montierbar (Kabeldurchführung) | früh im CAD klären |
| L298N: hoher Spannungsabfall, begrenzter Strom | Blockierstrom messen |
| Günstiges BMS mit groben Schwellen | Software-Sperre, HW-14 |
| 5-V-Einbruch durch Servo/Turmmotor | Step-down ≥ 3 A, HW-12 |
