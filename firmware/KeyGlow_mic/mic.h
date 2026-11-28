// mic.h — KeyGlow Mic: hears which piano note was just played.
//
// How it works
//   The microphone (IO36 on the WLED-ESP32 SP805E box) is read 8000 times a second
//   in the background. Every 64 ms the last 128 ms of sound is checked for the notes
//   KeyGlow is waiting for. A note counts as played when:
//     1. its frequency and overtones (2x and 3x) are much louder than the
//        neighbouring semitones' (so D doesn't count as C#),
//     2. it isn't really a C in another octave: C4's overtones include C5's
//        frequency, and C5 sounds like part of C4's overtones,
//     3. it just got louder — a fresh key press, so the fading sound of the
//        previous E can't count as the next E,
//     4. the sound is clearly louder than the room's background noise.
//   It knows which note to listen for, so it only has to answer "was it this
//   note?", which is far more reliable than naming any note it hears.

#pragma once
#include <Arduino.h>
#include <math.h>

// ============================ MIC SETTINGS =================================
#define MIC_PIN    36          // MIC (IO36) on the WLED-ESP32 box
#define MIC_RATE   8000        // samples per second
#define MIC_N      1024        // samples looked at each time (128 ms)
#define MIC_HOP    512         // a new look every 512 samples (64 ms)
const float TUNING_A4     = 440.0;   // change if your piano is tuned differently
const float MATCH_RATIO   = 2.5;     // note vs. neighbouring semitones
const float OCTAVE_RATIO  = 10.0;    // note vs. the octave below's own overtones
const float ODD_RATIO     = 0.1;     // odd overtones vs. even ones (rules out the octave above)
const float ATTACK_RATIO  = 1.5;     // how much louder the note must get to count as a new press
const float MIN_SHARE     = 0.06;    // the note's share of all the sound
float micSensitivity = 4.0;          // the sound must be this many times the room noise (lower = more sensitive)
// ===========================================================================

#define MIC_MAX_TARGETS 8

// ---------------------------------------------------------------- pure maths (no hardware)
static float micWin[MIC_N];          // Hann window
static float micWinSum = 0;

static void micInitWindow() {
  micWinSum = 0;
  for (int i = 0; i < MIC_N; i++) { micWin[i] = 0.5f - 0.5f * cosf(2 * PI * i / (MIC_N - 1)); micWinSum += micWin[i]; }
}

// Power of one frequency in the frame (Goertzel). A sine of amplitude A gives about A*A/2.
static float micPower(const float* x, float f) {
  if (f < 25 || f > MIC_RATE * 0.47f) return 0;
  float k = 2 * cosf(2 * PI * f / MIC_RATE), s1 = 0, s2 = 0;
  for (int i = 0; i < MIC_N; i++) { float s0 = x[i] + k * s1 - s2; s2 = s1; s1 = s0; }
  return 2 * (s1 * s1 + s2 * s2 - k * s1 * s2) / (micWinSum * micWinSum);
}

struct NoteFeat { float on, side, low, odd, even; };

static float noteFreq(int p) { return TUNING_A4 * powf(2, (p - 69) / 12.0f); }

// on:   the note and its overtones           side: the semitones next to them
// low:  what the octave BELOW would add (its 1st, 3rd and 5th overtones, at 0.5, 1.5 and 2.5 x f)
// odd/even: the note's 1st+3rd+5th vs 2nd+4th overtones. If only the even ones are there,
//       the sound is really the octave ABOVE.
static NoteFeat micFeat(const float* x, int p) {
  const float semi = 1.0594631f;
  float f = noteFreq(p);
  NoteFeat r = { 0, 0, 0, 0, 0 };
  float P[6] = { 0 };
  for (int h = 1; h <= 5; h++) P[h] = micPower(x, f * h);
  for (int h = 1; h <= 3; h++) {
    if (f * h > MIC_RATE * 0.45f) break;
    r.on   += P[h];
    r.side += max(micPower(x, f * h * semi), micPower(x, f * h / semi));
  }
  r.low  = micPower(x, f * 0.5f) + micPower(x, f * 1.5f) + micPower(x, f * 2.5f);
  r.odd  = P[1] + P[3] + P[5];
  r.even = P[2] + P[4];
  return r;
}

// chord = true when several notes are expected together: their overtones overlap,
// so the octave-below check is skipped (a C-E-G chord sounds a lot like a low C).
static bool micLooksLike(const NoteFeat& a, float energy, bool chord) {
  if (!(a.on > MIN_SHARE * energy && a.on > MATCH_RATIO * a.side)) return false;
  if (a.odd < ODD_RATIO * a.even) return false;
  if (!chord && a.on < OCTAVE_RATIO * a.low) return false;
  return true;
}

// Prepare a frame: remove the DC offset, apply the window. Returns the frame's energy.
static float micPrepare(const float* raw, float* out) {
  float mean = 0;
  for (int i = 0; i < MIC_N; i++) mean += raw[i];
  mean /= MIC_N;
  float e = 0;
  for (int i = 0; i < MIC_N; i++) { float v = raw[i] - mean; e += v * v; out[i] = v * micWin[i]; }
  return e / MIC_N;
}

// ---------------------------------------------------------------- listening state
// loop() sets the notes to wait for; the analysis marks each one when it's heard.
struct MicListen {
  uint8_t  target[MIC_MAX_TARGETS];
  uint8_t  nTarget = 0;
  uint32_t gen = 0;          // goes up whenever the targets change
  uint8_t  matched = 0;      // bit i = target i heard
  bool     attack[MIC_MAX_TARGETS];
  // for the page and Serial Monitor
  float    level = 0;        // loudness compared with the room (1 = room noise)
  int      heard = -1;       // loudest note it recognises, or -1
  uint32_t frames = 0;
};

