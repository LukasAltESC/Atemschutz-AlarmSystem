# Atemschutz-Alarm

Alarmsteuerung mit Blitz und Sirene für Atemschutzübungen beim THW Donaueschingen. Atemschutzgeräteträger sollen unter Stress arbeiten und den Alarm über einen roten Knopf abschalten. Bedient wird das System per Handy über ein eigenes WLAN.

> [!IMPORTANT]
> Das System ist für Übungen gedacht. Es ersetzt weder zugelassene Warngeräte noch die Atemschutzüberwachung.

## Funktionen

- Eigenes WLAN mit Captive Portal, die Oberfläche öffnet sich beim Verbinden meist von selbst
- Blitz und Sirene einzeln oder zusammen schalten
- Bis zu 10 gespeicherte Timer, die gleichzeitig laufen können: Intervall (z. B. 1 min an, 1 min aus), einmal für eine feste Dauer oder dauerhaft, jeweils sofort oder verzögert
- Schlüsselschalter, der alles ausschaltet und neue Alarme sperrt
- Roter Knopf mit wählbarer Funktion: Alarm ganz aus, nur Sirene aus, nur Blitz aus, Sirene oder beides pausieren, Alarm auslösen
- Knopffunktion abschaltbar: Der Druck wird dann nur auf dem Handy gemeldet
- Dunkle und helle Darstellung nach den THW-Gestaltungsrichtlinien
- Updates per WLAN (OTA)

Gut zu wissen:

- Nach einem Neustart oder Stromausfall ist der Alarm immer aus. Knopfeinstellungen und Timer bleiben gespeichert, die Timer sind dann gestoppt.
- Timer und Knopf laufen auf dem Board weiter, auch wenn kein Handy verbunden ist.
- Ist ein Kanal durch mehrere Timer gleichzeitig an, geht er erst aus, wenn keiner davon ihn mehr einschaltet.
- Ein sofort startender Timer übernimmt einen von Hand eingeschalteten Kanal, nach Ablauf ist er aus.
- Der Knopf bricht einen Timer nicht ab, der noch auf seinen Start wartet. „Alles aus“ in der Oberfläche schon.

## Bedienung

1. Mit dem WLAN `Atemschutz-Alarm` verbinden (derzeit offen, ohne Passwort).
2. Öffnet sich die Oberfläche nicht von selbst: `http://192.168.4.1/` im Browser aufrufen.
3. Meldet das Handy „kein Internet“, trotzdem verbunden bleiben.

> [!WARNING]
> Im offenen WLAN kann jeder in Reichweite den Alarm bedienen. Für ein Passwort `WLAN_PASSWORT` in `src/config.h` setzen (8 bis 63 Zeichen, WPA2 lässt kürzere nicht zu).

## Hardware

- Board: LC-Relay-ESP32-2R-D5 mit ESP32-WROOM-32E, 4 MB Flash, 2 Relais
- Kein USB am Board, geflasht wird über einen externen USB-TTL-Adapter mit CH340

| Funktion | GPIO |
|---|---|
| Relais 1: Blitz | 16 (HIGH = an) |
| Relais 2: Sirene | 17 (HIGH = an) |
| LED (an, solange ein Relais an ist) | 23 |
| Roter Knopf | 32 (gegen GND) |
| Schlüsselschalter | 33 (gegen GND) |
| Taster IO0 | 0 |

