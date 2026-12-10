#pragma once
// Standalone games: the hub runs the game and speaks every callout through its speaker, so no
// phone, laptop, Wi-Fi or Bluetooth is needed. Pure logic (no Arduino calls), unit-tested on a PC.
//
// Menu (idle): hit target N (N = 1..MODE_COUNT) to choose mode N; the hub says its name. Hit the
// same target again to start. Hitting a target above MODE_COUNT starts the current mode. The
// start button (short press) also starts / stops; a long press steps to the next mode.
//
// Every run: "Standby" → random 1.5–3.5 s → BEEP → the voice calls each target to hit.
#include <stdint.h>

#include "voice_tokens.h"

enum SoloMode : uint8_t { SOLO_CALLOUT = 1, SOLO_RAPID = 2, SOLO_SEQUENCE = 3, SOLO_TIMED = 4 };
static const uint8_t SOLO_MODE_COUNT = 4;

struct SoloOut {
  virtual void play(const uint8_t* toks, uint8_t n, bool interrupt) = 0;
  virtual bool speaking() = 0;
  virtual uint32_t random32() = 0;
  /** Bitmask (bit id-1) of targets usable now. Called at game start; may relearn switch rest states. */
  virtual uint32_t readyTargets() = 0;
  /** Result / state line for the log and any app listening. */
  virtual void report(const char* json) = 0;
  virtual void modeChanged(uint8_t mode) = 0;
  virtual ~SoloOut() {}
};

struct SoloConfig {
  uint8_t targets = 6;          // targets in use (1..8)
  uint8_t rounds = 10;          // callout drill: calls per run
  uint8_t seqLen = 4;           // sequence length
  uint8_t timedS = 30;          // timed challenge length
  uint16_t callTimeoutMs = 5000;  // a call nobody hits counts as a miss after this
};

class Solo {
 public:
  enum State : uint8_t { IDLE, INTRO, STANDBY, RUN, RESULT };

  void begin(SoloOut* o, uint8_t mode) {
    out = o;
    curMode = (mode >= 1 && mode <= SOLO_MODE_COUNT) ? mode : (uint8_t)SOLO_CALLOUT;
  }
  SoloConfig cfg;
  State state() const { return st; }
  uint8_t mode() const { return curMode; }
  bool running() const { return st == STANDBY || st == RUN || st == INTRO; }

  /** Say "Steel Strike ready, <mode>, to start hit target N". */
  void greet(int64_t now) {
    st = IDLE;
    ignoreUntil = now + 300000;
    uint8_t t[] = {V_READY, V_S_GAP};
    out->play(t, 2, true);
    announceMode(false);
  }

  void setMode(uint8_t m, bool speak) {
    if (m < 1 || m > SOLO_MODE_COUNT || running()) return;
    curMode = m;
    out->modeChanged(m);
    if (speak) announceMode(true);
  }

  /** Stop a run without speaking (the app took over). */
  void abort() {
    if (st != IDLE) out->play(nullptr, 0, true);
    st = IDLE;
    cur = 0;
  }

  void button(int64_t now, bool longPress) {
    if (longPress) {
      if (!running()) setMode(curMode % SOLO_MODE_COUNT + 1, true);
      return;
    }
    if (running()) {
      st = IDLE;
      cur = 0;
      uint8_t t[] = {V_STOP};
      out->play(t, 1, true);
      ignoreUntil = now + 1000000;
      report("stopped");
    } else {
      start(now);
    }
  }

  void hit(uint8_t id, int64_t ts, int64_t now) {
    if (id < 1 || id > 32) return;
    switch (st) {
      case IDLE:
      case RESULT:
        if (now < ignoreUntil) return;
        if (id == curMode || id > SOLO_MODE_COUNT || id > cfg.targets) {
          start(now);
        } else {
          setMode(id, true);
          ignoreUntil = now + 600000;
        }
        return;
      case INTRO:  // still speaking: count it but don't cut the callouts off
        if (now >= ignoreUntil) early++;
        return;
      case STANDBY:
        if (now < ignoreUntil) return;  // the start shot's own ring
        early++;
        buzz();
        return;
      case RUN:
        runHit(id, ts, now);
        return;
    }
  }

