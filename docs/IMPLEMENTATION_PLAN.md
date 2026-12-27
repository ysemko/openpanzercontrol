# Ausführungsplan – RC-Panzer-Firmware

## Ziel und Verbindlichkeit

Dieser Plan zerlegt die Umsetzung der ESP32-Wannen-Firmware in Arbeitspakete,
die nacheinander an KI-Agenten übergeben und separat geprüft werden können.
Er baut auf dem bereits initialisierten ESP-IDF-Projekt auf; er setzt keine
Implementierung voraus.

Die maßgebliche Spezifikation ist
[RC-Panzer-FSD.md](./Functionality/RC-Panzer-FSD.md). Bei Abweichungen gilt:

1. Festgelegte FSD-Anforderungen `[F]` sind verbindlich.
2. Vorschläge `[V]` werden wie beschrieben umgesetzt und zentral konfigurierbar
   gehalten.
3. Offene Punkte `[O]` werden nicht erfunden oder als freigegeben behandelt.
   Der HTTP-API-Vertrag wird in einer späteren Freigabephase konzipiert; bis
   dahin ist keine HTTP-Endpunkt- oder JSON-Semantik implementierungsreif.
   Betroffene Funktionen bleiben sicher deaktiviert oder ohne wirksame
   Schwellenwerte, bis der nötige Nachweis vorliegt.
4. Widersprüche, unklare Testvektoren und neue Entscheidungen werden mit
   Begründung in [QUESTIONS.md](./QUESTIONS.md) festgehalten. Tests werden
   nicht abgeschwächt, um sie grün zu bekommen.

Die FSD ist als Entwurf markiert. Vor der Implementierung muss das
Architektur-Arbeitspaket die Umsetzungsbasis bestätigen. Änderungen am
Funktionsumfang oder an offenen Sicherheits-/Hardwarewerten erfordern eine
Entscheidung des Auftraggebers.

## Reihenfolge und Abhängigkeiten

```text
WP-00 Architektur und Anforderungen
  └─ WP-01 Build, Host-Testgerüst und CI
       └─ WP-02 Core-Grundlagen und NRF-Frame
            └─ WP-03 Quellenwahl, Control-Kern und Konfiguration
                 ├─ WP-04 NRF24-Transport
                 └─ WP-05 WLAN-Grundlage und spätere HTTP-API-Freigabe
                      └─ WP-06 Startsequenz, Tasks, Watchdog und Phase-1-Integration
                           └─ WP-07 Kettenantrieb und Encoder
                                └─ WP-08 Turm, Rohr und Batterie
                                     └─ WP-09 LEDs, vollständiger Status und Betrieb
                                          └─ WP-10 Target-Tests und Systemhärtung
                                               └─ WP-11 Hardware-Abnahme und Release
```

Die beiden Kommunikationspakete WP-04 und WP-05 können nach Freigabe ihrer
gemeinsamen Schnittstellen parallel bearbeitet werden. Alle anderen Pakete
werden in der angegebenen Reihenfolge abgeschlossen. Ein Paket gilt erst als
fertig, wenn seine Tests bestanden sind, der Firmware-Build mit ESP-IDF 6.1.1
ohne Warnungen erfolgreich ist und seine Ergebnisse dokumentiert sind.

## Arbeitspakete

### WP-00 – Architektur- und Anforderungsbaseline

**Ziel:** Die FSD in einen abgestimmten, agentenfähigen Implementierungsvertrag
überführen, bevor Produktivcode entsteht.

**Aufgaben**
- FSD, Engineering-Standard, Toolchain und vorhandene API-, Fragen- und
  Abnahmedokumente abgleichen.
- Architektur aus FSD §3 konkretisieren: Komponentenverantwortung,
  Abhängigkeitsrichtung, Hardware-Interfaces, Command-/Status-Datenmodelle,
  Control-Task, Queues/Snapshots und Fehlerbehandlung.
- Festlegen, welche Komponente allein Aktorausgänge schreiben darf und wie
  zeitkritische Steuerung von HTTP, WLAN und I²C entkoppelt bleibt.
- Anforderungen und Tests aus FSD §12–13 in eine Anforderungs-/Testzuordnung
  überführen; offene Hardwarewerte und Voraussetzungen für ihre Freigabe
  sichtbar markieren.
