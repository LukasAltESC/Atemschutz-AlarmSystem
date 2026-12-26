#include "alarm.h"

static constexpr int64_t DEBOUNCE_MS = 30;

static uint8_t bit(int channel) { return static_cast<uint8_t>(1u << channel); }

void Alarm::setOn(Channel c) {
  if (locked()) return;
  manual_[c] = true;
  pausedUntil_[c] = 0;
}

void Alarm::setOff(Channel c) {
  manual_[c] = false;
  pausedUntil_[c] = 0;
  for (Timer& t : timers_) t.running &= ~bit(c);
}

// --- Timer -------------------------------------------------------------

uint32_t Alarm::addTimer(const SavedTimer& timer) {
  const TimerSpec& s = timer.spec;
  if (timers_.size() >= MAX_TIMERS) return 0;
  if (timer.channels == 0 || timer.channels >= bit(CHANNELS)) return 0;
  if (s.delayS > MAX_SECONDS || s.onS > MAX_SECONDS || s.offS > MAX_SECONDS ||
      s.cycles > MAX_CYCLES) {
    return 0;
  }
  // Wiederholungen brauchen eine Pause, sonst wäre der Kanal einfach dauernd an.
  if (s.onS > 0 && s.cycles != 1 && s.offS == 0) return 0;
  Timer t;
  t.id = nextId_++;
  t.saved = timer;
  timers_.push_back(t);
  return t.id;
}

Alarm::Timer* Alarm::find(uint32_t id) {
  for (Timer& t : timers_) {
    if (t.id == id) return &t;
  }
  return nullptr;
}

bool Alarm::startTimer(uint32_t id, int64_t now) {
  Timer* t = find(id);
  if (!t || locked()) return false;
  t->running = t->saved.channels;
  t->start = now;
  for (int c = 0; c < CHANNELS; c++) {
    if (!(t->running & bit(c))) continue;
    pausedUntil_[c] = 0;
    // Ein sofort startender Timer übernimmt den Kanal. Sonst bliebe er bei
    // "noch 2 min an" nach Ablauf durch das Einschalten von Hand weiter an.
    if (t->saved.spec.delayS == 0) manual_[c] = false;
  }
  return true;
}

bool Alarm::stopTimer(uint32_t id) {
  Timer* t = find(id);
  if (!t) return false;
  t->running = 0;
  return true;
}

bool Alarm::deleteTimer(uint32_t id) {
  Timer* t = find(id);
  if (!t) return false;
  timers_.erase(timers_.begin() + (t - timers_.data()));
  return true;
}

std::vector<SavedTimer> Alarm::savedTimers() const {
  std::vector<SavedTimer> result;
  for (const Timer& t : timers_) result.push_back(t.saved);
  return result;
}

Alarm::PhaseInfo Alarm::phase(const Timer& timer, int64_t now) {
  if (!timer.running) return {Phase::Off, -1, 0};
  const TimerSpec& spec = timer.saved.spec;
  const int64_t delay = spec.delayS * 1000LL;
  const int64_t on = spec.onS * 1000LL;
  const int64_t period = on + spec.offS * 1000LL;
  int64_t t = now - timer.start;
  if (t < delay) return {Phase::Waiting, delay - t, 0};
  t -= delay;
  if (on == 0) return {Phase::On, -1, 1};

  const int64_t n = t / period;
  const int64_t r = t % period;
  const bool last = spec.cycles != 0 && n >= spec.cycles - 1;
  if (last && (n >= spec.cycles || r >= on)) return {Phase::Off, -1, 0};
  if (r < on) return {Phase::On, on - r, uint32_t(n + 1)};
  return {Phase::Pause, period - r, uint32_t(n + 1)};
}

void Alarm::stopFinished(int64_t now) {
  for (Timer& t : timers_) {
    if (phase(t, now).phase == Phase::Off) t.running = 0;
  }
  for (int c = 0; c < CHANNELS; c++) {
    if (!begun(static_cast<Channel>(c), now)) pausedUntil_[c] = 0;
  }
}

bool Alarm::begun(Channel c, int64_t now) {
  if (manual_[c]) return true;
  for (const Timer& t : timers_) {
    const Phase p = phase(t, now).phase;
    if ((t.running & bit(c)) && (p == Phase::On || p == Phase::Pause)) return true;
  }
  return false;
}

// --- Ausgänge ----------------------------------------------------------

void Alarm::pause(Channel c, uint32_t seconds, int64_t now) {
  if (begun(c, now)) pausedUntil_[c] = now + seconds * 1000LL;
}

