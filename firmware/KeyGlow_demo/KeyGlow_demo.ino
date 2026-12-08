/*
  KeyGlow DEMO — drives BOTH LED strips at once, for showing them side by side:
    DATA1 (IO16): the Amazon 1 m, 60 LEDs/m strip, one LED per key from C2 (like KeyGlow v2)
    DATA2 (IO2):  the Adafruit 0.5 m, 332 LEDs/m strip, calibrated, from C3
  The web page's "LED strip" switch (or Serial 'v') picks Amazon, Adafruit or Both.
  Everything else is the KeyGlow Adafruit prototype below. Other versions are unchanged.

  KeyGlow Adafruit — PROTOTYPE for the Adafruit NeoPixel 332 LED/m silicone bead strip
  (0.5 m, 165 LEDs, exactly 3 octaves from C3), with everything from KeyGlow Mic:
  "Wait for me" with the microphone, the repeated-key blink, and the rest.
  Adds: 4 / 3 / 2 LEDs per key, the piano calibration (NOTE_SHIFTS) and Tune mode
  (Serial Monitor 't'). KeyGlow v2 and KeyGlow Mic themselves are unchanged.

  Based on KeyGlow Mic — prototype with LISTEN mode (separate from KeyGlow v2)

  "Wait for me" ON lights the next key(s), then waits until the microphone hears
  that note played on the piano before moving on. OFF plays at the set tempo. See mic.h for how notes are recognised.
  Everything else works like KeyGlow v2. Serial Monitor: 'd' shows what the mic hears.

  Based on KeyGlow v2 — LED piano teaching attachment (ESP32 + WS2812B + Wi-Fi web app)

  New in v2
    The ESP32 serves a web app. The first time, it makes its own Wi-Fi hotspot:
      1. Join the Wi-Fi network "KeyGlow" (password keyglow123). The page opens
         by itself, or open http://192.168.4.1
      2. Under Wi-Fi, pick your home network and enter its password.
    From then on KeyGlow joins your Wi-Fi, so your phone keeps its internet:
    open http://keyglow.local or the address shown on the setup page.
    From the page you can pick songs, upload MIDI files, change tempo, switch
    AUTO/STEP mode and see the lit keys on an on-screen keyboard.

    Upload MIDI files made for piano: every note of both hands is kept. Several
    keys can be lit at once: green = right hand, orange = left hand, dim blue =
    coming next. The page's Preview button plays the song with real piano samples.

  Still works without the web page
    BOOT button: short press = start / pause / next step (STEP); long press = next song
    Serial Monitor (115200): 0-9 song, p play/pause, s stop, n next, m mode,
                             + / - tempo, l list, c calibrate, h help

  Wiring
    GPIO16 --[330 ohm]--> strip DIN ; shared GND ; 1000 uF across strip 5V/GND

  Libraries: "Adafruit NeoPixel" (Library Manager). WiFi, WebServer and ESPmDNS
  come with the ESP32 board package. Board: "ESP32 Dev Module" (a regular ESP32, not S3).
  Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)" — the piano samples need the room.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>
#include "songs.h"
#include "webpage.h"
#include "piano_samples.h"
#include "mic.h"

// ============================ SETTINGS =====================================
// KeyGlow's own hotspot, used the first time (to set up your Wi-Fi) and whenever
// your Wi-Fi can't be found. Once set up, KeyGlow joins your Wi-Fi instead, so the
// phone keeps its internet. Hold the BOOT button for 5 seconds to forget your Wi-Fi.
const char* HOTSPOT_NAME     = "KeyGlow";
const char* HOTSPOT_PASSWORD = "keyglow123";   // at least 8 characters

#define LED_PIN     2       // DATA2 (IO2): the Adafruit strip's DIN wire
#define BUTTON_PIN  0       // BOOT button
#define BRIGHTNESS  50      // 0-255

// ---- LED strip: use ONE of these blocks ----
// Place the strip so its FIRST LED is at the LEFT EDGE of the LOWEST_NOTE key
// (LOWEST_NOTE must be a white key), then check with Calibrate.
//
// Adafruit NeoPixel 332 LED/m silicone bead, 0.5 m = 165 LEDs: exactly 3 octaves, C3 to C6.
// Put the strip's first LED (the cut end with the wires) at the left edge of C3.
#define NUM_LEDS    165
const float   LEDS_PER_METER = 332.0;
const uint8_t LOWEST_NOTE    = 48;             // 48 = C3
// Full piano, all 88 keys (A0-C8), about 1.23 m. At 332 LEDs/m that is about 410 LEDs.
// #define NUM_LEDS    410
// const float   LEDS_PER_METER = 332.0;
// const uint8_t LOWEST_NOTE    = 21;         // 21 = A0, the lowest piano key

float         LED_OFFSET     = 0.0;            // shift all lights by this many LEDs (can be 0.5 etc.)
                                               // Serial Monitor [ and ] move it live by 1 LED, to calibrate

// How many LEDs light for each kind of key (0 = light every LED behind the key)
const uint8_t LEDS_WHITE_EDGE   = 4;           // C, E, F, B: a black key on one side only
const uint8_t LEDS_WHITE_MIDDLE = 3;           // D, G, A: squeezed between two black keys
const uint8_t LEDS_BLACK        = 2;           // black keys

// Fine-tuning: move lights by whole LEDs (+ = right, - = left).
// 1. For a note name in EVERY octave (all C's, all D's, ...):
//                         C   C#  D   D#  E   F   F#  G   G#  A   A#  B
int8_t NOTE_SHIFTS[12] = { -2, -1, -1, -1, 0,  -1, -1, -1, -1, -1, 0,  -1 };   // calibrated on the piano
// 2. For one single key, on top of that. MIDI numbers: C3 = 48, C4 (middle C) = 60, C5 = 72.
//    Example: { 67, +1 },   // G4
struct KeyShift { uint8_t note; int8_t leds; };
const KeyShift KEY_SHIFTS[] = {
  { 0, 0 },     // (none yet)
};
// Live, in the Serial Monitor (press Enter after each):
//   G +1    move every G one LED right        C# -1   every C# one LED left
//   G4 +1   move only G4                      k       print the settings to paste here
const bool    REVERSE_STRIP  = false;          // true if the strip's input end is at the right

// Piano key sizes. Each key lights the LEDs behind the part of it you can see at the
// back of the keyboard: white keys between their black neighbours, black keys where
// they really sit (a little off-centre, as on a real piano).
const float WHITE_KEY_MM = 165.0 / 7;          // a standard octave is 165 mm wide
const float BLACK_KEY_MM = 9.5;                // width of a black key (measured: a little under 1 cm)
const float KEY_GAP_MM   = 1.5;                // dark gap between neighbouring keys' lights

const float   GAP_FRACTION   = 0.15;           // keys go dark for the last 15% before they're played again
const uint8_t COUNT_IN_BEATS = 4;
const uint16_t REPEAT_BLINK_MS = 200;          // Wait for me: a repeated key goes dark this long after it's heard

#define MAX_STEPS 2500                          // longest song the ESP32 will accept
#define MAX_POLY  8                             // most keys lit at the same time
// ===========================================================================

// ---- DEMO: a second strip, the Amazon 1 m, 60 LEDs/m strip on DATA1 (IO16) ----
#define AMAZON_PIN   16
#define AMAZON_LEDS  60
const float   AMAZON_PER_METER = 60.0;
const uint8_t AMAZON_LOWEST    = 36;            // its first LED sits at the left edge of C2
uint8_t stripMode = 2;                          // 0 = Amazon only, 1 = Adafruit only, 2 = both
const char* STRIP_NAMES[] = { "amazon", "adafruit", "both" };

// Both strips behave as one: clear / fill / show reach both; a strip that's switched off stays dark
struct DualStrip {
  Adafruit_NeoPixel ada{ NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800 };        // Adafruit, DATA2
  Adafruit_NeoPixel amz{ AMAZON_LEDS, AMAZON_PIN, NEO_GRB + NEO_KHZ800 };  // Amazon, DATA1
  void begin()                       { ada.begin(); amz.begin(); }
  void setBrightness(uint8_t b)      { ada.setBrightness(b); amz.setBrightness(b); }
  void clear()                       { ada.clear(); amz.clear(); }
  void fill(uint32_t c)              { ada.fill(c); amz.fill(c); }
  void setPixelColor(int i, uint32_t c) {        // a raw LED number: the same LED on both strips
    if (i >= 0 && i < NUM_LEDS) ada.setPixelColor(i, c);
    if (i >= 0 && i < AMAZON_LEDS) amz.setPixelColor(i, c);
  }
  void show() {
    if (stripMode == 0) ada.clear();
    if (stripMode == 1) amz.clear();
    ada.show(); amz.show();
  }
};
DualStrip strip;
int16_t amazonLed[128];                         // the Amazon strip's LED for each key, -1 = none
WebServer server(80);
DNSServer dns;            // makes phones open the setup page when they join the hotspot
Preferences prefs;        // remembers your Wi-Fi in the ESP32's flash

const uint32_t COLOR_PLAY  = Adafruit_NeoPixel::Color(0, 255, 40);    // play this key (both hands)
const uint32_t COLOR_NEXT  = Adafruit_NeoPixel::Color(0, 0, 60);      // coming up next
const uint32_t COLOR_C     = Adafruit_NeoPixel::Color(255, 0, 0);
const uint32_t COLOR_MIDC  = Adafruit_NeoPixel::Color(255, 255, 255);

// A song is a list of steps. Each step lasts `ms` (at 100% tempo) and lights up
// to MAX_POLY keys. Each key value packs:
//   bits 0-6  MIDI pitch
//   bit 7     HELD: already pressed in an earlier step, keep holding it
//   bit 8     LEFT: played with the left hand
const uint16_t HELD = 128, LEFT = 256;
struct Step { uint16_t ms; uint8_t n; uint16_t keys[MAX_POLY]; };

Step*    steps = nullptr;      // MAX_STEPS steps, reserved in setup() from the general memory
                               // (about 50 KB: too big for the ESP32's fixed space for variables)
uint16_t stepCount = 0;
char     songName[41] = "";
uint16_t songBpm = 100;
int      songIdx = 0;          // index into SONGS[], or -1 for an uploaded song
uint8_t  songLo = 60, songHi = 72;
uint16_t songVer = 0;          // goes up each time a song is loaded, so the page knows to fetch it

enum State { IDLE, COUNT_IN, PLAYING, PAUSED, CALIBRATE };
const char* STATE_NAMES[] = { "idle", "countin", "playing", "paused", "calibrate" };
State state = IDLE;

bool          showNext      = true;      // dim blue preview of the next key(s)
// Tune mode (Serial Monitor 't'): shows one key at a time to line the LEDs up with the keys
bool          tuneMode      = false;
int           tuneKey       = 60;        // the key being tuned (60 = middle C)
int           tuneLed       = -1;        // a single LED to show in white, or -1
bool          stepMode      = false;     // STEP and LISTEN both wait at each step
bool          listenMode    = false;     // LISTEN: the microphone moves on, not a button
bool          micDebug      = false;     // Serial Monitor 'd': print what the mic hears
uint16_t      stepIdx       = 0;
unsigned long stepStartMs   = 0;
unsigned long pausedElapsed = 0;
float         tempoScale    = 1.0;

// ---------------------------------------------------------------- helpers
unsigned long stepMs(uint16_t i) { return (unsigned long)(steps[i].ms / tempoScale); }
unsigned long beatMs()           { return (unsigned long)(60000.0 / (songBpm * tempoScale)); }
uint8_t pitchOf(uint16_t k)      { return k & 127; }

// ---- which LEDs belong to which key
bool isBlackKey(uint8_t p) { uint8_t n = p % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }

// Black keys split C-E into 5 equal parts and F-B into 7, so they sit off-centre
float blackCentreMM(uint8_t p) {
  const float ce = 3 * WHITE_KEY_MM / 5, fb = 4 * WHITE_KEY_MM / 7;
  switch (p % 12) {
    case 1:  return 1.5 * ce;                       // C#
    case 3:  return 3.5 * ce;                       // D#
    case 6:  return 3 * WHITE_KEY_MM + 1.5 * fb;    // F#
    case 8:  return 3 * WHITE_KEY_MM + 3.5 * fb;    // G#
    default: return 3 * WHITE_KEY_MM + 5.5 * fb;    // A#
  }
}

// Left edge of white key p, in mm from the left edge of the lowest C (MIDI 0)
float whiteLeftMM(uint8_t p) {
  static const uint8_t WHITE_INDEX[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
  return (p / 12) * 7 * WHITE_KEY_MM + WHITE_INDEX[p % 12] * WHITE_KEY_MM;
}

// The part of key p that is lit, in mm from the left edge of the lowest C (MIDI 0)
void keySpanMM(uint8_t p, float& a, float& b) {
  if (isBlackKey(p)) {
    float c = (p / 12) * 7 * WHITE_KEY_MM + blackCentreMM(p);
    a = c - BLACK_KEY_MM / 2; b = c + BLACK_KEY_MM / 2;
  } else {
    a = whiteLeftMM(p); b = a + WHITE_KEY_MM;
    float l, r;
    if (p > 21  && isBlackKey(p - 1)) { keySpanMM(p - 1, l, r); a = max(a, r); }   // trim off black neighbours
    if (p < 108 && isBlackKey(p + 1)) { keySpanMM(p + 1, l, r); b = min(b, l); }
  }
  a += KEY_GAP_MM / 2; b -= KEY_GAP_MM / 2;
}

int16_t keyFirst[128], keyLast[128];            // LED range of each key, -1 = not on the strip
int8_t  keyShift[128];                          // per-key fine-tuning, from KEY_SHIFTS and the Serial Monitor
bool    keyShiftLoaded = false;

void computeKeyLeds() {
  const float origin = whiteLeftMM(LOWEST_NOTE);  // the strip's first LED starts here
  const float pitch = 1000.0 / LEDS_PER_METER;   // mm between LEDs; LED i's centre is at (i + 0.5 - LED_OFFSET) * pitch
  for (int p = 0; p < 128; p++) {
    keyFirst[p] = keyLast[p] = -1;
    if (p < 21 || p > 108) continue;              // not a piano key
    float a, b;
    keySpanMM(p, a, b);
    a -= origin; b -= origin;
    int first = (int)ceilf(a / pitch - 0.5 + LED_OFFSET);
    int last  = (int)floorf(b / pitch - 0.5 + LED_OFFSET);
    if (first > last) first = last = (int)lroundf((a + b) / 2 / pitch - 0.5 + LED_OFFSET);   // sparse strip: nearest LED
    // A set number of LEDs, centred on the lit part of the key
    uint8_t n = p % 12;
    uint8_t want = isBlackKey(p) ? LEDS_BLACK
                 : (n == 2 || n == 7 || n == 9) ? LEDS_WHITE_MIDDLE : LEDS_WHITE_EDGE;
    if (want > 0) {
      float centre = (a + b) / 2 / pitch - 0.5 + LED_OFFSET;   // in LED positions
      first = (int)lroundf(centre - (want - 1) / 2.0f);
      last  = first + want - 1;
    }
    if (!keyShiftLoaded) {
      memset(keyShift, 0, sizeof(keyShift));
      for (const KeyShift& k : KEY_SHIFTS) keyShift[k.note] = k.leds;
      keyShiftLoaded = true;
    }
    int shift = NOTE_SHIFTS[p % 12] + keyShift[p];  // fine-tuning: every octave, then this key
    first += shift; last += shift;
    if (last < 0 || first >= NUM_LEDS) continue;
    first = max(first, 0); last = min(last, NUM_LEDS - 1);
    keyFirst[p] = first; keyLast[p] = last;
  }
  // Safety after fine-tuning: neighbouring keys never share an LED (the higher key gives it up)
  int prevLast = -1;
  for (int p = 21; p <= 108; p++) {
    if (keyFirst[p] < 0) continue;
    if (keyFirst[p] <= prevLast) {
      keyFirst[p] = prevLast + 1;
      if (keyFirst[p] > keyLast[p] || keyFirst[p] >= NUM_LEDS) { keyFirst[p] = keyLast[p] = -1; continue; }
    }
    prevLast = keyLast[p];
  }
  if (REVERSE_STRIP)
    for (int p = 21; p <= 108; p++)
      if (keyFirst[p] >= 0) { int f = NUM_LEDS - 1 - keyLast[p]; keyLast[p] = NUM_LEDS - 1 - keyFirst[p]; keyFirst[p] = f; }
}

bool onStrip(uint8_t pitch) { return pitch < 128 && keyFirst[pitch] >= 0; }

// DEMO: the Amazon strip gets one LED per key, the one nearest the key's centre (like KeyGlow v2)
void computeAmazonLeds() {
  const float origin = whiteLeftMM(AMAZON_LOWEST), pitch = 1000.0 / AMAZON_PER_METER;
  for (int p = 0; p < 128; p++) {
    amazonLed[p] = -1;
    if (p < 21 || p > 108) continue;
    float a, b;
    keySpanMM(p, a, b);
    int i = (int)lroundf(((a + b) / 2 - origin) / pitch - 0.5);
    if (i >= 0 && i < AMAZON_LEDS) amazonLed[p] = i;
  }
}

void lightNote(uint8_t pitch, uint32_t color) {
  if (pitch < 128 && amazonLed[pitch] >= 0) strip.amz.setPixelColor(amazonLed[pitch], color);
  if (!onStrip(pitch)) return;
  for (int i = keyFirst[pitch]; i <= keyLast[pitch]; i++) strip.ada.setPixelColor(i, color);
}

// A step "needs playing" if it strikes at least one new key
bool strikes(uint16_t i) {
  for (uint8_t k = 0; k < steps[i].n; k++) if (!(steps[i].keys[k] & HELD)) return true;
  return false;
}
int nextPlayable(uint16_t from) {
  for (uint16_t i = from; i < stepCount; i++) if (strikes(i)) return i;
  return -1;
}
// Is this pitch still held down in the step after `i`?
bool heldIntoNext(uint16_t i, uint8_t pitch) {
  if (i + 1 >= stepCount) return false;
  const Step& s = steps[i + 1];
  for (uint8_t k = 0; k < s.n; k++)
    if ((s.keys[k] & HELD) && pitchOf(s.keys[k]) == pitch) return true;
  return false;
}

// Keys on either strip (the Amazon strip reaches further: C2 to C7)
int lowestCovered()  { for (int p = 1; p < 128; p++)  if (onStrip(p) || amazonLed[p] >= 0) return p; return 0; }
int highestCovered() { for (int p = 108; p > 0; p--)  if (onStrip(p) || amazonLed[p] >= 0) return p; return 0; }   // 108 = C8

void flashLeds(uint8_t count, uint32_t color, uint16_t ms) {
  strip.clear();
  for (uint8_t i = 0; i < count && i < NUM_LEDS; i++) strip.setPixelColor(i, color);
  strip.show();
  delay(ms);
  strip.clear();
  strip.show();
}

void computeRange() {
  songLo = 127; songHi = 0;
  for (uint16_t i = 0; i < stepCount; i++)
    for (uint8_t k = 0; k < steps[i].n; k++) {
      uint8_t p = pitchOf(steps[i].keys[k]);
      if (p < songLo) songLo = p;
      if (p > songHi) songHi = p;
    }
  if (songLo > songHi) { songLo = 60; songHi = 72; }
}

void checkRange() {
  uint16_t outside = 0;
  for (uint16_t i = 0; i < stepCount; i++)
    for (uint8_t k = 0; k < steps[i].n; k++)
      if (!(steps[i].keys[k] & HELD) && !onStrip(pitchOf(steps[i].keys[k]))) outside++;
  if (outside)
    Serial.printf("  Warning: %u notes are outside the LED strip and won't light\n", outside);
}

// ---------------------------------------------------------------- song control
void stopSong() { state = IDLE; stepIdx = 0; }

void loadBuiltin(uint8_t i) {
  const Song& s = SONGS[i];
  unsigned long sixteenth = 15000UL / s.bpm;
  stepCount = min<uint16_t>(s.count, MAX_STEPS);
  for (uint16_t k = 0; k < stepCount; k++) {
    steps[k].ms = s.notes[k].len * sixteenth;
    steps[k].n = s.notes[k].pitch == REST ? 0 : 1;
    steps[k].keys[0] = s.notes[k].pitch;          // built-in songs: right hand only
  }
  strlcpy(songName, s.name, sizeof(songName));
  songBpm = s.bpm;
  songIdx = i;
  songVer++;
  computeRange();
}

void selectSong(int i) {
  if (i < 0 || i >= NUM_SONGS) { Serial.println("No song with that number."); return; }
  stopSong();
  loadBuiltin(i);
  Serial.printf("Selected %d: %s\n", i, songName);
  checkRange();
  flashLeds(i + 1, COLOR_NEXT, 600);   // song number as a row of LEDs
}

// Upload format (plain text, one step per line):
//   name
//   bpm
//   ms key key key ...        (no keys = rest)
// Reads the step lines starting at p. With out == nullptr it only checks them
// and counts; then it is run again to fill the real song, so a bad upload never
// overwrites the song that is loaded, and no second copy is needed in memory.
bool parseSteps(const char* p, Step* out, uint16_t& count, String& err) {
  count = 0;
  while (*p) {
    const char* eol = strchr(p, '\n');
    if (!eol) eol = p + strlen(p);
    char* q;
    long ms = strtol(p, &q, 10);
    if (q == p || q > eol) { p = *eol ? eol + 1 : eol; continue; }   // blank line
    if (ms <= 0 || ms > 65535) { err = "Bad step length"; return false; }
    if (count >= MAX_STEPS) { err = "Too many steps (max " + String(MAX_STEPS) + ")"; return false; }
    uint8_t n = 0;
    while (true) {
      char* r;
      long v = strtol(q, &r, 10);
      if (r == q || r > eol) break;                // end of this line
      if (v < 1 || v > 511 || pitchOf(v) == 0) { err = "Bad key value"; return false; }
      if (out && n < MAX_POLY) out[count].keys[n] = v;
      if (n < MAX_POLY) n++;
      q = r;
    }
    if (out) { out[count].ms = ms; out[count].n = n; }
    count++;
    p = *eol ? eol + 1 : eol;
  }
  if (count == 0) { err = "No notes in upload"; return false; }
  return true;
}

bool loadUploaded(const String& body, String& err) {
  const char* s  = body.c_str();
  const char* nl = strchr(s, '\n');
  if (!nl) { err = "Missing song name"; return false; }

  char name[sizeof(songName)];
  size_t n = min((size_t)(nl - s), sizeof(name) - 1);
  for (size_t k = 0; k < n; k++) {
    char c = s[k];
    name[k] = (c < 32 || c > 126 || c == '"' || c == '\\') ? ' ' : c;  // keep JSON-safe
  }
  name[n] = 0;

  char* p;
  long bpm = strtol(nl + 1, &p, 10);
  if (bpm < 20 || bpm > 400) bpm = 100;

  uint16_t count;
  if (!parseSteps(p, nullptr, count, err)) return false;   // check first
  stopSong();
  parseSteps(p, steps, count, err);                        // then load
  stepCount = count;
  strlcpy(songName, name, sizeof(songName));
  songBpm = bpm;
  songIdx = -1;
  songVer++;
  computeRange();
  Serial.printf("Uploaded \"%s\": %u steps, %ld bpm\n", songName, count, bpm);
  checkRange();
  return true;
}

void startSong() {
  if (stepCount == 0) return;
  stepIdx = 0;
  stepStartMs = millis();
  if (stepMode) {
    int first = nextPlayable(0);
    if (first < 0) return;
    stepIdx = first;
    state = PLAYING;
  } else {
    state = COUNT_IN;
  }
  Serial.printf("Playing \"%s\" — %s mode, tempo %d%%\n",
                songName, stepMode ? "STEP" : "AUTO", (int)lroundf(tempoScale * 100));
}

void finishSong() {
  Serial.println("Song complete — well done!");
  for (int k = 0; k < 3; k++) {
    strip.fill(COLOR_PLAY); strip.show(); delay(150);
    strip.clear();           strip.show(); delay(150);
  }
  stopSong();
}

void advance() {
  stepIdx++;
  if (stepMode) {
    int n = nextPlayable(stepIdx);
    if (n < 0) { finishSong(); return; }
    stepIdx = n;
  } else if (stepIdx >= stepCount) {
    finishSong();
  }
}

// Keys to switch off briefly because the next step plays them again (Wait for me)
uint8_t repeatKeys[MAX_POLY], repeatN = 0;
unsigned long repeatBlinkAt = 0;

void nextStep() {
  if (state != PLAYING && state != PAUSED) return;
  uint8_t before[MAX_POLY], nb = 0;               // keys played in the step we're leaving
  for (uint8_t k = 0; k < steps[stepIdx].n; k++)
    if (!(steps[stepIdx].keys[k] & HELD)) before[nb++] = pitchOf(steps[stepIdx].keys[k]);
  stepStartMs = millis();
  pausedElapsed = 0;
  advance();
  // If the new step asks for the same key again, blink it off for a moment so it
  // doesn't just stay on: then it's clear a new press is needed.
  repeatN = 0;
  if (listenMode && state == PLAYING)
    for (uint8_t k = 0; k < steps[stepIdx].n; k++) {
      uint16_t key = steps[stepIdx].keys[k];
      if (key & HELD) continue;
      for (uint8_t b = 0; b < nb; b++)
        if (before[b] == pitchOf(key)) { repeatKeys[repeatN++] = pitchOf(key); break; }
    }
  repeatBlinkAt = millis();
}

void togglePause() {
  unsigned long now = millis();
  if (state == PLAYING)     { pausedElapsed = now - stepStartMs; state = PAUSED; }
  else if (state == PAUSED) { stepStartMs = now - pausedElapsed; state = PLAYING; }
  else if (state == IDLE || state == CALIBRATE) { startSong(); }
}

void setMode(bool step) {
  if (step == stepMode) return;
  stepMode = step;
  showNext = !step;          // preview on when KeyGlow plays by itself, off when it waits for you
  if (state == COUNT_IN && step) {
    int f = nextPlayable(0);
    stepIdx = f < 0 ? 0 : f;
    state = PLAYING;
  } else if (state == PLAYING || state == PAUSED) {
    if (step) {                              // STEP has no pause: show the current step
      int n = nextPlayable(stepIdx);
      if (n < 0) { stopSong(); return; }
      stepIdx = n;
      state = PLAYING;
    } else {                                 // AUTO: restart the timer on this step
      stepStartMs = millis();
      pausedElapsed = 0;
    }
  }
  Serial.printf("Mode: %s\n", stepMode ? "STEP" : "AUTO");
}

const char* modeName() { return listenMode ? "listen" : "auto"; }

// "Wait for me": on = "listen" (wait until the mic hears the key), off = "auto" (play at tempo)
void setModeByName(const String& v) {
  listenMode = (v == "listen" || v == "on");
  setMode(listenMode);
  Serial.printf("Wait for me: %s\n", listenMode ? "ON" : "OFF");
}

void setTempo(float scale) {
  unsigned long now = millis();
  bool timing = (state == PLAYING && !stepMode);
  float progress = timing ? (float)(now - stepStartMs) / stepMs(stepIdx) : 0;
  tempoScale = constrain(scale, 0.3f, 2.0f);
  if (timing) stepStartMs = now - (unsigned long)(progress * stepMs(stepIdx));
  Serial.printf("Tempo %d%%\n", (int)lroundf(tempoScale * 100));
}

void startCalibrate() {
  stopSong();
  state = CALIBRATE;
  Serial.println("Calibration: every C is red, middle C is white. Adjust LED_OFFSET until they sit over the C keys.");
}

// ---------------------------------------------------------------- timing + drawing
void update() {
  unsigned long now = millis();
  if (state == COUNT_IN && now - stepStartMs >= COUNT_IN_BEATS * beatMs()) {
    state = PLAYING;
    stepStartMs = now;
  }
  if (state == PLAYING && !stepMode) {
    unsigned long d = stepMs(stepIdx);
    if (now - stepStartMs >= d) {
      stepStartMs += d;
      advance();
    }
  }
}

void lightStep(uint16_t i, bool inGap) {
  const Step& s = steps[i];
  for (uint8_t k = 0; k < s.n; k++) {
    uint8_t p = pitchOf(s.keys[k]);
    if (inGap && !heldIntoNext(i, p)) continue;   // about to be released: go dark so a repeat is visible
    lightNote(p, COLOR_PLAY);
  }
}

void lightNext(int i) {
  if (i < 0) return;
  const Step& s = steps[i];
  for (uint8_t k = 0; k < s.n; k++)
    if (!(s.keys[k] & HELD)) lightNote(pitchOf(s.keys[k]), COLOR_NEXT);
}

void tunePrint();

void render() {
  if (tuneMode) {                               // Tune mode: this key in green, its neighbours dim blue
    strip.clear();
    for (int p = tuneKey - 1; p >= 21; p--) if (onStrip(p)) { lightNote(p, COLOR_NEXT); break; }
    for (int p = tuneKey + 1; p <= 108; p++) if (onStrip(p)) { lightNote(p, COLOR_NEXT); break; }
    lightNote(tuneKey, COLOR_PLAY);
    if (tuneLed >= 0) strip.ada.setPixelColor(tuneLed, Adafruit_NeoPixel::Color(255, 255, 255));
    strip.show();
    return;
  }
  strip.clear();
  unsigned long now = millis();

  if (state == CALIBRATE) {
    for (uint8_t p = LOWEST_NOTE; p < 128; p++)
      if (p % 12 == 0) lightNote(p, p == 60 ? COLOR_MIDC : COLOR_C);
  } else if (state == COUNT_IN) {
    unsigned long beat = beatMs();
    int first = nextPlayable(0);
    if (first >= 0 && (now - stepStartMs) % beat < beat / 2) lightStep(first, false);
  } else if (state == PLAYING || state == PAUSED) {
    if (showNext) lightNext(nextPlayable(stepIdx + 1));   // drawn first, so current keys win
    bool inGap = state == PLAYING && !stepMode &&
                 (now - stepStartMs) >= stepMs(stepIdx) * (1.0 - GAP_FRACTION);
    lightStep(stepIdx, inGap);
    if (listenMode && now - repeatBlinkAt < REPEAT_BLINK_MS)       // repeated key: a short dark blink
      for (uint8_t k = 0; k < repeatN; k++) lightNote(repeatKeys[k], 0);
  }
  strip.show();
}

// ---------------------------------------------------------------- web server
// Writes a JSON array of key values, e.g. [64,304]
void keysJson(String& j, int i, bool onlyStruck) {
  j += "[";
  if (i >= 0) {
    bool first = true;
    for (uint8_t k = 0; k < steps[i].n; k++) {
      if (onlyStruck && (steps[i].keys[k] & HELD)) continue;
      if (!first) j += ",";
      j += String(steps[i].keys[k]);
      first = false;
    }
  }
  j += "]";
}

void sendStatus() {
  int cur = -1, nxt = -1;
  if (state == PLAYING || state == PAUSED) { cur = stepIdx; nxt = nextPlayable(stepIdx + 1); }
  else if (state == COUNT_IN)              { nxt = nextPlayable(0); }
  String j;
  j.reserve(300);
  j += "{\"state\":\""; j += STATE_NAMES[state];
  j += "\",\"mode\":\""; j += modeName();
  j += "\",\"shownext\":"; j += showNext ? "true" : "false";
  j += ",\"strip\":"; j += String(stripMode);
  j += ",\"tempo\":"; j += String((int)lroundf(tempoScale * 100));
  j += ",\"song\":"; j += String(songIdx);
  j += ",\"name\":\""; j += songName;
  j += "\",\"index\":"; j += String(stepIdx);
  j += ",\"count\":"; j += String(stepCount);
  j += ",\"cur\":"; keysJson(j, cur, false);
  j += ",\"next\":"; keysJson(j, nxt, true);
  j += ",\"lo\":"; j += String(songLo);
  j += ",\"hi\":"; j += String(songHi);
  // For the page's sound: how far into the current step (or count-in) we are, in ms
  unsigned long el = 0;
  if (state == PLAYING && !stepMode) el = millis() - stepStartMs;
  else if (state == PAUSED)          el = pausedElapsed;
  else if (state == COUNT_IN)        el = millis() - stepStartMs;
  j += ",\"el\":"; j += String(el);
  j += ",\"bpm\":"; j += String(songBpm);
  j += ",\"beats\":"; j += String(COUNT_IN_BEATS);
  j += ",\"ver\":"; j += String(songVer);
  MicListen m = micSnapshot();               // what the microphone is doing
  j += ",\"mic\":{\"lvl\":"; j += String(m.level, 1);
  j += ",\"heard\":"; j += String(m.heard);
  j += ",\"sens\":"; j += String(micSensitivity, 1);
  j += ",\"want\":[";
  for (int i = 0; i < m.nTarget; i++) { if (i) j += ","; j += String(m.target[i]); }
  j += "],\"got\":"; j += String(m.matched);
  j += "}}";
  server.send(200, "application/json", j);
}

void handleInfo() {
  String j = "{\"low\":" + String(lowestCovered()) + ",\"high\":" + String(highestCovered()) +
             ",\"maxSteps\":" + String(MAX_STEPS) + ",\"maxPoly\":" + String(MAX_POLY) + ",\"songs\":[";
  for (uint8_t i = 0; i < NUM_SONGS; i++) {
    if (i) j += ",";
    j += "\"" + String(SONGS[i].name) + "\"";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void handleCmd() {
  String c = server.arg("c");
  String v = server.arg("v");
  if      (c == "play")      togglePause();
  else if (c == "stop")      stopSong();
  else if (c == "next")      nextStep();
  else if (c == "mode")      setModeByName(v);
  else if (c == "micsens")   micSensitivity = constrain(v.toFloat(), 1.5f, 20.0f);
  else if (c == "tempo")     setTempo(v.toInt() / 100.0);
  else if (c == "select")    selectSong(v.toInt());
  else if (c == "calibrate") startCalibrate();
  else if (c == "shownext")  showNext = (v == "1" || v == "on");
  else if (c == "strip")     { stripMode = constrain((int)v.toInt(), 0, 2); Serial.printf("LED strip: %s\n", STRIP_NAMES[stripMode]); }
  else { server.send(400, "text/plain", "Unknown command"); return; }
  sendStatus();
}

void handleUpload() {
  String err;
  if (!loadUploaded(server.arg("plain"), err)) {
    server.send(400, "text/plain", err);
    return;
  }
  sendStatus();
}

// The loaded song in the upload format, so the page can play it in time with the LEDs
void handleSong() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain", "");
  String chunk = String(songName) + "\n" + String(songBpm) + "\n";
  for (uint16_t i = 0; i < stepCount; i++) {
    chunk += String(steps[i].ms);
    for (uint8_t k = 0; k < steps[i].n; k++) { chunk += ' '; chunk += String(steps[i].keys[k]); }
    chunk += '\n';
    if (chunk.length() > 1000) { server.sendContent(chunk); chunk = ""; }
  }
  if (chunk.length()) server.sendContent(chunk);
  server.sendContent("");                       // end of the chunked reply
}

// Piano samples for the page's Preview button, e.g. /piano?n=Ds4
void handlePiano() {
  String n = server.arg("n");
  for (uint8_t i = 0; i < NUM_PIANO_SAMPLES; i++) {
    if (n != PIANO_SAMPLES[i].name) continue;
    server.sendHeader("Cache-Control", "max-age=31536000");
    server.setContentLength(PIANO_SAMPLES[i].len);
    server.send(200, "audio/mpeg", "");
    server.sendContent((const char*)PIANO_SAMPLES[i].data, PIANO_SAMPLES[i].len);
    return;
  }
  server.send(404, "text/plain", "No such sample");
}

// ---------------------------------------------------------------- Wi-Fi
String homeSsid, homePass;              // the Wi-Fi saved in flash
bool   hotspotOn = false;
enum JoinState { JOIN_IDLE, JOIN_TRYING, JOIN_OK, JOIN_FAILED };
const char* JOIN_NAMES[] = { "idle", "trying", "ok", "failed" };
JoinState joinState = JOIN_IDLE;
String   joinSsid, joinPass;
unsigned long joinStart = 0, hotspotEmptySince = 0, hotspotOffAt = 0;

void restartMdns() { MDNS.end(); MDNS.begin("keyglow"); MDNS.addService("http", "tcp", 80); }

void startHotspot() {
  WiFi.mode(WIFI_AP_STA);                         // STA side is needed to scan for networks
  WiFi.softAP(HOTSPOT_NAME, HOTSPOT_PASSWORD);
  dns.start(53, "*", WiFi.softAPIP());
  hotspotOn = true;
  Serial.printf("Hotspot \"%s\" on — join it and open http://%s\n", HOTSPOT_NAME,
                WiFi.softAPIP().toString().c_str());
}

void stopHotspot() {
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  hotspotOn = false;
  hotspotOffAt = 0;
  restartMdns();
  Serial.printf("Hotspot off. KeyGlow is on \"%s\": open http://keyglow.local or http://%s\n",
                homeSsid.c_str(), WiFi.localIP().toString().c_str());
}

void setupWifi() {
  WiFi.persistent(false);                         // we keep the Wi-Fi details ourselves
  WiFi.setHostname("keyglow");
  prefs.begin("keyglow", false);
  homeSsid = prefs.getString("ssid", "");
  homePass = prefs.getString("pass", "");
  if (homeSsid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(homeSsid.c_str(), homePass.c_str());
    Serial.printf("Joining Wi-Fi \"%s\"", homeSsid.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(250); Serial.print('.'); }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      restartMdns();
      Serial.printf("On your Wi-Fi: open http://keyglow.local or http://%s\n", WiFi.localIP().toString().c_str());
      return;
    }
    Serial.println("Couldn't find it, so starting the KeyGlow hotspot instead.");
    WiFi.disconnect(true);                        // stop retrying, so the hotspot stays steady
  }
  startHotspot();
  restartMdns();
}

// Called from loop(): follows a connection attempt from the setup page, and turns
// the hotspot off once KeyGlow is on your Wi-Fi and no one is using the hotspot.
void wifiTick() {
  if (hotspotOn) dns.processNextRequest();
  if (joinState == JOIN_TRYING) {
    if (WiFi.status() == WL_CONNECTED) {
      joinState = JOIN_OK;
      homeSsid = joinSsid; homePass = joinPass;
      prefs.putString("ssid", homeSsid);          // saved only once it has worked
      prefs.putString("pass", homePass);
      restartMdns();
      Serial.printf("Joined \"%s\": http://%s\n", homeSsid.c_str(), WiFi.localIP().toString().c_str());
    } else if (millis() - joinStart > 20000) {
      joinState = JOIN_FAILED;
      WiFi.disconnect();
      Serial.printf("Couldn't join \"%s\"\n", joinSsid.c_str());
    }
  }
  if (hotspotOn && joinState != JOIN_TRYING && WiFi.status() == WL_CONNECTED) {
    if (hotspotOffAt && millis() > hotspotOffAt) { stopHotspot(); return; }
    if (WiFi.softAPgetStationNum() == 0) {
      if (!hotspotEmptySince) hotspotEmptySince = millis();
      else if (millis() - hotspotEmptySince > 30000) stopHotspot();
    } else hotspotEmptySince = 0;
  }
}

void forgetWifi() {
  prefs.remove("ssid");
  prefs.remove("pass");
  Serial.println("Forgot the saved Wi-Fi. Restarting with the KeyGlow hotspot.");
  flashLeds(NUM_LEDS, COLOR_C, 400);
  delay(300);
  ESP.restart();
}

void jsonString(String& j, const String& v) {     // adds "v" with quotes and escapes
  j += '"';
  for (size_t i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c == '"' || c == '\\') { j += '\\'; j += c; }
    else if ((uint8_t)c < 32) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); j += b; }
    else j += c;
  }
  j += '"';
}

void handleWifiStatus() {
  String j = "{\"hotspot\":"; j += hotspotOn ? "true" : "false";
  j += ",\"saved\":"; jsonString(j, homeSsid);
  j += ",\"connected\":"; j += WiFi.status() == WL_CONNECTED ? "true" : "false";
  j += ",\"ip\":\""; j += WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("");
  j += "\",\"join\":\""; j += JOIN_NAMES[joinState];
  j += "\",\"joining\":"; jsonString(j, joinSsid);
  j += "}";
  server.send(200, "application/json", j);
}

// Scans in the background: the first call starts it, later calls return the list
void handleScan() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true); n = WIFI_SCAN_RUNNING; }
  if (n == WIFI_SCAN_RUNNING) { server.send(200, "application/json", "{\"scanning\":true}"); return; }
  String j = "{\"scanning\":false,\"networks\":[";
  bool first = true;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    bool dup = false;                              // the strongest copy comes first
    for (int k = 0; k < i; k++) if (WiFi.SSID(k) == ssid) { dup = true; break; }
    if (dup) continue;
    if (!first) j += ",";
    j += "{\"ssid\":"; jsonString(j, ssid);
    j += ",\"rssi\":"; j += String(WiFi.RSSI(i));
    j += ",\"open\":"; j += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false";
    j += "}";
    first = false;
  }
  j += "]}";
  WiFi.scanDelete();
  server.send(200, "application/json", j);
}

// Body: network name \n password
void handleWifiJoin() {
  String b = server.arg("plain");
  int nl = b.indexOf('\n');
  String ssid = nl < 0 ? b : b.substring(0, nl);
  String pass = nl < 0 ? String("") : b.substring(nl + 1);
  ssid.replace("\r", ""); pass.replace("\r", "");
  if (!ssid.length() || ssid.length() > 32 || pass.length() > 63) {
    server.send(400, "text/plain", "Network name or password is too long or empty");
    return;
  }
  joinSsid = ssid; joinPass = pass;
  joinState = JOIN_TRYING;
  joinStart = millis();
  hotspotEmptySince = 0;
  server.send(200, "application/json", "{\"ok\":true}");
  WiFi.disconnect();
  WiFi.begin(joinSsid.c_str(), joinPass.c_str());
  Serial.printf("Trying Wi-Fi \"%s\"...\n", joinSsid.c_str());
}

void handleWifiFinish()  { hotspotOffAt = millis() + 3000; server.send(200, "application/json", "{\"ok\":true}"); }
void handleWifiForget()  { server.send(200, "application/json", "{\"ok\":true}"); delay(200); forgetWifi(); }

void setupWeb() {
  server.on("/",       HTTP_GET,  [] { server.send(200, "text/html", PAGE); });
  server.on("/info",   HTTP_GET,  handleInfo);
  server.on("/status", HTTP_GET,  sendStatus);
  server.on("/cmd",               handleCmd);
  server.on("/upload", HTTP_POST, handleUpload);
  server.on("/piano",  HTTP_GET,  handlePiano);
  server.on("/song",   HTTP_GET,  handleSong);
  server.on("/wifi",   HTTP_GET,  handleWifiStatus);
  server.on("/scan",   HTTP_GET,  handleScan);
  server.on("/wifi/join",   HTTP_POST, handleWifiJoin);
  server.on("/wifi/finish", HTTP_POST, handleWifiFinish);
  server.on("/wifi/forget", HTTP_POST, handleWifiForget);
  server.onNotFound([] {
    // On the hotspot, phones check a web address to see if there's internet:
    // send them to the KeyGlow page, so it pops up by itself.
    if (hotspotOn && server.hostHeader() != WiFi.softAPIP().toString()) {
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
      server.send(302, "text/plain", "");
      return;
    }
    server.send(404, "text/plain", "Not found");
  });
  server.begin();
}

// ---------------------------------------------------------------- button + serial
void shortPress() {
  switch (state) {
    case IDLE:      startSong(); break;
    case COUNT_IN:  stopSong(); break;
    case PLAYING:   if (stepMode) nextStep(); else togglePause(); break;
    case PAUSED:    togglePause(); break;
    case CALIBRATE: stopSong(); break;
  }
}

void handleButton() {
  static bool wasDown = false, longFired = false;
  static unsigned long downAt = 0;
  bool down = digitalRead(BUTTON_PIN) == LOW;
  unsigned long now = millis();
  if (down && !wasDown) { downAt = now; longFired = false; }
  if (down && !longFired && now - downAt > 5000) {          // 5 s: forget the Wi-Fi
    longFired = true;
    forgetWifi();
  }
  if (!down && wasDown && !longFired) {
    unsigned long held = now - downAt;
    if (held > 800) selectSong(songIdx < 0 ? 0 : (songIdx + 1) % NUM_SONGS);   // long press: next song
    else if (held > 30) shortPress();                                          // tap
  }
  wasDown = down;
}

void printHelp() {
  Serial.println(
    "\nKeyGlow commands:\n"
    "  0-9  pick song        p  play / pause     s  stop\n"
    "  n    next step        m  AUTO / STEP mode\n"
    "  +    faster           -  slower           l  list songs\n"
    "  c    calibrate        w  Wi-Fi address      h  help\n"
    "  b    show the next key (dim blue) on/off\n"
    "  [ ]  slide all lights left / right by one LED (use with c = calibrate)\n"
    "  G +1   move every G (any note name, + right / - left);  G4 +1  move only G4;  k  list settings\n"
    "  t    TUNE MODE: step through the keys one by one and line up each one's LEDs\n"
    "  v    LED strip: Amazon / Adafruit / both\n"
    "  m    wait for me on/off  d  show what the microphone hears\n"
    "  Hold BOOT for 5 s to forget the saved Wi-Fi.\n");
}

void printSongs() {
  Serial.println("Songs:");
  for (uint8_t i = 0; i < NUM_SONGS; i++)
    Serial.printf("  %u: %s%s\n", i, SONGS[i].name, (int)i == songIdx ? "   <- selected" : "");
  if (songIdx < 0) Serial.printf("  uploaded: %s   <- selected\n", songName);
}

// ---- fine-tuning single keys from the Serial Monitor, e.g. "C4 +2" or "D#4 -1"
const char* NOTE_NAMES[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

void printKeyShifts() {
  Serial.println("Paste this over NOTE_SHIFTS near the top of the code to keep it:");
  Serial.print("int8_t NOTE_SHIFTS[12] = {");
  for (int i = 0; i < 12; i++) Serial.printf(" %d%s", NOTE_SHIFTS[i], i < 11 ? "," : " };\n");
  bool any = false;
  for (int p = 0; p < 128; p++) if (keyShift[p]) any = true;
  if (!any) return;
  Serial.println("And these lines into KEY_SHIFTS:");
  for (int p = 0; p < 128; p++)
    if (keyShift[p]) Serial.printf("  { %d, %+d },   // %s%d\n", p, keyShift[p], NOTE_NAMES[p % 12], p / 12 - 1);
}

void keyShiftCommand(const String& line) {         // "C4 +2", "D#4 -1", "Bb3 1", "E4 0"
  static const int8_t BASE[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
  int i = 0, n = line.length();
  if (!n || line[0] < 'A' || line[0] > 'G') return;
  int note = BASE[line[0] - 'A']; i = 1;
  if (i < n && line[i] == '#') { note++; i++; }
  else if (i < n && line[i] == 'b') { note--; i++; }
  if (i < n && !isdigit(line[i])) {               // no octave: the note name in every octave, e.g. "G +1"
    String rest = line.substring(i); rest.trim();
    if (!rest.length()) { Serial.println("Type a key and a number, e.g.  G +1  or  G4 +1"); return; }
    int pc = (note + 12) % 12;
    NOTE_SHIFTS[pc] = constrain((int)rest.toInt(), -20, 20);
    computeKeyLeds();
    strip.clear();
    for (int p = pc; p < 128; p += 12) lightNote(p, COLOR_PLAY);   // show every one of them
    strip.show();
    Serial.printf("Every %s moved %+d LEDs. Type k to list the settings.\n", NOTE_NAMES[pc], NOTE_SHIFTS[pc]);
    return;
  }
  if (i >= n) { Serial.println("Type a key and a number, e.g.  G +1  or  G4 +1"); return; }
  int octave = 0;
  while (i < n && isdigit(line[i])) octave = octave * 10 + (line[i++] - '0');
  int midi = (octave + 1) * 12 + note;
  String rest = line.substring(i); rest.trim();
  if (midi >= 21 && midi <= 108 && !rest.length()) {   // just a key name, e.g. "G4": tune that key
    if (!tuneMode) { stopSong(); tuneMode = true; }
    tuneKey = midi; tuneLed = -1;
    tunePrint();
    return;
  }
  if (midi < 21 || midi > 108 || !rest.length()) { Serial.println("Type a key and a number, e.g.  G +1  or  G4 +1"); return; }
  int leds = rest.toInt();
  keyShift[midi] = constrain(leds, -20, 20);
  computeKeyLeds();
  strip.clear(); lightNote(midi, COLOR_PLAY); strip.show();   // show it straight away
  Serial.printf("%s%d moved %+d LEDs (on top of every-%s %+d) -> LEDs %d to %d. Type k to list the settings.\n",
                NOTE_NAMES[midi % 12], octave, keyShift[midi], NOTE_NAMES[midi % 12], NOTE_SHIFTS[midi % 12],
                keyFirst[midi], keyLast[midi]);
}

// ---- Tune mode
void tunePrint() {
  if (!onStrip(tuneKey)) {
    Serial.printf("Tuning %s%d: not on the strip\n", NOTE_NAMES[tuneKey % 12], tuneKey / 12 - 1);
    return;
  }
  Serial.printf("Tuning %s%d: LEDs %d to %d   (every %s %+d, this key %+d)\n",
                NOTE_NAMES[tuneKey % 12], tuneKey / 12 - 1, keyFirst[tuneKey], keyLast[tuneKey],
                NOTE_NAMES[tuneKey % 12], NOTE_SHIFTS[tuneKey % 12], keyShift[tuneKey]);
}

void tuneHelp() {
  Serial.println(
    "\nTUNE MODE: the key being tuned is green, its neighbours dim blue.\n"
    "  >  next key          <  previous key       G4  jump to a key (any name + octave)\n"
    "  ]  move right  [  move left    (this note in EVERY octave, e.g. all G's)\n"
    "  .  move right  ,  move left    (only THIS key)\n"
    "  57 + Enter  light LED number 57 in white (any number)      o  turn the white LED off\n"
    "  k  print the settings to keep     x  leave tune mode\n");
}

// One character in tune mode. Returns true if it was used.
bool tuneChar(char c) {
  static int num = 0;
  static bool haveNum = false;
  if (c >= '0' && c <= '9') { num = num * 10 + (c - '0'); haveNum = true; return true; }
  if (c == '\n' || c == '\r') {
    if (haveNum) {
      tuneLed = constrain(num, 0, NUM_LEDS - 1);
      Serial.printf("LED %d is lit in white (o turns it off)\n", tuneLed);
    }
    num = 0; haveNum = false;
    return true;
  }
  switch (c) {
    case '>': for (int p = tuneKey + 1; p <= 108; p++) if (onStrip(p)) { tuneKey = p; break; } tuneLed = -1; tunePrint(); return true;
    case '<': for (int p = tuneKey - 1; p >= 21; p--)  if (onStrip(p)) { tuneKey = p; break; } tuneLed = -1; tunePrint(); return true;
    case ']': NOTE_SHIFTS[tuneKey % 12]++; computeKeyLeds(); tunePrint(); return true;
    case '[': NOTE_SHIFTS[tuneKey % 12]--; computeKeyLeds(); tunePrint(); return true;
    case '.': keyShift[tuneKey]++; computeKeyLeds(); tunePrint(); return true;
    case ',': keyShift[tuneKey]--; computeKeyLeds(); tunePrint(); return true;
    case 'k': printKeyShifts(); return true;
    case 'h': tuneHelp(); return true;
    case 'o': tuneLed = -1; Serial.println("White LED off"); return true;
    case 'x': case 't': tuneMode = false; tuneLed = -1; Serial.println("Tune mode off. Type k to see the settings."); return true;
    case ' ': return true;
  }
  return false;
}

void handleSerial() {
  static String line;
  static bool inLine = false;
  while (Serial.available()) {
    char c = Serial.read();
    if (!inLine && c >= 'A' && c <= 'G') { inLine = true; line = ""; }   // a key name starts a fine-tune command
    if (inLine) {
      if (c == '\n' || c == '\r') { inLine = false; if (line.length()) keyShiftCommand(line); }
      else line += c;
      continue;
    }
    if (tuneMode) { tuneChar(c); continue; }
    if (c == 't') {
      stopSong(); tuneMode = true; tuneLed = -1;
      if (!onStrip(tuneKey)) tuneKey = lowestCovered();
      tuneHelp(); tunePrint();
      continue;
    }
    if (c >= '0' && c <= '9') { selectSong(c - '0'); continue; }
    switch (c) {
      case 'p': togglePause(); break;
      case 'k': printKeyShifts(); break;
      case 'v': stripMode = (stripMode + 1) % 3; Serial.printf("LED strip: %s\n", STRIP_NAMES[stripMode]); break;
      case 'b': showNext = !showNext; Serial.printf("Show next key: %s\n", showNext ? "ON" : "OFF"); break;
      case '[': case ']':                           // calibrate: slide every key's lights by one LED
        LED_OFFSET += (c == ']') ? 1.0f : -1.0f;
        computeKeyLeds();
        Serial.printf("LED_OFFSET = %.1f  (to keep it, put this number in the code)\n", LED_OFFSET);
        break;
      case 's': stopSong(); Serial.println("Stopped"); break;
      case 'n': nextStep(); break;
      case 'm': setModeByName(listenMode ? "auto" : "listen"); break;
      case 'd': micDebug = !micDebug; Serial.printf("Mic debug %s\n", micDebug ? "on" : "off"); break;
      case '+': setTempo(tempoScale * 1.1f); break;
      case '-': setTempo(tempoScale / 1.1f); break;
      case 'l': printSongs(); break;
      case 'c': startCalibrate(); break;
      case 'w':
        if (WiFi.status() == WL_CONNECTED)
          Serial.printf("On Wi-Fi \"%s\": http://keyglow.local or http://%s\n", homeSsid.c_str(), WiFi.localIP().toString().c_str());
        if (hotspotOn) Serial.printf("Hotspot \"%s\" is on: http://%s\n", HOTSPOT_NAME, WiFi.softAPIP().toString().c_str());
        break;
      case 'h': printHelp(); break;
      default: break;
    }
  }
}

// ---------------------------------------------------------------- LISTEN mode

// Tell the microphone which notes to wait for whenever the step changes,
// and move on once it has heard all of them.
void listenTick() {
  static uint32_t lastKey = 0xFFFFFFFF;
  bool listening = listenMode && state == PLAYING;
  uint32_t key = listening ? ((uint32_t)songVer << 16 | stepIdx) : 0xFFFFFFFE;
  if (key != lastKey) {
    lastKey = key;
    uint8_t notes[MAX_POLY], n = 0;
    if (listening)
      for (uint8_t k = 0; k < steps[stepIdx].n; k++)
        if (!(steps[stepIdx].keys[k] & HELD)) notes[n++] = pitchOf(steps[stepIdx].keys[k]);
    micListenFor(notes, n);
    return;
  }
  if (listening && micAllHeard()) {
    Serial.println("Heard it!");
    nextStep();
  }
}

void micDebugTick() {
  static unsigned long last = 0;
  if (!micDebug || millis() - last < 250) return;
  last = millis();
  MicListen m = micSnapshot();
  static const char* NM[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  if (m.heard < 0) Serial.printf("mic level %6.1f x room | hearing -", m.level);
  else Serial.printf("mic level %6.1f x room | hearing %s%d", m.level, NM[m.heard % 12], m.heard / 12 - 1);
  if (m.nTarget) {
    Serial.print(" | waiting for");
    for (int i = 0; i < m.nTarget; i++)
      Serial.printf(" %s%d%s", NM[m.target[i] % 12], m.target[i] / 12 - 1, (m.matched & (1 << i)) ? "(heard)" : "");
  }
  Serial.println();
}

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  steps = (Step*)calloc(MAX_STEPS, sizeof(Step));
  if (!steps) { Serial.println("Not enough memory for songs!"); while (true) delay(1000); }
  computeKeyLeds();
  computeAmazonLeds();
  micBegin();
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.clear();
  strip.show();

  delay(500);
  Serial.println("\n=== KeyGlow DEMO: Amazon strip on DATA1 + Adafruit strip on DATA2 ===");
  loadBuiltin(0);
  setupWifi();
  setupWeb();
  printHelp();
  printSongs();
  checkRange();
}

void loop() {
  server.handleClient();
  wifiTick();
  listenTick();
  micDebugTick();
  handleSerial();
  handleButton();
  update();

  static unsigned long lastDraw = 0;
  if (millis() - lastDraw >= 20) {
    lastDraw = millis();
    render();
  }
}
