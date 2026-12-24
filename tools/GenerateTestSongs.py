"""Generates the bundled test songs: python tools/GenerateTestSongs.py

Assets/Songs/Soluthm Test/Audio Check   left, right, both, low/mid/high beeps, then a key sound on each key.
Assets/Songs/Soluthm Test/Judge Timing  a metronome in the BGM channel with one silent note on every beat.

The judge chart feeds AutoJudgeAdjuster (src/TimingCalibration.h): it needs 30 non-scratch hits of GOOD or
better. Its notes are silent on purpose. A beep on the note itself would sound when the key is pressed and so
could not serve as the reference. Every beep starts at the first sample of its file.
"""
import math
import struct
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "Assets/Songs/Soluthm Test"
RATE = 44100
KEY_CHANNELS = ["11", "12", "13", "14", "15", "18", "19"]


def beep(path, hz, ms=100, left=0.25, right=0.25):
    frames = RATE * ms // 1000
    attack, release = RATE // 1000, RATE // 50  # 1 ms and 20 ms, against clicks
    data = bytearray()
    for i in range(frames):
        value = math.sin(2 * math.pi * hz * i / RATE) * min(1, i / attack, (frames - i) / release)
        data += struct.pack("<hh", round(value * left * 32767), round(value * right * 32767))
    with wave.open(str(path), "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(bytes(data))


def write_chart(path, headers, objects):
    lines = [f"#{name} {value}" for name, value in headers] + [""]
    lines += [f"#{measure:03d}{channel}:{data}" for measure, channel, data in objects]
    path.write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))


def audio_check():
    folder = ROOT / "Audio Check"
    folder.mkdir(parents=True, exist_ok=True)
    beep(folder / "left.wav", 880, 250, right=0)
    beep(folder / "right.wav", 880, 250, left=0)
    beep(folder / "both.wav", 880, 250)
    beep(folder / "low.wav", 110, 250)
    beep(folder / "mid.wav", 1000, 250)
    beep(folder / "high.wav", 8000, 250, 0.12, 0.12)
    headers = [
        ("PLAYER", 1), ("GENRE", "TEST"), ("TITLE", "Audio Check"),
        ("SUBTITLE", "[L - R - BOTH - LOW/MID/HIGH - KEYS]"), ("ARTIST", "Soluthm"),
        ("BPM", 120), ("PLAYLEVEL", 1), ("DIFFICULTY", 1), ("RANK", 3), ("TOTAL", 300),
        ("WAV01", "left.wav"), ("WAV02", "right.wav"), ("WAV03", "both.wav"),
        ("WAV04", "low.wav"), ("WAV05", "mid.wav"), ("WAV06", "high.wav"),
    ]
    for key, hz in enumerate([523.25, 587.33, 659.26, 698.46, 783.99, 880.0, 987.77], 1):
        beep(folder / f"key{key}.wav", hz, 200)
        headers.append((f"WAV1{key}", f"key{key}.wav"))
    objects = [(1, "01", "0101"), (2, "01", "0202"), (3, "01", "0303"), (4, "01", "04050600")]
    # Up over measures 5-6, down over 7-8: one key per beat, resting on the eighth.
    for start, order in ((5, range(7)), (7, range(6, -1, -1))):
        for beat, key in enumerate(order):
            slots = ["00"] * 4
            slots[beat % 4] = f"1{key + 1}"
            objects.append((start + beat // 4, KEY_CHANNELS[key], "".join(slots)))
    write_chart(folder / "audio_check.bms", headers, objects)


def judge_timing():
    folder = ROOT / "Judge Timing"
    folder.mkdir(parents=True, exist_ok=True)
    beep(folder / "accent.wav", 1760, 60)
    beep(folder / "beat.wav", 880, 60)
    beep(folder / "silent.wav", 880, 20, 0, 0)
    headers = [
        ("PLAYER", 1), ("GENRE", "TEST"), ("TITLE", "Judge Timing"),
        ("SUBTITLE", "[PRESS ON THE BEEP]"), ("ARTIST", "Soluthm"),
        ("BPM", 120), ("PLAYLEVEL", 1), ("DIFFICULTY", 2), ("RANK", 3), ("TOTAL", 500),
        ("WAV01", "accent.wav"), ("WAV02", "beat.wav"), ("WAV03", "silent.wav"),
    ]
    objects = []
    # Measures 1-2 count in; 3-26 hold 96 notes on the centre key. The last two measures touch the
    # outer keys as well, which also makes this a 7 key chart.
    for measure in range(1, 27):
        objects.append((measure, "01", "01020202"))
        if 3 <= measure <= 24:
            objects.append((measure, "14", "03030303"))
        elif measure > 24:
            objects += [(measure, "11", "03000000"), (measure, "14", "00030003"), (measure, "19", "00000300")]
    objects.append((27, "01", "03"))  # keeps the song going past the last note's miss window
    write_chart(folder / "judge_timing.bms", headers, objects)


if __name__ == "__main__":
    audio_check()
    judge_timing()
    print(ROOT)
