# WP-00 – Architektur- und Anforderungsbaseline

| Feld | Wert |
|---|---|
| Status | Maßnahmenfreigabe der offenen Entscheidungen dokumentiert; WP-00 bleibt vor WP-01 zu bestätigen |
| Maßgebliche Funktionalspezifikation | [RC-Panzer-FSD.md](./Functionality/RC-Panzer-FSD.md), Version 0.3, Entwurf |
| Umsetzungsreihenfolge | [IMPLEMENTATION_PLAN.md](./IMPLEMENTATION_PLAN.md) |
| Projektregeln | [engineering.md](./Method/standards/engineering.md), [Toolchain.md](./Method/project/Toolchain.md) |

Diese Baseline konkretisiert die Architektur und Testzuordnung für WP-01 ff.
Sie autorisiert weder Produktivcode noch WP-01: Die FSD ist noch nicht
freigegeben und die Umsetzungsbasis muss vom Auftraggeber bestätigt werden.
Die in der FSD als `[O]` bezeichneten Werte bleiben offen. `[V]`-Werte werden
nicht zu nachgewiesenen Hardwarewerten aufgewertet. Klärungsbedarf und
FSD-Widersprüche sind in [QUESTIONS.md](./QUESTIONS.md) aufgeführt.

## 1. Geprüfter Projektstand

- Das ESP-IDF-Projekt ist initialisiert, aber enthält noch keine
  Firmwareimplementierung: `main/main.cpp` hat ein leeres `app_main`.
- Es gibt noch keine `components/`, Host- oder Target-Tests, CI-Workflows oder
  implementierte API-/Hardwareadapter. `docs/API.md` markiert alle Endpunkte
  als ausstehend.
- Zielplattform und Toolchain sind ESP32-WROOM-32, ESP-IDF 6.1.1 und C++26;
  Toolchain-/Engineering-Regeln stehen in den oben verlinkten Dokumenten.
- `docs/IMPLEMENTATION_PLAN.md` war bei der Prüfung untracked. Diese Datei
  wurde als Arbeitsgrundlage gelesen, aber nicht geändert oder anderweitig
  übernommen.

Die Baseline definiert daher Verträge, keine Behauptung über bereits
existierende Schnittstellen oder verifizierte Hardware.

## 2. Komponenten und Abhängigkeitsrichtung

Abhängigkeiten verlaufen nur nach unten. `core` kennt weder ESP-IDF noch
Netzwerk-, FreeRTOS- oder Hardwaretypen.

| Komponente | Verantwortung | Darf nicht |
|---|---|---|
| `components/core` | Gemeinsame Datentypen; NRF-Frame-/CRC-Prüfung; Quellenfrische und -vorrang; Kommandozustand; Mischer/Rampe; Turm-/Rohrabbildung; Batterie-Telemetrie; Konfigurationsvalidierung; Statusmodell | ESP-IDF aufrufen, blockieren, selbst Zeit lesen oder Aktoren direkt ansprechen |
| `components/hal_esp32` | ESP-IDF-Adapter für SPI/NRF24, Motor-GPIO/LEDC, Servo, PCNT, I²C/AS5600/MCP23017, ADC und NVS | Quellenarbitrierung oder API-Semantik implementieren |
| `components/net` | WLAN/Reconnect und HTTP/JSON-Ein-/Ausgabe; syntaktische und API-seitige Validierung; Status-/Konfigurationszugriff | Aktoren bedienen oder im Control-Task arbeiten |
| `main` | Komposition, Initialisierung, Task-Start und Verbindungen zwischen Core, HAL und Netzwerk | Fachlogik duplizieren oder normalen Laufzeit-Aktorzugriff außerhalb des Control-Tasks erlauben |
| `test/host` | Deterministische Core- und API-Tests mit Fakes, ohne ESP-IDF-Header oder reale Wartezeiten | Hardwareverhalten als belegt ausweisen |
| `test/target` | Unity-/ESP32-Treibertests gemäß FSD §13.1 | Manuelle Hardwareabnahme ersetzen |

### Kernmodelle und Interface-Verträge

Die Namen sind beschreibende Vertragsnamen, keine bereits angelegten
Deklarationen.

