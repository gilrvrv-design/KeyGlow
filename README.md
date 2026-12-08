# KeyGlow

An LED attachment that teaches piano. A WS2812B LED strip sits above the keys and lights the key to play in **green** (both hands use the same colour).
**Show next key** adds a **dim blue** preview of the key coming after; it is on by default when KeyGlow plays at its own tempo and off when it waits for you, and can be switched either way on the page (Serial Monitor: `b`).
An ESP32 runs the strip and serves a web app over its own Wi-Fi, so a phone or tablet on the piano stand can pick songs, upload MIDI files and change the tempo.

STEM design capstone project.

**Try the simulator in your browser:** https://gilrvrv-design.github.io/KeyGlow/

## What's in this repository

| Folder | What it is |
|---|---|
| `firmware/KeyGlow_v1/` | v1: built-in songs, controlled with the BOOT button or the Serial Monitor. One key at a time. |
| `firmware/KeyGlow_v2/` | v2: Wi-Fi web app, piano MIDI upload (both hands, up to 8 keys lit at once), piano-sound preview. |
| `firmware/KeyGlow_v1/tools/midi_to_song.py` | Converts a simple one-melody `.mid` file into a song for `songs.h` (v1). |
| `simulator/index.html` | Runs the v2 firmware logic in a browser, with a real-size piano and LED strip. Open it in Chrome, Edge or Safari. |
| `test-files/bach_prelude.mid` | A two-hand piano test file (opening of Bach's Prelude in C) with sustain pedal. |

## KeyGlow Demo (both strips at once)

`firmware/KeyGlow_demo/` drives **both** LED strips from one box, for showing them side by side: the Amazon 1 m 60 LEDs/m strip on **DATA1 (IO16)** (one LED per key from C2, like KeyGlow v2) and the Adafruit strip on **DATA2 (IO2)** (calibrated, 4/3/2 LEDs per key, from C3). The page's **LED strip: Amazon | Adafruit | Both** switch (Serial `v`) picks which one lights; it starts on Both. Everything else is the KeyGlow Adafruit prototype, with the microphone. Both strips' red to VCC and black/white to GND; both run from the 5 V supply.

## KeyGlow Adafruit (prototype)

`firmware/KeyGlow_adafruit/` is KeyGlow Mic (Wait for me with the microphone, the repeated-key blink, synced phone sound, home Wi-Fi) set up for the **Adafruit NeoPixel 332 LED/m silicone bead strip** (0.5 m, 165 LEDs, exactly 3 octaves from C3), with the measured black-key width (9.5 mm). C, E, F, B light 4 LEDs, D, G, A light 3 (between the black keys), black keys light 2. `NOTE_SHIFTS` holds the calibration made on the piano, for every octave; **Tune mode** (Serial Monitor `t`) steps through the keys to fine-tune them: `>`/`<` next/previous key, `]`/`[` move that note in every octave, `.`/`,` move only that key, a number lights that single LED, `k` prints the settings, `x` leaves. KeyGlow v2 and KeyGlow Mic are unchanged and still set up for the 60 LED/m strip. Wire the strip by its own colours: red → VCC, black → GND, green → DATA1, at its input end; put its first LED at the left edge of C3.

## KeyGlow Mic (prototype)

`firmware/KeyGlow_mic/` is a separate version with a **Wait for me** switch. **On**: KeyGlow lights the key, then waits until its **microphone hears that note** on the piano before moving on. It uses the microphone built into the WLED-ESP32 SP805E controller (IO36). KeyGlow v2 is unchanged.

How it recognises a note (`mic.h`): the microphone is read 8000 times a second, and every 64 ms the last 128 ms of sound is checked for the note KeyGlow is waiting for. It counts only if the note's frequency and overtones are much louder than the neighbouring semitones', it isn't the same note in another octave, it just got louder (a fresh key press), and it's louder than the room. For two or more keys at once it waits for every key: each note is judged only on overtones the other notes don't share, and for an octave (or octave + fifth, or two octaves), where the higher note hides in the lower one's overtones, it checks those overtones got clearly louder, using what it learned from hearing the lower note alone. It also ignores people talking: a single note must hold steady for about 0.2 s (a voice slides through a pitch, a piano holds it), the room's noise level is its typical loudness over the last 3 seconds (so chatter counts as background), and once it knows how loud your piano is it ignores sounds far quieter. In tests with synthetic party chatter (5 talkers, up to 6 dB below the piano) it never moved on by itself, and still followed every note of a song played over the chatter. In tests it never moved on after only one key of a pair; for a soft upper note an octave above, it sometimes waits (press again, or use Skip). Tested on recordings of a real grand piano with room noise: all 35 notes from C3 to B5 recognised, no semitone or octave mistakes, about 0.15 s from key press to moving on.

Upload it the same way as v2 (open `KeyGlow_mic.ino`, same board and Partition Scheme). In the app, set **Wait for me** to **On** (**Off** plays at the set tempo; **Skip** jumps past a note the microphone missed); the microphone panel shows the sound level, the note it hears and what it's waiting for. Phone sound is muted while Wait for me is on so the microphone doesn't hear the phone. In the Serial Monitor, type `d` to watch what the microphone hears.

## Hardware

- ESP32 DevKit (a regular ESP32 such as the WROOM-32; in Arduino choose **ESP32 Dev Module**)
- A dense NeoPixel (WS2812B-type) strip. Now: Adafruit NeoPixel 332 LED/m silicone bead strip, 0.5 m (166 LEDs), covering C3–B5. All 88 keys (A0–C8) need about 1.23 m: about 410 LEDs at 332/m
- 5 V power supply, **3 A or more** for the 180-LED strip
- 330 Ω resistor, 1000 µF capacitor

### Wiring

```
ESP32 GPIO16 ──[330 Ω]──> strip DIN
5 V supply  ───────────> strip 5V (also connect at the far end of the strip)
GND         ───────────> strip GND and ESP32 GND (grounds must be shared)
1000 µF capacitor across the strip's 5V and GND
```

## Uploading the firmware (Arduino IDE)

1. **Boards Manager:** install "esp32 by Espressif Systems". Board: **ESP32 Dev Module**.
2. **Library Manager:** install **Adafruit NeoPixel**.
3. **v2 only:** Tools → Partition Scheme → **Huge APP (3MB No OTA/1MB SPIFFS)**. The piano samples need the space.
4. Open `KeyGlow_v1.ino` or `KeyGlow_v2.ino` and upload.

Settings at the top of `KeyGlow_v2.ino`: `LED_PIN` (16), `BRIGHTNESS`, and one of two LED strip blocks:
the **1 m, 60 LEDs/m strip** (starts at C2) is active; there are also blocks for the Adafruit 0.5 m 332/m strip (starts at C3) and for the full piano. Place the strip so its first LED is at the **left edge** of the `LOWEST_NOTE` key.

Each key lights a short bar of LEDs behind the part of it you can see at the back of the keyboard: white keys between their black neighbours, black keys where they really sit (slightly off-centre, as on a real piano). On a dense strip that is about 5 LEDs per white key and 3–4 per black key, with a small dark gap between keys. Key sizes are set by `WHITE_KEY_MM`, `BLACK_KEY_MM` and `KEY_GAP_MM`.
Use the **Calibrate** command (`c` in the Serial Monitor, or the button in the web app) to line the LEDs up with the C keys.

## Using v2

**First time: connect KeyGlow to your Wi-Fi**
1. On your phone, join the Wi-Fi network **KeyGlow** (password `keyglow123`). The KeyGlow page opens by itself; if not, open **http://192.168.4.1**.
2. Tap **Set up Wi-Fi**, pick your home network (it must be **2.4 GHz**), enter its password and tap **Connect KeyGlow**.
3. The page shows KeyGlow's new address. Bookmark it, then tap **Finish**. KeyGlow turns its hotspot off and your phone goes back to its normal Wi-Fi, with internet.

**Every time after that**
1. Open **http://keyglow.local** (iPhone, iPad, Mac, Windows) or the number address shown during setup (any device, including Android).
2. Pick a built-in song, or upload a `.mid` file made for piano. Use **Preview** to hear it, then **Send to KeyGlow**.
3. **Auto** mode plays at the set tempo; **Step** mode waits for you to tap **Next**.
4. Tap **Sound: on** to hear the piano on the phone in time with the lights. The phone downloads the song, keeps its clock lined up with the ESP32's position, and schedules each note slightly ahead, so the sound lands within about 10 ms of the LED. With Bluetooth speakers, use **Sound timing** to make up for their delay.

If KeyGlow can't find your Wi-Fi (for example at school), it starts its own **KeyGlow** hotspot again, so it always works.
To forget the saved Wi-Fi, tap **Forget Wi-Fi** on the page, or hold the **BOOT** button for 5 seconds.

The BOOT button also works: tap to start, pause or step; hold for 1 second for the next song; hold for 5 seconds to forget the Wi-Fi.

## How a MIDI file becomes lights

The browser reads the file, so the ESP32 stays simple. Notes started within 35 ms of each other become one chord. With two tracks, the higher one is the right hand. With one track, notes below middle C are the left hand.
The result is a list of steps sent to the ESP32: each step has a length in ms and the keys lit during it.
The tempo comes from the MIDI file (120 bpm if the file has none), and the tempo slider scales it from 30% to 200%.

## Credits

Piano sound: Salamander Grand Piano by Alexander Holm, licensed [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Trimmed and re-encoded for this project.