- Architekturentscheidungen, die über die FSD hinausgehen, begründen und
  freigabepflichtige Punkte in `docs/QUESTIONS.md` eintragen.

**Ergebnisse:** Geprüfter Komponenten- und Datenflussplan; dokumentierte
Schnittstellen und Task-Verantwortlichkeiten; nachvollziehbare
Anforderungs-/Testzuordnung; Liste offener Entscheidungen.

**Abnahme:** Keine unbeantwortete Architekturfrage, die die Folgepakete zu
unterschiedlichen oder unsicheren Implementierungen führen würde. `[O]`-Werte
bleiben explizit offen. Auftraggeber bestätigt die Umsetzungsbasis, bevor
WP-01 startet.

### WP-01 – Build-, Host-Testgerüst und CI

**Ziel:** Reproduzierbare Firmware- und Host-Test-Builds gemäß FSD herstellen.

**Aufgaben**
- Bestehendes ESP-IDF-Projekt für ESP32, ESP-IDF 6.1.1 und C++26 konfigurieren;
  Warnungen nicht deaktivieren.
- Host-Testprojekt nach FSD §11 mit doctest, cJSON, AddressSanitizer und UBSan
  einrichten; Host-Code muss ohne ESP-IDF-Header baubar sein.
- CI-Jobs für Host-Tests, Firmware-Build und Target-Test-App einrichten;
  Firmwareartefakt für jeden Commit erzeugen.
- Abhängigkeiten nachvollziehbar versionieren und Lockdateien einchecken.

**Ergebnisse:** Build-Konfiguration, Host-Testgerüst und CI-Workflow.

**Abnahme:** Host-Tests und `idf.py set-target esp32 && idf.py build` laufen
lokal bzw. in der vorgesehenen ESP-IDF-Umgebung; CI führt alle drei Jobs aus.
Keine stillen Toolchain-Fallbacks.

### WP-02 – Hostfähige Core-Grundlagen und NRF-Frame

**Ziel:** Reine, deterministische Kernlogik und das validierte Funk-Drahtformat
implementieren.

**Aufgaben**
- Interfaces und Core-Typen gemäß freigegebener Architektur anlegen; Core ohne
  ESP-IDF-Abhängigkeit, Zeit über `now_ms`, keine rohen `new`/`delete`.
- Zuerst Tests für CRC-16/CCITT-FALSE und alle NRF-Vektoren UT-CRC-01,
  UT-NRF-01…12 schreiben, danach Decoder/Encoder und Sequenzprüfung
  implementieren.
- Länge, Magic, Version, Typ, reservierte Bits, CRC, Wertebereiche und
  Sequenzregeln exakt validieren; ungültige Frames dürfen Zustand oder Timeout
  nicht verändern.
- Testvektoren gegen die FSD prüfen und jede erkannte Unstimmigkeit in
  `docs/QUESTIONS.md` dokumentieren, nicht eigenmächtig korrigieren.

**Ergebnisse:** Core-Grundtypen, NRF-Protokolllogik und fokussierte Host-Tests.

**Abnahme:** Alle zugehörigen UTs bestehen einschließlich Grenz-, Bitflip-,
Sequenzüberlauf- und Timeout-Fälle; Core wird unabhängig von ESP-IDF gebaut.

### WP-03 – Quellenwahl, Control-Kern und Konfiguration

**Ziel:** Sichere, alleinige Kommandoarbitrierung und versionierte Konfiguration
umsetzen.

**Status:** Implementiert in dieser Übergabe. Hostfähiger Quellen-/Control-Kern,
versioniertes Konfigurationsmodell und NVS-Adapter ergänzt; UT-CMD-01…11 und
UT-CFG-01…06 werden im Host-Testprojekt abgebildet.

**Aufgaben**
- Tests zuerst für Quellenfrische, NRF-Vorrang, sofortige Rückschaltung auf
  HTTP, IDLE/ACTIVE und Zeitüberlauf schreiben.
- Gemeinsames Command-Modell und Control-Kern implementieren; ausschließlich
  der Control-Pfad darf Aktorausgaben anfordern.
- Timeout fest 500 ms umsetzen, nicht konfigurierbar oder abschaltbar. Bei
  Kommandoverlust Antrieb und Turm rechtzeitig direkt stoppen;
  Servo hält Position und LEDs bleiben unverändert.
