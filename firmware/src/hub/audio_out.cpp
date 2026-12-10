// Feeds VoicePlayer samples to the ESP32 built-in DAC through I2S DMA, so playback never
// stutters while Wi-Fi or the web server are busy. The task always writes (silence = mid-scale)
// to keep the DAC at a steady level: no click at the start or end of a clip.
#include "audio_out.h"

#include <Arduino.h>

#include "config.h"

#if SS_SOLO
#include <driver/i2s.h>

#include "voice_data.h"
#include "voice_player.h"

static VoicePlayer player;
static VoiceClipRef refs[V_CLIP_COUNT];
static SemaphoreHandle_t mtx = nullptr;
static bool ok = false;

static void audioTask(void*) {
  static uint8_t s[256];
  static uint16_t frames[512];  // stereo frames; the DAC uses the high byte
  for (;;) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    player.render(s, sizeof s);
    xSemaphoreGive(mtx);
    for (size_t i = 0; i < sizeof s; i++) frames[2 * i] = frames[2 * i + 1] = (uint16_t)s[i] << 8;
    size_t written = 0;
    i2s_write(I2S_NUM_0, frames, sizeof frames, &written, portMAX_DELAY);
  }
}

void audioBegin(uint8_t volumePct) {
  static_assert(sizeof(VOICE_CLIPS) / sizeof(VOICE_CLIPS[0]) == V_CLIP_COUNT, "voice_data.h and voice_tokens.h disagree: rerun tools/make_voice.py");
  for (uint8_t i = 0; i < V_CLIP_COUNT; i++) refs[i] = {VOICE_CLIPS[i].data, VOICE_CLIPS[i].len};
  player.begin(refs, V_CLIP_COUNT, VOICE_RATE);
  player.setVolume(volumePct);
  mtx = xSemaphoreCreateMutex();

  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_DAC_BUILT_IN);
  cfg.sample_rate = VoicePlayer::OUT_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_MSB;
  cfg.intr_alloc_flags = 0;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = 256;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;
  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) return;
  i2s_set_pin(I2S_NUM_0, nullptr);            // built-in DAC
  i2s_set_dac_mode(I2S_DAC_CHANNEL_RIGHT_EN);  // GPIO25 only; GPIO26 stays free
  ok = true;
  xTaskCreatePinnedToCore(audioTask, "aud", 3072, nullptr, 5, nullptr, 0);
}

void audioPlay(const uint8_t* toks, uint8_t n, bool interrupt) {
  if (!ok) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  player.play(toks, n, interrupt);
  xSemaphoreGive(mtx);
}

bool audioBusy() {
  if (!ok) return false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  const bool b = player.busy();
  xSemaphoreGive(mtx);
  return b;
}

void audioVolume(uint8_t pct) {
  if (!ok) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  player.setVolume(pct);
  xSemaphoreGive(mtx);
}

#else
void audioBegin(uint8_t) {}
void audioPlay(const uint8_t*, uint8_t, bool) {}
bool audioBusy() { return false; }
void audioVolume(uint8_t) {}
#endif
