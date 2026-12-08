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
//     4. the sound is clearly louder than the room's background noise, measured as
//        its typical loudness over the last 3 seconds (so chatter counts as background),
//     5. it holds steady for ~0.2 s (a voice slides through a pitch; a piano holds it),
//     6. once KeyGlow knows how loud your piano is, it isn't far quieter than that.
//   Chords need every note. Notes' overtones overlap (G's 2nd overtone is C's 3rd), so
//   each note is judged only on overtones the other notes don't make. When a note's
//   whole sound hides inside a lower note's overtones (an octave, octave + fifth or two
//   octaves above), KeyGlow checks those shared overtones are clearly louder than the
//   lower note alone makes them. It learns that from your piano each time it hears the
//   lower note played alone; until then it uses careful defaults, and waits rather than
//   moving on early.
//   It knows which note to listen for, so it only has to answer "was it this
//   note?", which is far more reliable than naming any note it hears.

#pragma once
#include <Arduino.h>
#include <math.h>
#include <algorithm>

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
const float CHORD_SHARE   = 0.02;    // the same, for one note of a chord (the others share the sound)
// Chords where one note's sound hides inside another's overtones (octave, octave + fifth,
// 2 octaves): the shared overtones must be this much louder than the lower note alone makes them.
const float HIDDEN_VS_LEARNED = 2.0;                    // compared with the note heard alone earlier
const float HIDDEN_DEFAULT[5] = { 0, 0, 3.5, 0.6, 0.25 }; // if not heard alone yet, by overtone 2, 3, 4
float micSensitivity = 2.0;          // the sound must be this many times the room noise (lower = more sensitive)
// Noisy rooms (people talking):
const int   CONFIRM_FRAMES = 3;      // the note must match in this many frames in a row (~0.2 s): a piano holds
                                     // one steady pitch, a voice slides through it
const int   ROOM_FRAMES    = 48;     // the room's noise level = its typical (25th percentile) loudness over ~3 s,
                                     // so constant chatter counts as background, not as notes
const float PIANO_FRACTION = 0.1;    // once it knows how loud your piano is, ignore sounds 10x quieter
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

// ---------------------------------------------------------------- chords
// Is the h-th overtone of note p also an overtone of another expected note?
static bool micShared(int p, int h, const uint8_t* t, int n) {
  float fh = noteFreq(p) * h;
  for (int j = 0; j < n; j++) {
    if (t[j] == p) continue;
    float fq = noteFreq(t[j]);
    for (int k = 1; k <= 10; k++) if (fabsf(fq * k - fh) < 0.012f * fh) return true;
  }
  return false;
}

// For a lower note q: power of its overtones that are multiples of m (shared with the note
// m times higher) divided by the power of its other overtones.
static float micHiddenRatio(const float* x, int q, int m, float* sharedPower = nullptr) {
  float fq = noteFreq(q), shared = 0, own = 0;
  for (int k = 1; k <= 8; k++) {
    if (fq * k > MIC_RATE * 0.45f) break;
    float P = micPower(x, fq * k);
    if (k % m == 0) shared += P; else own += P;
  }
  if (sharedPower) *sharedPower = shared;
  return shared / (own + 1e-9f);
}

struct MicEvidence { float strength; bool ok; bool hidden; };
const int HIDDEN_WINDOW = 6;         // hidden pairs are judged in the first frames (~0.4 s) after the press,
                                     // the same moment the note's natural balance is learned

struct MicAnalyser {
  float learned[128][5];     // a note's natural overtone balance, learned when heard alone (-1 = not yet)
  MicAnalyser() { for (int p = 0; p < 128; p++) for (int m = 0; m < 5; m++) learned[p][m] = -1; }

  // The learned balance of note q (or a note up to 3 semitones away), or -1
  float learnedRatio(int q, int m) {
    for (int d = 0; d <= 3; d++) {
      if (q - d >= 0 && learned[q - d][m] > 0) return learned[q - d][m];
      if (q + d < 128 && learned[q + d][m] > 0) return learned[q + d][m];
    }
    return -1;
  }

  // How strongly target i is present in frame x, and whether it counts as played
  MicEvidence evidence(const float* x, const MicListen& L, int i, float e) {
    int p = L.target[i];
    if (L.nTarget == 1) {
      NoteFeat f = micFeat(x, p);
      return { f.on, micLooksLike(f, e, false), false };
    }
    // Hidden: p is an octave, octave + fifth or 2 octaves above another expected note q,
    // so p's sound sits inside q's overtones (p = m x q's pitch)
    int q = -1, m = 0;
    for (int j = 0; j < L.nTarget; j++) {
      int d = p - L.target[j];
      int mm = d == 12 ? 2 : d == 19 ? 3 : d == 24 ? 4 : 0;
      if (mm) { q = L.target[j]; m = mm; break; }
    }
    if (q >= 0) {
      float shared;
      float r = micHiddenRatio(x, q, m, &shared);
      float base = learnedRatio(q, m);
      float need = base > 0 ? HIDDEN_VS_LEARNED * base : HIDDEN_DEFAULT[m];
      return { shared, r > need && shared > CHORD_SHARE * e, true };   // strength = loudness, for the fresh-press check
    }
    // Other chords: judge the note only on overtones no other expected note also makes
    const float semi = 1.0594631f, fp = noteFreq(p);
    float on = 0, side = 0, odd = 0, even = 0;
    int used = 0;
    bool anyOdd = false;
    for (int h = 1; h <= 5; h++) {
      if (fp * h > MIC_RATE * 0.45f) break;
      if (micShared(p, h, L.target, L.nTarget)) continue;
      float P = micPower(x, fp * h);
      on += P; used++;
      side += max(micPower(x, fp * h * semi), micPower(x, fp * h / semi));
      if (h % 2) { odd += P; anyOdd = true; } else even += P;
    }
    if (used > 0) {
      // odd overtones present (rules out the octave above), unless none of them are this note's alone
      bool oddOk = !anyOdd || odd > ODD_RATIO * even;
      return { on, on > CHORD_SHARE * e && on > MATCH_RATIO * side && oddOk, false };
    }
    return { 0, false, false };                        // nothing of its own to hear
  }

