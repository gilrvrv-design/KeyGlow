/*
  KeyGlow v1 — LED piano teaching attachment (ESP32 + WS2812B)

  What it does
    Lights the key you should play next (green) and previews the key after
    that (dim blue). Songs are stored in songs.h.

  Two modes
    AUTO  — the song plays at a set tempo; the LEDs move on by themselves.
    STEP  — the LEDs wait for you; press the button (or send 'n') for the next note.

  Controls
    BOOT button (GPIO0, already on the ESP32 board):
      short press : start / pause / resume   (in STEP mode: next note)
      long press  : next song
    Serial Monitor (115200 baud) — type a letter and press Enter:
      0-9 pick song   p play/pause   s stop    n next note
      m AUTO/STEP     + faster       - slower  l list songs
      c calibrate (lights every C, middle C in white)   h help

  Wiring
    ESP32 GPIO5 --[330 ohm]--> strip DIN
    5V supply  -------------> strip 5V   (and ESP32 VIN if not on USB)
    GND        -------------> strip GND and ESP32 GND (grounds MUST be shared)
    1000 uF capacitor across the strip's 5V and GND.

  Library: install "Adafruit NeoPixel" from Tools > Manage Libraries.
  Board:   install "esp32 by Espressif Systems" in Boards Manager,
           then pick "ESP32 Dev Module".
*/

#include <Adafruit_NeoPixel.h>
#include "songs.h"

// ============================ SETTINGS =====================================
#define LED_PIN     5      // GPIO connected to strip DIN
#define BUTTON_PIN  0      // GPIO0 = BOOT button on ESP32 DevKit V1
#define NUM_LEDS    180    // 1.25 m of 144 LED/m strip covers all 88 keys (A0-C8)
#define BRIGHTNESS  50     // 0-255. Use a 5 V 3 A supply: 180 LEDs is too much for USB

// Key-to-LED mapping. A piano octave (12 keys) is about 165 mm wide, so each
// semitone moves ~13.75 mm along the keyboard. We convert that to LED steps.
const float   LEDS_PER_METER = 144.0;          // 30, 60 or 144 — check your strip
const float   KEY_PITCH_MM   = 165.0 / 12.0;   // average width per semitone
const uint8_t LOWEST_NOTE    = 21;             // MIDI note under LED 0 (21 = A0, the lowest piano key)
const float   LED_OFFSET     = 0.0;            // which LED sits above LOWEST_NOTE (tune with 'c')
const bool    REVERSE_STRIP  = false;          // true if the strip's DIN end is at the right side

// LEDs switch off for the last part of each note so repeated notes visibly blink.
const float GAP_FRACTION = 0.15;

const uint8_t COUNT_IN_BEATS = 4;              // beats of "get ready" before AUTO play starts
// ===========================================================================

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

const uint32_t COLOR_NOW   = Adafruit_NeoPixel::Color(0, 255, 40);   // play this now
const uint32_t COLOR_NEXT  = Adafruit_NeoPixel::Color(0, 0, 60);     // coming up
const uint32_t COLOR_C     = Adafruit_NeoPixel::Color(255, 0, 0);    // calibration: every C
const uint32_t COLOR_MIDC  = Adafruit_NeoPixel::Color(255, 255, 255);// calibration: middle C

enum State { IDLE, COUNT_IN, PLAYING, PAUSED, CALIBRATE };
State state = IDLE;

bool          stepMode      = false;
uint8_t       songIdx       = 0;
uint16_t      noteIdx       = 0;
unsigned long noteStartMs   = 0;
unsigned long pausedElapsed = 0;
float         tempoScale    = 1.0;   // 1.0 = song's own tempo

// ---------------------------------------------------------------- helpers
const Song& song() { return SONGS[songIdx]; }

unsigned long sixteenthMs() {               // one 16th note = a quarter of a beat
  return (unsigned long)(15000.0 / (song().bpm * tempoScale));
}

unsigned long noteMs(uint16_t i) { return song().notes[i].len * sixteenthMs(); }