- Konfiguration mit Schema-Version, Defaults, Validierung und atomarer
  Aktualisierung implementieren; beschädigte Werte führen zu Defaults und
  Fehlerflag, nicht zu stillen Erfolgsmeldungen.
- `IConfigStore`-Vertrag und NVS-Adapter gemäß Architektur abstimmen.

**Ergebnisse:** Hostfähiger Quellen-/Control-Kern, Konfigurationsmodell und
NVS-Integration.

**Abnahme:** UT-CMD-01…11 soweit in dieser Phase anwendbar und UT-CFG-01…06
bestehen; noch nicht verfügbare Aktoren werden durch Fakes geprüft.

### WP-04 – NRF24-Transport

**Status:** Implementiert in dieser Übergabe. Core-Treiber, ESP-IDF-SPI-Adapter,
Kconfig-Konfiguration und gezielte Fake-SPI-Tests wurden ergänzt. Hardwareempfang
und Reichweitenmessungen gelten weiterhin als ausstehend.

**Ziel:** Den validierten Core-Decoder über SPI an den NRF24L01+ anbinden.

**Aufgaben**
- Treiber über `ISpiDevice` implementieren; keine direkte Kopplung des
  Funk-Handlers an Aktoren.
- Funkparameter zentral konfigurierbar halten; Kanal/Adresse bleiben bis zum
  dokumentierten Funktest offene Werte.
- Polling mit FSD-Zielrate implementieren, SPI-Fehler und Readback-Fehler
  explizit melden. Fehlerhafte Frames dürfen die Quellenfrische nicht
  verlängern.

**Ergebnisse:** ESP-IDF-SPI-Adapter, NRF24-Treiber und Integrations-/Fake-Tests.

**Abnahme:** UT-NRF-12 besteht; Funkempfang speist ausschließlich gültige
Commands in den Control-Kern ein. Verfügbarkeit und Reichweite gelten erst nach
Hardwaretest als nachgewiesen.

### WP-05 – WLAN-Grundlage und HTTP-API-Design

**Ziel:** WLAN-Grundlage bereitstellen und die HTTP-API erst separat
konzipieren/freigeben. Die HTTP-API ist in diesem Schritt keine
Implementierungsannahme.

**Aufgaben**
- WLAN-Station, NVS/Kconfig-Zugangsdaten, Power-Save aus und Reconnect mit
  Backoff implementieren. Keine Zugangsdaten ins Repository.
- HTTP-Endpunkte und JSON-Schema gemeinsam mit dem Auftraggeber entwerfen;
  keine in einer älteren FSD-Version genannten Beispielendpunkte als bindend
  behandeln.
- Nur nach gesonderter Freigabe HTTP-Server, strenge JSON-Validierung,
  Status-Snapshot und Konfigurationszugriff implementieren.
- HTTP darf den Control-Task nicht blockieren; Requests werden als gemeinsame
  Command-Eingänge übergeben.

**Ergebnisse:** Netzwerkkomponente, Endpunkte, API-Tests und aktualisierte
`docs/API.md`.

**Abnahme:** WLAN-Grundlage und später freigegebene API-Verträge bestehen ihre
jeweiligen Tests. Bis zur API-Freigabe gibt es keine UT-API-Verpflichtung.
Netzwerkzugriff bleibt auf das Betreibernetz beschränkt.

### WP-06 – Startsequenz, Tasks, Watchdog und Phase-1-Integration

**Ziel:** Die Grundlagen als Firmware integrieren und die FSD-Phase 1 abschließen.

**Aufgaben**
- `app_main` und Control-Task verdrahten; erste Aktion in `app_main` setzt alle
  Aktorausgänge inaktiv. Task-Einstiegspunkte fangen Fehler gemäß Engineering-
  Standard ab; keine Exceptions verlassen FreeRTOS-Tasks.
- Control-Zyklus mit 10 ms, Prioritäten, Queue-/Snapshot-Nutzung,
  Watchdog-Anbindung und nicht-blockierender Kommunikation umsetzen.
- Initialisierungsfehler der sicherheitsrelevanten Basiskomponenten explizit
  loggen und gemäß FSD behandeln; optionale Peripherieausfälle als Fehlerflags
  melden.
- Target-Test-App und TT-01…03, TT-06…07 integrieren; Start, Reset-Grund und
  Zustandswechsel mit Zeitstempel loggen.