  float raw[MIC_N], cur[MIC_N], prev[MIC_N];
  float floorE = 0, prevE = 0;
  float roomHist[ROOM_FRAMES]; int roomN = 0, roomI = 0;  // recent frame loudness, for the room's noise level
  float pianoLevel = 0; int pianoNotes = 0;                // how loud your piano's notes are at the mic
  int   okRun[MIC_MAX_TARGETS];                            // frames in a row each note has matched
  bool  havePrev = false;
  uint32_t seenGen = 0xFFFFFFFF;
  bool  scanAll = true;      // also work out "heard" for the page (costs more time)
  int   learnPitch = -1, learnFrames = 0;   // a single note just heard: keep learning it for a few frames
  int   sinceAttack[MIC_MAX_TARGETS];      // frames since each expected note's fresh press
  int   quiet = 0;           // frames to ignore new presses after the notes change

  // Analyse one frame of raw samples against the listening state
  void frame(MicListen& L) {
    float e = micPrepare(raw, cur);
    // The room's noise level: the 25th-percentile loudness of the last ~3 s. In a quiet room
    // that's the silence; at a party it's the chatter, so talking alone doesn't count as loud.
    roomHist[roomI] = e; roomI = (roomI + 1) % ROOM_FRAMES; if (roomN < ROOM_FRAMES) roomN++;
    {
      float tmp[ROOM_FRAMES];
      memcpy(tmp, roomHist, roomN * sizeof(float));
      std::nth_element(tmp, tmp + roomN / 4, tmp + roomN);
      floorE = tmp[roomN / 4];
    }
    float floorUse = max(floorE, 1e-3f);
    bool loud = e > micSensitivity * floorUse;
    if (pianoNotes >= 3 && e < PIANO_FRACTION * pianoLevel) loud = false;   // far quieter than your piano
    L.level = e / floorUse;

    // A single note was just heard: for the next ~0.3 s, learn this piano's natural balance
    // of its overtones (the highest value seen), unless a new key is pressed meanwhile
    if (learnFrames > 0) {
      if (havePrev && e > ATTACK_RATIO * prevE) learnFrames = 0;
      else {
        for (int m = 2; m <= 4; m++) {
          float r = micHiddenRatio(cur, learnPitch, m);
          if (r > learned[learnPitch][m]) learned[learnPitch][m] = r;
        }
        learnFrames--;
      }
    }

    if (L.gen != seenGen) {                            // new notes to wait for
      seenGen = L.gen;
      L.matched = 0;
      for (int i = 0; i < MIC_MAX_TARGETS; i++) { L.attack[i] = false; sinceAttack[i] = 0; okRun[i] = 0; }
      quiet = MIC_N / MIC_HOP;                         // the last press is still inside the next 2 frames
    }
    if (quiet > 0) {                                   // so don't count it again (no one presses twice in 0.13 s)
      quiet--;
      memcpy(prev, cur, sizeof(cur)); havePrev = true; prevE = e; L.frames++;
      return;
    }
    for (int i = 0; i < L.nTarget; i++) {
      if (L.matched & (1 << i)) continue;
      MicEvidence now = evidence(cur, L, i, e);
      float before = havePrev ? evidence(prev, L, i, prevE).strength : 0;
      if (loud && now.strength > ATTACK_RATIO * before) { L.attack[i] = true; sinceAttack[i] = 0; }   // a fresh press
      else if (L.attack[i]) sinceAttack[i]++;
      bool okNow = L.attack[i] && loud && now.ok && (!now.hidden || sinceAttack[i] <= HIDDEN_WINDOW + CONFIRM_FRAMES);
      okRun[i] = okNow ? okRun[i] + 1 : 0;
      // Single notes (and octave-type chord notes) must hold steady for ~0.2 s, so a passing
      // voice can't count. Other chord notes count at once: a voice can't match a whole chord.
      if (okRun[i] >= ((L.nTarget > 1 && !now.hidden) ? 1 : CONFIRM_FRAMES)) {
        L.matched |= (1 << i);
        pianoLevel = pianoNotes ? pianoLevel * 0.8f + e * 0.2f : e;          // learn how loud the piano is
        pianoNotes++;
        if (L.nTarget == 1) { learnPitch = L.target[i]; learnFrames = 5; }   // heard alone: learn it
      }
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
