#pragma once
// Hub speaker: voice clips and beeps on the ESP32 built-in DAC (GPIO25), see config.h.
// Without SS_SOLO these are no-ops.
#include <stdint.h>

void audioBegin(uint8_t volumePct);
void audioPlay(const uint8_t* toks, uint8_t n, bool interrupt);
bool audioBusy();
void audioVolume(uint8_t pct);
