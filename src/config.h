#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// Name im Netzwerk: http://atemschutz-alarm.local/
constexpr char HOSTNAME[] = "atemschutz-alarm";

// WLAN
constexpr char WLAN_SSID[] = "Atemschutz-Alarm";
// Leer = offenes WLAN. Für WPA2 ein Passwort mit 8 bis 63 Zeichen eintragen.
constexpr char WLAN_PASSWORT[] = "";
constexpr int WLAN_KANAL = 6;
constexpr int WLAN_MAX_GERAETE = 8;

// Heim-WLAN: Suchzeit je Kanal (13 Kanäle), Zeit für einen Verbindungsversuch
// und Wartezeit bis zum nächsten
constexpr int HEIM_SUCHE_MS_JE_KANAL = 120;
constexpr int HEIM_VERBINDEN_MS = 20000;
constexpr int HEIM_WIEDERHOLEN_MS = 30000;

static_assert(sizeof(WLAN_PASSWORT) == 1 ||
                  (sizeof(WLAN_PASSWORT) >= 9 && sizeof(WLAN_PASSWORT) <= 64),
              "WLAN_PASSWORT muss leer sein oder 8 bis 63 Zeichen haben");

// Pins
constexpr int PIN_BLITZ = 16;   // Relais 1, HIGH = an
constexpr int PIN_SIRENE = 17;  // Relais 2, HIGH = an
constexpr int PIN_LED = 23;     // leuchtet, solange ein Relais an ist
constexpr int PIN_KNOPF = 32;   // Taster gegen GND, interner Pull-up
constexpr int PIN_SCHLUESSEL = 33;  // Schlüsselschalter gegen GND, interner Pull-up

// true: Kontakt geschlossen = gesperrt. Ohne Schalter ist das System freigegeben.
// false: Kontakt offen = gesperrt. Auch ein Kabelbruch sperrt dann.
constexpr bool SCHLUESSEL_GESCHLOSSEN_SPERRT = true;
