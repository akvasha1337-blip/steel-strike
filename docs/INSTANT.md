# Instant hub: switch targets, spoken callouts, no phone needed

Firmware env `hub_instant` (one ESP32 DevKit V1). It reads up to 6 switch targets, runs the games
itself and speaks every callout through a speaker. A phone or laptop is optional: scan the QR code
and the app opens on its own.

## The honest part about "no Wi-Fi or Bluetooth"
A phone can only show hits if it gets them from the ESP32 over some link (Wi-Fi, Bluetooth or a
cable). So there are two ways to play:

| | What you need | What you get |
|---|---|---|
| **Standalone** | ESP32 + speaker | Voice callouts, beep, times and scores spoken. Nothing to open or connect. |
| **With a screen** | Scan the QR code once | Phone joins the hub's network automatically, the app opens and connects by itself. All 9 app modes, results, leaderboard. |

When the app is connected, it runs the game. About 6 s after the app is closed, the hub goes back to standalone.

## Wiring
| Part | ESP32 pin | Notes |
|---|---|---|
| Target 1–6 switch | **32, 33, 27, 14, 16 (RX2), 17 (TX2)** | Each switch between its pin and **GND**. Internal pull-ups, no resistors needed. Optional 10 kΩ from pin to 3V3 for runs over ~3 m. |
| Speaker amp input | **25** (DAC) and GND | PAM8403 module (L in + GND), amp powered from **VIN (5 V)** and GND. Speaker on the amp's L+/L−. |
| Start button (optional) | **26** to GND | Same as the BOOT button: press = start/stop, hold 1 s = next mode. Put it at the shooting line if you like (2-core wire is fine). |
| LED strip (optional) | 13 | As before. |

Use a microswitch's **COM + NO** contacts or **COM + NC** contacts, either works: pick the matching setting.

Speaker wire to a speaker at the shooting line (10–15 m) is fine on the amp output side. Keep the ESP32 and amp behind cover.

Parts (approx. CAD, not checked live): PAM8403 module with volume knob ~$8–12 (multi-pack), 3–5 W 4–8 Ω speaker ~$8–15.

## Hit setting ("when does a hit count?")
Set in the app under **Setup → Target sensors** (saved in the hub):

- **Hit = switch closes**: switch open while the plate rests; a hit closes it.
- **Hit = switch opens for a moment**: switch pressed (closed) while the plate rests; a hit releases it briefly.
- **Auto** (default): whatever each switch reads at power-on and at every start is "rest"; any change is a hit.

Debounce: the switch must stay in the hit position for the **minimum pulse** (default 1 ms; 0.2–20 ms) to count. After a hit the target re-arms only once the switch has been back at rest for 50 ms *and* the ignore time (default 150 ms, per target) has passed, so a swinging plate counts once. A switch stuck in the hit position for 3 s is reported and left out of the next game ("Check target 3").

Unused inputs: with "closes" or "auto", leave them unconnected. With "opens", jumper them to GND. Set **Targets in use** (Setup) to the number of plates you have.

## Standalone games
After power-on the hub says "Steel Strike ready. Callout drill. To start, hit target one."

- Shoot target **N** (1–4) to pick mode N; the hub says its name. Shoot the same target again to start.
- Every game: "Standby" → random 1.5–3.5 s → beep → the voice calls targets.

| # | Mode | Callouts | Result |
|---|---|---|---|
| 1 | Callout drill | A random target, after a random pause; 10 calls | Average reaction time, misses |
| 2 | Rapid clear | Every target once, next called on each hit | Total time (+1 s per wrong hit) |
| 3 | Sequence | The whole order is called before the beep; repeated after a wrong hit | Total time (+1 s per wrong hit) |
| 4 | Timed challenge | Calls keep coming for 30 s | Score (wrong hit −1) |

A called target nobody hits for 5 s counts as a miss. Rounds, sequence length, time and volume are in **Setup → Hub speaker & standalone games**.

## In the app
- Every mode now calls each plate the moment it goes live ("All targets", "3", "2 and 5", "No shoot 4"). This can't be switched off. Choose where: this device, the hub speaker, or both (default). If the hub has no speaker, the device always speaks.
- **Connect → Instant-start QR code**: print it and tape it to the hub box.

## Install
Hosted app → Connect → **Install instant hub firmware** (Chrome/Edge on a computer), or flash the
single file `steel-strike-instant-hub-FLASH-AT-0x0.bin` at address 0x0 with esptool-js (from the CI build artifacts).

## Tested / not tested
- Tested on a PC: switch debounce, voice player, all four standalone games (`make -C firmware/test_host`); app callouts in all 9 modes (unit + browser tests); QR code.
- Compiled in CI. **Not tested on real hardware yet**: speaker loudness and clarity, real switch bounce on your plates, the captive-portal pop-up on your phone.
- Voice clips are synthesized (espeak-ng). To use your own recordings, see `firmware/tools/make_voice.py`.