bool Alarm::output(Channel c, int64_t now) {
  if (locked()) return false;
  stopFinished(now);
  if (now < pausedUntil_[c]) return false;
  if (manual_[c]) return true;
  for (const Timer& t : timers_) {
    if ((t.running & bit(c)) && phase(t, now).phase == Phase::On) return true;
  }
  return false;
}

// --- Knopf -------------------------------------------------------------

bool Alarm::setButtonConfig(const ButtonConfig& cfg) {
  if (cfg.action < Action::AllOff || cfg.action >= Action::Count) return false;
  if (cfg.pauseS < 1 || cfg.pauseS > MAX_SECONDS) return false;
  cfg_ = cfg;
  return true;
}

bool Alarm::Input::update(bool pressed, int64_t now) {
  if (!sampled || pressed != raw) {
    raw = pressed;
    since = now;
  }
  if (!sampled) {
    // Der Zustand beim Einschalten gilt sofort und nicht als Änderung.
    sampled = true;
    value = raw;
    return false;
  }
  if (raw == value || now - since < DEBOUNCE_MS) return false;
  value = raw;
  return true;
}

void Alarm::lockInput(bool locked, int64_t now) {
  lock_.update(locked, now);
  if (!lock_.value) return;
  for (int c = 0; c < CHANNELS; c++) setOff(static_cast<Channel>(c));
  pending_ = false;
}

void Alarm::buttonInput(bool pressed, int64_t now) {
  if (!button_.update(pressed, now) || !button_.value) return;
  presses_++;
  lastPress_ = now;
  if (locked()) return;
  if (cfg_.enabled) {
    pending_ = false;
    runAction(now);
  } else {
    pending_ = true;
  }
}

// Noch wartende Timer bleiben bestehen: Zu frühes Drücken soll einen geplanten
// Alarm nicht unbemerkt verhindern.
void Alarm::buttonOff(Channel c, int64_t now) {
  manual_[c] = false;
  pausedUntil_[c] = 0;
  for (Timer& t : timers_) {
    if (phase(t, now).phase != Phase::Waiting) t.running &= ~bit(c);
  }
}

void Alarm::runAction(int64_t now) {
  switch (cfg_.action) {
    case Action::AllOff:
      buttonOff(BLITZ, now);
      buttonOff(SIRENE, now);
      break;
    case Action::SoundOff:
      buttonOff(SIRENE, now);
      break;
    case Action::FlashOff:
      buttonOff(BLITZ, now);
      break;
    case Action::SoundPause:
      pause(SIRENE, cfg_.pauseS, now);
      break;
    case Action::AllPause:
      pause(BLITZ, cfg_.pauseS, now);
      pause(SIRENE, cfg_.pauseS, now);
      break;
    case Action::AllOn:
      setOn(BLITZ);
      setOn(SIRENE);
      break;
    case Action::Count:
      break;
  }
}

// --- Zustand als JSON --------------------------------------------------

std::string Alarm::stateJson(int64_t now) {
  static const char* const PHASES[] = {"off", "waiting", "on", "pause"};
  auto num = [](int64_t v) { return std::to_string(static_cast<long long>(v)); };
  auto boolean = [](bool v) { return std::string(v ? "true" : "false"); };

  stopFinished(now);
  std::string j = "{\"channels\":[";
  for (int i = 0; i < CHANNELS; i++) {
    const Channel c = static_cast<Channel>(i);
    if (i) j += ",";
    j += "{\"out\":" + boolean(output(c, now));
    j += ",\"manual\":" + boolean(manual_[c]);
    j += ",\"begun\":" + boolean(begun(c, now));
    j += ",\"muted\":" + num(pausedUntil_[c] > now ? pausedUntil_[c] - now : 0) + "}";
  }
  j += "],\"timers\":[";
  for (size_t i = 0; i < timers_.size(); i++) {
    const Timer& t = timers_[i];
    const PhaseInfo p = phase(t, now);
    if (i) j += ",";
    j += "{\"id\":" + num(t.id) + ",\"channels\":" + num(t.saved.channels);
    j += ",\"running\":" + num(t.running);
    j += ",\"delay\":" + num(t.saved.spec.delayS) + ",\"on\":" + num(t.saved.spec.onS);
    j += ",\"off\":" + num(t.saved.spec.offS) + ",\"cycles\":" + num(t.saved.spec.cycles);
    j += std::string(",\"phase\":\"") + PHASES[static_cast<int>(p.phase)] + "\"";
    j += ",\"remaining\":" + num(p.remainingMs) + ",\"cycle\":" + num(p.cycle) + "}";
  }
  j += "],\"maxTimers\":" + num(MAX_TIMERS);
  j += ",\"locked\":" + boolean(locked());
  j += ",\"button\":{\"pressed\":" + boolean(button_.value);
  j += ",\"pending\":" + boolean(pending_);
  j += ",\"presses\":" + num(presses_);
  j += ",\"lastAgo\":" + num(presses_ ? now - lastPress_ : -1);
  j += ",\"enabled\":" + boolean(cfg_.enabled);
  j += ",\"action\":" + num(static_cast<int>(cfg_.action));
  j += ",\"pauseS\":" + num(cfg_.pauseS) + "}}";
  return j;
}

