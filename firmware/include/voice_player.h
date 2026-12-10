#pragma once
// Turns a queue of voice tokens (clips and synthesized sounds) into 16 kHz unsigned 8-bit samples.
// Pure logic: the hub feeds the samples to the ESP32 DAC (src/hub/audio_out.cpp); the PC unit
// tests (firmware/test/) check it directly. Callers serialise access with their own lock.
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "voice_tokens.h"

struct VoiceClipRef {
  const uint8_t* data;
  uint32_t len;
};

class VoicePlayer {
 public:
  static const uint32_t OUT_RATE = 16000;
  static const uint8_t QMAX = 32;

  /** clips[i] is the clip for token i (i < clipCount), recorded at clipRate Hz. */
  void begin(const VoiceClipRef* c, uint8_t clipCount, uint32_t rate) {
    clips = c;
    nClips = clipCount;
    clipRate = rate;
  }
  void setVolume(uint8_t pct) { vol = pct > 100 ? 100 : pct; }
  uint8_t volume() const { return vol; }

  /** Queue tokens. interrupt = cut whatever is playing and drop the queue first. */
  bool play(const uint8_t* toks, uint8_t n, bool interrupt) {
    if (interrupt) {
      qHead = qTail = 0;
      cur = NONE;
    }
    for (uint8_t i = 0; i < n; i++) {
      const uint8_t next = (qTail + 1) % QMAX;
      if (next == qHead) return false;  // full: drop the rest
      q[qTail] = toks[i];
      qTail = next;
    }
    return true;
  }
  void stop() { play(nullptr, 0, true); }
  bool busy() const { return cur != NONE || qHead != qTail; }

  /** Fill out[0..n) with samples (128 = silence). */
  void render(uint8_t* out, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) out[i] = next();
  }

  /** Length of a token in output samples (for tests and timing). */
  uint32_t lengthOf(uint8_t t) const {
    if (t < nClips) return (uint32_t)((uint64_t)clips[t].len * OUT_RATE / clipRate);
    switch (t) {
      case V_S_BEEP: return OUT_RATE * 400 / 1000;
      case V_S_DING: return OUT_RATE * 180 / 1000;
      case V_S_BUZZ: return OUT_RATE * 450 / 1000;
      case V_S_GAP: return OUT_RATE * 150 / 1000;
      case V_S_END: return OUT_RATE * 520 / 1000;
    }
    return 0;
  }

 private:
  static const uint8_t NONE = 255;
  const VoiceClipRef* clips = nullptr;
  uint8_t nClips = 0;
  uint32_t clipRate = 8000;
  uint8_t vol = 80;
  uint8_t q[QMAX];
  volatile uint8_t qHead = 0, qTail = 0;
  uint8_t cur = NONE;
  uint32_t pos = 0, len = 0;
  float phase = 0;

  bool startNext() {
    while (qHead != qTail) {
      cur = q[qHead];
      qHead = (qHead + 1) % QMAX;
      pos = 0;
      phase = 0;
      len = lengthOf(cur);
      if (len) return true;
    }
    cur = NONE;
    return false;
  }

  // Raw sample in -1..1 for the current token at position pos.
  float sample() {
    const float t = (float)pos / OUT_RATE;
    if (cur < nClips) {
      // linear interpolation from the clip rate up to 16 kHz
      const uint64_t num = (uint64_t)pos * clipRate;
      const uint32_t idx = (uint32_t)(num / OUT_RATE);
      const float frac = (float)(num % OUT_RATE) / OUT_RATE;
      const VoiceClipRef& c = clips[cur];
      const float a = c.data[idx < c.len ? idx : c.len - 1];
      const float b = c.data[idx + 1 < c.len ? idx + 1 : c.len - 1];
      return ((a + (b - a) * frac) - 128.0f) / 128.0f;
    }
    switch (cur) {
      case V_S_BEEP: {  // shot-timer start: 2.4 kHz square, slightly softened
        const float env = edge(t, 0.002f, 0.4f, 0.01f);
        return (sinf(2 * (float)M_PI * 2400 * t) > 0 ? 0.9f : -0.9f) * env;
      }
      case V_S_DING: {  // short steel ring
        const float env = expf(-t * 22.0f) * edge(t, 0.001f, 0.18f, 0.005f);
        return (0.7f * sinf(2 * (float)M_PI * 1180 * t) + 0.3f * sinf(2 * (float)M_PI * 3260 * t)) * env;
      }
      case V_S_BUZZ: {  // wrong target: low rasp
        const float env = edge(t, 0.01f, 0.45f, 0.05f);
        phase += 140.0f / OUT_RATE;
        if (phase >= 1) phase -= 1;
        return (phase * 2 - 1) * 0.8f * env;
      }
      case V_S_END: {  // two falling tones
        if (t < 0.18f) return (sinf(2 * (float)M_PI * 1800 * t) > 0 ? 0.6f : -0.6f) * edge(t, 0.002f, 0.18f, 0.01f);
        if (t < 0.22f) return 0;
        const float u = t - 0.22f;
        return (sinf(2 * (float)M_PI * 1200 * u) > 0 ? 0.6f : -0.6f) * edge(u, 0.002f, 0.3f, 0.02f);
      }
      default:
        return 0;  // gap
    }
  }

  // Linear attack/release envelope so tones never click.
  static float edge(float t, float attack, float dur, float release) {
    if (t < attack) return t / attack;
    if (t > dur - release) return t >= dur ? 0 : (dur - t) / release;
    return 1;
  }

  uint8_t next() {
    if (cur == NONE && !startNext()) return 128;
    float s = sample() * vol / 100.0f;
    if (++pos >= len) cur = NONE;
    int v = (int)lrintf(128 + s * 127);
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
  }
};
