#pragma once
// Vorlage: als src/secrets.h kopieren und ausfüllen.
// src/secrets.h steht in .gitignore und darf nicht ins Repo.

// Passwort für Updates per WLAN. Leer = OTA abgeschaltet.
// Erlaubt: Buchstaben ohne Umlaute, Ziffern und _ . -
constexpr char OTA_PASSWORT[] = "";

// Heim-WLAN (nur 2,4 GHz). Leere SSID = nicht verwenden.
constexpr char HEIM_SSID[] = "";
constexpr char HEIM_PASSWORT[] = "";
