#include <unity.h>

#include "alarm.h"

void setUp() {}
void tearDown() {}

static void press(Alarm& a, int64_t now) {
  a.buttonInput(false, now - 100);
  a.buttonInput(true, now - 40);
  a.buttonInput(true, now);
  a.buttonInput(false, now + 1);
  a.buttonInput(false, now + 50);
}

static constexpr uint8_t B = 1, S = 2, BOTH = 3;

static uint32_t run(Alarm& a, uint8_t channels, TimerSpec spec, int64_t now) {
  const uint32_t id = a.addTimer({channels, spec});
  TEST_ASSERT_TRUE(id != 0);
  TEST_ASSERT_TRUE(a.startTimer(id, now));
  return id;
}

static bool has(Alarm& a, int64_t now, const char* text) {
  return a.stateJson(now).find(text) != std::string::npos;
}

static void test_start_ist_aus() {
  Alarm a;
  TEST_ASSERT_FALSE(a.output(BLITZ, 0));
  TEST_ASSERT_FALSE(a.output(SIRENE, 0));
}

static void test_manuell_getrennt_schaltbar() {
  Alarm a;
  TEST_ASSERT_TRUE(handleApi(a, "set", "ch=blitz&on=1", 0) == ApiResult::Ok);
  TEST_ASSERT_TRUE(a.output(BLITZ, 5));
  TEST_ASSERT_FALSE(a.output(SIRENE, 5));
  handleApi(a, "set", "ch=all&on=1", 10);
  TEST_ASSERT_TRUE(a.output(SIRENE, 10));
  handleApi(a, "set", "ch=all&on=0", 20);
  TEST_ASSERT_FALSE(a.output(BLITZ, 20));
  TEST_ASSERT_FALSE(a.output(SIRENE, 20));
}

static void test_intervall_endlos() {
  Alarm a;
  run(a, S, {0, 60, 60, 0}, 1000);
  TEST_ASSERT_TRUE(a.output(SIRENE, 1000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 60999));
  TEST_ASSERT_FALSE(a.output(SIRENE, 61000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 121000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 1000 + 120000LL * 50000));  // nach über 49 Tagen
}

static void test_noch_zwei_minuten_an() {
  Alarm a;
  a.setOn(SIRENE);
  run(a, S, {0, 120, 0, 1}, 0);
  TEST_ASSERT_TRUE(a.output(SIRENE, 119999));
  TEST_ASSERT_FALSE(a.output(SIRENE, 120000));
  TEST_ASSERT_TRUE(has(a, 120000, "\"phase\":\"off\""));
}

static void test_in_zwei_minuten_an() {
  Alarm a;
  run(a, B, {120, 0, 0, 1}, 0);
  TEST_ASSERT_FALSE(a.output(BLITZ, 119999));
  TEST_ASSERT_TRUE(a.output(BLITZ, 120000));
  TEST_ASSERT_TRUE(a.output(BLITZ, 90000000));
}

static void test_durchgaenge_enden_ohne_letzte_pause() {
  Alarm a;
  run(a, B, {0, 10, 5, 2}, 0);
  TEST_ASSERT_FALSE(a.output(BLITZ, 12000));
  TEST_ASSERT_TRUE(a.output(BLITZ, 24999));
  TEST_ASSERT_TRUE(has(a, 24999, "\"cycle\":2"));
  TEST_ASSERT_FALSE(a.output(BLITZ, 25000));
  TEST_ASSERT_FALSE(has(a, 25000, "\"running\":1"));
}

static void test_knopf_alles_aus() {
  Alarm a;
  a.setOn(BLITZ);
  a.setOn(SIRENE);
  press(a, 1000);
  TEST_ASSERT_FALSE(a.output(BLITZ, 1000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 1000));
  TEST_ASSERT_FALSE(has(a, 1100, "\"pending\":true"));
}

static void test_knopf_nur_ton_aus() {
  Alarm a;
  a.setButtonConfig({true, Action::SoundOff, 60});
  a.setOn(BLITZ);
  a.setOn(SIRENE);
  press(a, 1000);
  TEST_ASSERT_TRUE(a.output(BLITZ, 1000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 1000));
}

static void test_knopf_pausiert_ton_eine_minute() {
  Alarm a;
  a.setButtonConfig({true, Action::SoundPause, 60});
  a.setOn(BLITZ);
  a.setOn(SIRENE);
  press(a, 1000);
  TEST_ASSERT_TRUE(a.output(BLITZ, 2000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 60999));
  TEST_ASSERT_TRUE(a.output(SIRENE, 61000));
}

static void test_pause_im_ruhezustand_verhindert_keinen_alarm() {
  Alarm a;
  a.setButtonConfig({true, Action::AllPause, 60});
  press(a, 1000);
  a.setOn(SIRENE);
  TEST_ASSERT_TRUE(a.output(SIRENE, 2000));
}

