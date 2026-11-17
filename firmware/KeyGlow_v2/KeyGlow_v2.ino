/*
  KeyGlow v2 — LED piano teaching attachment (ESP32 + WS2812B + Wi-Fi web app)

  New in v2
    The ESP32 creates its own Wi-Fi network and serves a web page. On a phone,
    tablet or laptop:
      1. Join the Wi-Fi network "KeyGlow" (password below).
      2. Open http://192.168.4.1  (or http://keyglow.local on Apple devices)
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
#include <Adafruit_NeoPixel.h>
#include "songs.h"
#include "webpage.h"
#include "piano_samples.h"

// ============================ SETTINGS =====================================
const char* WIFI_NAME     = "KeyGlow";
const char* WIFI_PASSWORD = "keyglow123";      // at least 8 characters

#define LED_PIN     16      // GPIO connected to the strip's DIN wire
#define BUTTON_PIN  0       // BOOT button
#define BRIGHTNESS  50      // 0-255

// ---- LED strip: use ONE of these two blocks ----
// Test strip: 1 m, 60 LEDs/m. LED 0 sits over C2, so it covers about C2-C7.
#define NUM_LEDS    60
const float   LEDS_PER_METER = 60.0;
const uint8_t LOWEST_NOTE    = 36;             // MIDI note under LED 0 (36 = C2)
// Full piano: 1.25 m, 144 LEDs/m, all 88 keys (A0-C8). Needs a 5 V 3 A supply.
// #define NUM_LEDS    180
// const float   LEDS_PER_METER = 144.0;
// const uint8_t LOWEST_NOTE    = 21;         // 21 = A0, the lowest piano key

const float   KEY_PITCH_MM   = 165.0 / 12.0;
const float   LED_OFFSET     = 0.0;
const bool    REVERSE_STRIP  = false;

const float   GAP_FRACTION   = 0.15;           // keys go dark for the last 15% before they're played again
const uint8_t COUNT_IN_BEATS = 4;

#define MAX_STEPS 2500                          // longest song the ESP32 will accept
#define MAX_POLY  8                             // most keys lit at the same time
// ===========================================================================

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);

const uint32_t COLOR_RIGHT = Adafruit_NeoPixel::Color(0, 255, 40);    // right hand: play now
const uint32_t COLOR_LEFT  = Adafruit_NeoPixel::Color(255, 100, 0);   // left hand: play now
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

Step     steps[MAX_STEPS];
uint16_t stepCount = 0;
char     songName[41] = "";
uint16_t songBpm = 100;
int      songIdx = 0;          // index into SONGS[], or -1 for an uploaded song
uint8_t  songLo = 60, songHi = 72;
uint16_t songVer = 0;          // goes up each time a song is loaded, so the page knows to fetch it

enum State { IDLE, COUNT_IN, PLAYING, PAUSED, CALIBRATE };
const char* STATE_NAMES[] = { "idle", "countin", "playing", "paused", "calibrate" };
State state = IDLE;

bool          stepMode      = false;
uint16_t      stepIdx       = 0;
unsigned long stepStartMs   = 0;
unsigned long pausedElapsed = 0;
float         tempoScale    = 1.0;

// ---------------------------------------------------------------- helpers
unsigned long stepMs(uint16_t i) { return (unsigned long)(steps[i].ms / tempoScale); }
unsigned long beatMs()           { return (unsigned long)(60000.0 / (songBpm * tempoScale)); }
uint8_t pitchOf(uint16_t k)      { return k & 127; }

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

int lowestCovered()  { for (int p = 1; p < 128; p++)  if (ledForNote(p) >= 0) return p; return 0; }
int highestCovered() { for (int p = 108; p > 0; p--)  if (ledForNote(p) >= 0) return p; return 0; }   // 108 = C8, top key of a piano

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
      if (!(steps[i].keys[k] & HELD) && ledForNote(pitchOf(steps[i].keys[k])) < 0) outside++;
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
    strip.fill(COLOR_RIGHT); strip.show(); delay(150);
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

void nextStep() {
  if (state != PLAYING && state != PAUSED) return;
  stepStartMs = millis();
  pausedElapsed = 0;
  advance();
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
    lightNote(p, (s.keys[k] & LEFT) ? COLOR_LEFT : COLOR_RIGHT);
  }
}

void lightNext(int i) {
  if (i < 0) return;
  const Step& s = steps[i];
  for (uint8_t k = 0; k < s.n; k++)
    if (!(s.keys[k] & HELD)) lightNote(pitchOf(s.keys[k]), COLOR_NEXT);
}

void render() {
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
    lightNext(nextPlayable(stepIdx + 1));          // drawn first, so current keys win
    bool inGap = state == PLAYING && !stepMode &&
                 (now - stepStartMs) >= stepMs(stepIdx) * (1.0 - GAP_FRACTION);
    lightStep(stepIdx, inGap);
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
  j += "\",\"mode\":\""; j += stepMode ? "step" : "auto";
  j += "\",\"tempo\":"; j += String((int)lroundf(tempoScale * 100));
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
  j += "}";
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
  else if (c == "mode")      setMode(v == "step");
  else if (c == "tempo")     setTempo(v.toInt() / 100.0);
  else if (c == "select")    selectSong(v.toInt());
  else if (c == "calibrate") startCalibrate();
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

void setupWeb() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAME, WIFI_PASSWORD);
  MDNS.begin("keyglow");

  server.on("/",       HTTP_GET,  [] { server.send(200, "text/html", PAGE); });
  server.on("/info",   HTTP_GET,  handleInfo);
  server.on("/status", HTTP_GET,  sendStatus);
  server.on("/cmd",               handleCmd);
  server.on("/upload", HTTP_POST, handleUpload);
  server.on("/piano",  HTTP_GET,  handlePiano);
  server.on("/song",   HTTP_GET,  handleSong);
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
  server.begin();

  Serial.printf("Wi-Fi \"%s\" ready — open http://%s\n", WIFI_NAME,
                WiFi.softAPIP().toString().c_str());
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
  if (down && !longFired && now - downAt > 800) {
    longFired = true;
    selectSong(songIdx < 0 ? 0 : (songIdx + 1) % NUM_SONGS);
  }
  if (!down && wasDown && !longFired && now - downAt > 30) shortPress();
  wasDown = down;
}

void printHelp() {
  Serial.println(
    "\nKeyGlow commands:\n"
    "  0-9  pick song        p  play / pause     s  stop\n"
    "  n    next step        m  AUTO / STEP mode\n"
    "  +    faster           -  slower           l  list songs\n"
    "  c    calibrate        h  help\n");
}

void printSongs() {
  Serial.println("Songs:");
  for (uint8_t i = 0; i < NUM_SONGS; i++)
    Serial.printf("  %u: %s%s\n", i, SONGS[i].name, (int)i == songIdx ? "   <- selected" : "");
  if (songIdx < 0) Serial.printf("  uploaded: %s   <- selected\n", songName);
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '9') { selectSong(c - '0'); continue; }
    switch (c) {
      case 'p': togglePause(); break;
      case 's': stopSong(); Serial.println("Stopped"); break;
      case 'n': nextStep(); break;
      case 'm': setMode(!stepMode); break;
      case '+': setTempo(tempoScale * 1.1f); break;
      case '-': setTempo(tempoScale / 1.1f); break;
      case 'l': printSongs(); break;
      case 'c': startCalibrate(); break;
      case 'h': printHelp(); break;
      default: break;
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
  Serial.println("\n=== KeyGlow v2 ===");
  loadBuiltin(0);
  setupWeb();
  printHelp();
  printSongs();
  checkRange();
}

void loop() {
  server.handleClient();
  handleSerial();
  handleButton();
  update();

  static unsigned long lastDraw = 0;
  if (millis() - lastDraw >= 20) {
    lastDraw = millis();
    render();
  }
}