struct MicAnalyser {
  float raw[MIC_N], cur[MIC_N], prev[MIC_N];
  float floorE = 0, prevE = 0;
  bool  havePrev = false;
  uint32_t seenGen = 0xFFFFFFFF;
  bool  scanAll = true;      // also work out "heard" for the page (costs more time)
  int   quiet = 0;           // frames to ignore new presses after the notes change

  // Analyse one frame of raw samples against the listening state
  void frame(MicListen& L) {
    float e = micPrepare(raw, cur);
    if (floorE <= 0) floorE = e;
    if (e < floorE) floorE = e;                        // background noise: follow quiet moments down fast,
    else floorE += (e - floorE) * 0.002f;              // and creep up slowly
    float floorUse = max(floorE, 1e-3f);
    bool loud = e > micSensitivity * floorUse;
    L.level = e / floorUse;

    if (L.gen != seenGen) {                            // new notes to wait for
      seenGen = L.gen;
      L.matched = 0;
      for (int i = 0; i < MIC_MAX_TARGETS; i++) L.attack[i] = false;
      quiet = MIC_N / MIC_HOP;                         // the last press is still inside the next 2 frames
    }
    if (quiet > 0) {                                   // so don't count it again (no one presses twice in 0.13 s)
      quiet--;
      memcpy(prev, cur, sizeof(cur)); havePrev = true; prevE = e; L.frames++;
      return;
    }
    for (int i = 0; i < L.nTarget; i++) {
      if (L.matched & (1 << i)) continue;
      NoteFeat now = micFeat(cur, L.target[i]);
      float before = havePrev ? micFeat(prev, L.target[i]).on : 0;
      if (loud && now.on > ATTACK_RATIO * before) L.attack[i] = true;               // a fresh press
      if (L.attack[i] && loud && micLooksLike(now, e, L.nTarget > 1)) L.matched |= (1 << i);
    }

    if (!(L.frames & 1)) L.heard = -1;                 // keep last frame's answer on odd frames
    if (scanAll && loud && !(L.frames & 1)) {          // every other frame, to save time
      float best = 0;
      for (int p = 36; p <= 96; p++) {                 // C2 to C7
        NoteFeat f = micFeat(cur, p);
        if (micLooksLike(f, e, false) && f.on > best) { best = f.on; L.heard = p; }
      }
    } else if (!loud) L.heard = -1;
    memcpy(prev, cur, sizeof(cur));
    havePrev = true;
    prevE = e;
    L.frames++;
  }
};

// ---------------------------------------------------------------- ESP32 hardware
#ifdef ARDUINO
#include "esp_timer.h"

static volatile int16_t  micRing[2048];
static volatile uint32_t micWrite = 0;
static esp_timer_handle_t micTimer;
static MicAnalyser       micA;
MicListen                micL;                        // shared with loop()
static portMUX_TYPE      micMux = portMUX_INITIALIZER_UNLOCKED;

static void micSample(void*) { micRing[micWrite & 2047] = analogRead(MIC_PIN); micWrite++; }

static void micTask(void*) {
  uint32_t last = micWrite;
  for (;;) {
    while (micWrite - last < MIC_HOP) vTaskDelay(2);
    last = micWrite;
    for (int i = 0; i < MIC_N; i++) micA.raw[i] = micRing[(last - MIC_N + i) & 2047];
    MicListen L;
    portENTER_CRITICAL(&micMux); L = micL; portEXIT_CRITICAL(&micMux);
    micA.frame(L);
    portENTER_CRITICAL(&micMux);
    if (L.gen == micL.gen) { micL.matched |= L.matched; memcpy(micL.attack, L.attack, sizeof(L.attack)); }
    micL.level = L.level; micL.heard = L.heard; micL.frames = L.frames;
    portEXIT_CRITICAL(&micMux);
  }
}

void micBegin() {
  micInitWindow();
  pinMode(MIC_PIN, INPUT);
  analogReadResolution(12);
  esp_timer_create_args_t args = {};
  args.callback = micSample;
  args.name = "mic";
  esp_timer_create(&args, &micTimer);
  esp_timer_start_periodic(micTimer, 1000000 / MIC_RATE);
  xTaskCreatePinnedToCore(micTask, "micTask", 6144, nullptr, 1, nullptr, 1);
}

// Wait for these notes (MIDI numbers). n = 0 stops listening.
void micListenFor(const uint8_t* notes, uint8_t n) {
  portENTER_CRITICAL(&micMux);
  micL.nTarget = min<uint8_t>(n, MIC_MAX_TARGETS);
  for (int i = 0; i < micL.nTarget; i++) micL.target[i] = notes[i];
  micL.gen++;
  micL.matched = 0;
  portEXIT_CRITICAL(&micMux);
}

// True once every note being waited for has been heard
bool micAllHeard() {
  portENTER_CRITICAL(&micMux);
  bool all = micL.nTarget > 0 && micL.matched == (uint8_t)((1 << micL.nTarget) - 1);
  portEXIT_CRITICAL(&micMux);
  return all;
}

MicListen micSnapshot() {
  portENTER_CRITICAL(&micMux); MicListen L = micL; portEXIT_CRITICAL(&micMux);
  return L;
}
#endif