static void test_knopf_laesst_wartenden_timer_stehen() {
  Alarm a;
  run(a, S, {10, 0, 0, 1}, 0);
  press(a, 5000);
  TEST_ASSERT_TRUE(a.output(SIRENE, 10000));
}

static void test_mehrere_timer_gleichzeitig() {
  Alarm a;
  run(a, B, {0, 10, 10, 0}, 0);
  run(a, S, {5, 10, 0, 1}, 0);
  TEST_ASSERT_TRUE(a.output(BLITZ, 1000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 1000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 6000));
  TEST_ASSERT_FALSE(a.output(BLITZ, 12000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 12000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 15000));
  TEST_ASSERT_TRUE(a.output(BLITZ, 21000));
}

static void test_ueberlappende_timer_auf_einem_kanal() {
  Alarm a;
  const uint32_t first = run(a, S, {0, 10, 0, 1}, 0);
  run(a, S, {5, 20, 0, 1}, 0);
  a.stopTimer(first);
  TEST_ASSERT_FALSE(a.output(SIRENE, 1000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 6000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 25000));
}

static void test_kanal_aus_laesst_anderen_kanal_des_timers_laufen() {
  Alarm a;
  run(a, BOTH, {0, 0, 0, 1}, 0);
  a.setOff(SIRENE);
  TEST_ASSERT_TRUE(a.output(BLITZ, 1000));
  TEST_ASSERT_FALSE(a.output(SIRENE, 1000));
}

static void test_alles_aus_stoppt_auch_wartende_timer() {
  Alarm a;
  run(a, BOTH, {10, 0, 0, 1}, 0);
  handleApi(a, "set", "ch=all&on=0", 1000);
  TEST_ASSERT_FALSE(a.output(SIRENE, 20000));
  TEST_ASSERT_EQUAL_UINT32(1, a.savedTimers().size());  // bleibt gespeichert
}

static void test_verzoegerter_timer_schaltet_nicht_sofort_aus() {
  Alarm a;
  a.setOn(SIRENE);
  run(a, S, {10, 5, 0, 1}, 0);
  TEST_ASSERT_TRUE(a.output(SIRENE, 1000));
}

static void test_timerliste_hat_grenze_und_laesst_sich_loeschen() {
  Alarm a;
  uint32_t id = 0;
  for (size_t i = 0; i < Alarm::MAX_TIMERS; i++) id = a.addTimer({B, {0, 5, 5, 0}});
  TEST_ASSERT_TRUE(id != 0);
  TEST_ASSERT_EQUAL_UINT32(0, a.addTimer({B, {0, 5, 5, 0}}));
  a.startTimer(id, 0);
  TEST_ASSERT_TRUE(handleApi(a, "timer-delete", "id=" + std::to_string(id), 0) ==
                   ApiResult::OkSaveTimers);
  TEST_ASSERT_FALSE(a.output(BLITZ, 0));
  TEST_ASSERT_TRUE(handleApi(a, "timer-add", "ch=all&delay=0&on=5&off=5&cycles=0&start=1", 0) ==
                   ApiResult::OkSaveTimers);
  TEST_ASSERT_TRUE(a.output(SIRENE, 0));
}

static void test_knopf_nur_melden() {
  Alarm a;
  a.setButtonConfig({false, Action::AllOff, 60});
  a.setOn(SIRENE);
  press(a, 1000);
  TEST_ASSERT_TRUE(a.output(SIRENE, 1100));
  TEST_ASSERT_TRUE(has(a, 1100, "\"pending\":true"));
  handleApi(a, "ack", "", 1200);
  TEST_ASSERT_FALSE(has(a, 1200, "\"pending\":true"));
}

static void test_entprellen_und_gedrueckt_beim_start() {
  Alarm a;
  a.setOn(SIRENE);
  a.buttonInput(true, 0);
  a.buttonInput(true, 500);
  TEST_ASSERT_TRUE(a.output(SIRENE, 500));
  a.buttonInput(false, 510);
  a.buttonInput(false, 600);
  a.buttonInput(true, 700);  // nur ein kurzer Störimpuls
  a.buttonInput(false, 710);
  a.buttonInput(false, 800);
  TEST_ASSERT_TRUE(a.output(SIRENE, 800));
  TEST_ASSERT_TRUE(has(a, 800, "\"presses\":0"));
}

