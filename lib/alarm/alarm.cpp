#include "alarm.h"

static constexpr int64_t DEBOUNCE_MS = 30;

void Alarm::setOn(Channel c) {
  ch_[c] = State();
  ch_[c].mode = Mode::On;
}

void Alarm::setOff(Channel c) { ch_[c] = State(); }

bool Alarm::setTimer(Channel c, const TimerSpec& s, int64_t now) {
  if (s.delayS > MAX_SECONDS || s.onS > MAX_SECONDS || s.offS > MAX_SECONDS ||
      s.cycles > MAX_CYCLES) {
    return false;
  }
  // Wiederholungen brauchen eine Pause, sonst wäre der Kanal einfach dauernd an.
  if (s.onS > 0 && s.cycles != 1 && s.offS == 0) return false;
  ch_[c] = State();
  ch_[c].mode = Mode::Timer;
  ch_[c].spec = s;
  ch_[c].start = now;
  return true;
}

Alarm::PhaseInfo Alarm::phase(Channel c, int64_t now) {
  State& st = ch_[c];
  if (st.mode == Mode::Off) return {Phase::Off, -1, 0};
  if (st.mode == Mode::On) return {Phase::On, -1, 0};

  const int64_t delay = st.spec.delayS * 1000LL;
  const int64_t on = st.spec.onS * 1000LL;
  const int64_t period = on + st.spec.offS * 1000LL;
  int64_t t = now - st.start;
  if (t < delay) return {Phase::Waiting, delay - t, 0};
  t -= delay;
  if (on == 0) return {Phase::On, -1, 1};

  const int64_t n = t / period;
  const int64_t r = t % period;
  const bool last = st.spec.cycles != 0 && n >= st.spec.cycles - 1;
  if (last && (n >= st.spec.cycles || r >= on)) {
    setOff(c);
    return {Phase::Off, -1, 0};
  }
  if (r < on) return {Phase::On, on - r, uint32_t(n + 1)};
  return {Phase::Pause, period - r, uint32_t(n + 1)};
}

void Alarm::pause(Channel c, uint32_t seconds, int64_t now) {
  const Phase p = phase(c, now).phase;
  if (p == Phase::Off || p == Phase::Waiting) return;
  ch_[c].pausedUntil = now + seconds * 1000LL;
}

bool Alarm::output(Channel c, int64_t now) {
  return phase(c, now).phase == Phase::On && now >= ch_[c].pausedUntil;
}

bool Alarm::setButtonConfig(const ButtonConfig& cfg) {
  if (cfg.action < Action::AllOff || cfg.action >= Action::Count) return false;
  if (cfg.pauseS < 1 || cfg.pauseS > MAX_SECONDS) return false;
  cfg_ = cfg;
  return true;
}

void Alarm::buttonInput(bool raw, int64_t now) {
  if (!sampled_) {
    // Beim Einschalten bereits gedrückter Knopf zählt nicht als Druck.
    sampled_ = true;
    rawPressed_ = pressed_ = raw;
    rawSince_ = now;
    return;
  }
  if (raw != rawPressed_) {
    rawPressed_ = raw;
    rawSince_ = now;
  }
  if (rawPressed_ == pressed_ || now - rawSince_ < DEBOUNCE_MS) return;
  pressed_ = rawPressed_;
  if (!pressed_) return;
  presses_++;
  lastPress_ = now;
  if (cfg_.enabled) {
    pending_ = false;
    runAction(now);
  } else {
    pending_ = true;
  }
}

void Alarm::runAction(int64_t now) {
  // Ein noch wartender Timer bleibt bestehen: Zu frühes Drücken soll einen
  // geplanten Alarm nicht unbemerkt verhindern.
  auto stop = [&](Channel c) {
    if (phase(c, now).phase != Phase::Waiting) setOff(c);
  };
  switch (cfg_.action) {
    case Action::AllOff:
      stop(BLITZ);
      stop(SIRENE);
      break;
    case Action::SoundOff:
      stop(SIRENE);
      break;
    case Action::FlashOff:
      stop(BLITZ);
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

std::string Alarm::stateJson(int64_t now) {
  static const char* const PHASES[] = {"off", "waiting", "on", "pause"};
  auto num = [](int64_t v) { return std::to_string(static_cast<long long>(v)); };
  auto boolean = [](bool v) { return std::string(v ? "true" : "false"); };

  std::string j = "{\"channels\":[";
  for (int i = 0; i < CHANNELS; i++) {
    const Channel c = static_cast<Channel>(i);
    const PhaseInfo p = phase(c, now);
    const State& st = ch_[c];
    if (i) j += ",";
    j += "{\"out\":" + boolean(output(c, now));
    j += ",\"timer\":" + boolean(st.mode == Mode::Timer);
    j += std::string(",\"phase\":\"") + PHASES[static_cast<int>(p.phase)] + "\"";
    j += ",\"remaining\":" + num(p.remainingMs);
    j += ",\"cycle\":" + num(p.cycle);
    j += ",\"cycles\":" + num(st.spec.cycles);
    j += ",\"muted\":" + num(st.pausedUntil > now ? st.pausedUntil - now : 0) + "}";
  }
  j += "],\"button\":{\"pressed\":" + boolean(pressed_);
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
  if (!field(body, key, s) || s.empty() || s.size() > 6) return false;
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
    return alarm.setButtonConfig(cfg) ? ApiResult::OkSaveConfig : ApiResult::BadRequest;
  }

  if (name != "set" && name != "timer" && name != "pause") return ApiResult::NotFound;

  std::string ch;
  if (!field(body, "ch", ch)) return ApiResult::BadRequest;
  const bool use[CHANNELS] = {ch == "blitz" || ch == "all", ch == "sirene" || ch == "all"};
  if (!use[BLITZ] && !use[SIRENE]) return ApiResult::BadRequest;

  uint32_t on = 0, seconds = 0;
  TimerSpec spec;
  if (name == "set" && (!number(body, "on", on) || on > 1)) return ApiResult::BadRequest;
  if (name == "pause" &&
      (!number(body, "seconds", seconds) || seconds > Alarm::MAX_SECONDS)) {
    return ApiResult::BadRequest;
  }
  if (name == "timer" &&
      (!number(body, "delay", spec.delayS) || !number(body, "on", spec.onS) ||
       !number(body, "off", spec.offS) || !number(body, "cycles", spec.cycles))) {
    return ApiResult::BadRequest;
  }

  for (int i = 0; i < CHANNELS; i++) {
    if (!use[i]) continue;
    const Channel c = static_cast<Channel>(i);
    if (name == "timer") {
      if (!alarm.setTimer(c, spec, now)) return ApiResult::BadRequest;
    } else if (name == "pause") {
      alarm.pause(c, seconds, now);
    } else if (on) {
      alarm.setOn(c);
    } else {
      alarm.setOff(c);
    }
  }
  return ApiResult::Ok;
}
