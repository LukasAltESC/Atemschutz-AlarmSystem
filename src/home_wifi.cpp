#include "home_wifi.h"

#include <WiFi.h>

#include <atomic>

#include "config.h"

enum class State { Disabled, Searching, NotFound, Connecting, Connected, WrongPassword, Failed };
static const char* const NAMES[] = {"disabled",  "searching",      "not_found", "connecting",
                                    "connected", "wrong_password", "failed"};

static std::atomic<State> state{State::Disabled};
static std::atomic<uint32_t> ip{0};
static std::atomic<uint8_t> lastReason{0};
static std::atomic<bool> retryRequested{false};
static String foundSsid;
static int foundChannel = 0;
static uint32_t since = 0;  // Beginn des Verbindungsversuchs oder der Wartezeit
static uint32_t searches = 0;

static bool search() {
  state = State::Searching;
  // Abwechselnd alle Netze und gezielt nur dieses: Das erste verzeiht falsche
  // Groß- und Kleinschreibung, das zweite findet auch versteckte Netze.
  const char* filter = searches++ % 2 ? HEIM_SSID : nullptr;
  const uint32_t start = millis();
  const int count = WiFi.scanNetworks(false, false, false, HEIM_SUCHE_MS_JE_KANAL, 0, filter);
  foundChannel = 0;
  for (int i = 0; i < count && !foundChannel; i++) {
    if (!WiFi.SSID(i).equalsIgnoreCase(HEIM_SSID)) continue;
    foundSsid = WiFi.SSID(i);
    foundChannel = WiFi.channel(i);
    Serial.printf("Heim-WLAN gefunden: Kanal %d, %d dBm\n", foundChannel, int(WiFi.RSSI(i)));
  }
  WiFi.scanDelete();
  if (!foundChannel) {
    Serial.printf("Heim-WLAN nicht gefunden (%d Netze, Suche %lu ms)\n", count,
                  static_cast<unsigned long>(millis() - start));
  }
  return foundChannel != 0;
}

static void wait(State reason) {
  state = reason;
  ip = 0;
  since = millis();
  // Ohne diesen Schritt sucht das Funkmodul weiter und stört das eigene WLAN.
  WiFi.enableSTA(false);
}

static void connect() {
  lastReason = 0;
  state = State::Connecting;
  since = millis();
  WiFi.begin(foundSsid.c_str(), HEIM_PASSWORT, foundChannel);
}

static bool isPasswordError(uint8_t reason) {
  return reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
         reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE;
}

int homeWifiSearch() {
  if (!HEIM_SSID[0]) return 0;
  WiFi.onEvent(
      [](arduino_event_id_t, arduino_event_info_t info) {
        const uint8_t reason = info.wifi_sta_disconnected.reason;
        if (reason != WIFI_REASON_ASSOC_LEAVE) lastReason = reason;
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  search();
  return foundChannel;
}

void homeWifiBegin() {
  if (!HEIM_SSID[0]) return;
  if (foundChannel) {
    connect();
  } else {
    wait(State::NotFound);
  }
}

void homeWifiLoop() {
  const State current = state;
  if (current == State::Disabled) return;
  const bool retry = retryRequested.exchange(false);
  const uint32_t elapsed = millis() - since;

  if (current == State::Connecting || current == State::Connected) {
    if (WiFi.status() == WL_CONNECTED) {
      if (current == State::Connecting) {
        ip = static_cast<uint32_t>(WiFi.localIP());
        state = State::Connected;
        Serial.printf("Heim-WLAN verbunden, http://%s/\n", WiFi.localIP().toString().c_str());
      }
    } else if (current == State::Connected) {
      Serial.println("Heim-WLAN getrennt");
      ip = 0;
      state = State::Connecting;
      since = millis();
    } else if (elapsed > HEIM_VERBINDEN_MS) {
      const uint8_t reason = lastReason;
      Serial.printf("Heim-WLAN: Verbindung fehlgeschlagen (Grund %u, %s)\n", reason,
                    WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(reason)));
      wait(isPasswordError(reason) ? State::WrongPassword : State::Failed);
    }
    return;
  }

  // Die Suche unterbricht das eigene WLAN kurz. Von selbst sucht das Board
  // deshalb nur, solange dort kein Handy verbunden ist.
  if (retry || (elapsed > HEIM_WIEDERHOLEN_MS && WiFi.softAPgetStationNum() == 0)) {
    if (search()) {
      connect();
    } else {
      wait(State::NotFound);
    }
  }
}

void homeWifiRetry() { retryRequested = true; }
const char* homeWifiState() { return NAMES[static_cast<int>(state.load())]; }
uint32_t homeWifiIp() { return ip; }
