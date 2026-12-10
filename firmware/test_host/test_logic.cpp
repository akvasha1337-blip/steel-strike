// PC unit tests for the hub's pure logic: switch debounce, voice player, standalone games.
// Build + run:  make -C firmware/test_host   (needs only g++)
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../include/solo.h"
#include "../include/switch_logic.h"
#include "../include/voice_player.h"

static int fails = 0, checks = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    checks++;                                                            \
    if (!(c)) {                                                          \
      fails++;                                                           \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);           \
    }                                                                    \
  } while (0)

/* ---------------------------------------------------------------- switches */

// Drive one input with a level for a duration, sampling every stepUs. Returns hit timestamps.
struct SwSim {
  SwitchLogic sw;
  int64_t now = 0;
  std::vector<int64_t> hits;
  void hold(bool closed, int64_t durUs, int64_t stepUs = 100) {
    for (int64_t t = 0; t < durUs; t += stepUs) {
      int64_t ts;
      if (sw.feed(0, closed, now, ts)) hits.push_back(ts);
      now += stepUs;
    }
  }
};

static void testSwitchCloses() {
  SwSim s;
  s.sw.setup(1, SW_CLOSES, 1000);
  s.hold(false, 50000);           // at rest (open)
  CHECK(s.hits.empty());
  s.hold(true, 300);              // 0.3 ms glitch: ignored
  s.hold(false, 20000);
  CHECK(s.hits.empty());
  const int64_t hitStart = s.now;
  s.hold(true, 8000);             // real hit: 8 ms closure
  CHECK(s.hits.size() == 1);
  CHECK(s.hits.size() == 1 && s.hits[0] == hitStart);  // timestamp = start of pulse
  // contact bounce right after the hit must not count again
  for (int i = 0; i < 10; i++) {
    s.hold(false, 500);
    s.hold(true, 1500);
  }
  s.hold(false, 200000);
  CHECK(s.hits.size() == 1);
  s.hold(true, 5000);             // next real hit after re-arm
  CHECK(s.hits.size() == 2);
}

static void testSwitchOpens() {
  SwSim s;
  s.sw.setup(1, SW_OPENS, 1000);
  s.hold(true, 50000);            // pressed at rest
  CHECK(s.hits.empty());
  s.hold(false, 4000);            // released for 4 ms = hit
  s.hold(true, 200000);
  CHECK(s.hits.size() == 1);
  s.hold(false, 600);             // 0.6 ms release: below min pulse
  s.hold(true, 50000);
  CHECK(s.hits.size() == 1);
}

static void testSwitchLockoutAndStuck() {
  SwSim s;
  s.sw.setup(1, SW_CLOSES, 1000);
  s.sw.setLockout(0, 150);
  s.hold(false, 10000);
  s.hold(true, 3000);
  s.hold(false, 50000);           // back at rest, but lockout (150 ms) not over
  s.hold(true, 3000);
  CHECK(s.hits.size() == 1);
  s.hold(false, 200000);
  s.hold(true, 3500000);          // plate jammed in the hit position
  CHECK(s.hits.size() == 2);
  CHECK(s.sw.stuck(0));
  CHECK(s.sw.takeStuck(0));
  CHECK(!s.sw.takeStuck(0));      // reported once
  CHECK(s.sw.relearn(s.now) == 1);  // explicit mode: still not at rest
  s.hold(false, 100000);
  CHECK(!s.sw.stuck(0));
  s.hold(true, 3000);
  CHECK(s.hits.size() == 3);
}

static void testSwitchAuto() {
  // Auto: an input closed at power-on is a "pressed at rest" switch, an open one closes on hit.
  SwitchLogic sw;
  sw.setup(2, SW_AUTO, 1000);
  int64_t now = 0, ts;
  int hits[2] = {0, 0};
  auto step = [&](bool a, bool b, int64_t dur) {
    for (int64_t t = 0; t < dur; t += 100) {
      if (sw.feed(0, a, now, ts)) hits[0]++;
      if (sw.feed(1, b, now, ts)) hits[1]++;
      now += 100;
    }
  };
  step(true, false, 200000);
  CHECK(sw.relearn(now) == 0);
  step(false, true, 5000);  // both leave rest = both hit
  step(true, false, 200000);
  CHECK(hits[0] == 1 && hits[1] == 1);
}

/* ---------------------------------------------------------------- voice player */

static const uint8_t clipA[] = {128, 255, 128, 0, 128};
static VoiceClipRef refs[V_CLIP_COUNT];