**Ergebnisse:** Bootfähige Phase-1-Firmware, Target-Test-App und
CI-Integration.

**Abnahme:** Phase-1-Kriterien aus FSD §14 sind erfüllt: CRC/NRF/CMD/CFG-
Tests sowie TT-01…03, TT-06 grün; Firmware baut ohne Warnungen. Die
Fehlersicherheit bei angeschlossenen Motoren ist damit noch nicht manuell
abgenommen.

### WP-07 – Kettenantrieb und Encoder

**Ziel:** Zwei Ketten mit sicherer Mischung, Rampe und Statusmessung steuern.

**Aufgaben**
- Tests zuerst für Mischung, Skalierung, Rampe, sofortigen Timeout-Stopp,
  H-Brückenlogik und Richtungsinvertierung schreiben.
- LEDC-/GPIO-HAL für L298N nach Pinbelegung umsetzen; Ausgänge beim Boot/Reset
  inaktiv halten.
- Encoder über PCNT einbinden, Impulse/s im Status bereitstellen; v1 bleibt
  ungeregelt, solange Motor-/Encoder-Auswahl offen ist.
- Hardwareabhängige Werte und tatsächliche Richtung erst nach Messung/
  Inbetriebnahme bestätigen.

**Ergebnisse:** Fahrregelung, Motor-/Encoder-HAL, Tests und aktualisierte
Statusintegration.

**Abnahme:** UT-MIX-01…05, UT-RMP-01…03, UT-HBR-01…04 und einschlägige
UT-CMD-Fälle bestehen; TT-04 deckt Treiber-API ab. Reaktionszeit und
Geschwindigkeit sind bis HW-Abnahme unbestätigt.

### WP-08 – Turm, Rohr und Batterie

**Ziel:** Kontinuierlich drehbaren Turm, panzerspezifische Rohrwinkel und
Batterie-Telemetrie integrieren.

**Aufgaben**
- Host-Tests zuerst für UT-TUR, UT-GUN und UT-BAT schreiben.
- I²C-/AS5600- und DRV8833-Anbindung mit Fehler-/Altersprüfung, ohne
  Software-Winkelgrenzen
  und ohne Turmkalibrierung der Anschläge umsetzen. Bei ungültigem oder veraltetem Sensor
  Turmmotor stoppen.
- SG90-PWM mit panzerspezifischen Gradgrenzen umsetzen; 0° = 1500 µs,
  -1000/+1000 = 1000/2000 µs. Keine Pulse außerhalb der
  Grenzwerte, bei Boot neutral, in IDLE Position halten.
- ADC1 mit Kalibrierung und fortlaufender Messung integrieren. Keine
  Firmware-Unterspannungswarnung oder -sperre; diese schützt das BMS.

**Ergebnisse:** Turm-, Servo- und Batteriekomponenten, Konfiguration,
Host-Tests und Statusfelder.

**Abnahme:** UT-TUR-01…06, UT-GUN-01…03, UT-BAT-01…02 sowie TT-04…06
bestehen. Panzerspezifische Rohrwinkel werden nicht als kalibriert
ausgegeben; Messgenauigkeit und Aktorverhalten erfordern Hardwareabnahme.

### WP-09 – LEDs, vollständiger Status und Betriebsdokumentation

**Ziel:** Die letzte FSD-Implementierungsphase abschließen.

**Aufgaben**
- MCP23017-HAL für zehn LEDs und Verbindungs-LED implementieren; LEDs nur bei
  Änderung schreiben. I²C-Fehler führen zu Reinitialisierung und erneutem
  Schreiben des letzten Zustands.
- Vollständiges Status-Snapshot gemäß FSD §8.2 bereitstellen; ungültige Werte
  als `null`/`valid:false`, Alter und Einheiten korrekt melden.
- API-, Konfigurations-, Pin- und Abhängigkeitsdokumentation mit der
  Implementierung synchronisieren.
- Anforderungs-/Testmatrix aus Test-IDs und tatsächlichen Testergebnissen
  erzeugen. Host-, Target- und Hardwarebelege getrennt ausweisen.

**Ergebnisse:** LED-Steuerung, vollständige Status-API, aktualisierte
`docs/API.md` und nachvollziehbare Verifikationsmatrix.