static void test_schluesselschalter_sperrt_alles() {
  Alarm a;
  a.setButtonConfig({true, Action::AllOn, 60});
  a.lockInput(false, 0);
  a.setOn(BLITZ);
  const uint32_t id = run(a, S, {10, 0, 0, 1}, 0);
  a.lockInput(true, 1000);
  TEST_ASSERT_TRUE(a.output(BLITZ, 1000));  // Entprellung
  a.lockInput(true, 1040);
  TEST_ASSERT_TRUE(a.locked());
  TEST_ASSERT_FALSE(a.output(BLITZ, 1040));

  TEST_ASSERT_TRUE(handleApi(a, "set", "ch=all&on=1", 1100) == ApiResult::Locked);
  TEST_ASSERT_TRUE(handleApi(a, "timer-start", "id=" + std::to_string(id), 1100) ==
                   ApiResult::Locked);
  TEST_ASSERT_TRUE(handleApi(a, "timer-add", "ch=all&delay=0&on=5&off=5&cycles=0&start=1",
                             1100) == ApiResult::Locked);
  TEST_ASSERT_TRUE(handleApi(a, "set", "ch=all&on=0", 1100) == ApiResult::Ok);
  press(a, 1300);
  TEST_ASSERT_FALSE(a.output(SIRENE, 1300));

  // Nach dem Freigeben bleibt alles aus, auch der vorher wartende Timer.
  a.lockInput(false, 2000);
  a.lockInput(false, 2040);
  TEST_ASSERT_FALSE(a.locked());
  TEST_ASSERT_FALSE(a.output(BLITZ, 2040));
  TEST_ASSERT_FALSE(a.output(SIRENE, 20000));
  a.setOn(SIRENE);
  TEST_ASSERT_TRUE(a.output(SIRENE, 20000));
}

static void test_schluesselschalter_beim_einschalten_gesperrt() {
  Alarm a;
  a.lockInput(true, 0);
  a.setOn(SIRENE);
  TEST_ASSERT_FALSE(a.output(SIRENE, 10));
}

static void test_api_lehnt_ungueltiges_ab() {
  Alarm a;
  const char* bad[][2] = {
      {"set", ""}, {"set", "ch=x&on=1"}, {"set", "ch=all&on=2"}, {"set", "ch=all"},
      {"timer-add", "ch=all&delay=0&on=60&off=0&cycles=0&start=1"},
      {"timer-add", "ch=all&delay=-1&on=60&off=5&cycles=0&start=1"},
      {"timer-add", "ch=all&delay=0&on=86401&off=5&cycles=0&start=1"},
      {"timer-add", "ch=all&delay=0&on=60&start=1"},
      {"timer-start", "id=7"}, {"timer-stop", ""}, {"timer-delete", "id=x"},
      {"pause", "ch=all&seconds=999999"},
      {"button", "enabled=1&action=6&pauseS=60"},
      {"button", "enabled=1&action=0&pauseS=0"}};
  for (auto& b : bad) {
    TEST_ASSERT_TRUE_MESSAGE(handleApi(a, b[0], b[1], 0) == ApiResult::BadRequest, b[1]);
  }
  TEST_ASSERT_TRUE(handleApi(a, "gibtsnicht", "", 0) == ApiResult::NotFound);
  TEST_ASSERT_TRUE(handleApi(a, "button", "enabled=0&action=3&pauseS=90", 0) ==
                   ApiResult::OkSaveButton);
  TEST_ASSERT_EQUAL_UINT32(90, a.buttonConfig().pauseS);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_start_ist_aus);
  RUN_TEST(test_manuell_getrennt_schaltbar);
  RUN_TEST(test_intervall_endlos);
  RUN_TEST(test_noch_zwei_minuten_an);
  RUN_TEST(test_in_zwei_minuten_an);
  RUN_TEST(test_durchgaenge_enden_ohne_letzte_pause);
  RUN_TEST(test_knopf_alles_aus);
  RUN_TEST(test_knopf_nur_ton_aus);
  RUN_TEST(test_knopf_pausiert_ton_eine_minute);
  RUN_TEST(test_pause_im_ruhezustand_verhindert_keinen_alarm);
  RUN_TEST(test_knopf_laesst_wartenden_timer_stehen);
  RUN_TEST(test_mehrere_timer_gleichzeitig);
  RUN_TEST(test_ueberlappende_timer_auf_einem_kanal);
  RUN_TEST(test_kanal_aus_laesst_anderen_kanal_des_timers_laufen);
  RUN_TEST(test_alles_aus_stoppt_auch_wartende_timer);
  RUN_TEST(test_verzoegerter_timer_schaltet_nicht_sofort_aus);
  RUN_TEST(test_timerliste_hat_grenze_und_laesst_sich_loeschen);
  RUN_TEST(test_knopf_nur_melden);
  RUN_TEST(test_entprellen_und_gedrueckt_beim_start);
  RUN_TEST(test_schluesselschalter_sperrt_alles);
  RUN_TEST(test_schluesselschalter_beim_einschalten_gesperrt);
  RUN_TEST(test_api_lehnt_ungueltiges_ab);
  return UNITY_END();
}