static void testVoicePlayer() {
  for (auto& r : refs) r = {clipA, sizeof clipA};
  VoicePlayer vp;
  vp.begin(refs, V_CLIP_COUNT, 8000);
  vp.setVolume(100);
  uint8_t buf[64];
  vp.render(buf, 8);
  for (int i = 0; i < 8; i++) CHECK(buf[i] == 128);  // idle = mid-scale (no DC jump)
  uint8_t t[] = {V_N1};
  vp.play(t, 1, false);
  CHECK(vp.busy());
  CHECK(vp.lengthOf(V_N1) == 10);  // 5 samples at 8 kHz -> 10 at 16 kHz
  vp.render(buf, 10);
  CHECK(buf[0] == 128 && buf[2] >= 253);  // interpolated x2
  CHECK(buf[1] > 128 && buf[1] < 255);
  CHECK(!vp.busy());
  uint8_t beep[] = {V_S_BEEP, V_S_DING};
  vp.play(beep, 2, false);
  uint8_t big[16000];
  vp.render(big, sizeof big);
  int lo = 255, hi = 0;
  for (auto v : big) {
    lo = v < lo ? v : lo;
    hi = v > hi ? v : hi;
  }
  CHECK(hi - lo > 150);  // loud
  CHECK(!vp.busy());
  CHECK(big[sizeof big - 1] == 128);
  vp.play(beep, 1, false);
  uint8_t x[] = {V_N2};
  vp.play(x, 1, true);  // interrupt drops the beep
  vp.render(buf, 10);
  CHECK(!vp.busy());
  vp.setVolume(0);
  vp.play(beep, 1, false);
  vp.render(big, 2000);
  bool silent = true;
  for (int i = 0; i < 2000; i++) silent &= big[i] == 128;
  CHECK(silent);
}

/* ---------------------------------------------------------------- standalone games */

struct FakeOut : SoloOut {
  std::vector<std::vector<uint8_t>> said;
  std::vector<std::string> reports;
  int64_t speakUntil = 0;
  int64_t* clock = nullptr;
  uint32_t seed = 12345;
  uint32_t readyMask = 0x3F;
  uint8_t lastMode = 0;
  void play(const uint8_t* t, uint8_t n, bool) override {
    if (!n) return;
    said.emplace_back(t, t + n);
    speakUntil = *clock + 300000 * n;
  }
  bool speaking() override { return *clock < speakUntil; }
  uint32_t random32() override {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
  }
  uint32_t readyTargets() override { return readyMask; }
  void report(const char* j) override { reports.push_back(j); }
  void modeChanged(uint8_t m) override { lastMode = m; }
  bool saidToken(uint8_t tok) const {
    for (auto& s : said)
      for (auto x : s)
        if (x == tok) return true;
    return false;
  }
};

struct Game {
  int64_t now = 0;
  FakeOut out;
  Solo solo;
  Game(uint8_t mode, uint8_t targets = 6) {
    out.clock = &now;
    solo.cfg.targets = targets;
    solo.begin(&out, mode);
  }
  void run(int64_t us) {
    for (int64_t t = 0; t < us; t += 10000) {
      solo.tick(now);
      now += 10000;
    }
  }
  void hit(uint8_t id) { solo.hit(id, now, now); }
  // Tick until the start beep.
  void untilRun() {
    for (int i = 0; i < 2000 && solo.state() != Solo::RUN; i++) run(10000);
  }
  // Wait for a call, then answer it after reactMs.
  bool answer(int reactMs = 400) {
    for (int i = 0; i < 1000 && !solo.called(); i++) run(10000);
    if (!solo.called()) return false;
    run(reactMs * 1000);
    hit(solo.called());
    return true;
  }
};

static void testMenu() {
  Game g(SOLO_CALLOUT);
  g.solo.greet(g.now);
  CHECK(g.out.saidToken(V_READY));
  CHECK(g.out.saidToken(V_M_CALLOUT));
  g.run(1000000);
  g.hit(3);  // choose mode 3
  CHECK(g.solo.mode() == SOLO_SEQUENCE);
  CHECK(g.out.lastMode == SOLO_SEQUENCE);
  CHECK(g.solo.state() == Solo::IDLE);
  CHECK(g.out.said.back()[0] == V_M_SEQUENCE);
  g.hit(3);  // too soon after the announcement: ignored (same shot ringing)
  CHECK(g.solo.state() == Solo::IDLE);
  g.run(1000000);
  g.hit(3);  // again: start
  CHECK(g.solo.state() == Solo::INTRO);
  g.solo.button(g.now, false);  // stop
  CHECK(g.solo.state() == Solo::IDLE);
  CHECK(g.out.saidToken(V_STOP));
  g.run(2000000);
  g.solo.button(g.now, true);  // long press: next mode
  CHECK(g.solo.mode() == SOLO_TIMED);
  g.solo.button(g.now, true);
  CHECK(g.solo.mode() == SOLO_CALLOUT);  // wraps
}

static void testCalloutDrill() {
  Game g(SOLO_CALLOUT);
  g.solo.cfg.rounds = 5;
  g.run(1000000);
  g.hit(1);  // start
  CHECK(g.solo.state() == Solo::INTRO);
  CHECK(g.out.saidToken(V_STANDBY));
  g.untilRun();  // standby + beep
  CHECK(g.solo.state() == Solo::RUN);
  CHECK(g.out.saidToken(V_S_BEEP));
  int answered = 0;
  for (int i = 0; i < 5; i++) answered += g.answer(400);
  CHECK(answered == 5);
  CHECK(g.solo.state() == Solo::RESULT);
  CHECK(g.out.saidToken(V_AVERAGE));
  std::printf("callout avg %u\n", g.solo.lastResultMs());
  CHECK(g.solo.lastResultMs() >= 395 && g.solo.lastResultMs() <= 420);
  CHECK(g.solo.misses() == 0);
  // every call was a number token 1..6 (the mandatory callout)
  int calls = 0;
  for (auto& s : g.out.said)
    if (s.size() == 1 && s[0] >= V_N1 && s[0] <= V_N6) calls++;
  CHECK(calls >= 5);
}

