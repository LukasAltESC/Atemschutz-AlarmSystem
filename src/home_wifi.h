#pragma once
// Verbindung zum Heim-WLAN zusätzlich zum eigenen WLAN.

#include <Arduino.h>

// Vor dem Start des eigenen WLANs aufrufen. Sucht einmal kurz.
// Rückgabe: Kanal des Heim-WLANs, 0 = nicht gefunden oder nicht eingerichtet.
int homeWifiSearch();
// Nach dem Start des eigenen WLANs aufrufen.
void homeWifiBegin();
// Regelmäßig aus loop() aufrufen.
void homeWifiLoop();

// Dürfen aus jedem Task aufgerufen werden.
void homeWifiRetry();
const char* homeWifiState();
uint32_t homeWifiIp();