// --- API ---------------------------------------------------------------

static bool field(const std::string& body, const std::string& key, std::string& out) {
  size_t pos = 0;
  while (pos <= body.size()) {
    size_t end = body.find('&', pos);
    if (end == std::string::npos) end = body.size();
    if (body.compare(pos, key.size() + 1, key + "=") == 0) {
      out = body.substr(pos + key.size() + 1, end - pos - key.size() - 1);
      return true;
    }
    pos = end + 1;
  }
  return false;
}

static bool number(const std::string& body, const std::string& key, uint32_t& out) {
  std::string s;
  if (!field(body, key, s) || s.empty() || s.size() > 9) return false;
  uint32_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + (c - '0');
  }
  out = v;
  return true;
}

ApiResult handleApi(Alarm& alarm, const std::string& name, const std::string& body,
                    int64_t now) {
  if (name == "ack") {
    alarm.acknowledge();
    return ApiResult::Ok;
  }

  if (name == "button") {
    uint32_t enabled, action, pauseS;
    if (!number(body, "enabled", enabled) || enabled > 1 ||
        !number(body, "action", action) || !number(body, "pauseS", pauseS)) {
      return ApiResult::BadRequest;
    }
    ButtonConfig cfg;
    cfg.enabled = enabled == 1;
    cfg.action = static_cast<Action>(action);
    cfg.pauseS = pauseS;
    return alarm.setButtonConfig(cfg) ? ApiResult::OkSaveButton : ApiResult::BadRequest;
  }

  if (name == "timer-start" || name == "timer-stop" || name == "timer-delete") {
    uint32_t id;
    if (!number(body, "id", id)) return ApiResult::BadRequest;
    if (name == "timer-start" && alarm.locked()) return ApiResult::Locked;
    if (name == "timer-delete") {
      return alarm.deleteTimer(id) ? ApiResult::OkSaveTimers : ApiResult::BadRequest;
    }
    const bool ok = name == "timer-start" ? alarm.startTimer(id, now) : alarm.stopTimer(id);
    return ok ? ApiResult::Ok : ApiResult::BadRequest;
  }

  if (name != "set" && name != "timer-add" && name != "pause") return ApiResult::NotFound;

  std::string ch;
  if (!field(body, "ch", ch)) return ApiResult::BadRequest;
  const bool use[CHANNELS] = {ch == "blitz" || ch == "all", ch == "sirene" || ch == "all"};
  if (!use[BLITZ] && !use[SIRENE]) return ApiResult::BadRequest;

  if (name == "timer-add") {
    SavedTimer t;
    uint32_t start;
    t.channels = (use[BLITZ] ? bit(BLITZ) : 0) | (use[SIRENE] ? bit(SIRENE) : 0);
    if (!number(body, "delay", t.spec.delayS) || !number(body, "on", t.spec.onS) ||
        !number(body, "off", t.spec.offS) || !number(body, "cycles", t.spec.cycles) ||
        !number(body, "start", start) || start > 1) {
      return ApiResult::BadRequest;
    }
    if (start && alarm.locked()) return ApiResult::Locked;
    const uint32_t id = alarm.addTimer(t);
    if (!id) return ApiResult::BadRequest;
    if (start) alarm.startTimer(id, now);
    return ApiResult::OkSaveTimers;
  }

  uint32_t on = 0, seconds = 0;
  if (name == "set" && (!number(body, "on", on) || on > 1)) return ApiResult::BadRequest;
  if (on && alarm.locked()) return ApiResult::Locked;
  if (name == "pause" &&
      (!number(body, "seconds", seconds) || seconds > Alarm::MAX_SECONDS)) {
    return ApiResult::BadRequest;
  }
  for (int i = 0; i < CHANNELS; i++) {
    if (!use[i]) continue;
    const Channel c = static_cast<Channel>(i);
    if (name == "pause") {
      alarm.pause(c, seconds, now);
    } else if (on) {
      alarm.setOn(c);
    } else {
      alarm.setOff(c);
    }
  }
  return ApiResult::Ok;
}