static void testCalloutMissAndWrong() {
  Game g(SOLO_CALLOUT);
  g.solo.cfg.rounds = 2;
  g.solo.cfg.callTimeoutMs = 3000;
  g.run(500000);
  g.hit(1);
  g.untilRun();
  for (int i = 0; i < 200 && !g.solo.called(); i++) g.run(10000);
  const uint8_t called = g.solo.called();
  CHECK(called >= 1 && called <= 6);
  g.run(300000);
  g.hit(called == 1 ? 2 : 1);  // wrong plate
  CHECK(g.solo.wrongHits() == 1);
  g.run(3500000);  // let it time out
  CHECK(g.solo.misses() == 1);
  CHECK(g.out.saidToken(V_MISS));
  CHECK(g.answer(300));
  CHECK(g.solo.state() == Solo::RESULT);
}

static void testRapidClearAndStuckTarget() {
  Game g(SOLO_RAPID, 4);
  g.out.readyMask = 0b1011;  // target 3 stuck
  g.run(500000);
  g.hit(2);  // already mode 2: start
  CHECK(g.solo.state() == Solo::INTRO);
  CHECK(g.out.saidToken(V_CHECK));
  g.untilRun();
  int n = 0;
  while (g.solo.state() == Solo::RUN && n < 10) {
    for (int i = 0; i < 300 && !g.solo.called(); i++) g.run(10000);
    if (g.solo.state() != Solo::RUN) break;
    CHECK(g.solo.called() != 3);
    g.run(250000);
    g.hit(g.solo.called());
    n++;
  }
  CHECK(n == 3);  // each ready target exactly once
  CHECK(g.solo.state() == Solo::RESULT);
  CHECK(g.out.saidToken(V_TIME));
}

static void testSequence() {
  Game g(SOLO_SEQUENCE);
  g.solo.cfg.seqLen = 4;
  g.run(500000);
  g.hit(3);
  CHECK(g.solo.seqCount() == 4);
  // sequence is spoken before the beep
  bool spoken = false;
  for (auto& s : g.out.said)
    if (s.size() >= 5 && s[0] == V_N0 + g.solo.seqAt(0) && s[3] == V_N0 + g.solo.seqAt(3)) spoken = true;
  CHECK(spoken);
  for (int i = 1; i < 4; i++) CHECK(g.solo.seqAt(i) != g.solo.seqAt(i - 1));
  g.untilRun();
  CHECK(g.solo.state() == Solo::RUN);
  g.hit(g.solo.seqAt(0) % 6 + 1);  // wrong
  CHECK(g.solo.wrongHits() == 1);
  for (int i = 0; i < 4; i++) {
    g.run(300000);
    g.hit(g.solo.seqAt(i));
  }
  CHECK(g.solo.state() == Solo::RESULT);
  CHECK(g.solo.lastResultMs() >= 2200 && g.solo.lastResultMs() <= 2300);  // 1.2 s + 1 s penalty
}

static void testTimedAndEarly() {
  Game g(SOLO_TIMED);
  g.solo.cfg.timedS = 10;
  g.run(500000);
  g.hit(4);
  g.run(1500000);  // intro speech done, in standby
  CHECK(g.solo.state() == Solo::STANDBY);
  g.hit(2);  // early shot
  CHECK(g.solo.earlyShots() == 1);
  g.untilRun();
  CHECK(g.solo.state() == Solo::RUN);
  int got = 0;
  while (g.solo.state() == Solo::RUN && got < 100) {
    if (g.answer(500)) got++;
  }
  CHECK(g.solo.state() == Solo::RESULT);
  CHECK(g.solo.score() >= 15 && g.solo.score() <= 21);
  CHECK(g.out.saidToken(V_SCORE));
  CHECK(!g.out.reports.empty() && g.out.reports.back().find("\"state\":\"done\"") != std::string::npos);
}

static void testNoTargets() {
  Game g(SOLO_CALLOUT);
  g.out.readyMask = 0;
  g.run(500000);
  g.solo.button(g.now, false);
  CHECK(g.solo.state() == Solo::IDLE);
  CHECK(g.out.saidToken(V_NO_TARGETS));
}

int main() {
  testSwitchCloses();
  testSwitchOpens();
  testSwitchLockoutAndStuck();
  testSwitchAuto();
  testVoicePlayer();
  testMenu();
  testCalloutDrill();
  testCalloutMissAndWrong();
  testRapidClearAndStuckTarget();
  testSequence();
  testTimedAndEarly();
  testNoTargets();
  std::printf("%d/%d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