**Abnahme:** UT-LED-01…04 und alle UT-CMD-Tests bestehen; die Phase-3-Kriterien
aus FSD §14 sind erfüllt. Kein Hardware-Nachweis wird aus Host-Tests abgeleitet.

### WP-10 – Target-Tests und Systemhärtung

**Ziel:** Integriertes Verhalten auf dem ESP32 und unter Last verifizieren.

**Aufgaben**
- Target-Tests vollständig ausführen und fehlende Testfälle aus FSD §13.1
  ergänzen, ohne die Kriterien abzuschwächen.
- Control-Zyklus, Jitter, Watchdog, Resetverhalten, nach API-Freigabe API-Last, optionale
  Peripherie und Konfigurationspersistenz prüfen.
- Systematische Fehlerpfade und Status-/Logmeldungen prüfen; Befunde beheben
  und erneut testen.
- CI vollständig ausführen und reproduzierbare Ergebnisse sichern.

**Ergebnisse:** Target-Testbericht, behobene Integrationsfehler und
reproduzierbarer CI-Nachweis.

**Abnahme:** Alle automatisierbaren Tests aus FSD §11–13 grün; für nicht
verfügbare Hardware sind Tests als ausstehend mit Begründung markiert.

### WP-11 – Menschliche Hardware-Abnahme und Release

**Ziel:** Elektrische/mechanische Sicherheit und reale Leistungswerte
nachweisen, offene Hardwarewerte freigeben und Firmwareübergabe abschließen.

**Aufgaben**
- `docs/HARDWARE_ACCEPTANCE.md` gemäß FSD §13.2 mit Schritten und leeren
  Ergebnisfeldern führen. Abnahme ausschließlich durch einen Menschen.
- Vor erstem Motortest Panzer aufbocken und Ketten entlasten.
- HW-01…15 mit Datum, Firmwareversion, Konfiguration und Messwerten
  protokollieren; Abweichungen und offene Punkte dokumentieren.
- Batterie-, Motor-, Encoder-, Turm-, Rohr-, Funk- und Pinwerte erst mit
  erforderlichem Datenblatt/Mess-/Inbetriebnahmenachweis freigeben.
- Release-Checkliste, CI-Artefakt und bekannte Einschränkungen bereitstellen.

**Ergebnisse:** Vollständig ausgefülltes Abnahmeprotokoll, freigegebene
Konfiguration und Release-Artefakt.

**Abnahme:** Alle für v1 erforderlichen HW-Kriterien bestanden oder mit
expliziter Freigabe und dokumentierter Einschränkung behandelt. Ein KI-Agent
meldet diese Prüfungen niemals ohne menschlichen Messnachweis als bestanden.

## Übergabeformat für Folgeagenten

Jeder Agent erhält genau ein Arbeitspaket und soll:

1. FSD, Engineering-Standard, Toolchain und die Ergebnisse seiner Abhängigkeiten
   lesen.
2. Nur den Umfang und die Dateibereiche des Arbeitspakets ändern; bestehende
   Änderungen anderer Arbeiten erhalten.
3. Bei `[O]`-Werten, widersprüchlichen Tests oder sicherheitsrelevanter
   Mehrdeutigkeit zuerst `docs/QUESTIONS.md` aktualisieren und keine Annahme als
   final implementieren.
4. Tests vor der zugehörigen Implementierung ergänzen und die exakten
   Abnahmekriterien dieses Pakets ausführen.
5. Im Abschluss knapp nennen: geänderte Dateien, ausgeführte Befehle und
   Ergebnisse, nicht ausgeführte Hardwareprüfungen, offene Entscheidungen und
   Risiken für das nächste Paket.

Commits oder Änderungen außerhalb des Arbeitspakets sind nicht Teil der
Übergabe, sofern sie nicht ausdrücklich beauftragt wurden.

## Nicht Teil des v1-Abschlusses

Zurückgestellte FSD-Themen bleiben außerhalb dieses Plans: IR-Kampf,
Kamera/FPV, Sound, Outdoor-RF-Härtung, zusätzlicher Turm-ESP32, OTA, BLE, MQTT,
SD-Karte, autonomes Fahren, Match-Verwaltung, Replay, Abstandssensoren und
Laden im Panzer. Ihre Umsetzung benötigt eine eigene Freigabe und Planung.