| Modell/Interface | Vertragsinhalt |
|---|---|
| `Command` | Quelle (`NRF`/`HTTP`), `throttle`, `steering`, `turret`, `gun` (je −1000…+1000), `leds` (0…1023), lokale monotone Empfangszeit und quellenspezifische Sequenzmetadaten. Nur vollständig validierte Kommandos dürfen diesen Pfad erreichen. |
| `Config` | Schema-Version, validierte FSD-Parameter und expliziter Zustand für nicht konfigurierte `[O]`-Werte. Keine erfundenen Hardware-Defaults; ungültige Persistenz wird mit Fehlerstatus behandelt. |
| `SensorSnapshot` | Batterie-, Winkel- und Encodermesswerte jeweils mit Gültigkeit, Alter/Zeitbezug und Adapterfehler. Ungültige Messwerte dürfen nicht als gültige Zahlen erscheinen. |
| `StatusSnapshot` | Unveränderliche, konsistente Kopie aus Core-Zustand, Messwerten, Kommunikationsalter und Fehlerflags; HTTP serialisiert eine Kopie, nicht live veränderliche Control-Daten. |
| `IMotorOutput` | Setzt Kettenrichtung/Duty und Turmrichtung/Duty; vom Control-Task aufgerufen. Duty-/Richtungscodierung folgt ausschließlich FSD §5 und freigegebener Konfiguration. |
| `IServo` | Setzt einen innerhalb der freigegebenen Pulsgrenzen validierten Puls; kein unkalibrierter Messwert wird als Winkel ausgegeben. |
| `IAngleSensor`, `IEncoder`, `IBatteryAdc` | Liefert Messwert plus Gültigkeit/Fehler; Sensoralter wird nachvollziehbar und ungültige Messungen bleiben ungültig. |
| `ILeds` | Schreibt die Lichtmaske und den separaten Verbindungs-LED-Zustand; unnötige I²C-Schreibzugriffe unterbleiben. |
| `ISpiDevice` | Bietet die vom NRF24-Treiber benötigten SPI-Transaktionen; SPI-/Readback-Fehler werden explizit zurückgegeben. |
| `IConfigStore` | Lädt und speichert versionierte Konfiguration atomar; Fehler werden gemeldet, nicht als Erfolg oder stiller Default verborgen. |

Adapteroperationen geben ESP-IDF-Fehler bzw. einen typisierten Fehler zurück.
Core-Logik erhält Fehlerzustände als explizite Ergebnisse und erzeugt passende
Fault-/Validitätsinformationen. Kein Fehler darf eine Erfolgsmeldung oder
einen gültigen Messwert vortäuschen.

## 3. Tasks, Eigentümerschaft und Datenfluss

```text
NRF24/SPI ─> NRF-Empfang (≤ 5 ms Pollziel) ─┐
                                            ├─> validierte Command-Eingänge
HTTP/WLAN ─> Parser + API-Validierung ──────┘      je Quelle: neuester Stand
                                                      │
Sensoren/I²C/ADC/PCNT ─> Sensor-Snapshot ────────────┤
                                                      v
                                               Control-Task (10 ms)
                                       Quellenwahl → Zustandsmaschine
                                       → Regel-/Grenzlogik → Ausgänge
                                           │                  │
                                           │                  └─> HAL-Aktoren
                                           └─> Status-Snapshot ─> HTTP GET
Config HTTP/NVS ─> validierte atomare Aktualisierung ─> Core/Control
```

| Ausführungskontext | Zuständigkeit und Grenzen |
|---|---|
| `app_main`/Startsequenz | Erste Aktion setzt Aktorausgänge inaktiv. Initialisiert anschließend HAL, Store, Core und Tasks in definierter Reihenfolge. Fehler an sicherheitsrelevanten Startkomponenten führen zu inaktiven Ausgängen, explizitem Log und dem in der FSD §4 festgelegten Neustartverhalten. |
| Control-Task | 10-ms-Zyklus gemäß FSD-Vorschlag; einzige reguläre Laufzeitinstanz, die Motor-, Turm-, Servo- und LED-Ausgänge anfordert. Liest nur nichtblockierende/latest-value Eingänge, arbitriert Quellen und veröffentlicht einen konsistenten Snapshot. Keine HTTP-, WLAN-, NVS- oder blockierende I²C-Arbeit. |
| NRF-Empfang | Pollt höchstens im FSD-Zielintervall von 5 ms, prüft Frame, CRC, Werte und Sequenz. Ungültige, doppelte oder veraltete Frames aktualisieren weder Kommando noch Frischezeit. Liefert nur ein validiertes `Command`-Ereignis. |
| Netzwerk/HTTP | Validiert Body/JSON, Pflicht-/Zusatz-/Doppelfelder, Typen, Bereiche, Session/Sequenz, Content-Type und Größenlimit. Übergibt gültige Kommandos über eine begrenzte, nichtblockierende Übergabe und liest Status ausschließlich als Snapshot. Keine Aktor- oder Core-Zustandsmutation im Handler. |
| Peripherie-Erfassung | Liest I²C-/ADC-/Encoderwerte unabhängig vom Control-Task, mit begrenzten Treiber-Timeouts, und veröffentlicht den neuesten Mess-Snapshot. Sie blockiert nie den Control-Task. |
| Watchdog/Logs | Task- und Interrupt-Watchdogs bleiben aktiv gemäß FSD. Task-Einstiegspunkte fangen Fehler ab; keine Exception verlässt einen FreeRTOS-Task. Reset-Grund und Zustandswechsel werden mit Zeitbezug geloggt. |

