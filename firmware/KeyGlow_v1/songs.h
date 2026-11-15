// songs.h — KeyGlow v1 song library
//
// Each song is a list of {pitch, length} pairs.
//   pitch  = MIDI note number (60 = middle C). Use REST (0) for silence.
//   length = in 16th notes: EIGHTH = 2, QUARTER = 4, HALF = 8, WHOLE = 16.
//
// To add a song from a .mid file, run tools/midi_to_song.py and paste its
// output below, then add one line to the SONGS[] table at the bottom.

#pragma once
#include <stdint.h>

struct Note { uint8_t pitch; uint8_t len; };
struct Song { const char* name; uint16_t bpm; const Note* notes; uint16_t count; };

// Note names (underscore avoids clashing with the ESP32's analog pin names A0..A19)
constexpr uint8_t REST = 0;
constexpr uint8_t C_4 = 60, D_4 = 62, E_4 = 64, F_4 = 65, G_4 = 67, A_4 = 69, B_4 = 71, C_5 = 72;

// Note lengths in 16th notes
constexpr uint8_t EIGHTH = 2, QUARTER = 4, DOTTED_QUARTER = 6, HALF = 8, DOTTED_HALF = 12, WHOLE = 16;

// ---------------------------------------------------------------- Mary Had a Little Lamb
const Note MARY[] = {
  {E_4, QUARTER}, {D_4, QUARTER}, {C_4, QUARTER}, {D_4, QUARTER},
  {E_4, QUARTER}, {E_4, QUARTER}, {E_4, HALF},
  {D_4, QUARTER}, {D_4, QUARTER}, {D_4, HALF},
  {E_4, QUARTER}, {G_4, QUARTER}, {G_4, HALF},
  {E_4, QUARTER}, {D_4, QUARTER}, {C_4, QUARTER}, {D_4, QUARTER},
  {E_4, QUARTER}, {E_4, QUARTER}, {E_4, QUARTER}, {E_4, QUARTER},
  {D_4, QUARTER}, {D_4, QUARTER}, {E_4, QUARTER}, {D_4, QUARTER},
  {C_4, WHOLE},
};

// ---------------------------------------------------------------- Hot Cross Buns
const Note HOT_CROSS_BUNS[] = {
  {E_4, QUARTER}, {D_4, QUARTER}, {C_4, HALF},
  {E_4, QUARTER}, {D_4, QUARTER}, {C_4, HALF},
  {C_4, EIGHTH}, {C_4, EIGHTH}, {C_4, EIGHTH}, {C_4, EIGHTH},
  {D_4, EIGHTH}, {D_4, EIGHTH}, {D_4, EIGHTH}, {D_4, EIGHTH},
  {E_4, QUARTER}, {D_4, QUARTER}, {C_4, HALF},
};

// ---------------------------------------------------------------- Twinkle Twinkle Little Star
const Note TWINKLE[] = {
  {C_4, QUARTER}, {C_4, QUARTER}, {G_4, QUARTER}, {G_4, QUARTER},
  {A_4, QUARTER}, {A_4, QUARTER}, {G_4, HALF},
  {F_4, QUARTER}, {F_4, QUARTER}, {E_4, QUARTER}, {E_4, QUARTER},
  {D_4, QUARTER}, {D_4, QUARTER}, {C_4, HALF},
  {G_4, QUARTER}, {G_4, QUARTER}, {F_4, QUARTER}, {F_4, QUARTER},
  {E_4, QUARTER}, {E_4, QUARTER}, {D_4, HALF},
  {G_4, QUARTER}, {G_4, QUARTER}, {F_4, QUARTER}, {F_4, QUARTER},
  {E_4, QUARTER}, {E_4, QUARTER}, {D_4, HALF},
  {C_4, QUARTER}, {C_4, QUARTER}, {G_4, QUARTER}, {G_4, QUARTER},
  {A_4, QUARTER}, {A_4, QUARTER}, {G_4, HALF},
  {F_4, QUARTER}, {F_4, QUARTER}, {E_4, QUARTER}, {E_4, QUARTER},
  {D_4, QUARTER}, {D_4, QUARTER}, {C_4, HALF},
};

// ---------------------------------------------------------------- Ode to Joy (theme)
const Note ODE_TO_JOY[] = {
  {E_4, QUARTER}, {E_4, QUARTER}, {F_4, QUARTER}, {G_4, QUARTER},
  {G_4, QUARTER}, {F_4, QUARTER}, {E_4, QUARTER}, {D_4, QUARTER},
  {C_4, QUARTER}, {C_4, QUARTER}, {D_4, QUARTER}, {E_4, QUARTER},
  {E_4, DOTTED_QUARTER}, {D_4, EIGHTH}, {D_4, HALF},
  {E_4, QUARTER}, {E_4, QUARTER}, {F_4, QUARTER}, {G_4, QUARTER},
  {G_4, QUARTER}, {F_4, QUARTER}, {E_4, QUARTER}, {D_4, QUARTER},
  {C_4, QUARTER}, {C_4, QUARTER}, {D_4, QUARTER}, {E_4, QUARTER},
  {D_4, DOTTED_QUARTER}, {C_4, EIGHTH}, {C_4, HALF},
};

// ---------------------------------------------------------------- Song table
#define SONG(name, bpm, arr) { name, bpm, arr, (uint16_t)(sizeof(arr) / sizeof(arr[0])) }

const Song SONGS[] = {
  SONG("Mary Had a Little Lamb", 100, MARY),
  SONG("Hot Cross Buns",          90, HOT_CROSS_BUNS),
  SONG("Twinkle Twinkle",        100, TWINKLE),
  SONG("Ode to Joy",             100, ODE_TO_JOY),
};
const uint8_t NUM_SONGS = sizeof(SONGS) / sizeof(SONGS[0]);