// MIDI note -> LED index, or -1 if that key is not covered by the strip.
int ledForNote(uint8_t pitch) {
  if (pitch == REST || pitch < LOWEST_NOTE) return -1;
  float pos = LED_OFFSET + (pitch - LOWEST_NOTE) * KEY_PITCH_MM * LEDS_PER_METER / 1000.0;
  int i = (int)lroundf(pos);
  if (i < 0 || i >= NUM_LEDS) return -1;
  return REVERSE_STRIP ? (NUM_LEDS - 1 - i) : i;
}

void lightNote(uint8_t pitch, uint32_t color) {
  int i = ledForNote(pitch);
  if (i >= 0) strip.setPixelColor(i, color);
}

// Index of the first non-rest note at or after `from`, or -1.
int nextPlayable(uint16_t from) {
  for (uint16_t i = from; i < song().count; i++)
    if (song().notes[i].pitch != REST) return i;
  return -1;
}

void flashLeds(uint8_t count, uint32_t color, uint16_t ms) {  // short blocking feedback
  strip.clear();
  for (uint8_t i = 0; i < count && i < NUM_LEDS; i++) strip.setPixelColor(i, color);
  strip.show();
  delay(ms);
  strip.clear();
  strip.show();
}

// ---------------------------------------------------------------- song control
void printSongs() {
  Serial.println("Songs:");
  for (uint8_t i = 0; i < NUM_SONGS; i++)
    Serial.printf("  %u: %s%s\n", i, SONGS[i].name, i == songIdx ? "   <- selected" : "");
}

void checkRange() {   // warn if any note falls outside the strip
  for (uint16_t i = 0; i < song().count; i++) {
    uint8_t p = song().notes[i].pitch;
    if (p != REST && ledForNote(p) < 0) {
      Serial.printf("  Warning: note %u is outside the LED strip — check LOWEST_NOTE / NUM_LEDS\n", p);
      return;
    }
  }
}

void stopSong() {
  state = IDLE;
  noteIdx = 0;
}

void selectSong(uint8_t i) {
  if (i >= NUM_SONGS) { Serial.println("No song with that number."); return; }
  stopSong();
  songIdx = i;
  Serial.printf("Selected %u: %s\n", songIdx, song().name);
  checkRange();
  flashLeds(songIdx + 1, COLOR_NEXT, 600);   // shows the song number as a row of LEDs
}

void startSong() {
  noteIdx = 0;
  noteStartMs = millis();
  if (stepMode) {
    int first = nextPlayable(0);
    if (first < 0) return;
    noteIdx = first;
    state = PLAYING;
  } else {
    state = COUNT_IN;
  }
  Serial.printf("Playing \"%s\" — %s mode, tempo %d%%\n",
                song().name, stepMode ? "STEP" : "AUTO", (int)lroundf(tempoScale * 100));
}

void finishSong() {
  Serial.println("Song complete — well done!");
  for (int k = 0; k < 3; k++) {                  // celebration: flash the whole strip
    strip.fill(COLOR_NOW);
    strip.show();
    delay(150);
    strip.clear();
    strip.show();
    delay(150);
  }
  stopSong();
}

void advance() {
  noteIdx++;
  if (stepMode) {
    int n = nextPlayable(noteIdx);
    if (n < 0) { finishSong(); return; }
    noteIdx = n;
  } else if (noteIdx >= song().count) {
    finishSong();
  }
}

void togglePause() {
  unsigned long now = millis();
  if (state == PLAYING)       { pausedElapsed = now - noteStartMs; state = PAUSED; Serial.println("Paused"); }
  else if (state == PAUSED)   { noteStartMs = now - pausedElapsed; state = PLAYING; Serial.println("Resumed"); }
  else if (state == IDLE)     { startSong(); }
}

void changeTempo(float factor) {
  // Keep the current note's progress consistent when tempo changes mid-note
  unsigned long now = millis();
  float progress = (state == PLAYING && !stepMode) ? (float)(now - noteStartMs) / noteMs(noteIdx) : 0;
  tempoScale = constrain(tempoScale * factor, 0.3f, 2.0f);
  if (state == PLAYING && !stepMode) noteStartMs = now - (unsigned long)(progress * noteMs(noteIdx));
  Serial.printf("Tempo %d%%\n", (int)lroundf(tempoScale * 100));
}