**Übergaberegel:** Für jede Quelle wird nur das neueste gültige Kommando
vorgehalten (begrenzte Latest-Value-/Overwrite-Übergabe, kein abzuarbeitender
Kommandostau). Bei Überlast wird ein älteres noch nicht verarbeitetes
Kommando derselben Quelle ersetzt; Fehler der Übergabe sind sichtbar und
dürfen keine Frischezeit verlängern. Quellensequenz und Frische werden erst
nach erfolgreicher Validierung fortgeschrieben. Konkrete Queue-/Snapshot-
Primitive werden in WP-01/06 gewählt, ohne diesen Vertrag zu ändern.

**Ausgangseigentum:** Nur der Control-Task darf während des normalen Betriebs
Ausgänge anfordern. Die sichere Initialisierung in `app_main` ist die einzige
Ausnahme vor Task-Übergabe. HAL-Initialisierung konfiguriert Reset-/Bootpegel
inaktiv; externe Pull-downs und elektrische Sicherheit bleiben zusätzlich
Hardwareanforderungen, kein Softwaretest ersetzt ihren Nachweis.

## 4. Zustands- und Fehlerpfade

| Ereignis | Verhalten/Vertrag |
|---|---|
| Ungültiges NRF-Frame oder HTTP-Request | Ablehnen; weder Command, Sequenz-Frische, Timeout noch Aktorausgang verändern. HTTP liefert die in FSD §8 festgelegte 4xx-Klasse. |
| Gültiges NRF und HTTP gleichzeitig frisch | NRF gewinnt; keine Vermischung. Bei Ablauf von NRF fällt die Wahl im nächsten Control-Zyklus direkt auf frisches HTTP, sonst `IDLE`. |
| Keine frische Quelle/500-ms-Timeout | Control setzt Ketten- und Turm-Duty sofort auf null (keine Rampe beim Sicherheitsstopp); Servo hält letzte Position, LEDs behalten letzten Zustand. Startzustand ist `IDLE`, LEDs aus. Der Timeout ist fest und nicht konfigurierbar. |
| Batterie-/Winkelwert ungültig oder veraltet | Wert als ungültig mit Alter/Fault melden. Ungültiger oder veralteter Turmwinkel sperrt den Turmantrieb; ungültige Batterieprobe löst keine Firmware-Sperre aus. Unterspannungsschutz liegt beim BMS. |
| Turm bei fehlendem Sensor oder kontinuierlicher Drehung | Keine Software-Winkelgrenzen oder Richtungsanschläge. Sensorfehler/Alter stoppt nur den Turmmotor. Die elektrische Verbindung zum Turm muss einen Schleifring verwenden. |
| Rohrposition außerhalb/ohne Panzerprofil | Ohne gültiges Profil bleibt der Servo bei 0° (1500 µs); nicht-null Rohrkommandos werden nicht ausgeführt. Mit Profil werden -1000/+1000 auf die konfigurierten Gradgrenzen und 1000/2000 µs abgebildet. |
| Optionale Peripherie nicht vorhanden/Init fehlgeschlagen | Fehlerflag und betroffenes Teilsystem deaktivieren; übrige Funktionen und Boot bleiben verfügbar, wie FSD §4/TT-06 verlangen. |
| Motor-/Servo-Init, Watchdog- oder Control-Task-Start fehlerhaft | Ausgänge inaktiv, Fehler protokollieren, Neustart nach 5 s gemäß FSD §4. |
| Laufzeitfehler beim Aktorschreiben | Fehler explizit protokollieren und Fault-/Statuspfad auslösen; keine erfolgreiche Anwendung melden. Die sichere Rücksetz-/Wiederanlaufpolitik bei einem nicht schaltbaren Ausgang ist in der FSD nicht festgelegt und vor Implementierung zu entscheiden. |
| NVS beschädigt / Speichern fehlgeschlagen | Laden validierter Defaults mit Fehlerflag gemäß FSD; atomare PUT-Aktualisierung ganz oder gar nicht. Schreibfehler wird nicht als persistenter Erfolg bestätigt. |
| Netzwerkverlust | WLAN-/HTTP-Ausfall beeinflusst die NRF-Steuerung nicht; Reconnect mit Backoff außerhalb des Control-Tasks. |
| HTTP-API | Nicht im v1-Umfang dieses Durchgangs. Endpunkte, Sequenzen, Fehlerfälle und Antwort-Semantik werden erst in einer späteren freigegebenen API-Phase definiert. |

