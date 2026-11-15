#!/usr/bin/env python3
"""
Convert a simple, single-melody .mid file into a KeyGlow song for songs.h.

Usage:
    pip install mido
    python midi_to_song.py mary.mid MARY "Mary Had a Little Lamb"

Paste the printed array into songs.h and add the printed SONG(...) line to
the SONGS[] table. If the file has chords, only the top note is kept.
Durations are rounded to the nearest 16th note.
"""
import sys
import mido


def convert(path, var_name, title):
    mid = mido.MidiFile(path)
    sixteenth = mid.ticks_per_beat / 4
    tempo = 500000  # default 120 bpm

    starts = {}      # pitch -> start tick of the currently sounding note
    notes = []       # (start, end, pitch)
    tick = 0
    for msg in mido.merge_tracks(mid.tracks):
        tick += msg.time
        if msg.type == "set_tempo" and not notes and not starts:
            tempo = msg.tempo
        elif msg.type == "note_on" and msg.velocity > 0:
            starts[msg.note] = tick
        elif msg.type in ("note_off", "note_on") and msg.note in starts:
            notes.append((starts.pop(msg.note), tick, msg.note))

    # Keep the highest note at each start time (melody line)
    melody = {}
    for start, end, pitch in notes:
        if start not in melody or pitch > melody[start][1]:
            melody[start] = (end, pitch)
    timeline = sorted((s, e, p) for s, (e, p) in melody.items())
    if not timeline:
        sys.exit("No notes found in " + path)

    out = []
    pos = timeline[0][0]  # skip leading silence
    for i, (start, end, pitch) in enumerate(timeline):
        gap = round((start - pos) / sixteenth)
        if gap > 0:
            out.append((0, gap))  # rest
        next_start = timeline[i + 1][0] if i + 1 < len(timeline) else end
        end = min(end, next_start)  # cut overlaps so the melody stays single-note
        length = max(1, round((end - start) / sixteenth))
        while length > 255:  # one entry holds at most 255 sixteenths
            out.append((pitch, 255))
            length -= 255
        out.append((pitch, length))
        pos = start + length * sixteenth

    bpm = round(mido.tempo2bpm(tempo))
    print(f"// Converted from {path}")
    print(f"const Note {var_name}[] = {{")
    for k in range(0, len(out), 8):
        print("  " + " ".join(f"{{{p}, {l}}}," for p, l in out[k:k + 8]))
    print("};")
    print(f'\n// Add to SONGS[]:\n  SONG("{title}", {bpm}, {var_name}),')


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    convert(sys.argv[1], sys.argv[2], sys.argv[3])
