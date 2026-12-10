#pragma once
// Hit detection for targets with a mechanical switch (microswitch, lever or contact switch).
// Pure logic with no Arduino calls, so it is unit-tested on a PC (firmware/test/).
//
// Each input is read as "closed" (switch contacts touching: pin pulled to GND) or "open".
// Which state means "hit" depends on how the switch is mounted:
//   SW_CLOSES  rest = open,   hit = switch closes   (normally-open contact, pressed by the hit)
//   SW_OPENS   rest = closed, hit = switch opens briefly (pressed while the plate rests,
//              released for a moment when the plate swings)
//   SW_AUTO    rest = whatever state the input holds steadily at power-on / game start;
//              hit = any departure from it
//
// Debounce: a hit needs the input to stay away from rest for at least minPulseUs (glitches and
// contact chatter shorter than that are ignored). After a hit the target re-arms only once the
// switch has been back at rest for releaseUs AND lockoutMs has passed, so a ringing or bouncing
// plate counts once. A switch that never returns to rest is flagged "stuck".
#include <stdint.h>

enum SwLogic : uint8_t { SW_CLOSES = 0, SW_OPENS = 1, SW_AUTO = 2 };

#ifndef SS_SW_MAX
#define SS_SW_MAX 8
#endif

class SwitchLogic {
 public:
  struct Ch {
    bool restClosed = false;   // switch state that means "at rest"
    bool closed = false;       // latest raw reading
    int64_t changedAt = 0;     // when the raw reading last changed
    uint8_t st = 0;            // 0 armed, 1 pending (away from rest, not long enough yet), 2 triggered
    int64_t pendAt = 0;        // start of the current away-from-rest pulse
    int64_t hitAt = 0;
    int64_t lastAwayAt = 0;    // last time the input was seen away from rest (triggered state)
    uint16_t lockoutMs = 150;
    bool stuck = false;
    bool stuckReported = false;
    bool seen = false;         // has received at least one reading
  };

  SwLogic logic = SW_AUTO;
  uint32_t minPulseUs = 1000;
  uint32_t releaseUs = 50000;  // a swinging plate must settle at rest this long before it re-arms
  uint32_t stuckUs = 3000000;

  void setup(uint8_t count, SwLogic lg, uint32_t minPulse) {
    n = count > SS_SW_MAX ? SS_SW_MAX : count;
    logic = lg;
    minPulseUs = minPulse;
    for (uint8_t i = 0; i < n; i++) {
      Ch& c = chs[i];
      const uint16_t lo = c.lockoutMs;
      c = Ch();
      c.lockoutMs = lo;
      c.restClosed = (lg == SW_OPENS);
    }
  }

  void setLockout(uint8_t ch, uint16_t ms) {
    if (ch < n) chs[ch].lockoutMs = ms;
  }
  uint16_t lockout(uint8_t ch) const { return ch < n ? chs[ch].lockoutMs : 0; }
  uint8_t count() const { return n; }
  const Ch& ch(uint8_t i) const { return chs[i]; }
  bool closed(uint8_t i) const { return i < n && chs[i].closed; }
  bool atRest(uint8_t i) const { return i < n && chs[i].closed == chs[i].restClosed; }
  bool stuck(uint8_t i) const { return i < n && chs[i].stuck; }

  /**
   * Auto mode: take each input's steady state as its rest state. An input that changed within
   * the last stableUs keeps its previous rest state. Explicit modes: clears stuck flags of inputs
   * that are back at rest. Returns a bitmask (bit i = input i) of inputs that are NOT at rest
   * afterwards, i.e. look stuck in the "hit" position.
   */
  uint32_t relearn(int64_t now, uint32_t stableUs = 100000) {
    uint32_t bad = 0;
    for (uint8_t i = 0; i < n; i++) {
      Ch& c = chs[i];
      if (logic == SW_AUTO && c.seen && now - c.changedAt >= (int64_t)stableUs) {
        c.restClosed = c.closed;
        c.st = 0;
        c.stuck = false;
        c.stuckReported = false;
      }
      if (c.closed != c.restClosed) bad |= 1UL << i;
    }
    return bad;
  }

  /**
   * Feed one reading. Returns true when this reading completes a hit; the hit time (start of
   * the pulse, so splits don't include the debounce delay) is written to hitTs.
   */
  bool feed(uint8_t i, bool closedNow, int64_t now, int64_t& hitTs) {
    if (i >= n) return false;
    Ch& c = chs[i];
    if (!c.seen) {
      c.seen = true;
      c.closed = closedNow;
      c.changedAt = now;
      if (logic == SW_AUTO) c.restClosed = closedNow;
    } else if (closedNow != c.closed) {
      c.closed = closedNow;
      c.changedAt = now;
    }
    const bool away = c.closed != c.restClosed;
    switch (c.st) {
      case 0:  // armed
        if (away) {
          c.st = 1;
          c.pendAt = now;
          if (minPulseUs == 0) return fire(c, now, hitTs);
        }
        break;
      case 1:  // pending
        if (!away) {
          c.st = 0;  // too short: glitch or chatter
        } else if (now - c.pendAt >= (int64_t)minPulseUs) {
          return fire(c, now, hitTs);
        }
        break;
      case 2:  // triggered: wait for a clean return to rest
        if (away) {
          c.lastAwayAt = now;
          if (!c.stuck && now - c.hitAt >= (int64_t)stuckUs && now - c.changedAt >= (int64_t)stuckUs) c.stuck = true;
        } else if (now - c.lastAwayAt >= (int64_t)releaseUs && now - c.hitAt >= (int64_t)c.lockoutMs * 1000) {
          c.st = 0;
          c.stuck = false;
          c.stuckReported = false;
        }
        break;
    }
    return false;
  }

  /** True once per stuck episode, for reporting. */
  bool takeStuck(uint8_t i) {
    if (i >= n || !chs[i].stuck || chs[i].stuckReported) return false;
    chs[i].stuckReported = true;
    return true;
  }

 private:
  Ch chs[SS_SW_MAX];
  uint8_t n = 0;

  bool fire(Ch& c, int64_t now, int64_t& hitTs) {
    c.st = 2;
    c.hitAt = c.pendAt;
    c.lastAwayAt = now;
    hitTs = c.pendAt;
    return true;
  }
};
