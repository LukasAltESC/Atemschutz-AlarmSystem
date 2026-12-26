#include <Arduino.h>
#include <ArduinoOTA.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_timer.h>

#include "alarm.h"
#include "config.h"
#include "home_wifi.h"

extern const char INDEX_START[] asm("_binary_web_index_html_start");
extern const char INDEX_END[] asm("_binary_web_index_html_end");
extern const char LOGO_START[] asm("_binary_web_logo_png_start");
extern const char LOGO_END[] asm("_binary_web_logo_png_end");

static Alarm alarmLogic;
static SemaphoreHandle_t alarmMutex;
static Preferences prefs;
static DNSServer dns;
static bool otaActive = false;

static int64_t nowMs() { return esp_timer_get_time() / 1000; }

struct Lock {
  Lock() { xSemaphoreTake(alarmMutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(alarmMutex); }
};

// Eigener Task, damit Knopf und Timer unabhängig vom WLAN funktionieren.
static void alarmTask(void*) {
  for (;;) {
    bool blitz, sirene;
    {
      Lock lock;
      const int64_t now = nowMs();
      alarmLogic.lockInput((digitalRead(PIN_SCHLUESSEL) == LOW) == SCHLUESSEL_GESCHLOSSEN_SPERRT, now);
      alarmLogic.buttonInput(digitalRead(PIN_KNOPF) == LOW, now);
      blitz = alarmLogic.output(BLITZ, now);
      sirene = alarmLogic.output(SIRENE, now);
    }
    digitalWrite(PIN_BLITZ, blitz);
    digitalWrite(PIN_SIRENE, sirene);
    digitalWrite(PIN_LED, blitz || sirene);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// --- Einstellungen -----------------------------------------------------

static void loadConfig() {
  prefs.begin("alarm", false);
  ButtonConfig cfg;
  cfg.enabled = prefs.getBool("enabled", cfg.enabled);
  cfg.action = static_cast<Action>(prefs.getUChar("action", static_cast<uint8_t>(cfg.action)));
  cfg.pauseS = prefs.getUInt("pauseS", cfg.pauseS);
  alarmLogic.setButtonConfig(cfg);  // ungültige Werte: Standard bleibt

  SavedTimer timers[Alarm::MAX_TIMERS];
  const size_t bytes = prefs.getBytes("timers", timers, sizeof(timers));
  for (size_t i = 0; i < bytes / sizeof(SavedTimer); i++) alarmLogic.addTimer(timers[i]);
}

static void saveButton(const ButtonConfig& cfg) {
  prefs.putBool("enabled", cfg.enabled);
  prefs.putUChar("action", static_cast<uint8_t>(cfg.action));
  prefs.putUInt("pauseS", cfg.pauseS);
}

static void saveTimers(const std::vector<SavedTimer>& timers) {
  if (timers.empty()) {
    prefs.remove("timers");
  } else {
    prefs.putBytes("timers", timers.data(), timers.size() * sizeof(SavedTimer));
  }
}

// --- Webserver ---------------------------------------------------------

static esp_err_t sendIndex(httpd_req_t* req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  // embed_txtfiles hängt ein Nullbyte an, das nicht mitgesendet wird.
  return httpd_resp_send(req, INDEX_START, INDEX_END - INDEX_START - 1);
}

static esp_err_t sendLogo(httpd_req_t* req) {
  httpd_resp_set_type(req, "image/png");
  httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
  return httpd_resp_send(req, LOGO_START, LOGO_END - LOGO_START);
}

static esp_err_t sendState(httpd_req_t* req) {
  std::string json;
  {
    Lock lock;
    json = alarmLogic.stateJson(nowMs());
  }
  const uint32_t ip = homeWifiIp();
  json.pop_back();
  json += std::string(",\"home\":{\"state\":\"") + homeWifiState() + "\",\"ip\":\"" +
          (ip ? IPAddress(ip).toString().c_str() : "") + "\"}}";
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json.data(), json.size());
}

static esp_err_t postApi(httpd_req_t* req) {
  char body[128];
  if (req->content_len > sizeof(body)) {
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Anfrage zu lang");
  }
  size_t len = 0;
  while (len < req->content_len) {
    const int n = httpd_req_recv(req, body + len, req->content_len - len);
    if (n <= 0) return ESP_FAIL;
    len += n;
  }

  const std::string name = req->uri + strlen("/api/");
  if (name == "home-retry") {
    homeWifiRetry();
    return sendState(req);
  }
  ApiResult result;
  ButtonConfig cfg;
  std::vector<SavedTimer> timers;
  {
    Lock lock;
    result = handleApi(alarmLogic, name, std::string(body, len), nowMs());
    cfg = alarmLogic.buttonConfig();
    timers = alarmLogic.savedTimers();
  }
  switch (result) {
    case ApiResult::OkSaveButton:
      saveButton(cfg);
      return sendState(req);
    case ApiResult::OkSaveTimers:
      saveTimers(timers);
      return sendState(req);
    case ApiResult::Ok:
      return sendState(req);
    case ApiResult::NotFound:
      return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unbekannte Funktion");
    case ApiResult::Locked:
      httpd_resp_set_status(req, "409 Conflict");
      return httpd_resp_sendstr(req, "Am Schlüsselschalter gesperrt");
    case ApiResult::BadRequest:
      break;
  }
  return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Ungültige Werte");
}

// Captive Portal: Jede fremde Adresse führt zur Startseite. Daran erkennen
// Handys das Portal und öffnen es von selbst.
static esp_err_t redirectToPortal(httpd_req_t* req, httpd_err_code_t) {
  const String url = "http://" + WiFi.softAPIP().toString() + "/";
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", url.c_str());
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  // iOS erkennt das Portal nur, wenn die Antwort einen Inhalt hat.
  return httpd_resp_sendstr(req, "Weiterleitung zum Atemschutz-Alarm");
}

static void startWebServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.max_open_sockets = 10;
  config.lru_purge_enable = true;
  config.stack_size = 8192;
  config.uri_match_fn = httpd_uri_match_wildcard;

  httpd_handle_t server = nullptr;
  if (httpd_start(&server, &config) != ESP_OK) {
    Serial.println("FEHLER: Webserver startet nicht");
    return;
  }

  auto route = [&](const char* uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t*)) {
    httpd_uri_t r = {};
    r.uri = uri;
    r.method = method;
    r.handler = handler;
    httpd_register_uri_handler(server, &r);
  };
  route("/", HTTP_GET, sendIndex);
  route("/logo.png", HTTP_GET, sendLogo);
  route("/api/state", HTTP_GET, sendState);
  route("/api/*", HTTP_POST, postApi);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirectToPortal);
}

