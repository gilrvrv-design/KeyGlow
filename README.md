# KeyGlow

An LED attachment that teaches piano. A WS2812B LED strip sits above all 88 keys and lights the key to play next:
**green** for the right hand, **orange** for the left hand, and **dim blue** for the key coming after.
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

## Hardware

- ESP32 DevKit (a regular ESP32 such as the WROOM-32; in Arduino choose **ESP32 Dev Module**)
- WS2812B strip. Testing: 1 m at 60 LEDs/m (USB power is enough). Final: 1.25 m at 144 LEDs/m (180 LEDs) to cover all 88 keys (A0–C8)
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
the **test strip** (60 LEDs, 60/m, LED 0 over C2) is active; uncomment the **full piano** block (180 LEDs, 144/m, LED 0 over A0) when you upgrade, and comment out the test block.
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