Diese Verträge übernehmen Sicherheitsregeln aus der FSD. Wo sie die
Laufzeitpolitik über die FSD hinaus konkretisieren würden, ist die
Auftraggeberfreigabe ausdrücklich erforderlich.

## 5. Anforderungs- und Testzuordnung

Die Host-IDs und Target-/Hardware-IDs sind die der FSD §12–13. Host-Tests
belegen deterministische Logik, Target-Tests ESP32-Integration/Treiber-API;
nur HW-Tests mit dokumentierten Messungen belegen reales Fahrzeugverhalten.

| Anforderung / FSD-Abschnitt | Verifikation | Grenze / Hinweis |
|---|---|---|
| CRC, Frameformat, Feld-/Längenvalidierung, Sequenzregeln: FR-NRF-01/02, FSD §7 | UT-CRC-01, UT-NRF-01…11; UT-NRF-12 für Treiberkonfiguration/Readback | UT-NRF-04 prüft einzelne Bitfehler; HW-06 belegt reale Empfangsrate. Funkkanal/-adresse bleiben offen. |
| Senderate / Verarbeitung ≥100 Frames/s: NFR-NRF-01 | HW-06; ergänzend UT-NRF-12 | Keine reine Host-Logikprüfung belegt Funkdurchsatz. |
| Quellenexklusivität, NRF-Vorrang, Freshness, IDLE/ACTIVE, 500-ms-Timeout, Verlustverhalten: FR-CMD-01…03, FR-DRV-02, NFR-REL-01 | UT-CMD-01…11 | Timeout fest 500 ms; keine Konfiguration. WLAN-Unabhängigkeit zusätzlich HW-05. |
| Mischung, Skalierung, Rampe, Sofortstopp, H-Brückenlogik/-Invertierung: FR-DRV-01…03 | UT-MIX-01…05, UT-RMP-01…03, UT-HBR-01…04 | HW-02/03 und TT-04 für Reaktion, Richtung, Duty und physische Funktion. Motor-/Encoderparameter bleiben offen. |
| Kontinuierliche Turmgeschwindigkeit, keine Anschläge, Sensorfehler/Alter: FR-TWR-01 | UT-TUR-01…06; TT-04 (Treiber-API) | HW-07 für Endlosdrehung, Reaktion und Schleifring; Magnet-/Getriebeprofil bleibt hardwareseitig offen. |
| Rohrposition, Panzerspezifische Gradgrenzen/Halten: FR-GUN-01 | UT-GUN-01…03; TT-04 | HW-08 für mechanische Genauigkeit; feste Pulse 1000/1500/2000 µs, keine manuelle Kalibrierung. |
| LED-Maske, Verbindungsanzeige, I²C-Recovery: FR-LIGHT-01 | UT-LED-01…04 | HW-09 für Sichtbarkeit und Strom; LED-Zwecke sind Fahrzeugprofil. |
| Batteriemessung/Gültigkeit; keine Firmware-Unterspannungssperre: FR-BAT-01 | UT-BAT-01…02 | Hardware-BMS übernimmt Abschaltung; HW-10…12 sind Mess-/Last-/BMS-Nachweise. |
| HTTP-API | Wird in separater Freigabe in WP-05 konzipiert | Keine normativen UT-API- oder Endpunktbehauptungen in dieser Baseline. |
| Schema, Defaults, Validierung, atomare Konfiguration: FSD §9 | UT-CFG-01…06, TT-02 | Keine Hardwarefreigabe durch Default-/Hosttests. |
| Boot-/Reset-Ausgänge, Watchdog und optionale Peripherie: NFR-SAFE-01, FSD §4/§10 | TT-01, TT-03, TT-06; UT-CMD-01 | HW-01 und HW-13 mit angeschlossenen Aktoren erforderlich. |
| Control-Timing/Jitter: FSD §3/§13.1 | TT-05 | Keine Hostzeitmessung als Ersatz; Zyklus 10 ms, Jitter <2 ms wie FSD. API-Lastprüfung wird erst mit dem späteren HTTP-Vertrag festgelegt. |
| Buildversion, Sprache, Warnungen und CI-Artefakt: NFR-BLD-01/02 | Host-, Firmware- und Target-App-CI-Jobs; `idf.py build` | Erst nach WP-01 ausführbar; ESP-IDF 6.1.1, C++26, kein stiller Toolchain-Fallback. |
| Zugang nur im Betreibernetz, keine Internetfreigabe: NFR-SEC-01 | HW-15 und dokumentierte Netzwerk-/Routerkonfiguration | Sicherheits-/Netzwerknachweis, nicht durch Unit-Test abdeckbar. |
| Vollständiges Statusformat und reale Aktor-/Messgenauigkeit: FSD §8/§13 | UT/TT-Werte nach späterer HTTP-Freigabe; TT-04…06 soweit passend; HW-02…15 | `null`/`valid:false` für ungültige Messungen; Host- und Targettest sind kein Hardwarebeleg. |