static void startWifi() {
  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  // Eigenes WLAN und Heim-WLAN teilen sich ein Funkmodul und damit den Kanal.
  const int homeChannel = homeWifiSearch();
  WiFi.mode(homeChannel ? WIFI_AP_STA : WIFI_AP);

  const char* password = WLAN_PASSWORT[0] ? WLAN_PASSWORT : nullptr;
  if (!WiFi.softAP(WLAN_SSID, password, homeChannel ? homeChannel : WLAN_KANAL, 0,
                   WLAN_MAX_GERAETE)) {
    Serial.println("FEHLER: WLAN startet nicht");
  }
  dns.start(53, "*", WiFi.softAPIP());
  Serial.printf("WLAN \"%s\" (%s), http://%s/\n", WLAN_SSID,
                password ? "mit Passwort" : "offen", WiFi.softAPIP().toString().c_str());
  homeWifiBegin();
}

static void startOta() {
  if (!OTA_PASSWORT[0]) {
    Serial.println("OTA aus (kein OTA_PASSWORT in src/secrets.h)");
    return;
  }
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORT);
  ArduinoOTA.onStart([]() { Serial.println("OTA-Update startet"); });
  ArduinoOTA.onEnd([]() { Serial.println("OTA-Update fertig, Neustart"); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("OTA-Fehler %u\n", unsigned(e)); });
  ArduinoOTA.begin();
  otaActive = true;
}

// -----------------------------------------------------------------------

void setup() {
  for (int pin : {PIN_BLITZ, PIN_SIRENE, PIN_LED}) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  pinMode(PIN_KNOPF, INPUT_PULLUP);
  pinMode(PIN_SCHLUESSEL, INPUT_PULLUP);
  Serial.begin(115200);

  alarmMutex = xSemaphoreCreateMutex();
  loadConfig();
  xTaskCreate(alarmTask, "alarm", 4096, nullptr, 10, nullptr);

  startWifi();
  startWebServer();
  startOta();
}

void loop() {
  dns.processNextRequest();
  homeWifiLoop();
  if (otaActive) ArduinoOTA.handle();
  delay(10);
}