  void tick(int64_t now) {
    switch (st) {
      case INTRO:
        if (!out->speaking()) {
          st = STANDBY;
          beepAt = now + 1500000 + (int64_t)(out->random32() % 2000) * 1000;
        }
        break;
      case STANDBY:
        if (now >= beepAt) {
          uint8_t t[] = {V_S_BEEP};
          out->play(t, 1, true);
          st = RUN;
          t0 = now;
          runStart(now);
        }
        break;
      case RUN:
        runTick(now);
        break;
      case RESULT:
        if (!out->speaking() && now >= resultAt) st = IDLE;
        break;
      default:
        break;
    }
  }

  // --- for tests / reporting
  uint8_t called() const { return cur; }
  uint8_t misses() const { return nMiss; }
  uint8_t wrongHits() const { return nWrong; }
  int32_t score() const { return pts; }
  uint8_t earlyShots() const { return early; }
  uint32_t lastResultMs() const { return resultMs; }
  uint8_t seqAt(uint8_t i) const { return i < seqN ? seq[i] : 0; }
  uint8_t seqCount() const { return seqN; }
  uint32_t readyMask() const { return ready; }

 private:
  SoloOut* out = nullptr;
  State st = IDLE;
  uint8_t curMode = SOLO_CALLOUT;
  int64_t ignoreUntil = 0, beepAt = 0, t0 = 0, resultAt = 0;
  uint32_t ready = 0;
  uint8_t nReady = 0;

  // run state
  uint8_t cur = 0;          // target currently called (0 = none)
  uint8_t last = 0;
  int64_t calledAt = 0, nextCallAt = 0;
  uint8_t round = 0, nHit = 0, nMiss = 0, nWrong = 0, early = 0;
  int64_t sumUs = 0;
  int32_t pts = 0;
  uint8_t seq[16];
  uint8_t seqN = 0, seqI = 0;
  uint8_t order[32];
  uint8_t orderN = 0, orderI = 0;
  uint32_t resultMs = 0;

  static uint8_t modeToken(uint8_t m) {
    switch (m) {
      case SOLO_RAPID: return V_M_RAPID;
      case SOLO_SEQUENCE: return V_M_SEQUENCE;
      case SOLO_TIMED: return V_M_TIMED;
      default: return V_M_CALLOUT;
    }
  }

  void announceMode(bool interrupt) {
    uint8_t t[4];
    uint8_t n = 0;
    t[n++] = modeToken(curMode);
    t[n++] = V_TO_START;
    t[n++] = curMode <= cfg.targets ? (uint8_t)(V_N0 + curMode) : (uint8_t)(V_N0 + 1);
    out->play(t, n, interrupt);
  }

  void buzz() {
    uint8_t t[] = {V_S_BUZZ};
    out->play(t, 1, true);
  }

  void say(const uint8_t* t, uint8_t n, bool interrupt = true) { out->play(t, n, interrupt); }

  void callTarget(uint8_t id, int64_t now, bool withDing) {
    uint8_t t[2];
    uint8_t n = 0;
    if (withDing) t[n++] = V_S_DING;
    t[n++] = (uint8_t)(V_N0 + id);
    say(t, n);
    cur = id;
    // timing starts when the number starts, after the optional ding (180 ms)
    calledAt = now + (withDing ? 180000 : 0);
  }

  uint8_t randomTarget(uint8_t avoid) {
    uint8_t pool[32];
    uint8_t n = 0;
    for (uint8_t id = 1; id <= cfg.targets && id <= 32; id++)
      if ((ready >> (id - 1)) & 1 && id != avoid) pool[n++] = id;
    if (!n) return avoid;  // only one target: call it again
    return pool[out->random32() % n];
  }

