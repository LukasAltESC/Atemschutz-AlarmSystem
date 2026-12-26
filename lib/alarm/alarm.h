#pragma once
// Alarmlogik ohne Hardwarezugriff, damit sie auch auf dem PC testbar ist.
// Alle Zeiten "now" sind Millisekunden seit dem Start.

#include <cstdint>
#include <string>

enum Channel { BLITZ = 0, SIRENE = 1, CHANNELS = 2 };

enum class Mode { Off, On, Timer };
enum class Phase { Off, Waiting, On, Pause };

// Beispiel: 1 min an / 1 min aus, endlos = {0, 60, 60, 0}
struct TimerSpec {
  uint32_t delayS = 0;  // Wartezeit bis zum Start
  uint32_t onS = 0;     // Dauer "an", 0 = unbegrenzt
  uint32_t offS = 0;    // Pause zwischen zwei Durchgängen
  uint32_t cycles = 1;  // Anzahl Durchgänge, 0 = endlos
};

enum class Action {
  AllOff,      // Alarm ganz aus
  SoundOff,    // nur Sirene aus
  FlashOff,    // nur Blitz aus
  SoundPause,  // Sirene für pauseS stumm
  AllPause,    // Blitz und Sirene für pauseS aus
  AllOn,       // Alarm auslösen
  Count
};

struct ButtonConfig {
  bool enabled = true;  // false = Druck wird nur gemeldet
  Action action = Action::AllOff;
  uint32_t pauseS = 60;
};

class Alarm {
 public:
  static constexpr uint32_t MAX_SECONDS = 24 * 3600;
  static constexpr uint32_t MAX_CYCLES = 999;

  void setOn(Channel c);
  void setOff(Channel c);
  bool setTimer(Channel c, const TimerSpec& spec, int64_t now);
  // Schaltet nur bereits laufende Kanäle stumm. 0 Sekunden hebt die Pause auf.
  void pause(Channel c, uint32_t seconds, int64_t now);

  // Rohzustand des Knopfs, regelmäßig aufrufen. Entprellt und löst die Aktion aus.
  void buttonInput(bool pressed, int64_t now);
  void acknowledge() { pending_ = false; }
  bool setButtonConfig(const ButtonConfig& cfg);
  const ButtonConfig& buttonConfig() const { return cfg_; }

  bool output(Channel c, int64_t now);
  std::string stateJson(int64_t now);

 private:
  struct State {
    Mode mode = Mode::Off;
    TimerSpec spec;
    int64_t start = 0;
    int64_t pausedUntil = 0;
  };
  struct PhaseInfo {
    Phase phase;
    int64_t remainingMs;  // -1 = unbegrenzt
    uint32_t cycle;       // aktueller Durchgang ab 1
  };

  PhaseInfo phase(Channel c, int64_t now);
  void runAction(int64_t now);

  State ch_[CHANNELS];
  ButtonConfig cfg_;
  bool rawPressed_ = false;
  bool pressed_ = false;
  bool sampled_ = false;
  int64_t rawSince_ = 0;
  bool pending_ = false;
  uint32_t presses_ = 0;
  int64_t lastPress_ = 0;
};

enum class ApiResult { Ok, OkSaveConfig, BadRequest, NotFound };

// Verarbeitet einen POST auf /api/<name> mit formularkodiertem Body.
ApiResult handleApi(Alarm& alarm, const std::string& name, const std::string& body,
                    int64_t now);
