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
  TEST_ASSERT_TRUE(a.setTimer(SIRENE, {0, 60, 60, 0}, 1000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 1000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 60999));
  TEST_ASSERT_FALSE(a.output(SIRENE, 61000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 121000));
  TEST_ASSERT_TRUE(a.output(SIRENE, 1000 + 120000LL * 50000));  // nach über 49 Tagen
}

static void test_noch_zwei_minuten_an() {
  Alarm a;
  a.setOn(SIRENE);
  a.setTimer(SIRENE, {0, 120, 0, 1}, 0);
  TEST_ASSERT_TRUE(a.output(SIRENE, 119999));
  TEST_ASSERT_FALSE(a.output(SIRENE, 120000));
  TEST_ASSERT_TRUE(has(a, 120000, "\"phase\":\"off\""));
}

static void test_in_zwei_minuten_an() {
  Alarm a;
  a.setTimer(BLITZ, {120, 0, 0, 1}, 0);
  TEST_ASSERT_FALSE(a.output(BLITZ, 119999));
  TEST_ASSERT_TRUE(a.output(BLITZ, 120000));
  TEST_ASSERT_TRUE(a.output(BLITZ, 90000000));
}

static void test_durchgaenge_enden_ohne_letzte_pause() {
  Alarm a;
  a.setTimer(BLITZ, {0, 10, 5, 2}, 0);
  TEST_ASSERT_FALSE(a.output(BLITZ, 12000));
  TEST_ASSERT_TRUE(a.output(BLITZ, 24999));
  TEST_ASSERT_TRUE(has(a, 24999, "\"cycle\":2"));
  TEST_ASSERT_FALSE(a.output(BLITZ, 25000));
  TEST_ASSERT_FALSE(has(a, 25000, "\"timer\":true"));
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
  a.setTimer(SIRENE, {10, 0, 0, 1}, 0);
  press(a, 5000);
  TEST_ASSERT_TRUE(a.output(SIRENE, 10000));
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

static void test_api_lehnt_ungueltiges_ab() {
  Alarm a;
  const char* bad[][2] = {
      {"set", ""}, {"set", "ch=x&on=1"}, {"set", "ch=all&on=2"}, {"set", "ch=all"},
      {"timer", "ch=all&delay=0&on=60&off=0&cycles=0"},
      {"timer", "ch=all&delay=-1&on=60&off=5&cycles=0"},
      {"timer", "ch=all&delay=0&on=86401&off=5&cycles=0"},
      {"timer", "ch=all&delay=0&on=60"},
      {"pause", "ch=all&seconds=999999"},
      {"button", "enabled=1&action=6&pauseS=60"},
      {"button", "enabled=1&action=0&pauseS=0"}};
  for (auto& b : bad) {
    TEST_ASSERT_TRUE_MESSAGE(handleApi(a, b[0], b[1], 0) == ApiResult::BadRequest, b[1]);
  }
  TEST_ASSERT_TRUE(handleApi(a, "gibtsnicht", "", 0) == ApiResult::NotFound);
  TEST_ASSERT_TRUE(handleApi(a, "button", "enabled=0&action=3&pauseS=90", 0) ==
                   ApiResult::OkSaveConfig);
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
  RUN_TEST(test_knopf_nur_melden);
  RUN_TEST(test_entprellen_und_gedrueckt_beim_start);
  RUN_TEST(test_api_lehnt_ungueltiges_ab);
  return UNITY_END();
}
