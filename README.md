# ESP32-Relaisboard

PlatformIO-Projekt (Arduino-Framework) für das Board LC-Relay-ESP32-2R-D5.

**Stand:** Bisher enthält das Projekt nur einen Testsketch, der die beiden Relais abwechselnd für je eine Sekunde schaltet. Die LED leuchtet, solange Relais 1 an ist.

## Hardware

- Board: LC-Relay-ESP32-2R-D5 mit ESP32-WROOM-32E, 4 MB Flash, 2 Relais
- Kein USB am Board, geflasht wird über einen externen USB-TTL-Adapter mit CH340

| Funktion | GPIO |
|---|---|
| Relais 1 | 16 (HIGH = an) |
| Relais 2 | 17 (HIGH = an) |
| LED | 23 |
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

## Flashen

Voraussetzung ist VS Code mit der Erweiterung PlatformIO. In `platformio.ini` ist `COM4` eingetragen. Den tatsächlichen Port im Geräte-Manager prüfen und bei Bedarf `upload_port` und `monitor_port` anpassen.

Der Adapter schaltet den ESP32 nicht selbst in den Download-Modus, deshalb vor jedem Upload:

1. Board mit Strom versorgen.
2. **IO0 halten → EN kurz drücken → 1 Sekunde warten → IO0 loslassen.**
3. Optional im Serial Monitor (115200 Baud) prüfen: `waiting for download`
4. Serial Monitor schließen, sonst ist der COM-Port belegt.
5. In PlatformIO **Upload** klicken.
6. Nach `SUCCESS` **EN kurz drücken**, ohne IO0. Erst dann startet das Programm.

Zuletzt gebaut mit der Plattform `espressif32` 7.0.1.

## Fehlersuche

| Meldung | Lösung |
|---|---|
| `PermissionError(13, ..., 31)` | CH340-Treiber prüfen, siehe [Treiberproblem CH340](#treiberproblem-ch340-windows) |
| `Wrong boot mode detected`, `SPI_FAST_FLASH_BOOT` | Tastenfolge wiederholen oder IO0 beim Reset mit GND verbinden |
| `No serial data received` | Strom, GND und TX/RX prüfen, dann Tastenfolge wiederholen |
| `Brownout detector` | Stärkeres 5-V-Netzteil verwenden (ab 1 A) |