### Teststatus und Lücken

Zum Prüfzeitpunkt existieren keine Tests oder Testläufe im Repository. Die
FSD-IDs sind Soll-Zuordnung, keine bestandenen Ergebnisse. TT-01…07 und
HW-01…15 bleiben Nachweise für spätere Pakete; Hardwarefälle dürfen nur von
Menschen mit Datum, Firmware, Konfiguration und Messwerten abgenommen werden.

Die FSD enthält weitere konkrete Testvektoren, die von WP-02 ff. exakt
abzubilden sind. Batterie- und Turmtestwerte sind deterministische
Logik-Fixtures und keine Freigabe von Hardwarewerten. Die in
QUESTIONS.md dokumentierten Mehrdeutigkeiten müssen vor Tests auf den jeweils
betroffenen Sicherheitsverträgen entschieden werden; Tests dürfen nicht
abgeschwächt werden, um eine Annahme zu kaschieren.

## 7. WP-03-Ergebnis

- Das gemeinsame `Command`-Modell und `ControlKernel` liegen in `components/core`
  und verwenden ausschließlich `IControlOutputs` für Aktoranforderungen.
- Der 500-ms-Zeitablauf ist fest eingebaut und nicht Bestandteil von `Config`.
- NRF hat Vorrang; frischer HTTP wird unmittelbar gewählt, wenn NRF abläuft.
  Ungültige Kommandos verändern weder Frische, Zustand noch Ausgaben.
- Im Verlustzustand werden Ketten und Turm auf 0 angefordert. Servo-Position
  und LED-Maske werden nicht neu geschrieben.
- `IConfigStore`, `ConfigManager` und der ESP-IDF-NVS-Adapter verwenden ein
  versioniertes Binärformat. Ungültige oder beschädigte Persistenz lädt
  Defaults und setzt das Fehlerflag; Updates werden vor dem Speichern vollständig
  validiert. Konkrete offene Hardwarewerte bleiben offen.

## 8. WP-04-Ergebnis

- Der hostfähige `Nrf24Driver` verwendet `ISpiDevice`, dekodiert den 18-Byte-
  Frame ausschließlich über den Core-Decoder und liefert nur validierte
  `Command`-Ereignisse mit `CommandSource::Nrf` zurück.
- Ungültige Frames, Sequenzverstöße, Payload- und SPI-Lesefehler verändern
  weder die Decoder-Sequenz noch die Quellensequenz oder Frische. Der Pollpfad
  enthält keine Aktorausgabe.
- Der ESP-IDF-SPI-Adapter unterstützt Register-, Adress-, Payload-, FIFO-
  Flush- und CE-Operationen. Funkkanal und Adresse werden über Kconfig
  freigeschaltet; ohne freigegebene Adresse bleibt der Transport deaktiviert.
- Der Vorschlagskanal 76 und die Vorschlagsadresse `PZR01` sind keine
  hardwarefreigegebenen Werte. Sende-/Empfangsbelege bleiben in HW-06 ausstehend.

## 6. Umsetzungsgrenzen und nächste Freigabe

Bis zur Bestätigung dieser Baseline:

1. Keine Arbeit an WP-01 oder später und kein Produktivcode.
2. Keine als final behandelten `[O]`-Werte; Vorschläge bleiben klar als
   konfigurierbare Vorschläge markiert.
3. Auftraggeber entscheidet die in [QUESTIONS.md](./QUESTIONS.md) markierten
   Widersprüche und fehlenden Fehler-/Antwortverträge oder bestätigt eine
   dort explizit angebotene Baseline-Auslegung.
4. Nach schriftlicher Bestätigung kann WP-01 gemäß
   [IMPLEMENTATION_PLAN.md](./IMPLEMENTATION_PLAN.md) starten.