  void start(int64_t now) {
    ready = out->readyTargets();
    uint32_t want = cfg.targets >= 32 ? 0xFFFFFFFF : ((1UL << cfg.targets) - 1);
    const uint32_t stuck = want & ~ready;
    ready &= want;
    nReady = 0;
    for (uint8_t i = 0; i < 32; i++)
      if ((ready >> i) & 1) nReady++;
    uint8_t t[24];
    uint8_t n = 0;
    for (uint8_t id = 1; id <= cfg.targets && n < 8; id++)
      if ((stuck >> (id - 1)) & 1) {
        t[n++] = V_CHECK;
        t[n++] = (uint8_t)(V_N0 + id);
        t[n++] = V_S_GAP;
      }
    if (!nReady) {
      t[n++] = V_NO_TARGETS;
      say(t, n);
      ignoreUntil = now + 2000000;
      report("no_targets");
      return;
    }
    cur = last = 0;
    round = nHit = nMiss = nWrong = early = 0;
    sumUs = 0;
    pts = 0;
    seqN = seqI = 0;
    orderN = orderI = 0;
    if (curMode == SOLO_SEQUENCE) {
      // Call the whole sequence before the beep, then "standby".
      seqN = cfg.seqLen < 2 ? 2 : cfg.seqLen > 8 ? 8 : cfg.seqLen;
      uint8_t prev = 0;
      for (uint8_t i = 0; i < seqN; i++) {
        seq[i] = randomTarget(prev);
        prev = seq[i];
        t[n++] = (uint8_t)(V_N0 + seq[i]);
      }
      t[n++] = V_S_GAP;
    }
    t[n++] = V_STANDBY;
    say(t, n);
    st = INTRO;
    ignoreUntil = now + 800000;
    report("standby");
  }

  void runStart(int64_t now) {
    switch (curMode) {
      case SOLO_CALLOUT:
        nextCallAt = now + 450000;  // first call right after the beep
        break;
      case SOLO_RAPID: {
        orderN = 0;
        for (uint8_t id = 1; id <= cfg.targets; id++)
          if ((ready >> (id - 1)) & 1) order[orderN++] = id;
        for (int i = orderN - 1; i > 0; i--) {
          const int j = out->random32() % (i + 1);
          const uint8_t x = order[i];
          order[i] = order[j];
          order[j] = x;
        }
        orderI = 0;
        nextCallAt = now + 450000;
        break;
      }
      case SOLO_SEQUENCE:
        seqI = 0;
        cur = seq[0];
        calledAt = now;
        break;
      case SOLO_TIMED:
        nextCallAt = now + 450000;
        break;
    }
  }

  void runTick(int64_t now) {
    const bool calling = curMode != SOLO_SEQUENCE;
    if (calling && !cur && nextCallAt && now >= nextCallAt) {
      nextCallAt = 0;
      if (curMode == SOLO_RAPID) {
        if (orderI >= orderN) return finish(now);
        callTarget(order[orderI], now, false);
      } else {
        last = randomTarget(last);
        callTarget(last, now, false);
      }
    }
    if (curMode == SOLO_TIMED && now - t0 >= (int64_t)cfg.timedS * 1000000) return finish(now);
    if (curMode == SOLO_SEQUENCE && now - t0 >= 60000000) return finish(now);
    if (cur && calling && now - calledAt > (int64_t)cfg.callTimeoutMs * 1000) {
      // nobody hit the called target: count a miss and move on
      nMiss++;
      uint8_t t[] = {V_MISS};
      say(t, 1);
      cur = 0;
      if (curMode == SOLO_CALLOUT) {
        if (++round >= cfg.rounds) return finish(now + 600000);
      } else if (curMode == SOLO_RAPID) {
        orderI++;
      }
      nextCallAt = now + 900000;
    }
  }

  void runHit(uint8_t id, int64_t ts, int64_t now) {
    switch (curMode) {
      case SOLO_CALLOUT: {
        // A hit within 100 ms of the call can't be a reaction to it: treat it as wrong.
        if (!cur || id != cur || ts < calledAt + 100000) {
          nWrong++;
          buzz();
          return;
        }
        nHit++;
        sumUs += ts - calledAt;
        cur = 0;
        uint8_t t[] = {V_S_DING};
        say(t, 1);
        if (++round >= cfg.rounds) return finish(now);
        nextCallAt = now + 800000 + (int64_t)(out->random32() % 1700) * 1000;
        return;
      }
      case SOLO_RAPID:
        if (id != cur) {
          nWrong++;
          buzz();
          // repeat the call so the shooter knows what is still wanted
          if (cur) callTarget(cur, now, false);
          return;
        }
        nHit++;
        orderI++;
        cur = 0;
        if (orderI >= orderN) return finish(now, ts);
        callTarget(order[orderI], now, true);
        return;
      case SOLO_SEQUENCE:
        if (id != seq[seqI]) {
          nWrong++;
          buzz();
          uint8_t t[] = {V_S_GAP, (uint8_t)(V_N0 + seq[seqI])};
          say(t, 2, false);
          return;
        }
        nHit++;
        if (++seqI >= seqN) return finish(now, ts);
        cur = seq[seqI];
        {
          uint8_t t[] = {V_S_DING};
          say(t, 1);
        }
        return;
      case SOLO_TIMED:
        if (id != cur) {
          nWrong++;
          pts--;
          buzz();
          if (cur) callTarget(cur, now, false);
          return;
        }
        pts++;
        nHit++;
        last = cur;
        callTarget(randomTarget(cur), now, true);
        last = cur;
        return;
    }
  }

