#pragma once
// Alarmlogik ohne Hardwarezugriff, damit sie auch auf dem PC testbar ist.
// Alle Zeiten "now" sind Millisekunden seit dem Start.

#include <cstdint>
#include <string>
#include <vector>

enum Channel { BLITZ = 0, SIRENE = 1, CHANNELS = 2 };

enum class Phase { Off, Waiting, On, Pause };

// Ablauf eines Timers. Beispiel: 1 min an / 1 min aus, endlos = {0, 60, 60, 0}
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

// Teil eines Timers, der einen Neustart überlebt.
struct SavedTimer {
  uint8_t channels = 0;  // Bitmaske, Bit 0 = Blitz, Bit 1 = Sirene
  TimerSpec spec;
};

// Ein Kanal ist an, wenn er von Hand eingeschaltet wurde oder mindestens ein
// laufender Timer ihn gerade einschaltet, und er nicht pausiert ist.
class Alarm {
 public:
  static constexpr uint32_t MAX_SECONDS = 24 * 3600;
  static constexpr uint32_t MAX_CYCLES = 999;
  static constexpr size_t MAX_TIMERS = 10;

  // Schlüsselschalter, regelmäßig aufrufen. Gesperrt ist alles aus, laufende und
  // wartende Timer werden gestoppt, und nichts lässt sich einschalten. Nach dem
  // Freigeben bleibt alles aus.
  void lockInput(bool locked, int64_t now);
  bool locked() const { return lock_.value; }

  void setOn(Channel c);
  // Nimmt den Kanal auch aus allen laufenden Timern heraus.
  void setOff(Channel c);
  // Schaltet nur bereits laufende Kanäle stumm. 0 Sekunden hebt die Pause auf.
  void pause(Channel c, uint32_t seconds, int64_t now);

  // Legt einen gestoppten Timer an. Rückgabe: ID, 0 = ungültig oder Liste voll.
  uint32_t addTimer(const SavedTimer& timer);
  bool startTimer(uint32_t id, int64_t now);
  bool stopTimer(uint32_t id);
  bool deleteTimer(uint32_t id);
  std::vector<SavedTimer> savedTimers() const;

  // Rohzustand des Knopfs, regelmäßig aufrufen. Entprellt und löst die Aktion aus.
  void buttonInput(bool pressed, int64_t now);
  void acknowledge() { pending_ = false; }
  bool setButtonConfig(const ButtonConfig& cfg);
  const ButtonConfig& buttonConfig() const { return cfg_; }

  bool output(Channel c, int64_t now);
  std::string stateJson(int64_t now);

 private:
  struct Timer {
    uint32_t id;
    SavedTimer saved;
    uint8_t running = 0;  // Kanäle, die der Timer gerade steuert, 0 = gestoppt
    int64_t start = 0;
  };
  // Entprellter Eingang
  struct Input {
    bool sampled = false;
    bool raw = false;
    bool value = false;
    int64_t since = 0;
    bool update(bool pressed, int64_t now);  // true, wenn sich value geändert hat
  };
  struct PhaseInfo {
    Phase phase;
    int64_t remainingMs;  // -1 = unbegrenzt
    uint32_t cycle;       // aktueller Durchgang ab 1
  };

  static PhaseInfo phase(const Timer& t, int64_t now);
  Timer* find(uint32_t id);
  void stopFinished(int64_t now);
  // Von Hand an oder von einem Timer gesteuert, der nicht mehr wartet
  bool begun(Channel c, int64_t now);
  void buttonOff(Channel c, int64_t now);
  void runAction(int64_t now);

  bool manual_[CHANNELS] = {};
  int64_t pausedUntil_[CHANNELS] = {};
  std::vector<Timer> timers_;
  uint32_t nextId_ = 1;

  ButtonConfig cfg_;
  Input button_;
  Input lock_;
  bool pending_ = false;
  uint32_t presses_ = 0;
  int64_t lastPress_ = 0;
};

enum class ApiResult { Ok, OkSaveButton, OkSaveTimers, Locked, BadRequest, NotFound };

// Verarbeitet einen POST auf /api/<name> mit formularkodiertem Body.
ApiResult handleApi(Alarm& alarm, const std::string& name, const std::string& body,
                    int64_t now);