Der Taster EN löst einen Reset aus. Die Pinbelegung stammt aus der [ESPHome-Dokumentation](https://devices.esphome.io/devices/esp32-relay-x2/).

## Verkabelung

> [!WARNING]
> Beim Flashen darf nichts an den Relaisklemmen hängen, erst recht keine 230 V.

6-Pin-Header am Board: 5V, TX, RX, GND, GND, IO0. Vor dem Anschließen den Aufdruck prüfen.

| Adapter | Board |
|---|---|
| GND | GND |
| TX | RX |
| RX | TX |
| VCC | frei, wenn das Board über die 5-V-Klemme versorgt wird |

- Der Adapter muss 3,3-V-Pegel haben. Die ESP32-Pins vertragen keine 5 V.
- Nie zwei Stromquellen gleichzeitig anschließen.
- Es gibt getrennte Klemmen für 5 V und für höhere Gleichspannung. Nicht verwechseln.

### Roter Knopf

Einen Taster (Schließer) zwischen **GPIO 32** und **GND** anschließen, ohne Fremdspannung. Vorher prüfen, ob IO32 auf der Stiftleiste herausgeführt ist. Sonst `PIN_KNOPF` in `src/config.h` ändern, z. B. auf 25, 26 oder 27.

Der interne Pull-up reicht für kurze Leitungen. Bei mehreren Metern zusätzlich 4,7 kΩ zwischen GPIO 32 und 3,3 V sowie 100 nF zwischen GPIO 32 und GND direkt am Board vorsehen. Sonst kann der Knopf durch Störungen von selbst auslösen.

### Schlüsselschalter

Den Kontakt zwischen **GPIO 33** und **GND** anschließen, ohne Fremdspannung. Für lange Leitungen gilt dieselbe Entstörung wie beim Knopf.

- Kontakt geschlossen = **gesperrt**: Alarm und alle Timer gehen aus, auch wartende. Handy, Knopf und Timer können nichts mehr auslösen. Die Oberfläche zeigt „Alarm gesperrt“.
- Kontakt offen = **freigegeben**. Der Alarm bleibt aus, bis ihn jemand neu auslöst.

Ohne angeschlossenen Schalter ist das System also freigegeben. Soll auch ein Kabelbruch sperren, in `src/config.h` `SCHLUESSEL_GESCHLOSSEN_SPERRT` auf `false` setzen. Dann ist der offene Kontakt gesperrt.

> [!WARNING]
> Die Sperre wirkt nur in der Software. Vor Arbeiten an Blitz, Sirene oder Relaisklemmen die Versorgung trennen.

## Treiberproblem CH340 (Windows)

**Symptom:** Kompilieren klappt, der Upload bricht sofort ab:

```
Cannot configure port, something went wrong. Original message:
PermissionError(13, 'Ein an das System angeschlossenes Gerät funktioniert nicht.', None, 31)
```

**Ursache:** CH340-Treiber 3.9.2024.9. Neuere Treiber ab 3.8 sind mit manchen CH340-Chips unverträglich, vor allem mit Nachbauten. Mit Board, Code und Tasten hat der Fehler nichts zu tun.

**Lösung:** Treiber **3.3.2011.11** installieren (`CH340_WINDOWS.zip`, Ordner `CH341SER`):

1. ZIP entpacken, VS Code schließen, Adapter einstecken.
2. Geräte-Manager → Anschlüsse (COM & LPT) → USB-SERIAL CH340 → Treiber → Treiber aktualisieren
3. Auf meinem Computer nach Treibern suchen → Aus einer Liste verfügbarer Treiber auswählen
4. Datenträger… → Durchsuchen… → `CH341SER.INF` → OK → USB-SERIAL CH340 → Weiter
5. Adapter neu einstecken und die Treiberversion prüfen.

**Hinweise:**

- Die unsignierte EXE im Ordner `INSTALL` der ZIP nicht starten, sie wird nicht gebraucht.
- Windows Update kann wieder einen neueren Treiber einspielen. Kommt Fehler 31 zurück, zuerst die Treiberversion prüfen.
- Hintergrund: [esptool-Issue 879](https://github.com/espressif/esptool/issues/879)

## Zugangsdaten für OTA und Heim-WLAN

Die Zugangsdaten stehen in `src/secrets.h`. Der erste Build legt die Datei aus der Vorlage `src/secrets.example.h` an, danach ausfüllen und neu bauen. Sie steht in `.gitignore` und bleibt nur auf dem eigenen Rechner.

> [!CAUTION]
> Dieses Repo ist öffentlich. Echte Zugangsdaten nie in `secrets.example.h` eintragen und keine gebaute `firmware.bin` weitergeben: Sie enthält die Passwörter im Klartext.

- `OTA_PASSWORT`: Ohne Passwort bleibt OTA abgeschaltet, weil sonst jeder im offenen WLAN das Board umprogrammieren könnte. Erlaubt sind Buchstaben ohne Umlaute, Ziffern und `_ . -`.
- `HEIM_SSID`, `HEIM_PASSWORT`: Findet das Board dieses WLAN beim Einschalten, verbindet es sich zusätzlich damit. Beim Start sucht es rund 2 Sekunden, danach startet in jedem Fall das eigene WLAN. Klappt die Verbindung nicht, versucht es das Board alle 30 Sekunden erneut, solange kein Handy im eigenen WLAN ist. Auch im Heim-WLAN ist die Oberfläche ohne Anmeldung erreichbar.

**Die Datei vor dem ersten Flashen per Kabel ausfüllen**, sonst geht das nächste Update wieder nur per Kabel.

## Flashen per WLAN (OTA)

Geht, sobald einmal eine Version mit `OTA_PASSWORT` per Kabel geflasht wurde.

1. Rechner und Board ins selbe Netz bringen: entweder beide ins Heim-WLAN oder den Rechner ins WLAN `Atemschutz-Alarm`.
2. In PlatformIO die Umgebung **ota** wählen und **Upload** klicken, oder `pio run -e ota -t upload`.
3. Das Board startet danach von selbst neu. Dabei geht ein laufender Alarm aus.

Wird `atemschutz-alarm.local` nicht gefunden, in `platformio.ini` unter `[env:ota]` als `upload_port` die IP-Adresse eintragen: `192.168.4.1` im WLAN des Boards, sonst die Adresse aus dem Serial Monitor. Bricht der Upload mit `No response from device` ab, blockiert oft die Windows-Firewall Python.

## Flashen per Kabel

Voraussetzung ist VS Code mit der Erweiterung PlatformIO. In `platformio.ini` ist `COM4` eingetragen. Den tatsächlichen Port im Geräte-Manager prüfen und bei Bedarf `upload_port` und `monitor_port` anpassen.

Der Adapter schaltet den ESP32 nicht selbst in den Download-Modus, deshalb vor jedem Upload:

1. Board mit Strom versorgen.
2. **IO0 halten → EN kurz drücken → 1 Sekunde warten → IO0 loslassen.**
3. Optional im Serial Monitor (115200 Baud) prüfen: `waiting for download`
4. Serial Monitor schließen, sonst ist der COM-Port belegt.
5. In PlatformIO die Umgebung **esp32dev** wählen und **Upload** klicken.
6. Nach `SUCCESS` **EN kurz drücken**, ohne IO0. Erst dann startet das Programm.

Die Plattform ist auf `espressif32` 9.0.0 festgelegt (Arduino-Core 4.0.0).

## Fehlersuche

Ob das Heim-WLAN verbunden ist und woran es sonst hakt, steht in der Oberfläche unter **Netzwerk**:

| Anzeige | Lösung |
|---|---|
| Heim-WLAN nicht eingerichtet | `src/secrets.h` ausfüllen und neu flashen |
| Heim-WLAN nicht gefunden | Name prüfen. Das WLAN muss mit 2,4 GHz senden, 5 GHz kann der ESP32 nicht. |
| Anmeldung am Heim-WLAN abgelehnt | Passwort in `src/secrets.h` prüfen |
| Heim-WLAN verbindet nicht | Empfang prüfen, im Router WPA2 oder WPA2/WPA3 einstellen |
| Verbunden, aber `atemschutz-alarm.local` geht nicht | Die angezeigte IP-Adresse verwenden, viele Handys lösen den Namen nicht auf |

Beim Flashen:

| Meldung | Lösung |
|---|---|
| `PermissionError(13, ..., 31)` | CH340-Treiber prüfen, siehe [Treiberproblem CH340](#treiberproblem-ch340-windows) |
| `Wrong boot mode detected`, `SPI_FAST_FLASH_BOOT` | Tastenfolge wiederholen oder IO0 beim Reset mit GND verbinden |
| `No serial data received` | Strom, GND und TX/RX prüfen, dann Tastenfolge wiederholen |
| `Brownout detector` | Stärkeres 5-V-Netzteil verwenden (ab 1 A) |

## Aufbau

| Pfad | Inhalt |
|---|---|
| `src/config.h` | WLAN-Name, WLAN-Passwort, Pins |
| `src/main.cpp` | Eigenes WLAN, Webserver, OTA, Ein- und Ausgänge |
| `src/home_wifi.cpp` | Verbindung zum Heim-WLAN |
| `lib/alarm/` | Alarmlogik ohne Hardwarezugriff |
| `web/` | Weboberfläche und Logo, wird in die Firmware eingebettet |
| `test/` | Tests der Alarmlogik, `pio test -e native` (braucht einen C++-Compiler) |