// ---------------------------------------------------------------- timing
void update() {
  unsigned long now = millis();

  if (state == COUNT_IN && now - noteStartMs >= COUNT_IN_BEATS * 4 * sixteenthMs()) {
    state = PLAYING;
    noteStartMs = now;
  }

  if (state == PLAYING && !stepMode) {
    unsigned long d = noteMs(noteIdx);
    if (now - noteStartMs >= d) {
      noteStartMs += d;          // add, not reset, so the tempo doesn't drift
      advance();
    }
  }
}

// ---------------------------------------------------------------- drawing
void render() {
  strip.clear();
  unsigned long now = millis();

  if (state == CALIBRATE) {
    for (uint8_t p = LOWEST_NOTE; p < 128; p++)
      if (p % 12 == 0) lightNote(p, p == 60 ? COLOR_MIDC : COLOR_C);
  }
  else if (state == COUNT_IN) {
    // Blink the first note on every beat
    unsigned long beat = 4 * sixteenthMs();
    int first = nextPlayable(0);
    if (first >= 0 && (now - noteStartMs) % beat < beat / 2)
      lightNote(song().notes[first].pitch, COLOR_NOW);
  }
  else if (state == PLAYING || state == PAUSED) {
    // Preview the next key first, so the current key wins if they're the same
    int nxt = nextPlayable(noteIdx + 1);
    if (nxt >= 0) lightNote(song().notes[nxt].pitch, COLOR_NEXT);

    bool lit = true;
    if (state == PLAYING && !stepMode)
      lit = (now - noteStartMs) < noteMs(noteIdx) * (1.0 - GAP_FRACTION);
    if (lit) lightNote(song().notes[noteIdx].pitch, COLOR_NOW);
  }

  strip.show();
}

// ---------------------------------------------------------------- input
void shortPress() {
  switch (state) {
    case IDLE:      startSong(); break;
    case COUNT_IN:  stopSong(); Serial.println("Stopped"); break;
    case PLAYING:   if (stepMode) advance(); else togglePause(); break;
    case PAUSED:    togglePause(); break;
    case CALIBRATE: state = IDLE; Serial.println("Calibration off"); break;
  }
}

void handleButton() {
  static bool wasDown = false, longFired = false;
  static unsigned long downAt = 0;
  bool down = digitalRead(BUTTON_PIN) == LOW;
  unsigned long now = millis();

  if (down && !wasDown) { downAt = now; longFired = false; }
  if (down && !longFired && now - downAt > 800) {            // long press
    longFired = true;
    selectSong((songIdx + 1) % NUM_SONGS);
  }
  if (!down && wasDown && !longFired && now - downAt > 30)   // short press (30 ms debounce)
    shortPress();
  wasDown = down;
}

void printHelp() {
  Serial.println(
    "\nKeyGlow commands:\n"
    "  0-9  pick song        p  play / pause     s  stop\n"
    "  n    next note        m  AUTO / STEP mode\n"
    "  +    faster           -  slower           l  list songs\n"
    "  c    calibrate        h  help\n");
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '9') { selectSong(c - '0'); continue; }
    switch (c) {
      case 'p': togglePause(); break;
      case 's': stopSong(); Serial.println("Stopped"); break;
      case 'n':
        if (state == PLAYING || state == PAUSED) {
          noteStartMs = millis();   // give the new note its full length
          pausedElapsed = 0;
          advance();
        }
        break;
      case 'm':
        stepMode = !stepMode;
        stopSong();
        Serial.printf("Mode: %s\n", stepMode ? "STEP (waits for you)" : "AUTO (plays at tempo)");
        break;
      case '+': changeTempo(1.1); break;
      case '-': changeTempo(1 / 1.1); break;
      case 'l': printSongs(); break;
      case 'c': stopSong(); state = CALIBRATE;
                Serial.println("Calibration: every C is red, middle C is white. Adjust LED_OFFSET until they sit over the C keys. Press s to exit.");
                break;
      case 'h': printHelp(); break;
      default: break;   // ignore newlines and unknown keys
    }
  }
}

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.clear();
  strip.show();

  delay(500);
  Serial.println("\n=== KeyGlow v1 ===");
  printHelp();
  printSongs();
  checkRange();
}

void loop() {
  handleSerial();
  handleButton();
  update();

  static unsigned long lastDraw = 0;
  if (millis() - lastDraw >= 20) {   // redraw ~50 times per second
    lastDraw = millis();
    render();
  }
}