  // Speak a number 0..999.
  static uint8_t number(uint8_t* t, uint32_t v) {
    uint8_t n = 0;
    if (v > 999) v = 999;
    if (v >= 100) {
      t[n++] = (uint8_t)(V_N0 + v / 100);
      t[n++] = V_HUNDRED;
      v %= 100;
      if (!v) return n;
    }
    if (v < 20) {
      t[n++] = (uint8_t)(V_N0 + v);
    } else {
      t[n++] = (uint8_t)(V_N20 + (v / 10 - 2));
      if (v % 10) t[n++] = (uint8_t)(V_N0 + v % 10);
    }
    return n;
  }

  // "twelve point three four seconds"
  static uint8_t seconds(uint8_t* t, uint32_t ms) {
    const uint32_t cs = (ms + 5) / 10;
    uint8_t n = number(t, cs / 100);
    t[n++] = V_POINT;
    t[n++] = (uint8_t)(V_N0 + (cs / 10) % 10);
    t[n++] = (uint8_t)(V_N0 + cs % 10);
    t[n++] = V_SECONDS;
    return n;
  }

  void finish(int64_t now, int64_t lastTs = 0) {
    uint8_t t[24];
    uint8_t n = 0;
    t[n++] = V_S_END;
    const uint8_t misses = nMiss + nWrong;
    switch (curMode) {
      case SOLO_CALLOUT:
        resultMs = nHit ? (uint32_t)(sumUs / nHit / 1000) : 0;
        if (nHit) {
          t[n++] = V_AVERAGE;
          n += seconds(t + n, resultMs);
        }
        break;
      case SOLO_RAPID:
      case SOLO_SEQUENCE: {
        const int64_t end = lastTs ? lastTs : now;
        // wrong hits add one second each
        resultMs = (uint32_t)((end - t0) / 1000) + (uint32_t)nWrong * 1000;
        t[n++] = V_TIME;
        n += seconds(t + n, resultMs);
        break;
      }
      case SOLO_TIMED:
        resultMs = 0;
        t[n++] = V_SCORE;
        n += number(t + n, pts < 0 ? 0 : (uint32_t)pts);
        break;
    }
    if (misses) {
      t[n++] = V_S_GAP;
      n += number(t + n, misses);
      t[n++] = misses == 1 ? V_MISS : V_MISSES;
    }
    say(t, n);
    st = RESULT;
    cur = 0;
    resultAt = now + 500000;
    ignoreUntil = now + 2500000;
    report("done");
  }

  void report(const char* what) {
    char buf[200];
    snprintfSafe(buf, sizeof buf, what);
    out->report(buf);
  }

  void snprintfSafe(char* buf, unsigned size, const char* what) {
    // {"t":"solo","state":"done","mode":1,"hits":9,"misses":1,"wrong":0,"early":0,"ms":812,"score":0}
    // (tiny formatter to keep this file free of stdio for embedded and host alike)
    unsigned n = 0;
    auto put = [&](const char* s) {
      while (*s && n + 1 < size) buf[n++] = *s++;
    };
    auto num = [&](int32_t v) {
      char tmp[12];
      int k = 0;
      bool neg = v < 0;
      uint32_t u = neg ? (uint32_t)(-v) : (uint32_t)v;
      do {
        tmp[k++] = (char)('0' + u % 10);
        u /= 10;
      } while (u && k < 11);
      if (neg && n + 1 < size) buf[n++] = '-';
      while (k && n + 1 < size) buf[n++] = tmp[--k];
    };
    put("{\"t\":\"solo\",\"state\":\"");
    put(what);
    put("\",\"mode\":");
    num(curMode);
    put(",\"hits\":");
    num(nHit);
    put(",\"misses\":");
    num(nMiss);
    put(",\"wrong\":");
    num(nWrong);
    put(",\"early\":");
    num(early);
    put(",\"ms\":");
    num((int32_t)resultMs);
    put(",\"score\":");
    num(pts);
    put("}");
    buf[n] = 0;
  }
};
